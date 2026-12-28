
#ifndef SAOFARA_LEXER_LEXER_HPP
#define SAOFARA_LEXER_LEXER_HPP

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/lexer/token.hpp"
#include "saofara/support/limits.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::lexer {

class Lexer {
public:
    explicit Lexer(
        std::string_view source,
        std::string_view source_name = "<input>",
        support::ResourceLimits limits = {}
    );

    [[nodiscard]] std::vector<Token> tokenize();

    [[nodiscard]] const std::vector<diagnostics::Diagnostic>&
    diagnostics() const noexcept;

private:
    [[nodiscard]] bool is_at_end() const noexcept;
    [[nodiscard]] char peek() const noexcept;
    [[nodiscard]] char peek_next() const noexcept;

    char advance() noexcept;
    bool match(char expected) noexcept;

    void skip_whitespace();

    [[nodiscard]] Token make_token(
        TokenType type,
        std::size_t start_offset,
        SourcePosition start_position
    ) const;

    [[nodiscard]] Token scan_token();

    [[nodiscard]] Token scan_identifier();
    [[nodiscard]] Token scan_number();
    [[nodiscard]] Token scan_string();

    [[nodiscard]] TokenType identifier_type(
        std::string_view identifier
    ) const noexcept;

    void advance_position(char current) noexcept;

    [[nodiscard]] Token invalid_token(
        std::size_t start_offset,
        SourcePosition start_position,
        std::string_view message,
        std::string_view explanation
    );

    void report(
        std::string_view code,
        std::string_view message,
        SourceSpan span,
        std::string_view explanation
    );

private:
    std::string source_;
    std::string source_name_;

    std::size_t current_ = 0;

    SourcePosition position_{};
    SourcePosition token_start_{};

    support::ResourceLimits limits_;
    std::vector<Token> tokens_;
    std::vector<diagnostics::Diagnostic> diagnostics_;
};

} // namespace saofara::lexer

#endif // SAOFARA_LEXER_LEXER_HPP
