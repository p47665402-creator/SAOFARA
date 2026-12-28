#ifndef SAOFARA_SEMA_SEMANTIC_ANALYZER_HPP
#define SAOFARA_SEMA_SEMANTIC_ANALYZER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/support/limits.hpp"
#include "saofara/types/numeric.hpp"
#include "saofara/types/type.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace saofara::sema {

class SemanticAnalyzer {
public:
    explicit SemanticAnalyzer(
        ast::Program& program,
        support::ResourceLimits limits = {}
    );

    [[nodiscard]] bool analyze();

    [[nodiscard]] const std::vector<diagnostics::Diagnostic>&
    diagnostics() const noexcept;

private:
    enum class BorrowKind {
        Immutable,
        Mutable
    };

    struct Symbol {
        std::string name;
        ast::Type type;
        support::SourceSpan span;
        std::size_t id_ = 0;
        bool mutable_ = false;
        bool moved_ = false;
        std::size_t immutable_borrows_ = 0;
        bool mutable_borrow_ = false;
        std::size_t borrowed_owner_id_ = 0;
        BorrowKind borrowed_kind_ = BorrowKind::Immutable;

        [[nodiscard]] bool has_borrows() const noexcept {
            return immutable_borrows_ > 0 || mutable_borrow_;
        }
    };

    struct VariableInfo {
        ast::Type type;
        bool mutable_ = false;
        support::SourceSpan span;
        bool moved_ = false;
        bool global_ = false;
        std::size_t immutable_borrows_ = 0;
        bool mutable_borrow_ = false;

        [[nodiscard]] bool has_borrows() const noexcept {
            return immutable_borrows_ > 0 || mutable_borrow_;
        }
    };

    struct TemporaryBorrow {
        std::size_t owner_id = 0;
        BorrowKind kind = BorrowKind::Immutable;
    };

    using ScopeSnapshot = std::vector<std::vector<Symbol>>;

    struct NumericPair {
        ast::Type left;
        ast::Type right;
    };

    struct EnumInfo {
        ast::Type type;
        std::vector<std::string> variant_names;
        std::vector<std::vector<ast::Type>> payloads;
    };

    void collect_structs();
    void collect_enums();
    void collect_globals();
    void collect_functions();
    void resolve_all_structs();
    void resolve_all_enums();
    [[nodiscard]] ast::Type resolve_type(
        const ast::Type& type,
        support::SourceSpan span
    );
    [[nodiscard]] ast::Type resolve_struct_type(
        std::string_view name,
        support::SourceSpan span
    );
    [[nodiscard]] ast::Type resolve_enum_type(
        std::string_view name,
        support::SourceSpan span
    );
    void resolve_declared_type(
        ast::Type& type,
        support::SourceSpan span,
        bool allow_aggregate
    );
    void check_global(ast::GlobalDecl& declaration, std::size_t index);
    void check_function(ast::FunctionDecl& function);
    void check_contract(ast::ContractClause& contract);
    void validate_declared_type(
        const ast::Type& type,
        support::SourceSpan span,
        bool allow_aggregate
    );
    [[nodiscard]] ast::Type check_move(
        ast::Expr& expression,
        ast::MoveExpr& move_expression,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_borrow(
        ast::Expr& expression,
        ast::BorrowExpr& borrow_expression,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    void record_reference_binding(
        std::string_view name,
        const ast::Expr& initializer
    );
    void add_borrow(Symbol& owner, BorrowKind kind);
    void release_borrow(std::size_t owner_id, BorrowKind kind);
    void release_temporary_borrows();
    void require_transfer(ast::Expr& expression, std::string_view context);
    void check_ownership_reads(const ast::Expr& expression);
    void validate_main();

    void check_block(ast::Block& block, bool create_scope);
    void check_statement(ast::Stmt& statement);

    [[nodiscard]] bool block_definitely_returns(const ast::Block& block) const;
    [[nodiscard]] bool statement_definitely_returns(const ast::Stmt& statement) const;

    void push_scope();
    void pop_scope();
    [[nodiscard]] ScopeSnapshot snapshot_scopes() const;
    void restore_scopes(const ScopeSnapshot& snapshot);
    void merge_scopes(
        const ScopeSnapshot& then_state,
        const ScopeSnapshot& else_state
    );
    [[nodiscard]] Symbol* find_local_symbol(std::string_view name);
    void mark_available(std::string_view name);
    bool declare_local(
        std::string_view name,
        const ast::Type& type,
        bool mutable_,
        support::SourceSpan span
    );
    [[nodiscard]] std::optional<VariableInfo>
    lookup_variable(std::string_view name) const;

    ast::Type check_expr(
        ast::Expr& expression,
        const ast::Type* expected = nullptr,
        std::string_view mismatch_code = diagnostics::type_codes::mismatch
    );

    [[nodiscard]] ast::Type finish_expr(
        ast::Expr& expression,
        ast::Type actual,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] NumericPair check_numeric_pair(
        ast::Expr& left,
        ast::Expr& right
    );

    [[nodiscard]] bool is_string_like(const ast::Expr& expression) const;

    [[nodiscard]] ast::Type check_cast(
        ast::Expr& expression,
        ast::CastExpr& cast,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_unary(
        ast::Expr& expression,
        ast::UnaryExpr& unary,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_binary(
        ast::Expr& expression,
        ast::BinaryExpr& binary,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_call(
        ast::Expr& expression,
        ast::CallExpr& call,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_tuple_literal(
        ast::Expr& expression,
        ast::TupleLiteralExpr& tuple,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_tuple_access(
        ast::Expr& expression,
        ast::TupleAccessExpr& access,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_array_literal(
        ast::Expr& expression,
        ast::ArrayLiteralExpr& array,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_array_access(
        ast::Expr& expression,
        ast::ArrayAccessExpr& access,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_struct_literal(
        ast::Expr& expression,
        ast::StructLiteralExpr& literal,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_enum_variant(
        ast::Expr& expression,
        ast::EnumVariantExpr& variant,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_field_access(
        ast::Expr& expression,
        ast::FieldAccessExpr& access,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] ast::Type check_match(
        ast::Expr& expression,
        ast::MatchExpr& match_expression,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    [[nodiscard]] std::optional<std::size_t> check_pattern(
        ast::Pattern& pattern,
        const ast::Type& scrutinee_type,
        bool& catch_all
    );

    [[nodiscard]] bool patterns_cover_enum(
        const std::vector<const ast::Pattern*>& patterns,
        const std::string& enum_name
    ) const;

    [[nodiscard]] bool pattern_column_covers_variant(
        const std::vector<const ast::Pattern*>& patterns,
        const std::string& enum_name,
        std::size_t variant_index
    ) const;

    [[nodiscard]] ast::Type check_integer_literal(
        ast::Expr& expression,
        ast::IntegerLiteralExpr& literal,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_float_literal(
        ast::Expr& expression,
        ast::FloatLiteralExpr& literal,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_string_literal(
        ast::Expr& expression,
        ast::StringLiteralExpr& literal,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_bool_literal(
        ast::Expr& expression,
        ast::BoolLiteralExpr& literal,
        const ast::Type* expected,
        std::string_view mismatch_code
    );
    [[nodiscard]] ast::Type check_identifier(
        ast::Expr& expression,
        ast::IdentifierExpr& identifier,
        const ast::Type* expected,
        std::string_view mismatch_code
    );

    void resolve_integer_literal(
        ast::Expr& expression,
        std::string_view lexeme,
        types::TypeKind target
    );
    void resolve_negated_integer_literal(
        ast::Expr& unary_expression,
        ast::Expr& operand,
        std::string_view lexeme,
        types::TypeKind target
    );

    void fold_unary(
        ast::Expr& expression,
        lexer::TokenType op,
        types::TypeKind result_kind
    );
    void fold_arithmetic(
        ast::Expr& expression,
        lexer::TokenType op,
        types::TypeKind result_kind,
        const ast::LiteralValue& left,
        const ast::LiteralValue& right
    );
    void fold_comparison(
        ast::Expr& expression,
        lexer::TokenType op,
        types::TypeKind operand_kind,
        const ast::LiteralValue& left,
        const ast::LiteralValue& right,
        bool equality
    );
    void fold_logical(
        ast::Expr& expression,
        lexer::TokenType op,
        const ast::LiteralValue& left,
        const ast::LiteralValue& right
    );

    void set_integer_constant(
        ast::Expr& expression,
        types::TypeKind kind,
        types::IntegerValue value
    );

    void report_numeric_error(
        ast::Expr& expression,
        types::ArithmeticError arithmetic_error
    );

    void error(
        std::string_view code,
        diagnostics::Phase phase,
        std::string_view message,
        support::SourceSpan span,
        std::string_view explanation
    );

    void enter_depth(support::SourceSpan span);
    void leave_depth() noexcept;

    struct DepthGuard {
        SemanticAnalyzer& analyzer;

        explicit DepthGuard(SemanticAnalyzer& owner)
            : analyzer(owner) {
            ++analyzer.semantic_depth_;
        }

        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;

        ~DepthGuard() {
            analyzer.leave_depth();
        }
    };

private:
    ast::Program& program_;
    std::string source_name_;
    support::ResourceLimits limits_;
    std::size_t semantic_depth_ = 0;

    std::vector<diagnostics::Diagnostic> diagnostics_;
    std::vector<std::vector<Symbol>> scopes_;
    std::vector<TemporaryBorrow> temporary_borrows_;
    std::size_t next_symbol_id_ = 1;

    std::unordered_map<std::string, std::size_t> structs_;
    std::unordered_map<std::string, std::size_t> enums_;
    std::unordered_map<std::string, std::size_t> functions_;
    std::unordered_map<std::string, std::size_t> globals_;
    std::unordered_map<std::string, ast::Type> resolved_structs_;
    std::unordered_map<std::string, EnumInfo> resolved_enums_;
    std::vector<std::string> resolving_structs_;
    std::vector<std::string> resolving_enums_;

    std::size_t visible_globals_ = 0;
    bool checking_global_ = false;

    const ast::FunctionDecl* current_function_ = nullptr;
    ast::Type current_return_type_{types::TypeKind::Unit};
    bool return_value_error_ = false;
};

} // namespace saofara::sema

#endif // SAOFARA_SEMA_SEMANTIC_ANALYZER_HPP
