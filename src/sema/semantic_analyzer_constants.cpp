
#include "saofara/sema/semantic_analyzer.hpp"

#include <charconv>
#include <cstdint>
#include <string>
#include <system_error>

namespace saofara::sema {

namespace {

using types::TypeKind;

[[nodiscard]] bool parse_magnitude(
    std::string_view text,
    std::uint64_t& magnitude
) noexcept {
    if (text.empty()) {
        return false;
    }
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(begin, end, magnitude);
    return result.ec == std::errc{} && result.ptr == end;
}

[[nodiscard]] std::string range_text(TypeKind kind) {
    const types::IntegerBounds bounds = types::integer_bounds(kind);
    if (bounds.is_signed) {
        return "[" + std::to_string(bounds.min_signed) + ", " +
               std::to_string(bounds.max_signed) + "]";
    }
    return "[0, " + std::to_string(bounds.max_unsigned) + "]";
}

[[nodiscard]] bool literal_is_integer(const ast::LiteralValue& value) noexcept {
    return value.kind == ast::LiteralValue::Kind::SignedInteger ||
           value.kind == ast::LiteralValue::Kind::UnsignedInteger;
}

[[nodiscard]] types::IntegerValue literal_to_integer(
    const ast::LiteralValue& value
) noexcept {
    if (value.kind == ast::LiteralValue::Kind::UnsignedInteger) {
        return types::IntegerValue{true, 0, value.unsigned_integer};
    }
    return types::IntegerValue{false, value.signed_integer, 0};
}

} // namespace

void SemanticAnalyzer::resolve_integer_literal(
    ast::Expr& expression,
    std::string_view lexeme,
    TypeKind target
) {
    expression.type = types::make_type(target);

    std::uint64_t magnitude = 0;

    if (!parse_magnitude(lexeme, magnitude)) {
        error(
            diagnostics::type_codes::literal_out_of_range,
            diagnostics::Phase::TypeChecking,
            "integer literal '" + std::string(lexeme) + "' is out of range",
            expression.span,
            "Integer literals must fit in an unsigned 64-bit magnitude before "
            "their target type is applied."
        );

        expression.constant = ast::LiteralValue{};
        return;
    }

    const types::IntegerBounds bounds = types::integer_bounds(target);

    if (bounds.is_signed) {
        if (magnitude >
            static_cast<std::uint64_t>(bounds.max_signed)) {
            error(
                diagnostics::type_codes::literal_out_of_range,
                diagnostics::Phase::TypeChecking,
                "integer literal '" + std::string(lexeme) +
                    "' is out of range for type '" +
                    std::string(types::type_name(target)) + "'",
                expression.span,
                "The valid range of '" + std::string(types::type_name(target)) +
                    "' is " + range_text(target) + "."
            );

            expression.constant = ast::LiteralValue{};
            expression.constant.kind =
                ast::LiteralValue::Kind::SignedInteger;
            return;
        }

        expression.constant = ast::LiteralValue{};
        expression.constant.kind = ast::LiteralValue::Kind::SignedInteger;
        expression.constant.signed_integer =
            static_cast<std::int64_t>(magnitude);
        return;
    }

    if (magnitude > bounds.max_unsigned) {
        error(
            diagnostics::type_codes::literal_out_of_range,
            diagnostics::Phase::TypeChecking,
            "integer literal '" + std::string(lexeme) +
                "' is out of range for type '" +
                std::string(types::type_name(target)) + "'",
            expression.span,
            "The valid range of '" + std::string(types::type_name(target)) +
                "' is " + range_text(target) + "."
        );

        expression.constant = ast::LiteralValue{};
        expression.constant.kind =
            ast::LiteralValue::Kind::UnsignedInteger;
        return;
    }

    expression.constant = ast::LiteralValue{};
    expression.constant.kind = ast::LiteralValue::Kind::UnsignedInteger;
    expression.constant.unsigned_integer = magnitude;
}

void SemanticAnalyzer::resolve_negated_integer_literal(
    ast::Expr& unary_expression,
    ast::Expr& operand,
    std::string_view lexeme,
    TypeKind target
) {
    operand.type = types::make_type(target);
    operand.constant = ast::LiteralValue{};

    unary_expression.type = types::make_type(target);

    std::uint64_t magnitude = 0;

    if (!parse_magnitude(lexeme, magnitude)) {
        error(
            diagnostics::type_codes::literal_out_of_range,
            diagnostics::Phase::TypeChecking,
            "integer literal '" + std::string(lexeme) + "' is out of range",
            operand.span,
            "The negated literal does not fit in the target integer type."
        );
        return;
    }

    const types::IntegerBounds bounds = types::integer_bounds(target);

    if (!bounds.is_signed) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "unary minus is invalid for unsigned type '" +
                std::string(types::type_name(target)) + "'",
            unary_expression.span,
            "SAOFARA 0.1.0 defines unary minus only for signed integers and "
            "floating-point values."
        );
        return;
    }

    const std::uint64_t limit =
        static_cast<std::uint64_t>(-(bounds.min_signed + 1)) + 1;

    if (magnitude > limit) {
        error(
            diagnostics::type_codes::literal_out_of_range,
            diagnostics::Phase::TypeChecking,
            "integer literal '-" + std::string(lexeme) +
                "' is out of range for type '" +
                std::string(types::type_name(target)) + "'",
            unary_expression.span,
            "The valid range of '" + std::string(types::type_name(target)) +
                "' is " + range_text(target) + "."
        );
        return;
    }

    const std::int64_t value = magnitude == limit
                                   ? bounds.min_signed
                                   : -static_cast<std::int64_t>(magnitude);

    unary_expression.constant = ast::LiteralValue{};
    unary_expression.constant.kind = ast::LiteralValue::Kind::SignedInteger;
    unary_expression.constant.signed_integer = value;
}

void SemanticAnalyzer::fold_unary(
    ast::Expr& expression,
    lexer::TokenType op,
    TypeKind result_kind
) {
    auto* unary = std::get_if<ast::UnaryExpr>(&expression.node);

    if (!unary || !unary->operand) {
        return;
    }

    const ast::LiteralValue& operand = unary->operand->constant;

    if (op == lexer::TokenType::Bang &&
        operand.kind == ast::LiteralValue::Kind::Bool) {
        expression.constant = ast::LiteralValue{};
        expression.constant.kind = ast::LiteralValue::Kind::Bool;
        expression.constant.boolean = !operand.boolean;
        return;
    }

    if (op != lexer::TokenType::Minus) {
        return;
    }

    if (types::is_signed_integer(result_kind) &&
        operand.kind == ast::LiteralValue::Kind::SignedInteger) {
        const types::ArithmeticResult result = types::checked_negate(
            result_kind,
            literal_to_integer(operand)
        );

        if (!result.ok) {
            report_numeric_error(expression, result.error);
            return;
        }

        set_integer_constant(expression, result_kind, result.value);
        return;
    }

    if (types::is_float(result_kind) &&
        operand.kind == ast::LiteralValue::Kind::Float) {
        double value = -operand.floating;

        if (result_kind == TypeKind::F32) {
            value = static_cast<double>(static_cast<float>(value));
        }

        expression.constant = ast::LiteralValue{};
        expression.constant.kind = ast::LiteralValue::Kind::Float;
        expression.constant.floating = value;
    }
}

void SemanticAnalyzer::fold_arithmetic(
    ast::Expr& expression,
    lexer::TokenType op,
    TypeKind result_kind,
    const ast::LiteralValue& left,
    const ast::LiteralValue& right
) {
    if (types::is_integer(result_kind) && literal_is_integer(left) &&
        literal_is_integer(right)) {
        const types::IntegerValue left_value = literal_to_integer(left);
        const types::IntegerValue right_value = literal_to_integer(right);

        types::ArithmeticResult result;

        switch (op) {
            case lexer::TokenType::Plus:
                result = types::checked_add(result_kind, left_value, right_value);
                break;
            case lexer::TokenType::Minus:
                result =
                    types::checked_subtract(result_kind, left_value, right_value);
                break;
            case lexer::TokenType::Star:
                result =
                    types::checked_multiply(result_kind, left_value, right_value);
                break;
            case lexer::TokenType::Slash:
                result =
                    types::checked_divide(result_kind, left_value, right_value);
                break;
            case lexer::TokenType::Percent:
                result =
                    types::checked_remainder(result_kind, left_value, right_value);
                break;
            default:
                return;
        }

        if (!result.ok) {
            report_numeric_error(expression, result.error);
            return;
        }

        set_integer_constant(expression, result_kind, result.value);
        return;
    }

    if (types::is_float(result_kind) &&
        left.kind == ast::LiteralValue::Kind::Float &&
        right.kind == ast::LiteralValue::Kind::Float) {
        double value = 0.0;

        switch (op) {
            case lexer::TokenType::Plus:
                value = left.floating + right.floating;
                break;
            case lexer::TokenType::Minus:
                value = left.floating - right.floating;
                break;
            case lexer::TokenType::Star:
                value = left.floating * right.floating;
                break;
            case lexer::TokenType::Slash:
                value = left.floating / right.floating;
                break;
            default:
                return;
        }

        if (result_kind == TypeKind::F32) {
            value = static_cast<double>(static_cast<float>(value));
        }

        expression.constant = ast::LiteralValue{};
        expression.constant.kind = ast::LiteralValue::Kind::Float;
        expression.constant.floating = value;
    }
}

void SemanticAnalyzer::fold_comparison(
    ast::Expr& expression,
    lexer::TokenType op,
    TypeKind operand_kind,
    const ast::LiteralValue& left,
    const ast::LiteralValue& right,
    bool equality
) {
    bool computed = false;
    bool result = false;

    if (types::is_signed_integer(operand_kind) &&
        left.kind == ast::LiteralValue::Kind::SignedInteger &&
        right.kind == ast::LiteralValue::Kind::SignedInteger) {
        const std::int64_t a = left.signed_integer;
        const std::int64_t b = right.signed_integer;

        switch (op) {
            case lexer::TokenType::EqualEqual: result = a == b; computed = true; break;
            case lexer::TokenType::BangEqual: result = a != b; computed = true; break;
            case lexer::TokenType::Less: result = a < b; computed = true; break;
            case lexer::TokenType::LessEqual: result = a <= b; computed = true; break;
            case lexer::TokenType::Greater: result = a > b; computed = true; break;
            case lexer::TokenType::GreaterEqual: result = a >= b; computed = true; break;
            default: break;
        }
    } else if (types::is_unsigned_integer(operand_kind) &&
               left.kind == ast::LiteralValue::Kind::UnsignedInteger &&
               right.kind == ast::LiteralValue::Kind::UnsignedInteger) {
        const std::uint64_t a = left.unsigned_integer;
        const std::uint64_t b = right.unsigned_integer;

        switch (op) {
            case lexer::TokenType::EqualEqual: result = a == b; computed = true; break;
            case lexer::TokenType::BangEqual: result = a != b; computed = true; break;
            case lexer::TokenType::Less: result = a < b; computed = true; break;
            case lexer::TokenType::LessEqual: result = a <= b; computed = true; break;
            case lexer::TokenType::Greater: result = a > b; computed = true; break;
            case lexer::TokenType::GreaterEqual: result = a >= b; computed = true; break;
            default: break;
        }
    } else if (types::is_float(operand_kind) &&
               left.kind == ast::LiteralValue::Kind::Float &&
               right.kind == ast::LiteralValue::Kind::Float) {
        const double a = left.floating;
        const double b = right.floating;

        switch (op) {
            case lexer::TokenType::EqualEqual: result = a == b; computed = true; break;
            case lexer::TokenType::BangEqual: result = a != b; computed = true; break;
            case lexer::TokenType::Less: result = a < b; computed = true; break;
            case lexer::TokenType::LessEqual: result = a <= b; computed = true; break;
            case lexer::TokenType::Greater: result = a > b; computed = true; break;
            case lexer::TokenType::GreaterEqual: result = a >= b; computed = true; break;
            default: break;
        }
    } else if (equality && operand_kind == TypeKind::Bool &&
               left.kind == ast::LiteralValue::Kind::Bool &&
               right.kind == ast::LiteralValue::Kind::Bool) {
        result = op == lexer::TokenType::EqualEqual
                     ? left.boolean == right.boolean
                     : left.boolean != right.boolean;
        computed = true;
    } else if (equality && operand_kind == TypeKind::Str &&
               left.kind == ast::LiteralValue::Kind::String &&
               right.kind == ast::LiteralValue::Kind::String) {
        result = op == lexer::TokenType::EqualEqual
                     ? left.string == right.string
                     : left.string != right.string;
        computed = true;
    }

    if (computed) {
        expression.constant = ast::LiteralValue{};
        expression.constant.kind = ast::LiteralValue::Kind::Bool;
        expression.constant.boolean = result;
    }
}

void SemanticAnalyzer::fold_logical(
    ast::Expr& expression,
    lexer::TokenType op,
    const ast::LiteralValue& left,
    const ast::LiteralValue& right
) {
    if (left.kind != ast::LiteralValue::Kind::Bool ||
        right.kind != ast::LiteralValue::Kind::Bool) {
        return;
    }

    expression.constant = ast::LiteralValue{};
    expression.constant.kind = ast::LiteralValue::Kind::Bool;

    if (op == lexer::TokenType::AndAnd) {
        expression.constant.boolean = left.boolean && right.boolean;
    } else {
        expression.constant.boolean = left.boolean || right.boolean;
    }
}

void SemanticAnalyzer::set_integer_constant(
    ast::Expr& expression,
    TypeKind kind,
    types::IntegerValue value
) {
    expression.constant = ast::LiteralValue{};

    if (types::is_unsigned_integer(kind)) {
        expression.constant.kind = ast::LiteralValue::Kind::UnsignedInteger;
        expression.constant.unsigned_integer =
            value.is_unsigned
                ? value.unsigned_value
                : static_cast<std::uint64_t>(value.signed_value);
        return;
    }

    expression.constant.kind = ast::LiteralValue::Kind::SignedInteger;
    expression.constant.signed_integer = value.signed_value;
}

void SemanticAnalyzer::report_numeric_error(
    ast::Expr& expression,
    types::ArithmeticError arithmetic_error
) {
    const std::string type_text =
        std::string(types::type_name(expression.type.kind));

    switch (arithmetic_error) {
        case types::ArithmeticError::Overflow:
            error(
                diagnostics::numeric_codes::overflow,
                diagnostics::Phase::Numeric,
                "integer overflow in '" + type_text + "' expression",
                expression.span,
                "SAOFARA 0.1.0 uses checked integer arithmetic; the result "
                "does not fit in the declared type and must not wrap around."
            );
            break;
        case types::ArithmeticError::Underflow:
            error(
                diagnostics::numeric_codes::underflow,
                diagnostics::Phase::Numeric,
                "integer underflow in '" + type_text + "' expression",
                expression.span,
                "The result is below the minimum value of the declared "
                "integer type."
            );
            break;
        case types::ArithmeticError::DivisionByZero:
            error(
                diagnostics::numeric_codes::division_by_zero,
                diagnostics::Phase::Numeric,
                "division by zero",
                expression.span,
                "Integer division by zero is invalid and must not produce a "
                "wrapped or undefined result."
            );
            break;
        case types::ArithmeticError::RemainderByZero:
            error(
                diagnostics::numeric_codes::remainder_by_zero,
                diagnostics::Phase::Numeric,
                "remainder by zero",
                expression.span,
                "Integer remainder by zero is invalid."
            );
            break;
        case types::ArithmeticError::None:
            break;
    }
}


} // namespace saofara::sema
