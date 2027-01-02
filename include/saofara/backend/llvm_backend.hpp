#ifndef SAOFARA_BACKEND_LLVM_BACKEND_HPP
#define SAOFARA_BACKEND_LLVM_BACKEND_HPP

#include "saofara/backend/sandbox_mode.hpp"
#include "saofara/ir/ir.hpp"

#include <chrono>
#include <cstdint>
#include <string>

namespace saofara::backend {

struct EmitResult {
    bool ok = false;
    std::string text;
    std::string error;
};

struct NativeExecutionOptions {
    std::chrono::milliseconds timeout{10000};
    std::chrono::milliseconds termination_grace{250};
    std::chrono::seconds cpu_time_limit{5};
    std::uint64_t memory_limit_bytes{256ULL * 1024ULL * 1024ULL};
    SandboxMode sandbox_mode = SandboxMode::Required;
};

struct NativeResult {
    bool ok = false;
    bool timed_out = false;
    bool sandbox_degraded = false;
    int exit_code = 0;
    std::string sandbox_backend;
    std::string stdout_text;
    std::string error;
};

[[nodiscard]] EmitResult emit_llvm(const ir::Module& module);

[[nodiscard]] bool emit_object(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
);

[[nodiscard]] bool emit_executable(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
);

[[nodiscard]] NativeResult run_native(
    const ir::Module& module,
    const NativeExecutionOptions& options = {}
);

[[nodiscard]] std::string clang_executable();

} // namespace saofara::backend

#endif // SAOFARA_BACKEND_LLVM_BACKEND_HPP
