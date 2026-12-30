#include "saofara/cli/options.hpp"
#include "commands_internal.hpp"

#include "saofara/backend/sandbox.hpp"
#ifdef SAOFARA_HAS_LLVM_BACKEND
#include "saofara/backend/llvm_backend.hpp"
#include "saofara/ir/ir.hpp"
#include "saofara/protocol/compiler.hpp"
#include "saofara/diagnostics/diagnostic.hpp"

#include <iostream>
#include <optional>
#include <string>
#include <utility>

namespace saofara::cli::detail {

using Compilation = saofara::protocol::Analysis;

namespace {

std::optional<saofara::ir::Module> prepare_native_ir(
    const std::string& path,
    int& exit_code
) {
    std::string source;
    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        exit_code = 2;
        return std::nullopt;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);
    if (compilation.has_errors() || !compilation.program) {
        exit_code = 1;
        return std::nullopt;
    }

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*compilation.program, true);
    for (const auto& diagnostic : lowering.diagnostics) {
        print_diagnostic(diagnostic);
    }
    if (!lowering.module) {
        exit_code = 1;
        return std::nullopt;
    }

    exit_code = 0;
    return std::move(lowering.module);
}

} // namespace

int emit_llvm_file(const std::string& path) {
    int exit_code = 0;
    std::optional<saofara::ir::Module> module =
        prepare_native_ir(path, exit_code);

    if (!module) {
        return exit_code;
    }

    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(*module);

    if (!emitted.ok) {
        std::cerr << "error: " << emitted.error << '\n';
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
        prepare_native_ir(path, exit_code);

    if (!module) {
        return exit_code;
    }

    std::string error;
    const bool ok = object_only
        ? saofara::backend::emit_object(*module, output_path, error)
        : saofara::backend::emit_executable(*module, output_path, error);

    if (!ok) {
        std::cerr << "error: " << error << '\n';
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
        prepare_native_ir(path, exit_code);

    if (!module) {
        return exit_code;
    }

    saofara::backend::NativeExecutionOptions execution;
    execution.sandbox_mode = sandbox_mode;
    const saofara::backend::NativeResult result =
        saofara::backend::run_native(*module, execution);

    if (!result.ok) {
        std::cerr << "error: " << result.error << '\n';
        return 1;
    }

    if (result.sandbox_degraded &&
        sandbox_mode == saofara::backend::SandboxMode::BestEffort) {
        std::cerr << "warning: native sandbox isolation is degraded\n";
    }

    return result.exit_code;
}

} // namespace saofara::cli::detail
#endif // SAOFARA_HAS_LLVM_BACKEND
