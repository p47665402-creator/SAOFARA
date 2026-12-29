#ifndef SAOFARA_BACKEND_SANDBOX_MODE_HPP
#define SAOFARA_BACKEND_SANDBOX_MODE_HPP

namespace saofara::backend {

enum class SandboxMode {
    Required,
    BestEffort,
    Disabled
};

} // namespace saofara::backend

#endif // SAOFARA_BACKEND_SANDBOX_MODE_HPP
