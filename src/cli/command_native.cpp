#include "saofara/cli/options.hpp"
#include "commands_internal.hpp"

#include "saofara/backend/sandbox.hpp"
#ifdef SAOFARA_HAS_LLVM_BACKEND
#include "saofara/backend/llvm_backend.hpp"

#include <iostream>
#include <string>

namespace saofara::cli::detail {

int emit_llvm_file(const std::string& path) {
    int exit_code = 0;
    std::optional<saofara::ir::Module> module =
        prepare_ir(path, true, exit_code);

    if (!module) {
        return exit_code;
    }

    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(*module);

    if (!emitted.ok) {
        std::cerr << "error: " << emitted.error << '\\n';
        return 1;
    }

    std::cout << emitted.text;
    return 0;
}

int emit_native_file(
    const std::string& path,
    const std::string& output_path,
    bool object_only
) {
    int exit_code = 0;
    std::optional<saofara::ir::Module> module =
        prepare_ir(path, true, exit_code);

    if (!module) {
        return exit_code;
    }

    std::string error;
    const bool ok = object_only
        ? saofara::backend::emit_object(*module, output_path, error)
        : saofara::backend::emit_executable(*module, output_path, error);

    if (!ok) {
        std::cerr << "error: " << error << '\\n';
        return 1;
    }

    return 0;
}

int run_native_file(
    const std::string& path,
    saofara::backend::SandboxMode sandbox_mode
) {
    int exit_code = 0;
    std::optional<saofara::ir::Module> module =
        prepare_ir(path, true, exit_code);

    if (!module) {
        return exit_code;
    }

    saofara::backend::NativeExecutionOptions execution;
    execution.sandbox_mode = sandbox_mode;
    const saofara::backend::NativeResult result =
        saofara::backend::run_native(*module, execution);

    if (!result.ok) {
        std::cerr << "error: " << result.error << '\\n';
        return 1;
    }

    if (result.sandbox_degraded &&
        sandbox_mode == saofara::backend::SandboxMode::BestEffort) {
        std::cerr << "warning: native sandbox isolation is degraded\\n";
    }

    return result.exit_code;
}

} // namespace saofara::cli::detail
#endif // SAOFARA_HAS_LLVM_BACKEND
