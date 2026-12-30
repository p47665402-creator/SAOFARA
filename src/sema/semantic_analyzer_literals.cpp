#include "saofara/sema/semantic_analyzer.hpp"

#include "saofara/support/string_literal.hpp"

#include <charconv>
#include <cmath>
#include <system_error>
#include <variant>

namespace saofara::sema {

using types::TypeKind;

ast::Type SemanticAnalyzer::check_integer_literal(
    ast::Expr& expression,
    ast::IntegerLiteralExpr& literal,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (expected && expected->kind != TypeKind::Invalid &&
        expected->kind != TypeKind::Unit &&
        !types::is_integer(expected->kind)) {
        resolve_integer_literal(
            expression,
            literal.lexeme,
            TypeKind::I32
        );

        return finish_expr(expression, expression.type, expected, mismatch_code);
    }

    const TypeKind target = expected ? expected->kind : TypeKind::I32;

    resolve_integer_literal(
        expression,
        literal.lexeme,
        target
    );

    return finish_expr(expression, expression.type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_float_literal(
    ast::Expr& expression,
    ast::FloatLiteralExpr& literal,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    TypeKind target = TypeKind::F64;

    if (expected && expected->kind != TypeKind::Invalid &&
        expected->kind != TypeKind::Unit) {
        if (types::is_float(expected->kind)) {
            target = expected->kind;
        }
    }

    double value = 0.0;
    const char* begin = literal.lexeme.data();
    const char* end = literal.lexeme.data() + literal.lexeme.size();
    const auto parsed = std::from_chars(begin, end, value);

    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        error(
            diagnostics::type_codes::literal_out_of_range,
            diagnostics::Phase::TypeChecking,
            "floating-point literal '" + literal.lexeme + "' is out of range",
            expression.span,
            "The literal cannot be represented by the target floating-point "
            "type."
        );
        value = 0.0;
    }

    if (target == TypeKind::F32) {
        const double rounded = static_cast<double>(static_cast<float>(value));

        if (std::isfinite(value) && !std::isfinite(rounded)) {
            error(
                diagnostics::type_codes::literal_out_of_range,
                diagnostics::Phase::TypeChecking,
                "floating-point literal '" + literal.lexeme +
                    "' is out of range for type 'f32'",
                expression.span,
                "A finite literal must remain finite after conversion to f32."
            );
            value = 0.0;
        } else {
            value = rounded;
        }
    }

    expression.type = types::make_type(target);
    expression.constant = ast::LiteralValue{};
    expression.constant.kind = ast::LiteralValue::Kind::Float;
    expression.constant.floating = value;

    return finish_expr(expression, expression.type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_string_literal(
    ast::Expr& expression,
    ast::StringLiteralExpr& literal,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    expression.type = types::make_type(TypeKind::Str);
    expression.constant = ast::LiteralValue{};
    expression.constant.kind = ast::LiteralValue::Kind::String;
    expression.constant.string = support::decode_string_literal(literal.lexeme);

    return finish_expr(expression, expression.type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_bool_literal(
    ast::Expr& expression,
    ast::BoolLiteralExpr& literal,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    expression.type = types::make_type(TypeKind::Bool);
    expression.constant = ast::LiteralValue{};
    expression.constant.kind = ast::LiteralValue::Kind::Bool;
    expression.constant.boolean = literal.value;

    return finish_expr(expression, expression.type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_identifier(
    ast::Expr& expression,
    ast::IdentifierExpr& identifier,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const auto variable = lookup_variable(identifier.name);

    if (!variable) {
        error(
            diagnostics::semantic_codes::undeclared_identifier,
            diagnostics::Phase::Semantic,
            "use of undeclared variable '" + identifier.name + "'",
            expression.span,
            "Declare the variable with 'let' or 'let mut' in an enclosing "
            "scope before using it."
        );

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->moved_) {
        error(
            diagnostics::ownership_codes::use_after_move,
            diagnostics::Phase::TypeChecking,
            "use of moved value '" + identifier.name + "'",
            expression.span,
            "A non-copyable value can be moved only once. Reinitialize the "
            "variable before using it again."
        );

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    return finish_expr(expression, variable->type, expected, mismatch_code);
}

} // namespace saofara::sema
