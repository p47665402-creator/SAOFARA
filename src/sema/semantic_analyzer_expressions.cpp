#include "saofara/sema/semantic_analyzer.hpp"

#include <variant>

namespace saofara::sema {

using types::TypeKind;


namespace saofara::sema {

ast::Type SemanticAnalyzer::check_expr(
    ast::Expr& expression,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (semantic_depth_ >= limits_.max_semantic_depth) {
        enter_depth(expression.span);
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    DepthGuard guard(*this);

    if (auto* literal = std::get_if<ast::IntegerLiteralExpr>(&expression.node)) {
        return check_integer_literal(
            expression,
            *literal,
            expected,
            mismatch_code
        );
    }

    if (auto* literal = std::get_if<ast::FloatLiteralExpr>(&expression.node)) {
        return check_float_literal(
            expression,
            *literal,
            expected,
            mismatch_code
        );
    }

    if (auto* literal = std::get_if<ast::StringLiteralExpr>(&expression.node)) {
        return check_string_literal(
            expression,
            *literal,
            expected,
            mismatch_code
        );
    }

    if (auto* literal = std::get_if<ast::BoolLiteralExpr>(&expression.node)) {
        return check_bool_literal(
            expression,
            *literal,
            expected,
            mismatch_code
        );
    }

    if (auto* identifier = std::get_if<ast::IdentifierExpr>(&expression.node)) {
        return check_identifier(
            expression,
            *identifier,
            expected,
            mismatch_code
        );
    }

    if (auto* borrow_expression = std::get_if<ast::BorrowExpr>(
            &expression.node)) {
        return check_borrow(
            expression,
            *borrow_expression,
            expected,
            mismatch_code
        );
    }

    if (auto* move_expression = std::get_if<ast::MoveExpr>(&expression.node)) {
        return check_move(
            expression,
            *move_expression,
            expected,
            mismatch_code
        );
    }

    if (auto* cast = std::get_if<ast::CastExpr>(&expression.node)) {
        return check_cast(expression, *cast, expected, mismatch_code);
    }

    if (auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        return check_unary(expression, *unary, expected, mismatch_code);
    }

    if (auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        return check_binary(expression, *binary, expected, mismatch_code);
    }

    if (auto* call = std::get_if<ast::CallExpr>(&expression.node)) {
        return check_call(expression, *call, expected, mismatch_code);
    }

    if (auto* tuple = std::get_if<ast::TupleLiteralExpr>(&expression.node)) {
        return check_tuple_literal(expression, *tuple, expected, mismatch_code);
    }

    if (auto* access = std::get_if<ast::TupleAccessExpr>(&expression.node)) {
        return check_tuple_access(expression, *access, expected, mismatch_code);
    }

    if (auto* array = std::get_if<ast::ArrayLiteralExpr>(&expression.node)) {
        return check_array_literal(expression, *array, expected, mismatch_code);
    }

    if (auto* access = std::get_if<ast::ArrayAccessExpr>(&expression.node)) {
        return check_array_access(expression, *access, expected, mismatch_code);
    }

    if (auto* literal = std::get_if<ast::StructLiteralExpr>(&expression.node)) {
        return check_struct_literal(
            expression,
            *literal,
            expected,
            mismatch_code
        );
    }

    if (auto* variant = std::get_if<ast::EnumVariantExpr>(&expression.node)) {
        return check_enum_variant(
            expression,
            *variant,
            expected,
            mismatch_code
        );
    }

    if (auto* access = std::get_if<ast::FieldAccessExpr>(&expression.node)) {
        return check_field_access(expression, *access, expected, mismatch_code);
    }

    if (auto* match_expression = std::get_if<ast::MatchExpr>(&expression.node)) {
        return check_match(
            expression,
            *match_expression,
            expected,
            mismatch_code
        );
    }

    error(
        diagnostics::runtime_codes::internal_error,
        diagnostics::Phase::Internal,
        "unknown expression node in semantic analysis",
        expression.span,
        "This is an internal compiler error."
    );

    expression.type = types::make_type(TypeKind::Invalid);
    return expression.type;
}

} // namespace saofara::sema
