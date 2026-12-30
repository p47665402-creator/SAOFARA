#include "saofara/ast/ast_printer.hpp"
#include "saofara/cli/options.hpp"
#include "commands_internal.hpp"

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/lexer/lexer.hpp"

#include <iostream>
#include <string>
#include <utility>

namespace saofara::cli::detail {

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

int dump_ast(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path
                  << "' or source exceeds the 8 MiB limit\n";
        return 2;
    }

    saofara::protocol::Analysis compilation =
        compile_source(std::move(source), path);
    print_diagnostics(compilation);

    if (compilation.program) {
        std::cout << saofara::ast::dump_program(*compilation.program);
    }

    return compilation.has_errors() ? 1 : 0;
}

} // namespace saofara::cli::detail
