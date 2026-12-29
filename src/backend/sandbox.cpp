#include "saofara/backend/sandbox.hpp"
#include "sandbox_platform.hpp"

namespace saofara::backend {

SandboxCapabilities probe_sandbox() {
#if defined(__unix__) || defined(__APPLE__)
    return probe_sandbox_unix();
#elif defined(_WIN32)
    SandboxCapabilities capabilities;
    capabilities.resource_limits = true;
    capabilities.process_containment = true;
    capabilities.mandatory_satisfied = true;
    capabilities.backend = "windows-job-object";
    capabilities.detail =
        "Job Object limits and descendant containment; no filesystem or "
        "syscall sandbox";
    return capabilities;
#else
    SandboxCapabilities capabilities;
    capabilities.backend = "none";
    capabilities.detail = "process execution is not supported";
    capabilities.mandatory_satisfied = false;
    return capabilities;
#endif
}

SandboxResult run_sandboxed(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy
) {
    const SandboxCapabilities capabilities = probe_sandbox();

#if defined(__unix__) || defined(__APPLE__)
    return run_sandboxed_unix(arguments, policy, capabilities);
#elif defined(_WIN32)
    return run_sandboxed_windows(arguments, policy, capabilities);
#else
    SandboxResult result;
    result.backend = capabilities.backend;
    result.error = "process execution is not supported on this platform";
    return result;
#endif
}

} // namespace saofara::backend
