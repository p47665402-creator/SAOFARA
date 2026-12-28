#include "saofara/ast/ast_printer.hpp"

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

namespace saofara {

#ifndef SAOFARA_PROJECT_VERSION
#define SAOFARA_PROJECT_VERSION "0.1.1"
#endif

constexpr std::string_view PROJECT_NAME = "SAOFARA";
constexpr std::string_view PROJECT_VERSION = SAOFARA_PROJECT_VERSION;

void print_banner() {
    std::cout << "================================\n";
    std::cout << "       " << PROJECT_NAME << "\n";
    std::cout << "================================\n";
    std::cout << "Version: " << PROJECT_VERSION << '\n';
    std::cout << "AI-native programming language\n";
#if defined(SAOFARA_HAS_LLVM_BACKEND)
    std::cout << "Compiler status: front end, SAO-IR, interpreter, protocol "
                 "and native backend\n";
#else
    std::cout << "Compiler status: front end, SAO-IR, interpreter and "
                 "protocol\n";
#endif
    std::cout << "================================\n";
}

} // namespace saofara

namespace {

using Compilation = saofara::protocol::Analysis;

struct CliOptions {
    std::string diagnostics_format = "human";
    std::string ir_format = "text";
    std::string request_id = "cli";
    bool protocol_jsonl = false;
    saofara::backend::SandboxMode native_sandbox =
        saofara::backend::SandboxMode::Required;
    std::vector<std::string> arguments;
};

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

[[nodiscard]] std::optional<std::string> option_value(
    const std::vector<std::string>& arguments,
    std::size_t& index,
    std::string_view name,
    std::string& error
) {
    const std::string argument = arguments[index];
    const std::string prefix = std::string(name) + "=";

    if (argument.rfind(prefix, 0) == 0) {
        return argument.substr(prefix.size());
    }

    if (argument == name) {
        if (index + 1 >= arguments.size()) {
            error = "missing value after '" + std::string(name) + "'";
            return std::nullopt;
        }

        ++index;
        return arguments[index];
    }

    return std::nullopt;
}

[[nodiscard]] std::optional<CliOptions> parse_cli_options(
    const std::vector<std::string>& arguments,
    std::string& error
) {
    CliOptions options;

    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string& argument = arguments[index];

        if (auto value = option_value(
                arguments,
                index,
                "--diagnostics-format",
                error
            )) {
            options.diagnostics_format = std::move(*value);
            continue;
        }

        if (auto value = option_value(arguments, index, "--ir-format", error)) {
            options.ir_format = std::move(*value);
            continue;
        }

        if (auto value = option_value(arguments, index, "--request-id", error)) {
            options.request_id = std::move(*value);
            continue;
        }

        if (auto value = option_value(
                arguments,
                index,
                "--native-sandbox",
                error
            )) {
            if (*value == "required") {
                options.native_sandbox =
                    saofara::backend::SandboxMode::Required;
            } else if (*value == "best-effort") {
                options.native_sandbox =
                    saofara::backend::SandboxMode::BestEffort;
            } else if (*value == "disabled") {
                options.native_sandbox =
                    saofara::backend::SandboxMode::Disabled;
            } else {
                error = "unsupported native sandbox mode '" + *value + "'";
                return std::nullopt;
            }

            continue;
        }

        if (auto value = option_value(arguments, index, "--protocol", error)) {
            if (*value != "jsonl") {
                error = "unsupported protocol '" + *value + "'";
                return std::nullopt;
            }

            options.protocol_jsonl = true;
            continue;
        }

        if (argument == "--jsonl") {
            options.protocol_jsonl = true;
            continue;
        }

        options.arguments.push_back(argument);
    }

    if (!error.empty()) {
        return std::nullopt;
    }

    if (options.diagnostics_format != "human" &&
        options.diagnostics_format != "json" &&
        options.diagnostics_format != "jsonl") {
        error = "unsupported diagnostics format '" +
                options.diagnostics_format + "'";
        return std::nullopt;
    }

    if (options.ir_format != "text" && options.ir_format != "json") {
        error = "unsupported IR format '" + options.ir_format + "'";
        return std::nullopt;
    }

    if (options.request_id.empty()) {
        error = "request id must not be empty";
        return std::nullopt;
    }

    if (options.protocol_jsonl && !options.arguments.empty()) {
        error = "--protocol=jsonl does not accept command arguments";
        return std::nullopt;
    }

    return options;
}

void emit_json_value(
    const saofara::protocol::json::Value& value,
    bool pretty
) {
    std::cout << value.dump(pretty) << '\n';
}

void emit_machine_error(
    const CliOptions& options,
    std::string_view operation,
    std::string_view code,
    std::string_view message
) {
    emit_json_value(
        saofara::protocol::error_response(
            options.request_id,
            operation,
            code,
            message
        ),
        options.diagnostics_format != "jsonl"
    );
}

void emit_diagnostic_stream(
    const std::vector<saofara::diagnostics::Diagnostic>& diagnostics,
    std::string_view request_id
) {
    for (const auto& diagnostic : diagnostics) {
        std::cout
            << saofara::protocol::diagnostic_message(diagnostic, request_id)
                   .dump()
            << '\n';
    }
}

[[nodiscard]] bool is_machine_diagnostics(const CliOptions& options) {
    return options.diagnostics_format != "human";
}

std::string quote_lexeme(std::string_view text) {
    std::string result;
    result.reserve(text.size() + 2);
    result.push_back('"');

    for (char character : text) {
        const auto value = static_cast<unsigned char>(character);

        switch (value) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (value < 0x20 || value >= 0x7F) {
                    char buffer[8];
                    std::snprintf(
                        buffer,
                        sizeof(buffer),
                        "\\x%02X",
                        static_cast<unsigned int>(value)
                    );
                    result += buffer;
                } else {
                    result.push_back(static_cast<char>(value));
                }
        }
    }

    result.push_back('"');
    return result;
}

void print_diagnostic(const saofara::diagnostics::Diagnostic& diagnostic) {
    std::cerr
        << saofara::diagnostics::severity_name(diagnostic.severity)
        << '[' << diagnostic.code << "]: "
        << diagnostic.message << "\n\n";

    std::cerr
        << "  --> " << diagnostic.source
        << ':' << diagnostic.range.start.line
        << ':' << diagnostic.range.start.column << "\n\n";

    std::cerr
        << "  Phase: "
        << saofara::diagnostics::phase_name(diagnostic.phase) << "\n\n";

    std::cerr
        << "  Explanation:\n"
        << "  " << diagnostic.explanation << "\n\n";
}

void print_diagnostics(const Compilation& compilation) {
    for (const auto& diagnostic : compilation.diagnostics) {
        print_diagnostic(diagnostic);
    }
}

Compilation compile_source(std::string source, const std::string& path) {
    return saofara::protocol::analyze_source(std::move(source), path);
}

int dump_tokens(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 1;
    }

    saofara::lexer::Lexer lexer(source, path);
    const auto tokens = lexer.tokenize();

    for (const auto& token : tokens) {
        std::cout
            << saofara::lexer::token_type_name(token.type)
            << ' ' << quote_lexeme(token.lexeme)
            << ' ' << token.span.start.line
            << ':' << token.span.start.column
            << '-' << token.span.end.line
            << ':' << token.span.end.column
            << '\n';
    }

    bool has_error = false;

    for (const auto& diagnostic : lexer.diagnostics()) {
        if (diagnostic.severity == saofara::diagnostics::Severity::Error) {
            has_error = true;
        }

        print_diagnostic(diagnostic);
    }

    return has_error ? 1 : 0;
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

int dump_ast(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.program) {
        std::cout << saofara::ast::dump_program(*compilation.program);
    }

    return compilation.has_errors() ? 1 : 0;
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

int check_file_machine(const std::string& path, const CliOptions& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "check",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    const bool valid = !compilation.has_errors();

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(compilation.diagnostics, options.request_id);
    }

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "check",
            saofara::protocol::analysis_result(valid, compilation.diagnostics)
        ),
        options.diagnostics_format != "jsonl"
    );

    return valid ? 0 : 1;
}

int verify_file_machine(const std::string& path, const CliOptions& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "verify",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    bool verification_ok = false;
    saofara::protocol::json::Value contracts =
        saofara::protocol::json::Value::array();

    if (!compilation.has_errors() && compilation.program) {
        const saofara::verify::VerificationResult verified =
            saofara::verify::verify_program(*compilation.program);
        verification_ok = verified.ok;
        diagnostics.insert(
            diagnostics.end(),
            verified.diagnostics.begin(),
            verified.diagnostics.end()
        );

        for (const auto& contract : verified.contracts) {
            saofara::protocol::json::Value entry =
                saofara::protocol::json::Value::object();
            entry.set(
                "function",
                saofara::protocol::json::Value::string(
                    contract.function_name
                )
            );
            entry.set(
                "kind",
                saofara::protocol::json::Value::string(
                    contract.kind == saofara::ast::ContractKind::Requires
                        ? "requires"
                        : "ensures"
                )
            );
            entry.set(
                "status",
                saofara::protocol::json::Value::string(
                    std::string(
                        saofara::verify::contract_status_name(contract.status)
                    )
                )
            );
            entry.set(
                "span",
                saofara::protocol::span_value(contract.span)
            );
            contracts.push(std::move(entry));
        }
    }

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(diagnostics, options.request_id);
    }

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(
            !compilation.has_errors(),
            diagnostics
        );
    result.set(
        "verification_ok",
        saofara::protocol::json::Value::boolean(verification_ok)
    );
    result.set("contracts", std::move(contracts));

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "verify",
            std::move(result)
        ),
        options.diagnostics_format != "jsonl"
    );

    return verification_ok ? 0 : 1;
}

int run_file_machine(const std::string& path, const CliOptions& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "run",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        if (options.diagnostics_format == "jsonl") {
            emit_diagnostic_stream(
                compilation.diagnostics,
                options.request_id
            );
        }

        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set(
            "executed",
            saofara::protocol::json::Value::boolean(false)
        );
        result.set("runtime_ok", saofara::protocol::json::Value::boolean(false));
        result.set("exit_code", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "run",
                std::move(result)
            ),
            options.diagnostics_format != "jsonl"
        );
        return 1;
    }

    saofara::runtime::Interpreter interpreter(*compilation.program, path);
    saofara::runtime::Interpreter::Result result = interpreter.run();

    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    diagnostics.insert(
        diagnostics.end(),
        result.diagnostics.begin(),
        result.diagnostics.end()
    );

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(diagnostics, options.request_id);
    }

    saofara::protocol::json::Value json_result =
        saofara::protocol::analysis_result(true, diagnostics);
    json_result.set(
        "executed",
        saofara::protocol::json::Value::boolean(true)
    );
    json_result.set(
        "runtime_ok",
        saofara::protocol::json::Value::boolean(result.ok)
    );
    json_result.set(
        "exit_code",
        result.ok
            ? saofara::protocol::json::Value::number(static_cast<std::int64_t>(result.exit_code))
            : saofara::protocol::json::Value::null()
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "run",
            std::move(json_result)
        ),
        options.diagnostics_format != "jsonl"
    );

    return result.ok ? result.exit_code : 1;
}

int dump_ir_machine(
    const std::string& path,
    bool optimize,
    const CliOptions& options
) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "dump_ir",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set("optimized", saofara::protocol::json::Value::boolean(optimize));
        result.set("ir", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "dump_ir",
                std::move(result)
            ),
            true
        );
        return 1;
    }

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*compilation.program, optimize);
    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    diagnostics.insert(
        diagnostics.end(),
        lowering.diagnostics.begin(),
        lowering.diagnostics.end()
    );

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(
            lowering.module.has_value(),
            diagnostics
        );
    result.set("optimized", saofara::protocol::json::Value::boolean(optimize));
    result.set(
        "ir",
        lowering.module
            ? saofara::protocol::ir_module_value(*lowering.module)
            : saofara::protocol::json::Value::null()
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "dump_ir",
            std::move(result)
        ),
        true
    );

    return lowering.module ? 0 : 1;
}

int inspect_file(const std::string& path, const CliOptions& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "inspect",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set("program", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "inspect",
                std::move(result)
            ),
            true
        );
        return 1;
    }

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(true, compilation.diagnostics);
    result.set(
        "program",
        saofara::protocol::inspect_program(
            *compilation.program,
            llvm_backend_available()
        )
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "inspect",
            std::move(result)
        ),
        true
    );
    return 0;
}

int capabilities_command(const CliOptions& options) {
    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "capabilities",
            saofara::protocol::capabilities_value(llvm_backend_available())
        ),
        true
    );
    return 0;
}

#ifdef SAOFARA_HAS_LLVM_BACKEND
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
        prepare_ir(path, true, exit_code);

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
        prepare_ir(path, true, exit_code);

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
#endif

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

    saofara::runtime::Interpreter interpreter(*compilation.program, path);
    saofara::runtime::Interpreter::Result result = interpreter.run();

    for (const auto& diagnostic : result.diagnostics) {
        print_diagnostic(diagnostic);
    }

    return result.ok ? result.exit_code : 1;
}

} // namespace

namespace {

int run_cli(int argc, char* argv[]) {
    const std::vector<std::string> raw_arguments(argv + 1, argv + argc);
    std::string option_error;
    std::optional<CliOptions> parsed_options =
        parse_cli_options(raw_arguments, option_error);

    if (!parsed_options) {
        std::cerr << "error: " << option_error << "\n\n";
        print_usage(std::cerr);
        return 2;
    }

    CliOptions options = std::move(*parsed_options);

    if (options.protocol_jsonl) {
        saofara::protocol::TransportOptions transport_options;
        transport_options.llvm_backend = llvm_backend_available();
        return saofara::protocol::run_jsonl(
            std::cin,
            std::cout,
            transport_options
        );
    }

    if (options.arguments.empty()) {
        saofara::print_banner();
        std::cout << "SAOFARA compiler foundation initialized.\n";
        return 0;
    }

    const std::vector<std::string>& arguments = options.arguments;
    const std::string& command = arguments.front();

    if (command == "--help" || command == "-h") {
        print_usage(std::cout);
        return 0;
    }

    const bool machine_diagnostics = is_machine_diagnostics(options);

    if (command == "--dump-tokens") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --dump-tokens requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_tokens(arguments[1]);
    }

    if (command == "--dump-ast") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --dump-ast requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ast(arguments[1]);
    }

    if (command == "--dump-ir" || command == "--dump-ir-opt") {
        if (arguments.size() != 2) {
            std::cerr << "error: " << command
                      << " requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        const bool optimize = command == "--dump-ir-opt";

        if (options.ir_format == "json") {
            return dump_ir_machine(arguments[1], optimize, options);
        }

        if (machine_diagnostics) {
            std::cerr << "error: --dump-ir uses --ir-format=json for "
                         "machine-readable output\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ir(arguments[1], optimize);
    }

    if (command == "inspect" || command == "--inspect") {
        if (arguments.size() != 2) {
            std::cerr << "error: inspect requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return inspect_file(arguments[1], options);
    }

    if (command == "capabilities" || command == "--capabilities") {
        if (arguments.size() != 1) {
            std::cerr << "error: capabilities takes no arguments\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return capabilities_command(options);
    }

#ifdef SAOFARA_HAS_LLVM_BACKEND
    if (command == "--emit-llvm") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --emit-llvm requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return emit_llvm_file(arguments[1]);
    }

    if (command == "--emit-object" || command == "--emit-exe") {
        if (arguments.size() != 4 || arguments[2] != "-o" ||
            machine_diagnostics || options.ir_format != "text") {
            std::cerr << "error: " << command
                      << " requires FILE -o OUTPUT and no machine output "
                         "options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return emit_native_file(
            arguments[1],
            arguments[3],
            command == "--emit-object"
        );
    }

    if (command == "--run-native") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --run-native requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return run_native_file(arguments[1], options.native_sandbox);
    }
#endif

    if (command == "check" || command == "--check") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: check requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? check_file_machine(arguments[1], options)
            : check_file(arguments[1]);
    }

    if (command == "verify" || command == "--verify") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: verify requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? verify_file_machine(arguments[1], options)
            : verify_file(arguments[1]);
    }

    if (command == "run" || command == "--run") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: run requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? run_file_machine(arguments[1], options)
            : run_file(arguments[1]);
    }

    if (command == "format" || command == "--format") {
        if (arguments.size() != 2) {
            std::cerr << "error: format requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        if (machine_diagnostics) {
            emit_machine_error(
                options,
                "format",
                saofara::diagnostics::agent_codes::format_not_supported,
                "Source formatting is not implemented in SAOFARA 0.1.0."
            );
            return 1;
        }

        std::cerr << "error: source formatting is not implemented\n";
        return 1;
    }

    std::cerr << "error: unknown option '" << command << "'\n\n";
    print_usage(std::cerr);

    return 2;
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        return run_cli(argc, argv);
    } catch (const std::bad_alloc&) {
        std::cerr << "error: out of memory while processing the request\n";
        return 1;
    }
}
