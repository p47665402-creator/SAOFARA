#include "saofara/backend/llvm_backend.hpp"

#include "saofara/backend/sandbox.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace saofara::backend {

namespace {

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds default_clang_timeout = 60s;
constexpr std::chrono::seconds default_clang_cpu_limit = 60s;
constexpr std::uint64_t default_clang_memory_limit =
    1024ULL * 1024ULL * 1024ULL;

class TemporaryDirectory {
public:
    explicit TemporaryDirectory(std::filesystem::path path)
        : path_(std::move(path)) {}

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

std::optional<std::filesystem::path> create_temporary_directory(
    std::string& error
) {
    std::error_code code;
    const std::filesystem::path base =
        std::filesystem::temp_directory_path(code);

    if (code) {
        error = "cannot locate the temporary directory: " + code.message();
        return std::nullopt;
    }

#if defined(__unix__) || defined(__APPLE__)
    const std::string pattern =
        (base / "saofara-native-XXXXXX").string();
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');

    if (mkdtemp(buffer.data()) == nullptr) {
        error = "cannot create a temporary directory: " +
                std::string(std::strerror(errno));
        return std::nullopt;
    }

    return std::filesystem::path(buffer.data());
#else
    std::random_device random;

    for (int attempt = 0; attempt < 32; ++attempt) {
        std::ostringstream name;
        name << "saofara-native-" << std::hex
             << (static_cast<std::uint64_t>(random()) << 32U)
             << static_cast<std::uint64_t>(random());
        const std::filesystem::path candidate = base / name.str();

        if (!std::filesystem::create_directory(candidate, code)) {
            if (!code) {
                continue;
            }

            error = "cannot create a temporary directory: " + code.message();
            return std::nullopt;
        }

        std::filesystem::permissions(
            candidate,
            std::filesystem::perms::owner_all,
            std::filesystem::perm_options::replace,
            code
        );

        if (code) {
            std::error_code ignored;
            std::filesystem::remove_all(candidate, ignored);
            error = "cannot restrict the temporary directory: " +
                    code.message();
            return std::nullopt;
        }

        return candidate;
    }

    error = "cannot create a unique temporary directory";
    return std::nullopt;
#endif
}

bool write_text_file(
    const std::filesystem::path& path,
    const std::string& text,
    std::string& error
) {
    std::ofstream output(path, std::ios::binary);

    if (!output) {
        error = "cannot write '" + path.string() + "'";
        return false;
    }

    output << text;

    if (!output) {
        error = "cannot write '" + path.string() + "'";
        return false;
    }

    return true;
}

bool compile_ir(
    const std::string& ir,
    const std::string& output_path,
    bool object_only,
    std::string& error
) {
    std::optional<std::filesystem::path> directory =
        create_temporary_directory(error);

    if (!directory) {
        return false;
    }

    TemporaryDirectory cleanup(*directory);
    const std::filesystem::path source = cleanup.path() / "module.ll";

    if (!write_text_file(source, ir, error)) {
        return false;
    }

    const std::filesystem::path adapter =
        cleanup.path() / "native_io_adapter.c";
    if (!object_only) {
        const std::string adapter_source = R"SAO(#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

int32_t sao_io_write_v1(
    const void *data,
    uint64_t length,
    uint64_t *bytes_written
) {
    if (bytes_written == NULL) {
        return 1;
    }
    *bytes_written = 0;
    if (data == NULL && length != 0) {
        return 1;
    }
    if (length > (uint64_t)SIZE_MAX) {
        return 1;
    }

    const unsigned char *bytes = (const unsigned char *)data;
    size_t offset = 0;
    const size_t total = (size_t)length;
    while (offset < total) {
        const size_t written = fwrite(bytes + offset, 1, total - offset, stdout);
        if (written == 0) {
            *bytes_written = (uint64_t)offset;
            return 1;
        }
        offset += written;
    }
    *bytes_written = (uint64_t)offset;
    return fflush(stdout) == 0 ? 0 : 1;
}

int32_t sao_io_write_cstr_v1(const char *data) {
    if (data == NULL) {
        return 1;
    }
    const uint64_t length = (uint64_t)strlen(data);
    uint64_t bytes_written = 0;
    const int32_t status = sao_io_write_v1(data, length, &bytes_written);
    return status == 0 && bytes_written == length ? 0 : 1;
}

int32_t sao_io_print_i32_v1(int32_t value) {
    char buffer[16];
    const int length = snprintf(buffer, sizeof(buffer), "%d", (int)value);
    if (length < 0 || (size_t)length >= sizeof(buffer)) {
        return 1;
    }
    uint64_t bytes_written = 0;
    const int32_t status =
        sao_io_write_v1(buffer, (uint64_t)length, &bytes_written);
    return status == 0 && bytes_written == (uint64_t)length ? 0 : 1;
}
)SAO";
        if (!write_text_file(adapter, adapter_source, error)) {
            return false;
        }
    }

    const std::string clang = clang_executable();
    std::vector<std::string> arguments{
        clang,
        "-Wno-override-module",
        "-x",
        "ir"
    };

    if (object_only) {
        arguments.emplace_back("-c");
    }

    arguments.push_back(source.string());
    if (!object_only) {
        arguments.emplace_back("-x");
        arguments.emplace_back("c");
        arguments.push_back(adapter.string());
    }
    arguments.push_back("-o");
    arguments.push_back(output_path);

    SandboxPolicy policy;
    policy.mode = SandboxMode::Disabled;
    policy.timeout = default_clang_timeout;
    policy.cpu_time_limit = default_clang_cpu_limit;
    policy.memory_limit_bytes = default_clang_memory_limit;
    policy.file_size_limit_bytes = 0;
    policy.process_limit = 0;
    policy.file_descriptor_limit = 0;
    policy.restrict_filesystem = false;
    policy.filter_syscalls = false;

    const SandboxResult status = run_sandboxed(arguments, policy);

    if (!status.launched || status.timed_out || status.signaled ||
        status.exit_code != 0) {
        if (!status.error.empty()) {
            error = status.error;
        } else if (status.timed_out) {
            error = "clang timed out";
        } else if (status.signaled) {
            error = "clang terminated by signal " +
                    std::to_string(status.signal);
        } else {
            error = "clang failed with exit status " +
                    std::to_string(status.exit_code);
        }

        return false;
    }

    return true;
}

} // namespace

std::string clang_executable() {
    if (const char* configured = std::getenv("SAOFARA_CLANG");
        configured != nullptr && *configured != '\0') {
        return configured;
    }

#ifdef SAOFARA_CLANG_EXECUTABLE
    return SAOFARA_CLANG_EXECUTABLE;
#else
    return "clang";
#endif
}

bool emit_object(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
) {
    const EmitResult emitted = emit_llvm(module);

    if (!emitted.ok) {
        error = emitted.error;
        return false;
    }

    return compile_ir(emitted.text, output_path, true, error);
}

bool emit_executable(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
) {
    const EmitResult emitted = emit_llvm(module);

    if (!emitted.ok) {
        error = emitted.error;
        return false;
    }

    return compile_ir(emitted.text, output_path, false, error);
}

NativeResult run_native(
    const ir::Module& module,
    const NativeExecutionOptions& options
) {
    NativeResult result;

    if (options.timeout <= 0ms) {
        result.error = "native execution timeout must be positive";
        return result;
    }

    constexpr std::uint64_t minimum_memory_limit =
        16ULL * 1024ULL * 1024ULL;

    if (options.memory_limit_bytes > 0 &&
        options.memory_limit_bytes < minimum_memory_limit) {
        result.error =
            "native memory limit is too small; the minimum is 16 MiB";
        return result;
    }

    std::string error;
    std::optional<std::filesystem::path> directory =
        create_temporary_directory(error);

    if (!directory) {
        result.error = std::move(error);
        return result;
    }

    TemporaryDirectory cleanup(*directory);
    const std::filesystem::path executable = cleanup.path() / "program.out";

    if (!emit_executable(module, executable.string(), error)) {
        result.error = std::move(error);
        return result;
    }

    SandboxPolicy policy;
    policy.mode = options.sandbox_mode;
    policy.timeout = options.timeout;
    policy.termination_grace = options.termination_grace;
    policy.cpu_time_limit = options.cpu_time_limit;
    policy.memory_limit_bytes = options.memory_limit_bytes;
    policy.working_directory = cleanup.path();

    const std::vector<std::string> arguments{executable.string()};
    const SandboxResult process = run_sandboxed(arguments, policy);
    result.timed_out = process.timed_out;
    result.sandbox_backend = process.backend;
    result.sandbox_degraded = process.isolation_degraded;
    result.stdout_text = process.stdout_text;

    if (!process.launched) {
        result.error = process.error.empty()
            ? "native executable failed to start"
            : process.error;
        return result;
    }

    if (process.timed_out) {
        result.error = process.error;
        return result;
    }

    if (process.signaled) {
        result.error = "native executable terminated by signal " +
                       std::to_string(process.signal);
        return result;
    }

    result.ok = true;
    result.exit_code = process.exit_code;
    return result;
}

} // namespace saofara::backend
