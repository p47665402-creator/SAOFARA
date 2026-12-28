
#ifndef SAOFARA_LEXER_TOKEN_HPP
#define SAOFARA_LEXER_TOKEN_HPP

#include "saofara/support/source.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace saofara::lexer {

using support::SourcePosition;
using support::SourceSpan;

enum class TokenType {
    // Special tokens
    EndOfFile,
    Invalid,

    // Identifiers and literals
    Identifier,
    IntegerLiteral,
    FloatLiteral,
    StringLiteral,
    BooleanLiteral,

    // Keywords
    Let,
    Mut,
    Fn,
    Struct,
    Enum,
    Return,
    If,
    Else,
    While,
    Match,
    True,
    False,
    Move,
    Requires,
    Ensures,
    As,

    // Arithmetic operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,

    // Assignment and comparison
    Equal,
    EqualEqual,
    Bang,
    BangEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,

    // Logical and borrowing operators
    Amp,
    AndAnd,
    OrOr,

    // Punctuation
    LeftParen,
    RightParen,
    LeftBrace,
    RightBrace,
    LeftBracket,
    RightBracket,
    Comma,
    Dot,
    Colon,
    ColonColon,
    Semicolon,
    Arrow,
    FatArrow
};

struct Token {
    TokenType type = TokenType::Invalid;
    std::string lexeme;
    SourceSpan span;

    [[nodiscard]] std::string_view text() const noexcept {
        return lexeme;
    }
};

[[nodiscard]] constexpr std::string_view
token_type_name(TokenType type) noexcept {
    switch (type) {
        case TokenType::EndOfFile: return "EndOfFile";
        case TokenType::Invalid: return "Invalid";
        case TokenType::Identifier: return "Identifier";
        case TokenType::IntegerLiteral: return "IntegerLiteral";
        case TokenType::FloatLiteral: return "FloatLiteral";
        case TokenType::StringLiteral: return "StringLiteral";
        case TokenType::BooleanLiteral: return "BooleanLiteral";
        case TokenType::Let: return "Let";
        case TokenType::Mut: return "Mut";
        case TokenType::Fn: return "Fn";
        case TokenType::Struct: return "Struct";
        case TokenType::Enum: return "Enum";
        case TokenType::Return: return "Return";
        case TokenType::If: return "If";
        case TokenType::Else: return "Else";
        case TokenType::While: return "While";
        case TokenType::Match: return "Match";
        case TokenType::True: return "True";
        case TokenType::False: return "False";
        case TokenType::Move: return "Move";
        case TokenType::Requires: return "Requires";
        case TokenType::Ensures: return "Ensures";
        case TokenType::As: return "As";
        case TokenType::Plus: return "Plus";
        case TokenType::Minus: return "Minus";
        case TokenType::Star: return "Star";
        case TokenType::Slash: return "Slash";
        case TokenType::Percent: return "Percent";
        case TokenType::Equal: return "Equal";
        case TokenType::EqualEqual: return "EqualEqual";
        case TokenType::Bang: return "Bang";
        case TokenType::BangEqual: return "BangEqual";
        case TokenType::Less: return "Less";
        case TokenType::LessEqual: return "LessEqual";
        case TokenType::Greater: return "Greater";
        case TokenType::GreaterEqual: return "GreaterEqual";
        case TokenType::Amp: return "Amp";
        case TokenType::AndAnd: return "AndAnd";
        case TokenType::OrOr: return "OrOr";
        case TokenType::LeftParen: return "LeftParen";
        case TokenType::RightParen: return "RightParen";
        case TokenType::LeftBrace: return "LeftBrace";
        case TokenType::RightBrace: return "RightBrace";
        case TokenType::LeftBracket: return "LeftBracket";
        case TokenType::RightBracket: return "RightBracket";
        case TokenType::Comma: return "Comma";
        case TokenType::Dot: return "Dot";
        case TokenType::Colon: return "Colon";
        case TokenType::ColonColon: return "ColonColon";
        case TokenType::Semicolon: return "Semicolon";
        case TokenType::Arrow: return "Arrow";
        case TokenType::FatArrow: return "FatArrow";
    }

    return "Unknown";
}

} // namespace saofara::lexer

#endif // SAOFARA_LEXER_TOKEN_HPP
