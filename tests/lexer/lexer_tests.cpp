
#include "saofara/lexer/lexer.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using saofara::lexer::Lexer;
using saofara::lexer::Token;
using saofara::lexer::TokenType;

namespace {

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

void expect_token(
    const std::vector<Token>& tokens,
    std::size_t index,
    TokenType expected_type,
    const std::string& expected_lexeme
) {
    require(index < tokens.size(), "Token index out of range.");

    const Token& token = tokens[index];

    require(
        token.type == expected_type,
        "Unexpected token type at index " + std::to_string(index)
    );

    require(
        token.lexeme == expected_lexeme,
        "Unexpected token lexeme at index " + std::to_string(index)
    );
}

void test_empty_source() {
    Lexer lexer("");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 1, "Empty source must produce EOF.");

    expect_token(tokens, 0, TokenType::EndOfFile, "");
}

void test_keywords() {
    Lexer lexer("let mut fn return if else while true false");
    const auto tokens = lexer.tokenize();

    const std::vector<TokenType> expected = {
        TokenType::Let,
        TokenType::Mut,
        TokenType::Fn,
        TokenType::Return,
        TokenType::If,
        TokenType::Else,
        TokenType::While,
        TokenType::True,
        TokenType::False,
        TokenType::EndOfFile
    };

    require(
        tokens.size() == expected.size(),
        "Unexpected keyword token count."
    );

    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(
            tokens[i].type == expected[i],
            "Keyword token mismatch at index " + std::to_string(i)
        );
    }
}

void test_unreserved_words_are_identifiers() {
    const std::vector<std::string> words = {
        "for", "in", "struct", "enum", "module", "import", "pub"
    };

    Lexer lexer("for in struct enum module import pub");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == words.size() + 1, "Unreserved words must lex as identifiers.");

    for (std::size_t i = 0; i < words.size(); ++i) {
        expect_token(tokens, i, TokenType::Identifier, words[i]);
    }

    expect_token(tokens, words.size(), TokenType::EndOfFile, "");
}

void test_identifiers() {
    Lexer lexer("name user_name _private value123");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 5, "Unexpected identifier token count.");

    expect_token(tokens, 0, TokenType::Identifier, "name");
    expect_token(tokens, 1, TokenType::Identifier, "user_name");
    expect_token(tokens, 2, TokenType::Identifier, "_private");
    expect_token(tokens, 3, TokenType::Identifier, "value123");
    expect_token(tokens, 4, TokenType::EndOfFile, "");
}

void test_numeric_literals() {
    Lexer lexer("0 42 12345 3.14 0.5");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 6, "Unexpected numeric token count.");

    expect_token(tokens, 0, TokenType::IntegerLiteral, "0");
    expect_token(tokens, 1, TokenType::IntegerLiteral, "42");
    expect_token(tokens, 2, TokenType::IntegerLiteral, "12345");
    expect_token(tokens, 3, TokenType::FloatLiteral, "3.14");
    expect_token(tokens, 4, TokenType::FloatLiteral, "0.5");
    expect_token(tokens, 5, TokenType::EndOfFile, "");
}

void test_string_literals() {
    Lexer lexer("\"hello\" \"SAOFARA\" \"escaped\\\"quote\"");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 4, "Unexpected string token count.");

    expect_token(tokens, 0, TokenType::StringLiteral, "\"hello\"");
    expect_token(tokens, 1, TokenType::StringLiteral, "\"SAOFARA\"");
    expect_token(tokens, 2, TokenType::StringLiteral, "\"escaped\\\"quote\"");
    expect_token(tokens, 3, TokenType::EndOfFile, "");
}

void test_arithmetic_operators() {
    Lexer lexer("+ - * / %");
    const auto tokens = lexer.tokenize();

    const std::vector<TokenType> expected = {
        TokenType::Plus,
        TokenType::Minus,
        TokenType::Star,
        TokenType::Slash,
        TokenType::Percent,
        TokenType::EndOfFile
    };

    require(tokens.size() == expected.size(), "Unexpected arithmetic token count.");

    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(tokens[i].type == expected[i], "Arithmetic operator mismatch.");
    }
}

void test_comparison_and_logical_operators() {
    Lexer lexer("= == ! != < <= > >= && || -> =>");
    const auto tokens = lexer.tokenize();

    const std::vector<TokenType> expected = {
        TokenType::Equal,
        TokenType::EqualEqual,
        TokenType::Bang,
        TokenType::BangEqual,
        TokenType::Less,
        TokenType::LessEqual,
        TokenType::Greater,
        TokenType::GreaterEqual,
        TokenType::AndAnd,
        TokenType::OrOr,
        TokenType::Arrow,
        TokenType::FatArrow,
        TokenType::EndOfFile
    };

    require(tokens.size() == expected.size(), "Unexpected operator token count.");

    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(tokens[i].type == expected[i], "Comparison or logical operator mismatch.");
    }
}

void test_delimiters() {
    Lexer lexer("( ) { } [ ] , . : ;");
    const auto tokens = lexer.tokenize();

    const std::vector<TokenType> expected = {
        TokenType::LeftParen,
        TokenType::RightParen,
        TokenType::LeftBrace,
        TokenType::RightBrace,
        TokenType::LeftBracket,
        TokenType::RightBracket,
        TokenType::Comma,
        TokenType::Dot,
        TokenType::Colon,
        TokenType::Semicolon,
        TokenType::EndOfFile
    };

    require(tokens.size() == expected.size(), "Unexpected delimiter token count.");

    for (std::size_t i = 0; i < expected.size(); ++i) {
        require(tokens[i].type == expected[i], "Delimiter mismatch.");
    }
}

void test_comments_and_whitespace() {
    Lexer lexer("let   value // ignored comment\n42");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 4, "Comments or whitespace were not handled correctly.");

    expect_token(tokens, 0, TokenType::Let, "let");
    expect_token(tokens, 1, TokenType::Identifier, "value");
    expect_token(tokens, 2, TokenType::IntegerLiteral, "42");
    expect_token(tokens, 3, TokenType::EndOfFile, "");
}

void test_invalid_characters() {
    Lexer lexer("@ & |");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 4, "Unexpected invalid token count.");

    expect_token(tokens, 0, TokenType::Invalid, "@");
    expect_token(tokens, 1, TokenType::Invalid, "&");
    expect_token(tokens, 2, TokenType::Invalid, "|");
    expect_token(tokens, 3, TokenType::EndOfFile, "");
}

void test_unterminated_string() {
    Lexer lexer("\"unfinished");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "Unterminated string must produce an invalid token and EOF.");

    expect_token(tokens, 0, TokenType::Invalid, "\"unfinished");
    expect_token(tokens, 1, TokenType::EndOfFile, "");
}

void test_source_positions() {
    Lexer lexer("let\nvalue");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 3, "Unexpected source position test token count.");

    require(tokens[0].span.start.line == 1, "First token must start on line 1.");
    require(tokens[0].span.start.column == 1, "First token must start at column 1.");

    require(tokens[1].span.start.line == 2, "Second token must start on line 2.");
    require(tokens[1].span.start.column == 1, "Second token must start at column 1.");
}

void test_no_diagnostics_for_valid_source() {
    Lexer lexer("let value: i32 = 42;", "valid.sao");
    (void)lexer.tokenize();

    require(
        lexer.diagnostics().empty(),
        "Valid source must not produce diagnostics."
    );
}

void test_invalid_character_diagnostic() {
    Lexer lexer("@", "invalid.sao");
    (void)lexer.tokenize();

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 1,
        "Invalid character must produce one diagnostic."
    );

    const auto& diagnostic = diagnostics.front();

    require(
        std::string_view(diagnostic.code) ==
            saofara::diagnostics::lex_codes::invalid_character,
        "Invalid character must use SAO-LEX-001."
    );

    require(
        diagnostic.severity == saofara::diagnostics::Severity::Error,
        "Invalid character must be an error."
    );

    require(
        diagnostic.phase == saofara::diagnostics::Phase::Lexical,
        "Invalid character must be reported by the lexical phase."
    );

    require(
        diagnostic.source == "invalid.sao",
        "Diagnostic must reference the source name."
    );

    require(
        diagnostic.message == "Unexpected character '@'",
        "Diagnostic message must describe the invalid character."
    );

    require(
        !diagnostic.explanation.empty(),
        "Diagnostic must include an explanation."
    );

    require(
        diagnostic.range.start.line == 1 &&
            diagnostic.range.start.column == 1 &&
            diagnostic.range.end.column == 2,
        "Diagnostic must carry the invalid character location."
    );
}

void test_unterminated_string_diagnostic() {
    Lexer lexer("\"unfinished", "string.sao");
    (void)lexer.tokenize();

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 1,
        "Unterminated string must produce one diagnostic."
    );

    require(
        std::string_view(diagnostics.front().code) ==
            saofara::diagnostics::lex_codes::unterminated_string,
        "Unterminated string must use SAO-LEX-002."
    );

    require(
        diagnostics.front().range.start.column == 1,
        "Unterminated string diagnostic must start at the opening quote."
    );
}

void test_newline_in_string_diagnostic() {
    Lexer lexer("\"line\n", "string.sao");
    (void)lexer.tokenize();

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 1,
        "Line break in string must produce one diagnostic."
    );

    require(
        std::string_view(diagnostics.front().code) ==
            saofara::diagnostics::lex_codes::newline_in_string,
        "Line break in string must use SAO-LEX-003."
    );

    require(
        diagnostics.front().range.start.line == 1 &&
            diagnostics.front().range.end.line == 2,
        "Line break diagnostic must span the line break."
    );
}

void test_single_operator_diagnostics() {
    Lexer lexer("& |", "operator.sao");
    (void)lexer.tokenize();

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 2,
        "Each lone logical operator must produce a diagnostic."
    );

    require(
        diagnostics[0].explanation.find("&&") != std::string::npos,
        "Single '&' diagnostic must suggest '&&'."
    );

    require(
        diagnostics[1].explanation.find("||") != std::string::npos,
        "Single '|' diagnostic must suggest '||'."
    );
}

} // namespace

int main() {
    test_empty_source();
    test_keywords();
    test_unreserved_words_are_identifiers();
    test_identifiers();
    test_numeric_literals();
    test_string_literals();
    test_arithmetic_operators();
    test_comparison_and_logical_operators();
    test_delimiters();
    test_comments_and_whitespace();
    test_invalid_characters();
    test_unterminated_string();
    test_source_positions();
    test_no_diagnostics_for_valid_source();
    test_invalid_character_diagnostic();
    test_unterminated_string_diagnostic();
    test_newline_in_string_diagnostic();
    test_single_operator_diagnostics();

    std::cout << "[PASS] All SAOFARA lexer tests passed.\n";

    return EXIT_SUCCESS;
}
