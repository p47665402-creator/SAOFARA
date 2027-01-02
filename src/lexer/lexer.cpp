
#include "saofara/lexer/lexer.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

namespace saofara::lexer {

namespace {

bool is_ascii_alpha(char value) noexcept {
    return (value >= 'a' && value <= 'z') ||
           (value >= 'A' && value <= 'Z');
}

bool is_ascii_digit(char value) noexcept {
    return value >= '0' && value <= '9';
}

bool is_ascii_alphanumeric(char value) noexcept {
    return is_ascii_alpha(value) || is_ascii_digit(value);
}

bool is_valid_utf8(std::string_view bytes) noexcept {
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto lead = static_cast<unsigned char>(bytes[i]);
        if (lead <= 0x7F) {
            ++i;
            continue;
        }
        std::size_t count = 0;
        std::uint32_t codepoint = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            count = 2;
            codepoint = lead & 0x1F;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            count = 3;
            codepoint = lead & 0x0F;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            count = 4;
            codepoint = lead & 0x07;
        } else {
            return false;
        }
        if (count > bytes.size() - i) return false;
        for (std::size_t j = 1; j < count; ++j) {
            const auto continuation =
                static_cast<unsigned char>(bytes[i + j]);
            if ((continuation & 0xC0) != 0x80) return false;
            codepoint = (codepoint << 6) | (continuation & 0x3F);
        }
        if ((count == 3 && codepoint < 0x800) ||
            (count == 4 && codepoint < 0x10000) ||
            (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
            codepoint > 0x10FFFF) {
            return false;
        }
        i += count;
    }
    return true;
}

std::string unexpected_character_message(unsigned char value) {
    if (value >= 0x20 && value <= 0x7E) {
        return "Unexpected character '" + std::string(1, static_cast<char>(value)) + "'";
    }

    char buffer[32];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "Unexpected byte 0x%02X",
        static_cast<unsigned int>(value)
    );

    return buffer;
}

} // namespace

Lexer::Lexer(
    std::string_view source,
    std::string_view source_name,
    support::ResourceLimits limits
)
    : source_(source),
      source_name_(source_name),
      limits_(limits) {
}

bool Lexer::is_at_end() const noexcept {
    return current_ >= source_.size();
}

char Lexer::peek() const noexcept {
    return is_at_end() ? '\0' : source_[current_];
}

char Lexer::peek_next() const noexcept {
    if (current_ + 1 >= source_.size()) {
        return '\0';
    }

    return source_[current_ + 1];
}

char Lexer::advance() noexcept {
    if (is_at_end()) {
        return '\0';
    }

    const char current = source_[current_++];
    advance_position(current);

    return current;
}

bool Lexer::match(char expected) noexcept {
    if (is_at_end() || peek() != expected) {
        return false;
    }

    advance();
    return true;
}

void Lexer::advance_position(char current) noexcept {
    ++position_.offset;

    if (current == '\n') {
        ++position_.line;
        position_.column = 1;
    } else {
        ++position_.column;
    }
}

void Lexer::skip_whitespace() {
    while (!is_at_end()) {
        const char current = peek();

        if (current == ' ' || current == '\t' ||
            current == '\r' || current == '\n') {
            advance();
            continue;
        }

        if (current == '/' && peek_next() == '/') {
            while (!is_at_end() && peek() != '\n') {
                advance();
            }
            continue;
        }

        break;
    }
}

Token Lexer::make_token(
    TokenType type,
    std::size_t start_offset,
    SourcePosition start_position
) const {
    Token token{};

    token.type = type;
    token.lexeme = source_.substr(
        start_offset,
        current_ - start_offset
    );

    token.span.start = start_position;
    token.span.end = position_;

    return token;
}

Token Lexer::invalid_token(
    std::size_t start_offset,
    SourcePosition start_position,
    std::string_view message,
    std::string_view explanation
) {
    Token token = make_token(
        TokenType::Invalid,
        start_offset,
        start_position
    );

    report(
        diagnostics::lex_codes::invalid_character,
        message,
        token.span,
        explanation
    );

    return token;
}

void Lexer::report(
    std::string_view code,
    std::string_view message,
    SourceSpan span,
    std::string_view explanation
) {
    diagnostics_.push_back(diagnostics::make_diagnostic(
        code,
        diagnostics::Severity::Error,
        diagnostics::Phase::Lexical,
        message,
        source_name_,
        span,
        explanation
    ));
}

TokenType Lexer::identifier_type(
    std::string_view identifier
) const noexcept {
    if (identifier == "let") return TokenType::Let;
    if (identifier == "mut") return TokenType::Mut;
    if (identifier == "fn") return TokenType::Fn;
    if (identifier == "struct") return TokenType::Struct;
    if (identifier == "enum") return TokenType::Enum;
    if (identifier == "return") return TokenType::Return;
    if (identifier == "if") return TokenType::If;
    if (identifier == "else") return TokenType::Else;
    if (identifier == "while") return TokenType::While;
    if (identifier == "match") return TokenType::Match;
    if (identifier == "true") return TokenType::True;
    if (identifier == "false") return TokenType::False;
    if (identifier == "move") return TokenType::Move;
    if (identifier == "requires") return TokenType::Requires;
    if (identifier == "ensures") return TokenType::Ensures;
    if (identifier == "as") return TokenType::As;

    return TokenType::Identifier;
}

Token Lexer::scan_identifier() {
    const std::size_t start_offset = current_;
    const SourcePosition start_position = position_;

    while (
        is_ascii_alphanumeric(peek()) || peek() == '_'
    ) {
        advance();
    }

    const std::string_view identifier(
        source_.data() + start_offset,
        current_ - start_offset
    );

    return make_token(
        identifier_type(identifier),
        start_offset,
        start_position
    );
}

Token Lexer::scan_number() {
    const std::size_t start_offset = current_;
    const SourcePosition start_position = position_;

    while (
        is_ascii_digit(peek())
    ) {
        advance();
    }

    TokenType type = TokenType::IntegerLiteral;

    if (
        peek() == '.' &&
        is_ascii_digit(peek_next())
    ) {
        advance();

        while (
            is_ascii_digit(peek())
        ) {
            advance();
        }

        type = TokenType::FloatLiteral;
    }

    return make_token(type, start_offset, start_position);
}

Token Lexer::scan_string() {
    const std::size_t start_offset = current_;
    const SourcePosition start_position = position_;

    // SAOFARA text strings are UTF-8 and exclude U+0000. The native
    // stdout adapter may use C-string helpers only because this invariant is
    // enforced by the lexer for both escaped and raw NUL bytes.
    bool contains_nul = false;

    // Consume the opening quotation mark.
    advance();

    while (!is_at_end() && peek() != '"') {
        if (peek() == '\n') {
            advance();

            Token token = make_token(
                TokenType::Invalid,
                start_offset,
                start_position
            );

            report(
                diagnostics::lex_codes::newline_in_string,
                "String literal contains a line break",
                token.span,
                "String literals must close on the same line; use an escape sequence instead of a line break."
            );

            return token;
        }

        if (peek() == '\\') {
            advance();

            // Leave an escaped line feed for the newline diagnostic below.
            // Escapes may quote characters, but they cannot continue a string
            // literal onto another source line.
            if (!is_at_end() && peek() != '\n') {
                contains_nul = contains_nul || peek() == '0';
                advance();
            }
        } else {
            contains_nul = contains_nul || peek() == '\0';
            advance();
        }
    }

    if (is_at_end()) {
        Token token = make_token(
            TokenType::Invalid,
            start_offset,
            start_position
        );

        report(
            diagnostics::lex_codes::unterminated_string,
            "Unterminated string literal",
            token.span,
            "Add a closing double quote before the end of the file."
        );

        return token;
    }

    // Consume the closing quotation mark.
    advance();

    if (contains_nul) {
        Token token = make_token(
            TokenType::Invalid,
            start_offset,
            start_position
        );
        report(
            diagnostics::lex_codes::nul_in_string,
            "String literal contains U+0000",
            token.span,
            "SAOFARA text strings must be valid UTF-8 without the NUL code point."
        );
        return token;
    }

    const std::string_view contents(
        source_.data() + start_offset + 1,
        current_ - start_offset - 2
    );
    if (!is_valid_utf8(contents)) {
        Token token = make_token(
            TokenType::Invalid,
            start_offset,
            start_position
        );
        report(
            diagnostics::lex_codes::invalid_utf8_string,
            "String literal is not valid UTF-8",
            token.span,
            "SAOFARA text strings must contain well-formed UTF-8 sequences."
        );
        return token;
    }

    return make_token(
        TokenType::StringLiteral,
        start_offset,
        start_position
    );
}

Token Lexer::scan_token() {
    skip_whitespace();

    const std::size_t start_offset = current_;
    const SourcePosition start_position = position_;

    if (is_at_end()) {
        return make_token(
            TokenType::EndOfFile,
            start_offset,
            start_position
        );
    }

    const char current = peek();

    // Identifiers and keywords.
    if (
        is_ascii_alpha(current) ||
        current == '_'
    ) {
        return scan_identifier();
    }

    // Numeric literals.
    if (is_ascii_digit(current)) {
        return scan_number();
    }

    // String literals.
    if (current == '"') {
        return scan_string();
    }

    advance();

    switch (current) {
        case '+':
            return make_token(
                TokenType::Plus, start_offset, start_position
            );

        case '-':
            return make_token(
                match('>') ? TokenType::Arrow : TokenType::Minus,
                start_offset,
                start_position
            );

        case '*':
            return make_token(
                TokenType::Star, start_offset, start_position
            );

        case '/':
            return make_token(
                TokenType::Slash, start_offset, start_position
            );

        case '%':
            return make_token(
                TokenType::Percent, start_offset, start_position
            );

        case '=':
            if (match('=')) {
                return make_token(
                    TokenType::EqualEqual,
                    start_offset,
                    start_position
                );
            }

            return make_token(
                match('>') ? TokenType::FatArrow : TokenType::Equal,
                start_offset,
                start_position
            );

        case '!':
            return make_token(
                match('=') ? TokenType::BangEqual : TokenType::Bang,
                start_offset,
                start_position
            );

        case '<':
            return make_token(
                match('=') ? TokenType::LessEqual : TokenType::Less,
                start_offset,
                start_position
            );

        case '>':
            return make_token(
                match('=') ? TokenType::GreaterEqual : TokenType::Greater,
                start_offset,
                start_position
            );

        case '&':
            if (match('&')) {
                return make_token(
                    TokenType::AndAnd,
                    start_offset,
                    start_position
                );
            }
            return make_token(
                TokenType::Amp,
                start_offset,
                start_position
            );

        case '|':
            if (match('|')) {
                return make_token(
                    TokenType::OrOr,
                    start_offset,
                    start_position
                );
            }
            return invalid_token(
                start_offset,
                start_position,
                "Unexpected character '|'",
                "A single '|' is not a valid token; use '||' for logical OR."
            );

        case '(':
            return make_token(
                TokenType::LeftParen, start_offset, start_position
            );

        case ')':
            return make_token(
                TokenType::RightParen, start_offset, start_position
            );

        case '{':
            return make_token(
                TokenType::LeftBrace, start_offset, start_position
            );

        case '}':
            return make_token(
                TokenType::RightBrace, start_offset, start_position
            );

        case '[':
            return make_token(
                TokenType::LeftBracket, start_offset, start_position
            );

        case ']':
            return make_token(
                TokenType::RightBracket, start_offset, start_position
            );

        case ',':
            return make_token(
                TokenType::Comma, start_offset, start_position
            );

        case '.':
            return make_token(
                TokenType::Dot, start_offset, start_position
            );

        case ':':
            return make_token(
                match(':') ? TokenType::ColonColon : TokenType::Colon,
                start_offset,
                start_position
            );

        case ';':
            return make_token(
                TokenType::Semicolon, start_offset, start_position
            );

        default:
            return invalid_token(
                start_offset,
                start_position,
                unexpected_character_message(
                    static_cast<unsigned char>(current)
                ),
                "The character cannot begin a SAOFARA token."
            );
    }
}

std::vector<Token> Lexer::tokenize() {
    tokens_.clear();
    diagnostics_.clear();

    if (source_.size() > limits_.max_source_bytes) {
        report(
            diagnostics::lex_codes::source_too_large,
            "source exceeds the " +
                std::to_string(limits_.max_source_bytes) + "-byte limit",
            SourceSpan{position_, position_},
            "Reduce the source size or raise the configurable compiler limit."
        );

        Token end{};
        end.type = TokenType::EndOfFile;
        tokens_.push_back(std::move(end));
        return std::move(tokens_);
    }

    while (true) {
        Token token = scan_token();

        if (token.type != TokenType::EndOfFile &&
            tokens_.size() >= limits_.max_tokens) {
            report(
                diagnostics::lex_codes::token_limit,
                "token count exceeds the " +
                    std::to_string(limits_.max_tokens) + "-token limit",
                token.span,
                "Reduce the source size or raise the configurable compiler "
                "limit."
            );

            Token end{};
            end.type = TokenType::EndOfFile;
            end.span = token.span;
            tokens_.push_back(std::move(end));
            break;
        }

        tokens_.push_back(std::move(token));

        if (tokens_.back().type == TokenType::EndOfFile) {
            break;
        }
    }

    return std::move(tokens_);
}

const std::vector<diagnostics::Diagnostic>&
Lexer::diagnostics() const noexcept {
    return diagnostics_;
}

} // namespace saofara::lexer
