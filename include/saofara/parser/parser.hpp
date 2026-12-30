#ifndef SAOFARA_PARSER_PARSER_HPP
#define SAOFARA_PARSER_PARSER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/lexer/token.hpp"
#include "saofara/support/limits.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::parser {

class Parser {
public:
    Parser(
        std::vector<lexer::Token> tokens,
        std::string source_name,
        support::ResourceLimits limits = {}
    );

    [[nodiscard]] std::optional<ast::Program> parse();

    [[nodiscard]] const std::vector<diagnostics::Diagnostic>&
    diagnostics() const noexcept;

private:
    [[nodiscard]] const lexer::Token& current() const noexcept;
    [[nodiscard]] const lexer::Token& previous() const noexcept;
    [[nodiscard]] const lexer::Token& peek(std::size_t distance) const noexcept;

    [[nodiscard]] bool check(lexer::TokenType type) const noexcept;
    [[nodiscard]] bool is_at_end() const noexcept;

    const lexer::Token& advance() noexcept;
    bool match(lexer::TokenType type) noexcept;
    const lexer::Token& consume(
        lexer::TokenType type,
        std::string_view message,
        std::string_view explanation
    );

    void parse_declaration(ast::Program& program);
    void synchronize_declaration(std::size_t declaration_start) noexcept;
    ast::FunctionDecl parse_function();
    ast::StructDecl parse_struct();
    ast::EnumDecl parse_enum();
    ast::StructLiteralExpr parse_struct_literal(
        std::string name,
        support::SourceSpan name_span
    );
    ast::EnumVariantExpr parse_enum_variant(
        std::string enum_name,
        support::SourceSpan enum_span
    );
    std::vector<ast::ContractClause> parse_contracts();
    ast::Block parse_block();

    ast::StmtPtr parse_statement();
    ast::StmtPtr parse_let_statement();
    ast::StmtPtr parse_assignment_statement();
    ast::StmtPtr parse_return_statement();
    ast::StmtPtr parse_if_statement();
    ast::StmtPtr parse_while_statement();

    ast::ExprPtr parse_expression();
    ast::ExprPtr parse_logical_or();
    ast::ExprPtr parse_logical_and();
    ast::ExprPtr parse_equality();
    ast::ExprPtr parse_comparison();
    ast::ExprPtr parse_additive();
    ast::ExprPtr parse_multiplicative();
    ast::ExprPtr parse_unary();
    ast::ExprPtr parse_primary();
    ast::ExprPtr parse_atom();
    ast::MatchExpr parse_match();
    ast::PatternPtr parse_pattern();

    ast::Type parse_type();
    std::size_t parse_size_literal(
        std::string_view text,
        support::SourceSpan span,
        std::string_view role
    );
    std::string parse_identifier(std::string_view role);

    [[nodiscard]] std::string describe(const lexer::Token& token) const;

    [[nodiscard]] ast::ExprPtr make_expr(ast::Expr expression);
    [[nodiscard]] ast::StmtPtr make_stmt(ast::Stmt statement);
    void consume_node(support::SourceSpan span);
    void enter_depth(support::SourceSpan span);
    void leave_depth() noexcept;

    struct DepthGuard {
        Parser& parser;

        DepthGuard(Parser& owner, support::SourceSpan span)
            : parser(owner) {
            parser.enter_depth(span);
        }

        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;

        ~DepthGuard() {
            parser.leave_depth();
        }
    };

    [[noreturn]] void fail(
        std::string_view code,
        std::string_view message,
        support::SourceSpan span,
        std::string_view explanation
    );

private:
    std::vector<lexer::Token> tokens_;
    std::string source_name_;
    support::ResourceLimits limits_;
    std::size_t current_ = 0;
    std::size_t ast_nodes_ = 0;
    std::size_t parse_depth_ = 0;
    std::vector<std::string> active_type_parameters_;

    std::vector<diagnostics::Diagnostic> diagnostics_;
};

} // namespace saofara::parser

#endif // SAOFARA_PARSER_PARSER_HPP
