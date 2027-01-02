#ifndef SAOFARA_TEST_SUPPORT_HPP
#define SAOFARA_TEST_SUPPORT_HPP

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/lexer/lexer.hpp"
#include "saofara/parser/parser.hpp"
#include "saofara/runtime/interpreter.hpp"
#include "saofara/sema/semantic_analyzer.hpp"
#include "saofara/support/limits.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace test_support {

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

    [[nodiscard]] bool has_code(std::string_view code) const {
        for (const auto& diagnostic : diagnostics) {
            if (diagnostic.code == code) {
                return true;
            }
        }

        return false;
    }
};

inline Compilation compile_source(
    std::string source,
    std::string name = "test.sao",
    saofara::support::ResourceLimits limits = {}
) {
    Compilation compilation;

    saofara::lexer::Lexer lexer(source, name, limits);
    auto tokens = lexer.tokenize();

    for (const auto& diagnostic : lexer.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    if (compilation.has_errors()) {
        return compilation;
    }

    saofara::parser::Parser parser(std::move(tokens), name, limits);
    std::optional<saofara::ast::Program> parsed = parser.parse();

    for (const auto& diagnostic : parser.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    if (!parsed) {
        return compilation;
    }

    saofara::sema::SemanticAnalyzer analyzer(*parsed, limits);
    (void)analyzer.analyze();

    for (const auto& diagnostic : analyzer.diagnostics()) {
        compilation.diagnostics.push_back(diagnostic);
    }

    compilation.program = std::move(parsed);
    return compilation;
}

inline saofara::runtime::Interpreter::Result run(
    saofara::ast::Program& program,
    const std::string& name = "test.sao",
    saofara::runtime::IoHost* io_host = nullptr
) {
    saofara::runtime::Interpreter interpreter(program, name, io_host);
    return interpreter.run();
}

} // namespace test_support

#endif // SAOFARA_TEST_SUPPORT_HPP
