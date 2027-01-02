#ifndef SAOFARA_BACKEND_SANDBOX_HPP
#define SAOFARA_BACKEND_SANDBOX_HPP

#include "saofara/backend/sandbox_mode.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace saofara::backend {

struct SandboxCapabilities {
    bool filesystem_restriction = false;
    bool syscall_filter = false;
    bool process_containment = false;
    bool resource_limits = false;
    bool mandatory_satisfied = false;
    std::string backend;
    std::string detail;
};

struct SandboxPolicy {
    SandboxMode mode = SandboxMode::Required;
    std::chrono::milliseconds timeout{10000};
    std::chrono::milliseconds termination_grace{250};
    std::chrono::seconds cpu_time_limit{5};
    std::uint64_t memory_limit_bytes{256ULL * 1024ULL * 1024ULL};
    std::uint64_t file_size_limit_bytes{16ULL * 1024ULL * 1024ULL};
    std::uint64_t max_output_bytes{16ULL * 1024ULL * 1024ULL};
    std::uint32_t process_limit = 8;
    std::uint32_t file_descriptor_limit = 32;
    std::filesystem::path working_directory;
    bool restrict_filesystem = true;
    bool filter_syscalls = true;
};

struct SandboxResult {
    bool launched = false;
    bool timed_out = false;
    bool signaled = false;
    bool isolation_degraded = false;
    int exit_code = 0;
    int signal = 0;
    std::string backend;
    std::string stdout_text;
    std::string error;
};

[[nodiscard]] SandboxCapabilities probe_sandbox();

[[nodiscard]] SandboxResult run_sandboxed(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy
);

} // namespace saofara::backend

#endif // SAOFARA_BACKEND_SANDBOX_HPP
