#ifndef SAOFARA_TESTS_FUZZ_SOURCE_PIPELINE_HPP
#define SAOFARA_TESTS_FUZZ_SOURCE_PIPELINE_HPP

#include "saofara/ir/lowerer.hpp"
#include "saofara/lexer/lexer.hpp"
#include "saofara/parser/parser.hpp"
#include "saofara/sema/semantic_analyzer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::tests::fuzz {

inline constexpr std::size_t source_limit = 64U * 1024U;

inline std::optional<ir::Module> lower_source(
    const std::uint8_t* data,
    std::size_t size
) {
    const std::size_t length = size < source_limit ? size : source_limit;
    const std::string_view source(
        reinterpret_cast<const char*>(data),
        length
    );

    lexer::Lexer lexer(source, "<fuzz>");
    std::vector<lexer::Token> tokens = lexer.tokenize();
    parser::Parser parser(std::move(tokens), "<fuzz>");
    std::optional<ast::Program> program = parser.parse();

    if (!program) {
        return std::nullopt;
    }

    sema::SemanticAnalyzer analyzer(*program);

    if (!analyzer.analyze()) {
        return std::nullopt;
    }

    ir::Lowerer lowerer(*program);
    ir::LoweringResult lowered = lowerer.lower();

    if (!lowered.ok) {
        return std::nullopt;
    }

    return std::move(lowered.module);
}

} // namespace saofara::tests::fuzz

#endif // SAOFARA_TESTS_FUZZ_SOURCE_PIPELINE_HPP
