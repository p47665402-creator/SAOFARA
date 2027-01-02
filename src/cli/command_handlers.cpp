#include "saofara/ast/ast_printer.hpp"
#include "saofara/cli/options.hpp"
#include "commands_internal.hpp"

#include "saofara/backend/sandbox.hpp"

#ifdef SAOFARA_HAS_LLVM_BACKEND
#include "saofara/backend/llvm_backend.hpp"
#endif
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/printer.hpp"
#include "saofara/lexer/lexer.hpp"
#include "saofara/protocol/compiler.hpp"
#include "saofara/protocol/export.hpp"
#include "saofara/protocol/json.hpp"
#include "saofara/protocol/transport.hpp"
#include "saofara/runtime/interpreter.hpp"
#include "saofara/runtime/io_host.hpp"
#include "saofara/support/limits.hpp"
#include "saofara/verify/verifier.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::cli::detail {

using Compilation = saofara::protocol::Analysis;

using CliOptions = saofara::cli::Options;

void print_usage(std::ostream& output) {
    output
        << "Usage:\n"
        << "  saofara                            Show compiler information.\n"
        << "  saofara check FILE                 Lex, parse and type-check FILE.\n"
        << "  saofara verify FILE                Verify contracts and report proofs.\n"
        << "  saofara run FILE                   Compile and execute FILE.\n"
        << "  saofara inspect FILE               Print machine-readable program data.\n"
        << "  saofara capabilities               Print machine-readable capabilities.\n"
        << "  saofara --dump-tokens FILE         Print the token stream.\n"
        << "  saofara --dump-ast FILE            Print the syntax tree.\n"
        << "  saofara --dump-ir FILE             Lower to SAO-IR and print it.\n"
        << "  saofara --dump-ir-opt FILE         Optimize SAO-IR and print it.\n"
#ifdef SAOFARA_HAS_LLVM_BACKEND
        << "  saofara --emit-llvm FILE           Emit textual LLVM IR.\n"
        << "  saofara --emit-object FILE -o OUT  Emit a native object file.\n"
        << "  saofara --emit-exe FILE -o OUT     Emit a native executable.\n"
        << "  saofara --run-native FILE          Compile and run FILE natively.\n"
#endif
        << "  saofara --protocol=jsonl           Serve JSONL requests on stdin.\n"
        << "\n"
        << "Machine-readable options:\n"
        << "  --diagnostics-format=human|json|jsonl\n"
        << "  --ir-format=text|json\n"
        << "  --request-id=ID\n"
        << "  --native-sandbox=required|best-effort|disabled\n"
        << "\n"
        << "  saofara --help                     Show this help.\n";
}

bool read_file(const std::string& path, std::string& contents) {
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        return false;
    }

    constexpr std::size_t chunk_size = 64U * 1024U;
    const std::size_t limit =
        saofara::support::ResourceLimits{}.max_source_bytes;

    contents.clear();
    std::string buffer(chunk_size, '\0');

    while (input) {
        input.read(
            buffer.data(),
            static_cast<std::streamsize>(buffer.size())
        );

        const std::streamsize count = input.gcount();

        if (count > 0) {
            const std::size_t available = limit - contents.size();

            if (static_cast<std::size_t>(count) > available) {
                return false;
            }

            contents.append(
                buffer.data(),
                static_cast<std::size_t>(count)
            );
        }

        if (input.bad()) {
            return false;
        }

        if (input.eof()) {
            break;
        }

        if (input.fail()) {
            return false;
        }
    }

    return true;
}

[[nodiscard]] bool llvm_backend_available() noexcept {
#ifdef SAOFARA_HAS_LLVM_BACKEND
    return true;
#else
    return false;
#endif
}

Compilation compile_source(std::string source, const std::string& path) {
    return saofara::protocol::analyze_source(std::move(source), path);
}

int check_file(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    return compilation.has_errors() ? 1 : 0;
}

int verify_file(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.has_errors() || !compilation.program) {
        return 1;
    }

    const saofara::verify::VerificationResult result =
        saofara::verify::verify_program(*compilation.program);

    for (const auto& diagnostic : result.diagnostics) {
        print_diagnostic(diagnostic);
    }

    for (const auto& contract : result.contracts) {
        std::cout
            << contract.function_name << ' '
            << (contract.kind == saofara::ast::ContractKind::Requires
                    ? "requires"
                    : "ensures")
            << ": "
            << saofara::verify::contract_status_name(contract.status)
            << " (line " << contract.span.start.line << ")\n";
    }

    return result.ok ? 0 : 1;
}

std::optional<saofara::ir::Module> prepare_ir(
    const std::string& path,
    bool optimize,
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
        saofara::protocol::lower_program(*compilation.program, optimize);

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

int dump_ir(const std::string& path, bool optimize) {
    int exit_code = 0;
    std::optional<saofara::ir::Module> module =
        prepare_ir(path, optimize, exit_code);

    if (!module) {
        return exit_code;
    }

    std::cout << saofara::ir::dump_module(*module);
    return 0;
}

int run_file(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.has_errors() || !compilation.program) {
        return 1;
    }

    saofara::runtime::StdioIoHost io_host(std::cin, std::cout, std::cerr);
    saofara::runtime::Interpreter interpreter(
        *compilation.program, path, &io_host
    );
    saofara::runtime::Interpreter::Result result = interpreter.run();

    for (const auto& diagnostic : result.diagnostics) {
        print_diagnostic(diagnostic);
    }

    return result.ok ? result.exit_code : 1;
}

} // namespace saofara::cli::detail
