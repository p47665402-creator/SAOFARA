
#include "saofara/lexer/lexer.hpp"

#include <cstdlib>
#include <initializer_list>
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

    require(
        tokens[0].span.start.offset == 0 &&
            tokens[0].span.start.line == 1 &&
            tokens[0].span.start.column == 1 &&
            tokens[0].span.end.offset == 0 &&
            tokens[0].span.end.line == 1 &&
            tokens[0].span.end.column == 1,
        "Empty source must produce an EOF token at the origin."
    );
}

void test_keywords() {
    Lexer lexer("let mut fn struct return if else while true false as");
    const auto tokens = lexer.tokenize();

    const std::vector<TokenType> expected = {
        TokenType::Let,
        TokenType::Mut,
        TokenType::Fn,
        TokenType::Struct,
        TokenType::Return,
        TokenType::If,
        TokenType::Else,
        TokenType::While,
        TokenType::True,
        TokenType::False,
        TokenType::As,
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

void test_as_is_reserved_keyword() {
    Lexer lexer("as as_value");
    const auto tokens = lexer.tokenize();
    require(tokens.size() == 3, "Unexpected as keyword token count.");
    expect_token(tokens, 0, TokenType::As, "as");
    expect_token(tokens, 1, TokenType::Identifier, "as_value");
    expect_token(tokens, 2, TokenType::EndOfFile, "");
}

void test_unreserved_words_are_identifiers() {
    const std::vector<std::string> words = {
        "for", "in", "module", "import", "pub"
    };

    Lexer lexer("for in module import pub");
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
    Lexer lexer("@ |");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 3, "Unexpected invalid token count.");

    expect_token(tokens, 0, TokenType::Invalid, "@");
    expect_token(tokens, 1, TokenType::Invalid, "|");
    expect_token(tokens, 2, TokenType::EndOfFile, "");
}

void test_borrow_operator() {
    Lexer lexer("& &str");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 4, "Unexpected borrow token count.");

    expect_token(tokens, 0, TokenType::Amp, "&");
    expect_token(tokens, 1, TokenType::Amp, "&");
    expect_token(tokens, 2, TokenType::Identifier, "str");
    expect_token(tokens, 3, TokenType::EndOfFile, "");
}

void test_nul_string_literals_are_rejected() {
    Lexer escaped("\"A\\0B\"", "escaped-nul.sao");
    const auto escaped_tokens = escaped.tokenize();
    require(
        escaped_tokens.size() == 2 &&
            escaped_tokens.front().type == TokenType::Invalid,
        "An escaped NUL must invalidate a string literal."
    );
    require(
        escaped.diagnostics().size() == 1 &&
            std::string_view(escaped.diagnostics().front().code) ==
                saofara::diagnostics::lex_codes::nul_in_string,
        "An escaped NUL must use SAO-LEX-006."
    );

    std::string raw_source = "\"A";
    raw_source.push_back('\0');
    raw_source += "B\"";
    Lexer raw(std::move(raw_source), "raw-nul.sao");
    const auto raw_tokens = raw.tokenize();
    require(
        raw_tokens.size() == 2 &&
            raw_tokens.front().type == TokenType::Invalid &&
            raw.diagnostics().size() == 1 &&
            std::string_view(raw.diagnostics().front().code) ==
                saofara::diagnostics::lex_codes::nul_in_string,
        "A raw NUL byte must invalidate a string literal with SAO-LEX-006."
    );
}

void test_invalid_utf8_string_literals_are_rejected() {
    const auto bytes = [](std::initializer_list<unsigned char> values) {
        std::string result;
        for (const unsigned char value : values) {
            result.push_back(static_cast<char>(value));
        }
        return result;
    };
    const std::vector<std::string> invalid_values = {
        bytes({0xC0, 0xAF}),
        bytes({0xE2, 0x82}),
        bytes({0xED, 0xA0, 0x80}),
        bytes({0xF4, 0x90, 0x80, 0x80}),
        bytes({0x80})
    };
    for (const auto& value : invalid_values) {
        std::string source(1, '"');
        source += value;
        source.push_back('"');
        Lexer lexer(std::move(source), "invalid-utf8.sao");
        const auto tokens = lexer.tokenize();
        require(tokens.size() == 2 && tokens.front().type == TokenType::Invalid,
            "Malformed UTF-8 in a string literal must be rejected.");
        require(lexer.diagnostics().size() == 1 &&
                std::string_view(lexer.diagnostics().front().code) ==
                    saofara::diagnostics::lex_codes::invalid_utf8_string,
            "Malformed UTF-8 must use SAO-LEX-007.");
    }

    const std::string valid = bytes({0xC3, 0xA9, 0xF0, 0x9F, 0x8C, 0x8D});
    std::string valid_source(1, '"');
    valid_source += valid;
    valid_source.push_back('"');
    Lexer valid_lexer(std::move(valid_source));
    const auto valid_tokens = valid_lexer.tokenize();
    require(valid_tokens.size() == 2 &&
            valid_tokens.front().type == TokenType::StringLiteral &&
            valid_lexer.diagnostics().empty(),
        "Well-formed multibyte UTF-8 string literals must remain accepted.");
}

void test_unterminated_string() {
    Lexer lexer("\"unfinished");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "Unterminated string must produce an invalid token and EOF.");

    expect_token(tokens, 0, TokenType::Invalid, "\"unfinished");
    expect_token(tokens, 1, TokenType::EndOfFile, "");
}

void test_token_spans_end_exclusive() {
    Lexer lexer("let x");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 3, "Unexpected span test token count.");

    require(
        tokens[0].span.start.offset == 0 &&
            tokens[0].span.end.offset == 3 &&
            tokens[0].span.end.column == 4,
        "Token end must be exclusive."
    );

    require(
        tokens[1].span.start.offset == 4 &&
            tokens[1].span.start.column == 5 &&
            tokens[1].span.end.offset == 5,
        "Second token must start after the separating space."
    );

    require(
        tokens[2].span.start.offset == 5 &&
            tokens[2].span.end.offset == 5,
        "EOF must be an empty span at the end of the source."
    );
}

void test_crlf_positions() {
    Lexer lexer("let\r\nvalue");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 3, "Unexpected CRLF token count.");

    require(
        tokens[1].span.start.line == 2 &&
            tokens[1].span.start.column == 1,
        "CRLF must advance to the next line."
    );

    require(
        lexer.diagnostics().empty(),
        "CRLF must not produce diagnostics."
    );
}

void test_tab_position() {
    Lexer lexer("\tvalue");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "Unexpected tab token count.");

    require(
        tokens[0].span.start.column == 2,
        "A tab must advance the column by one."
    );
}

void test_trailing_dot_is_separate_token() {
    Lexer lexer("5. 1.2.3");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 6, "Unexpected dotted literal token count.");

    expect_token(tokens, 0, TokenType::IntegerLiteral, "5");
    expect_token(tokens, 1, TokenType::Dot, ".");
    expect_token(tokens, 2, TokenType::FloatLiteral, "1.2");
    expect_token(tokens, 3, TokenType::Dot, ".");
    expect_token(tokens, 4, TokenType::IntegerLiteral, "3");
    expect_token(tokens, 5, TokenType::EndOfFile, "");
}

void test_comment_at_end_of_file() {
    Lexer lexer("let // trailing");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "Comment at EOF must be ignored.");

    expect_token(tokens, 0, TokenType::Let, "let");
    expect_token(tokens, 1, TokenType::EndOfFile, "");

    require(
        tokens[1].span.start.offset == 15 &&
            tokens[1].span.start.column == 16,
        "EOF must follow the skipped comment."
    );

    require(
        lexer.diagnostics().empty(),
        "A comment at EOF must not produce diagnostics."
    );
}

void test_non_ascii_bytes_diagnostics() {
    Lexer lexer("\xC3\xA9", "utf8.sao");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 3, "Each non-ASCII byte must be an invalid token.");

    require(
        tokens[0].type == TokenType::Invalid &&
            tokens[1].type == TokenType::Invalid,
        "Non-ASCII bytes must produce invalid tokens."
    );

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 2,
        "Each non-ASCII byte must produce a diagnostic."
    );

    require(
        diagnostics[0].message == "Unexpected byte 0xC3" &&
            diagnostics[1].message == "Unexpected byte 0xA9",
        "Non-ASCII diagnostics must identify the offending byte."
    );

    require(
        diagnostics[0].range.start.column == 1 &&
            diagnostics[0].range.end.column == 2 &&
            diagnostics[1].range.start.column == 2 &&
            diagnostics[1].range.end.column == 3,
        "Non-ASCII diagnostics must carry byte-accurate locations."
    );
}

void test_unterminated_escape_diagnostic() {
    Lexer lexer("\"abc\\", "escape.sao");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "Unterminated escape must produce an invalid token and EOF.");

    require(
        std::string_view(lexer.diagnostics().front().code) ==
            saofara::diagnostics::lex_codes::unterminated_string,
        "Unterminated escape must use SAO-LEX-002."
    );
}


void test_escaped_newline_in_string_diagnostic() {
    Lexer lexer("\"line\\\n", "escaped-newline.sao");
    const auto tokens = lexer.tokenize();

    require(
        tokens.size() == 2 && tokens[0].type == TokenType::Invalid,
        "An escaped line feed must invalidate the string literal."
    );

    require(
        lexer.diagnostics().size() == 1 &&
            std::string_view(lexer.diagnostics().front().code) ==
                saofara::diagnostics::lex_codes::newline_in_string,
        "An escaped line feed must use SAO-LEX-003."
    );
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
    Lexer lexer("|", "operator.sao");
    (void)lexer.tokenize();

    const auto& diagnostics = lexer.diagnostics();

    require(
        diagnostics.size() == 1,
        "A lone '|' must produce a diagnostic."
    );

    require(
        diagnostics[0].explanation.find("||") != std::string::npos,
        "Single '|' diagnostic must suggest '||'."
    );
}

void test_resource_limits() {
    saofara::support::ResourceLimits source_limits;
    source_limits.max_source_bytes = 3;
    Lexer oversized("abcd", "limits.sao", source_limits);
    (void)oversized.tokenize();

    require(
        oversized.diagnostics().size() == 1 &&
            std::string_view(oversized.diagnostics().front().code) ==
                saofara::diagnostics::lex_codes::source_too_large,
        "Source size limit must produce SAO-LEX-004."
    );

    saofara::support::ResourceLimits token_limits;
    token_limits.max_tokens = 2;
    Lexer crowded("alpha beta gamma", "limits.sao", token_limits);
    (void)crowded.tokenize();

    require(
        crowded.diagnostics().size() == 1 &&
            std::string_view(crowded.diagnostics().front().code) ==
                saofara::diagnostics::lex_codes::token_limit,
        "Token limit must produce SAO-LEX-005."
    );
}


void test_non_ascii_single_byte_is_rejected() {
    const std::string source(1, static_cast<char>(0xE9));
    Lexer lexer(source, "non-ascii.sao");
    const auto tokens = lexer.tokenize();

    require(tokens.size() == 2, "A non-ASCII byte must produce an invalid token and EOF.");
    expect_token(tokens, 0, TokenType::Invalid, source);
    expect_token(tokens, 1, TokenType::EndOfFile, "");

    require(
        lexer.diagnostics().size() == 1 &&
            lexer.diagnostics().front().message == "Unexpected byte 0xE9",
        "A non-ASCII byte must be rejected deterministically as a byte."
    );
}

} // namespace

int main() {
    test_empty_source();
    test_keywords();
    test_as_is_reserved_keyword();
    test_unreserved_words_are_identifiers();
    test_identifiers();
    test_numeric_literals();
    test_string_literals();
    test_arithmetic_operators();
    test_comparison_and_logical_operators();
    test_delimiters();
    test_comments_and_whitespace();
    test_invalid_characters();
    test_borrow_operator();
    test_unterminated_string();
    test_nul_string_literals_are_rejected();
    test_invalid_utf8_string_literals_are_rejected();
    test_token_spans_end_exclusive();
    test_crlf_positions();
    test_tab_position();
    test_trailing_dot_is_separate_token();
    test_comment_at_end_of_file();
    test_non_ascii_bytes_diagnostics();
    test_non_ascii_single_byte_is_rejected();
    test_unterminated_escape_diagnostic();
    test_source_positions();
    test_no_diagnostics_for_valid_source();
    test_invalid_character_diagnostic();
    test_unterminated_string_diagnostic();
    test_newline_in_string_diagnostic();
    test_escaped_newline_in_string_diagnostic();
    test_single_operator_diagnostics();
    test_resource_limits();

    std::cout << "[PASS] All SAOFARA lexer tests passed.\n";

    return EXIT_SUCCESS;
}
