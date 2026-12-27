
#include "saofara/lexer/lexer.hpp"

#include <cctype>
#include <string>
#include <utility>

namespace saofara::lexer {

Lexer::Lexer(std::string_view source)
    : source_(source) {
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

TokenType Lexer::identifier_type(
    std::string_view identifier
) const noexcept {
    if (identifier == "let") return TokenType::Let;
    if (identifier == "mut") return TokenType::Mut;
    if (identifier == "fn") return TokenType::Fn;
    if (identifier == "return") return TokenType::Return;
    if (identifier == "if") return TokenType::If;
    if (identifier == "else") return TokenType::Else;
    if (identifier == "while") return TokenType::While;
    if (identifier == "for") return TokenType::For;
    if (identifier == "in") return TokenType::In;
    if (identifier == "struct") return TokenType::Struct;
    if (identifier == "enum") return TokenType::Enum;
    if (identifier == "module") return TokenType::Module;
    if (identifier == "import") return TokenType::Import;
    if (identifier == "pub") return TokenType::Pub;
    if (identifier == "true") return TokenType::True;
    if (identifier == "false") return TokenType::False;

    return TokenType::Identifier;
}

Token Lexer::scan_identifier() {
    const std::size_t start_offset = current_;
    const SourcePosition start_position = position_;

    while (
        std::isalnum(
            static_cast<unsigned char>(peek())
        ) || peek() == '_'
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
        std::isdigit(
            static_cast<unsigned char>(peek())
        )
    ) {
        advance();
    }

    TokenType type = TokenType::IntegerLiteral;

    if (
        peek() == '.' &&
        std::isdigit(
            static_cast<unsigned char>(peek_next())
        )
    ) {
        advance();

        while (
            std::isdigit(
                static_cast<unsigned char>(peek())
            )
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

    // Consume the opening quotation mark.
    advance();

    while (!is_at_end() && peek() != '"') {
        if (peek() == '\n') {
            advance();

            return make_token(
                TokenType::Invalid,
                start_offset,
                start_position
            );
        }

        if (peek() == '\\') {
            advance();

            if (!is_at_end()) {
                advance();
            }
        } else {
            advance();
        }
    }

    if (is_at_end()) {
        return make_token(
            TokenType::Invalid,
            start_offset,
            start_position
        );
    }

    // Consume the closing quotation mark.
    advance();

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
        std::isalpha(static_cast<unsigned char>(current)) ||
        current == '_'
    ) {
        return scan_identifier();
    }

    // Numeric literals.
    if (std::isdigit(static_cast<unsigned char>(current))) {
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
                TokenType::Invalid,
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
            return make_token(
                TokenType::Invalid,
                start_offset,
                start_position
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
                TokenType::Colon, start_offset, start_position
            );

        case ';':
            return make_token(
                TokenType::Semicolon, start_offset, start_position
            );

        default:
            return make_token(
                TokenType::Invalid, start_offset, start_position
            );
    }
}

std::vector<Token> Lexer::tokenize() {
    tokens_.clear();

    while (true) {
        Token token = scan_token();
        tokens_.push_back(std::move(token));

        if (tokens_.back().type == TokenType::EndOfFile) {
            break;
        }
    }

    return tokens_;
}

} // namespace saofara::lexer
