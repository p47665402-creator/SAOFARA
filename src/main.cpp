#include "saofara/ast/ast_printer.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/lowerer.hpp"
#include "saofara/ir/optimizer.hpp"
#include "saofara/ir/printer.hpp"
#include "saofara/ir/validator.hpp"
#include "saofara/lexer/lexer.hpp"
#include "saofara/parser/parser.hpp"
#include "saofara/runtime/interpreter.hpp"
#include "saofara/sema/semantic_analyzer.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara {

constexpr std::string_view PROJECT_NAME = "SAOFARA";
constexpr std::string_view PROJECT_VERSION = "0.1.0";

void print_banner() {
    std::cout << "================================\n";
    std::cout << "       " << PROJECT_NAME << "\n";
    std::cout << "================================\n";
    std::cout << "Version: " << PROJECT_VERSION << '\n';
    std::cout << "AI-native programming language\n";
    std::cout << "Compiler status: parser, type checker and interpreter\n";
    std::cout << "================================\n";
}

} // namespace saofara

namespace {

struct Compilation {
    std::optional<saofara::ast::Program> program;
    std::vector<saofara::diagnostics::Diagnostic> diagnostics;

    [[nodiscard]] bool has_errors() const {
        for (const auto& diagnostic : diagnostics) {
            if (diagnostic.severity ==
                saofara::diagnostics::Severity::Error) {
                return true;
            }
        }

        return false;
    }
};

void print_usage(std::ostream& output) {
    output
        << "Usage:\n"
        << "  saofara                            Show compiler information.\n"
        << "  saofara check FILE                 Lex, parse and type-check FILE.\n"
        << "  saofara run FILE                   Compile and execute FILE.\n"
        << "  saofara --dump-tokens FILE         Print the token stream.\n"
        << "  saofara --dump-ast FILE            Print the syntax tree.\n"
        << "  saofara --dump-ir FILE             Lower to SAO-IR and print it.\n"
        << "  saofara --dump-ir-opt FILE         Optimize SAO-IR and print it.\n"
        << "  saofara --help                     Show this help.\n";
}

bool read_file(const std::string& path, std::string& contents) {
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        return false;
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();

    if (input.bad()) {
        return false;
    }

    contents = buffer.str();
    return true;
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
    Compilation compilation;

    saofara::lexer::Lexer lexer(source, path);
    auto tokens = lexer.tokenize();

    for (const auto& diagnostic : lexer.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    if (compilation.has_errors()) {
        return compilation;
    }

    saofara::parser::Parser parser(std::move(tokens), path);
    std::optional<saofara::ast::Program> parsed = parser.parse();

    for (const auto& diagnostic : parser.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    if (!parsed) {
        return compilation;
    }

    saofara::sema::SemanticAnalyzer analyzer(*parsed);
    (void)analyzer.analyze();

    for (const auto& diagnostic : analyzer.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    compilation.program = std::move(parsed);
    return compilation;
}

int dump_tokens(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path << "'\n";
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
        std::cerr << "error: cannot read '" << path << "'\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    return compilation.has_errors() ? 1 : 0;
}

int dump_ast(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path << "'\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.program) {
        std::cout << saofara::ast::dump_program(*compilation.program);
    }

    return compilation.has_errors() ? 1 : 0;
}

int dump_ir(const std::string& path, bool optimize) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path << "'\n";
        return 2;
    }

    Compilation compilation = compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.has_errors() || !compilation.program) {
        return 1;
    }

    saofara::ir::Lowerer lowerer(*compilation.program);
    saofara::ir::LoweringResult lowered = lowerer.lower();

    for (const auto& diagnostic : lowered.diagnostics) {
        print_diagnostic(diagnostic);
    }

    if (!lowered.ok) {
        return 1;
    }

    const saofara::ir::ValidationResult validation =
        saofara::ir::validate_module(lowered.module);

    for (const auto& diagnostic : validation.diagnostics) {
        print_diagnostic(diagnostic);
    }

    if (!validation.ok) {
        return 1;
    }

    saofara::ir::Module module = std::move(lowered.module);

    if (optimize) {
        saofara::ir::OptimizationResult optimized =
            saofara::ir::optimize_module(std::move(module));

        const saofara::ir::ValidationResult optimized_validation =
            saofara::ir::validate_module(optimized.module);

        for (const auto& diagnostic : optimized_validation.diagnostics) {
            print_diagnostic(diagnostic);
        }

        if (!optimized_validation.ok) {
            return 1;
        }

        module = std::move(optimized.module);
    }

    std::cout << saofara::ir::dump_module(module);
    return 0;
}

int run_file(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path << "'\n";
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

int main(int argc, char* argv[]) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);

    if (arguments.empty()) {
        saofara::print_banner();
        std::cout << "SAOFARA compiler foundation initialized.\n";
        return 0;
    }

    const std::string& command = arguments.front();

    if (command == "--help" || command == "-h") {
        print_usage(std::cout);
        return 0;
    }

    if (command == "--dump-tokens") {
        if (arguments.size() != 2) {
            std::cerr << "error: --dump-tokens requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_tokens(arguments[1]);
    }

    if (command == "--dump-ast") {
        if (arguments.size() != 2) {
            std::cerr << "error: --dump-ast requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ast(arguments[1]);
    }

    if (command == "--dump-ir") {
        if (arguments.size() != 2) {
            std::cerr << "error: --dump-ir requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ir(arguments[1], false);
    }

    if (command == "--dump-ir-opt") {
        if (arguments.size() != 2) {
            std::cerr << "error: --dump-ir-opt requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ir(arguments[1], true);
    }

    if (command == "check" || command == "--check") {
        if (arguments.size() != 2) {
            std::cerr << "error: check requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return check_file(arguments[1]);
    }

    if (command == "run" || command == "--run") {
        if (arguments.size() != 2) {
            std::cerr << "error: run requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return run_file(arguments[1]);
    }

    std::cerr << "error: unknown option '" << command << "'\n\n";
    print_usage(std::cerr);

    return 2;
}
