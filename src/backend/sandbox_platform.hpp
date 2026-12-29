#ifndef SAOFARA_BACKEND_SANDBOX_PLATFORM_HPP
#define SAOFARA_BACKEND_SANDBOX_PLATFORM_HPP

#include "saofara/backend/sandbox.hpp"

#if defined(__unix__) || defined(__APPLE__)
namespace saofara::backend {

[[nodiscard]] SandboxCapabilities probe_sandbox_unix();

[[nodiscard]] SandboxResult run_sandboxed_unix(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    const SandboxCapabilities& capabilities
);

} // namespace saofara::backend
#endif

#if defined(_WIN32)
namespace saofara::backend {

[[nodiscard]] SandboxResult run_sandboxed_windows(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    const SandboxCapabilities& capabilities
);

} // namespace saofara::backend
#endif

#endif // SAOFARA_BACKEND_SANDBOX_PLATFORM_HPP
