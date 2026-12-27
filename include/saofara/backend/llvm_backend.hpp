#ifndef SAOFARA_BACKEND_LLVM_BACKEND_HPP
#define SAOFARA_BACKEND_LLVM_BACKEND_HPP

#include "saofara/ir/ir.hpp"

#include <string>

namespace saofara::backend {

struct EmitResult {
    bool ok = false;
    std::string text;
    std::string error;
};

struct NativeResult {
    bool ok = false;
    int exit_code = 0;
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

[[nodiscard]] NativeResult run_native(const ir::Module& module);

[[nodiscard]] std::string clang_executable();

} // namespace saofara::backend

#endif // SAOFARA_BACKEND_LLVM_BACKEND_HPP
