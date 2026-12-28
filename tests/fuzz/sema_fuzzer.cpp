#include "saofara/lexer/lexer.hpp"
#include "saofara/parser/parser.hpp"
#include "saofara/sema/semantic_analyzer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    constexpr std::size_t limit = 64U * 1024U;
    const std::size_t length = size < limit ? size : limit;
    const std::string_view source(
        reinterpret_cast<const char*>(data),
        length
    );

    saofara::lexer::Lexer lexer(source, "<fuzz>");
    std::vector<saofara::lexer::Token> tokens = lexer.tokenize();
    saofara::parser::Parser parser(std::move(tokens), "<fuzz>");
    std::optional<saofara::ast::Program> program = parser.parse();

    if (!program) {
        return 0;
    }

    saofara::sema::SemanticAnalyzer analyzer(*program);
    (void)analyzer.analyze();
    return 0;
}
