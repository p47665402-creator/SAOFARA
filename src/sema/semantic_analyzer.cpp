#include "saofara/sema/semantic_analyzer.hpp"

#include "saofara/support/string_literal.hpp"
#include "saofara/types/float_conversion.hpp"
#include "saofara/types/numeric.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace saofara::sema {

namespace {

using types::TypeKind;

[[nodiscard]] bool is_string_kind(TypeKind kind) noexcept {
    return kind == TypeKind::Str || types::is_reference(kind);
}

[[nodiscard]] bool is_literal_like(const ast::Expr& expression) {
    if (std::holds_alternative<ast::IntegerLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::FloatLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::StringLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::BoolLiteralExpr>(expression.node)) {
        return true;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        return unary->operand && is_literal_like(*unary->operand);
    }

    if (const auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        const bool arithmetic =
            binary->op == lexer::TokenType::Plus ||
            binary->op == lexer::TokenType::Minus ||
            binary->op == lexer::TokenType::Star ||
            binary->op == lexer::TokenType::Slash ||
            binary->op == lexer::TokenType::Percent;

        return arithmetic && binary->left && binary->right &&
               is_literal_like(*binary->left) &&
               is_literal_like(*binary->right);
    }

    return false;
}

} // namespace

SemanticAnalyzer::SemanticAnalyzer(
    ast::Program& program,
    support::ResourceLimits limits
)
    : program_(program),
      source_name_(program.source_name),
      limits_(limits) {
}

void SemanticAnalyzer::enter_depth(support::SourceSpan span) {
    if (semantic_depth_ < limits_.max_semantic_depth) {
        return;
    }

    error(
        diagnostics::semantic_codes::semantic_depth_limit,
        diagnostics::Phase::Semantic,
        "semantic analysis nesting exceeds the " +
            std::to_string(limits_.max_semantic_depth) + "-level limit",
        span,
        "Simplify the program nesting or raise the configurable compiler "
        "limit."
    );
}

void SemanticAnalyzer::leave_depth() noexcept {
    if (semantic_depth_ > 0) {
        --semantic_depth_;
    }
}

const std::vector<diagnostics::Diagnostic>&
SemanticAnalyzer::diagnostics() const noexcept {
    return diagnostics_;
}

bool SemanticAnalyzer::analyze() {
    collect_structs();
    collect_enums();
    collect_globals();
    collect_functions();
    resolve_all_structs();
    resolve_all_enums();

    for (std::size_t index = 0; index < program_.globals.size(); ++index) {
        check_global(program_.globals[index], index);
    }

    checking_global_ = false;
    visible_globals_ = program_.globals.size();

    for (auto& function : program_.functions) {
        check_function(function);
    }

    validate_main();

    for (const auto& diagnostic : diagnostics_) {
        if (diagnostic.severity == diagnostics::Severity::Error) {
            return false;
        }
    }

    return true;
}





ast::Type SemanticAnalyzer::finish_expr(
    ast::Expr& expression,
    ast::Type actual,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    expression.type = actual;

    if (!expected || expected->kind == TypeKind::Invalid ||
        expected->kind == TypeKind::Unit || actual.kind == TypeKind::Invalid) {
        return actual;
    }

    if (actual != *expected) {
        if (expected->kind == TypeKind::StrRef &&
            actual.kind == TypeKind::Str &&
            std::holds_alternative<ast::StringLiteralExpr>(expression.node)) {
            expression.type = *expected;
            return *expected;
        }

        if (expected->kind == TypeKind::StrRef &&
            actual.kind == TypeKind::Str) {
            error(
                diagnostics::ownership_codes::requires_borrow,
                diagnostics::Phase::Memory,
                "expected '&str', found owned 'str'",
                expression.span,
                "Borrow the value explicitly with '&name' when passing it to "
                "an immutable reference parameter."
            );
            expression.type = *expected;
            return *expected;
        }

        error(
            mismatch_code,
            diagnostics::Phase::TypeChecking,
            "type mismatch: expected '" +
                types::format_type(*expected) +
                "', found '" + types::format_type(actual) + "'",
            expression.span,
            "SAOFARA 0.1.0 uses strong static typing and does not perform "
            "implicit conversions."
        );
    }

    return actual;
}

bool SemanticAnalyzer::is_string_like(const ast::Expr& expression) const {
    if (std::holds_alternative<ast::StringLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::BorrowExpr>(expression.node)) {
        return true;
    }

    if (const auto* identifier = std::get_if<ast::IdentifierExpr>(
            &expression.node)) {
        const auto variable = lookup_variable(identifier->name);
        return variable && is_string_kind(variable->type.kind);
    }

    return false;
}

SemanticAnalyzer::NumericPair SemanticAnalyzer::check_numeric_pair(
    ast::Expr& left,
    ast::Expr& right
) {
    ast::Type left_type;
    ast::Type right_type;

    const bool left_is_literal = is_literal_like(left);
    const bool right_is_literal = is_literal_like(right);

    if (!left_is_literal) {
        left_type = check_expr(left);
        right_type = check_expr(
            right,
            types::is_numeric(left_type.kind) ? &left_type : nullptr
        );
    } else if (!right_is_literal) {
        right_type = check_expr(right);
        left_type = check_expr(
            left,
            types::is_numeric(right_type.kind) ? &right_type : nullptr
        );
    } else {
        left_type = check_expr(left);
        right_type = check_expr(right);
    }

    return NumericPair{left_type, right_type};
}

void SemanticAnalyzer::error(
    std::string_view code,
    diagnostics::Phase phase,
    std::string_view message,
    support::SourceSpan span,
    std::string_view explanation
) {
    diagnostics_.push_back(diagnostics::make_diagnostic(
        code,
        diagnostics::Severity::Error,
        phase,
        message,
        source_name_,
        span,
        explanation
    ));
}

} // namespace saofara::sema
