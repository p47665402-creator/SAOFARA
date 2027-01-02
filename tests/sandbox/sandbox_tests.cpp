#include "saofara/backend/sandbox.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#ifndef SAOFARA_SANDBOX_CHILD
#error "SAOFARA_SANDBOX_CHILD must point to the sandbox helper executable"
#endif

#if defined(__SANITIZE_ADDRESS__)
#define SAOFARA_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SAOFARA_TEST_ASAN 1
#endif
#endif

#ifndef SAOFARA_TEST_ASAN
#define SAOFARA_TEST_ASAN 0
#endif

namespace {

constexpr bool address_sanitized = SAOFARA_TEST_ASAN != 0;

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        std::error_code code;
        const std::filesystem::path base =
            std::filesystem::temp_directory_path(code);
        require(!code, "cannot locate the temporary directory");

        for (int attempt = 0; attempt < 32; ++attempt) {
            const std::filesystem::path candidate =
                base / ("saofara-sandbox-test-" +
                        std::to_string(static_cast<unsigned long long>(
                            std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()
                        )) +
                        "-" + std::to_string(attempt));

            if (std::filesystem::create_directory(candidate, code)) {
                path_ = candidate;
                return;
            }

            require(!code, "cannot create a temporary directory");
        }

        fail("cannot create a unique temporary directory");
    }

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
};

saofara::backend::SandboxPolicy default_policy(
    const std::filesystem::path& working_directory
) {
    saofara::backend::SandboxPolicy policy;
    policy.mode = saofara::backend::SandboxMode::Required;
    policy.timeout = std::chrono::milliseconds(2000);
    policy.cpu_time_limit = std::chrono::seconds(2);
    policy.memory_limit_bytes = address_sanitized
        ? 0
        : 128ULL * 1024ULL * 1024ULL;
    policy.working_directory = working_directory;
    return policy;
}

saofara::backend::SandboxResult run_child(
    const saofara::backend::SandboxPolicy& policy,
    const std::vector<std::string>& extra
) {
    std::vector<std::string> arguments{SAOFARA_SANDBOX_CHILD};
    arguments.insert(arguments.end(), extra.begin(), extra.end());

#if !defined(_WIN32)
    // LeakSanitizer uses ptrace internally; the sandbox deliberately blocks it.
    (void)setenv("ASAN_OPTIONS", "detect_leaks=0", 1);
#endif

    return saofara::backend::run_sandboxed(arguments, policy);
}

void require_exit(
    const saofara::backend::SandboxResult& result,
    int expected,
    const std::string& label
) {
    require(
        result.launched,
        label + " did not start: " + result.error
    );
    require(
        !result.timed_out,
        label + " unexpectedly timed out"
    );
    require(
        !result.signaled,
        label + " was killed by a signal instead of a controlled failure"
    );
    require(
        result.exit_code == expected,
        label + " expected exit " + std::to_string(expected) +
        ", got " + std::to_string(result.exit_code) +
        " (" + result.error + ")"
    );
}

void test_capabilities() {
    const saofara::backend::SandboxCapabilities capabilities =
        saofara::backend::probe_sandbox();

    require(!capabilities.backend.empty(), "sandbox backend must be reported");
    require(
        capabilities.resource_limits,
        "resource limits must be available on supported platforms"
    );
    require(
        capabilities.process_containment,
        "process containment must be available on supported platforms"
    );

    std::cout << "[sandbox] backend=" << capabilities.backend
              << " mandatory="
              << (capabilities.mandatory_satisfied ? "yes" : "no")
              << " detail=" << capabilities.detail << '\n';
}

void test_normal_exit_and_timeout() {
    TemporaryDirectory directory;
    auto policy = default_policy(directory.path());
    const auto capabilities = saofara::backend::probe_sandbox();
    if (!capabilities.mandatory_satisfied) {
        policy.mode = saofara::backend::SandboxMode::BestEffort;
    }

    const auto normal = run_child(policy, {"exit"});
    require_exit(normal, 0, "normal child");

    auto sleeper_policy = policy;
    sleeper_policy.timeout = std::chrono::milliseconds(150);
    const auto sleeper = run_child(sleeper_policy, {"sleep"});
    require(sleeper.launched, "sleeping child did not start");
    require(sleeper.timed_out, "sleeping child must be terminated by timeout");
}

void test_stdout_limit() {
    TemporaryDirectory directory;
    auto policy = default_policy(directory.path());
    const auto capabilities = saofara::backend::probe_sandbox();
    if (!capabilities.mandatory_satisfied) {
        policy.mode = saofara::backend::SandboxMode::BestEffort;
    }
    policy.max_output_bytes = 8192;
    const auto exact = run_child(policy, {"write_exact"});
    require_exit(exact, 0, "stdout exactly at limit");
    require(exact.stdout_text.size() == policy.max_output_bytes,
            "stdout exactly at configured limit must be accepted");

    const auto result = run_child(policy, {"flood"});
    require(result.launched, "stdout flood child did not start: " + result.error);
    require(!result.timed_out, "stdout flood must not be reported as timeout");
    require(result.stdout_text.size() == policy.max_output_bytes,
            "stdout capture must stop exactly at configured limit");
    require(result.error.find("stdout exceeded") != std::string::npos,
            "stdout overflow must produce a deterministic error");
}

void test_memory_limit() {
#if defined(__APPLE__)
    // macOS has no enforceable RLIMIT_AS equivalent.
    std::cout << "[sandbox] address-space limit test skipped on macOS\n";
    return;
#endif
    if (address_sanitized) {
        std::cout << "[sandbox] memory limit test skipped under ASan\n";
        return;
    }

    TemporaryDirectory directory;
    auto policy = default_policy(directory.path());
    const auto capabilities = saofara::backend::probe_sandbox();
    if (!capabilities.mandatory_satisfied) {
        policy.mode = saofara::backend::SandboxMode::BestEffort;
    }
    policy.memory_limit_bytes = 32ULL * 1024ULL * 1024ULL;

    const auto result = run_child(policy, {"memory"});
    require(result.launched, "memory child did not start: " + result.error);
    require(
        !result.timed_out,
        "memory child must fail through the memory limit, not the timeout"
    );
    require(
        result.exit_code != 0,
        "memory child must not succeed beyond its address-space limit"
    );
}

void test_linux_isolation() {
#if defined(__linux__)
    const auto capabilities = saofara::backend::probe_sandbox();

    if (!capabilities.mandatory_satisfied) {
        std::cout << "[sandbox] isolation tests skipped: "
                  << capabilities.detail << '\n';
        return;
    }

    TemporaryDirectory directory;
    const auto policy = default_policy(directory.path());

    const auto write = run_child(
        policy,
        {"write", "escape.txt"}
    );
    require_exit(write, 42, "filesystem write denial");

    TemporaryDirectory secret_directory;
    const std::filesystem::path secret =
        secret_directory.path() / "secret.txt";
    std::ofstream(secret) << "secret";
    const auto read = run_child(
        policy,
        {"read", secret.string()}
    );
    require_exit(read, 43, "filesystem read denial outside the work directory");

    const auto spawn = run_child(policy, {"spawn"});
    require_exit(spawn, 46, "descendant process denial");

    const auto network = run_child(policy, {"network"});
    require_exit(network, 47, "network syscall denial");
#endif
}

} // namespace

int main() {
    test_capabilities();
    test_normal_exit_and_timeout();
    test_stdout_limit();
    test_memory_limit();
    test_linux_isolation();
    std::cout << "sandbox tests passed\n";
    return 0;
}
