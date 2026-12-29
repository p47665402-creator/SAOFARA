#include "saofara/sema/semantic_analyzer.hpp"

#include "saofara/types/numeric.hpp"
#include "saofara/types/float_conversion.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <variant>

namespace saofara::sema {

namespace {

using types::TypeKind;

[[nodiscard]] std::string operator_text(lexer::TokenType op) {
    switch (op) {
        case lexer::TokenType::Plus: return "+";
        case lexer::TokenType::Minus: return "-";
        case lexer::TokenType::Star: return "*";
        case lexer::TokenType::Slash: return "/";
        case lexer::TokenType::Percent: return "%";
        case lexer::TokenType::EqualEqual: return "==";
        case lexer::TokenType::BangEqual: return "!=";
        case lexer::TokenType::Less: return "<";
        case lexer::TokenType::LessEqual: return "<=";
        case lexer::TokenType::Greater: return ">";
        case lexer::TokenType::GreaterEqual: return ">=";
        case lexer::TokenType::AndAnd: return "&&";
        case lexer::TokenType::OrOr: return "||";
        case lexer::TokenType::Bang: return "!";
        default: return "?";
    }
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



[[nodiscard]] bool is_string_kind(TypeKind kind) noexcept {
    return kind == TypeKind::Str || types::is_reference(kind);
}


} // namespace

ast::Type SemanticAnalyzer::check_cast(
    ast::Expr& expression,
    ast::CastExpr& cast,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!cast.operand) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type source_type = check_expr(*cast.operand);

    if (source_type.kind == TypeKind::Invalid) {
        expression.type = source_type;
        return expression.type;
    }

    if (!types::is_numeric(source_type.kind) ||
        !types::is_numeric(cast.target_type.kind)) {
        error(
            diagnostics::type_codes::invalid_operands,
            diagnostics::Phase::TypeChecking,
            "numeric cast requires numeric source and target types, found '" +
                types::format_type(source_type) + "' as '" +
                types::format_type(cast.target_type) + "'",
            expression.span,
            "The 'as' operator converts only between the integer and "
            "floating-point primitive types. Boolean, string, unit, "
            "reference and aggregate values are not numeric."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    expression.type = cast.target_type;
    expression.constant = ast::LiteralValue{};

    if (cast.operand->constant.has_value()) {
        const TypeKind source = source_type.kind;
        const TypeKind target = cast.target_type.kind;
        const ast::LiteralValue& input = cast.operand->constant;
        ast::LiteralValue output;

        const auto report_conversion_error = [&](std::string_view code,
                                                  std::string message,
                                                  std::string explanation) {
            error(
                code,
                diagnostics::Phase::Numeric,
                message,
                expression.span,
                explanation
            );
            expression.type = types::make_type(TypeKind::Invalid);
        };

        if (types::is_integer(source) && types::is_integer(target) &&
            literal_is_integer(input)) {
            const auto converted = types::checked_convert_integer(
                source,
                target,
                literal_to_integer(input)
            );

            if (!converted.ok) {
                const bool underflow =
                    converted.error == types::ConversionError::Underflow;
                report_conversion_error(
                    underflow ? diagnostics::numeric_codes::underflow
                              : diagnostics::numeric_codes::overflow,
                    "constant numeric cast from '" +
                        std::string(types::type_name(source)) + "' to '" +
                        std::string(types::type_name(target)) +
                        "' is out of range",
                    "Integer casts preserve the mathematical value and "
                    "never wrap or saturate. The source value must fit "
                    "within the target type's range."
                );
                return expression.type;
            }

            output.kind = converted.value.is_unsigned
                ? ast::LiteralValue::Kind::UnsignedInteger
                : ast::LiteralValue::Kind::SignedInteger;
            output.signed_integer = converted.value.signed_value;
            output.unsigned_integer = converted.value.unsigned_value;
            expression.constant = output;
        } else if (types::is_integer(source) && types::is_float(target) &&
                   literal_is_integer(input)) {
            const double value = input.kind ==
                    ast::LiteralValue::Kind::UnsignedInteger
                ? static_cast<double>(input.unsigned_integer)
                : static_cast<double>(input.signed_integer);
            double converted = value;

            if (target == TypeKind::F32) {
                if (!std::numeric_limits<float>::is_iec559) {
                    report_conversion_error(
                        diagnostics::numeric_codes::invalid_float_operation,
                        "constant numeric cast requires IEEE 754 f32 support",
                        "The compiler cannot guarantee SAOFARA's specified "
                        "floating-point conversion semantics on this platform."
                    );
                    return expression.type;
                }
                converted = static_cast<double>(static_cast<float>(value));
            }

            output.kind = ast::LiteralValue::Kind::Float;
            output.floating = converted;
            expression.constant = output;
        } else if (types::is_float(source) && types::is_float(target) &&
                   input.kind == ast::LiteralValue::Kind::Float) {
            const auto converted = types::checked_convert_float(
                source,
                target,
                input.floating
            );

            if (!converted.ok) {
                const bool overflow =
                    converted.error == types::FloatConversionError::Overflow;
                report_conversion_error(
                    overflow ? diagnostics::numeric_codes::overflow
                             : diagnostics::numeric_codes::invalid_float_operation,
                    overflow
                        ? "constant floating-point cast to 'f32' overflows"
                        : "constant floating-point cast is unsupported",
                    "Floating-point casts follow IEEE 754 precision and "
                    "rounding rules. A finite value must not become infinity "
                    "when narrowed to f32."
                );
                return expression.type;
            }

            output.kind = ast::LiteralValue::Kind::Float;
            output.floating = converted.value;
            expression.constant = output;
        } else if (types::is_float(source) && types::is_integer(target) &&
                   input.kind == ast::LiteralValue::Kind::Float) {
            const double value = input.floating;

            if (!std::isfinite(value)) {
                report_conversion_error(
                    diagnostics::numeric_codes::invalid_float_operation,
                    "cannot convert NaN or infinity to an integer type",
                    "Float-to-integer casts require a finite source value. "
                    "NaN and positive or negative infinity are invalid."
                );
                return expression.type;
            }

            const long double truncated = std::trunc(
                static_cast<long double>(value));
            const unsigned bits = target == TypeKind::I8 ||
                                  target == TypeKind::U8 ? 8U :
                                  target == TypeKind::I16 ||
                                  target == TypeKind::U16 ? 16U :
                                  target == TypeKind::I32 ||
                                  target == TypeKind::U32 ? 32U : 64U;
            const bool signed_target = types::is_signed_integer(target);
            const long double upper = std::ldexp(
                1.0L, signed_target ? bits - 1U : bits);
            const long double lower = signed_target ? -upper : 0.0L;

            if (truncated < lower || truncated >= upper) {
                report_conversion_error(
                    truncated < lower ? diagnostics::numeric_codes::underflow
                                       : diagnostics::numeric_codes::overflow,
                    "constant floating-point cast to '" +
                        std::string(types::type_name(target)) +
                        "' is out of range",
                    "Float-to-integer casts truncate toward zero, then "
                    "require the resulting integer to fit the target type. "
                    "Out-of-range values are rejected."
                );
                return expression.type;
            }

            if (signed_target) {
                output.kind = ast::LiteralValue::Kind::SignedInteger;
                output.signed_integer = static_cast<std::int64_t>(truncated);
            } else {
                output.kind = ast::LiteralValue::Kind::UnsignedInteger;
                output.unsigned_integer = static_cast<std::uint64_t>(truncated);
            }
            expression.constant = output;
        }
    }

    return finish_expr(
        expression,
        cast.target_type,
        expected,
        mismatch_code
    );
}

ast::Type SemanticAnalyzer::check_unary(
    ast::Expr& expression,
    ast::UnaryExpr& unary,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!unary.operand) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (unary.op == lexer::TokenType::Bang) {
        const ast::Type operand_type = check_expr(*unary.operand);

        if (operand_type.kind != TypeKind::Invalid &&
            operand_type.kind != TypeKind::Bool) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "operator '!' requires a 'bool' operand, found '" +
                    std::string(types::type_name(operand_type.kind)) + "'",
                unary.operand->span,
                "Logical negation is defined only for boolean values."
            );
        }

        expression.type = types::make_type(TypeKind::Bool);

        if (unary.operand->constant.kind == ast::LiteralValue::Kind::Bool) {
            expression.constant = ast::LiteralValue{};
            expression.constant.kind = ast::LiteralValue::Kind::Bool;
            expression.constant.boolean = !unary.operand->constant.boolean;
        }

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    if (auto* literal = std::get_if<ast::IntegerLiteralExpr>(
            &unary.operand->node)) {
        if (expected && types::is_unsigned_integer(expected->kind)) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "unary minus is invalid for unsigned type '" +
                    std::string(types::type_name(expected->kind)) + "'",
                expression.span,
                "SAOFARA 0.1.0 defines unary minus only for signed integers "
                "and floating-point values."
            );

            resolve_integer_literal(
                *unary.operand,
                literal->lexeme,
                expected->kind
            );
            expression.type = types::make_type(expected->kind);
            return expression.type;
        }

        TypeKind target = TypeKind::I32;

        if (expected && types::is_signed_integer(expected->kind)) {
            target = expected->kind;
        }

        resolve_negated_integer_literal(
            expression,
            *unary.operand,
            literal->lexeme,
            target
        );

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    const ast::Type* hint = nullptr;

    if (expected && (types::is_signed_integer(expected->kind) ||
                     types::is_float(expected->kind))) {
        hint = expected;
    }

    const ast::Type operand_type = check_expr(*unary.operand, hint);

    if (operand_type.kind != TypeKind::Invalid &&
        !types::is_signed_integer(operand_type.kind) &&
        !types::is_float(operand_type.kind)) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "unary minus requires a signed integer or floating-point operand, "
            "found '" + std::string(types::type_name(operand_type.kind)) + "'",
            unary.operand->span,
            "Unsigned values, booleans and strings cannot be negated in "
            "SAOFARA 0.1.0."
        );
    }

    expression.type = operand_type;

    if (types::is_signed_integer(operand_type.kind) ||
        types::is_float(operand_type.kind)) {
        fold_unary(expression, unary.op, operand_type.kind);
    }

    return finish_expr(expression, expression.type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_binary(
    ast::Expr& expression,
    ast::BinaryExpr& binary,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!binary.left || !binary.right) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const lexer::TokenType op = binary.op;

    if (op == lexer::TokenType::Plus ||
        op == lexer::TokenType::Minus ||
        op == lexer::TokenType::Star ||
        op == lexer::TokenType::Slash ||
        op == lexer::TokenType::Percent) {
        ast::Type left_type;
        ast::Type right_type;

        if (expected && types::is_numeric(expected->kind)) {
            left_type = check_expr(*binary.left, expected);
            right_type = check_expr(*binary.right, expected);
        } else {
            const NumericPair pair = check_numeric_pair(
                *binary.left,
                *binary.right
            );
            left_type = pair.left;
            right_type = pair.right;
        }

        bool valid = true;

        if (left_type.kind != TypeKind::Invalid &&
            !types::is_numeric(left_type.kind)) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires numeric operands, found '" +
                    std::string(types::type_name(left_type.kind)) + "'",
                binary.left->span,
                "Arithmetic operators are defined only for numeric types."
            );
            valid = false;
        }

        if (right_type.kind != TypeKind::Invalid &&
            !types::is_numeric(right_type.kind)) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires numeric operands, found '" +
                    std::string(types::type_name(right_type.kind)) + "'",
                binary.right->span,
                "Arithmetic operators are defined only for numeric types."
            );
            valid = false;
        }

        if (valid && left_type != right_type) {
            error(
                diagnostics::numeric_codes::invalid_type_combination,
                diagnostics::Phase::Numeric,
                "mixed numeric types '" +
                    std::string(types::type_name(left_type.kind)) + "' and '" +
                    std::string(types::type_name(right_type.kind)) +
                    "' in '" + operator_text(op) + "' expression",
                expression.span,
                "Both operands must have the same numeric type; SAOFARA 0.1.0 "
                "does not perform implicit conversions."
            );
            valid = false;
        }

        if (valid && op == lexer::TokenType::Percent &&
            (types::is_float(left_type.kind) ||
             types::is_float(right_type.kind))) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "operator '%' is defined only for integer types",
                expression.span,
                "Floating-point remainder is not part of SAOFARA 0.1.0."
            );
            valid = false;
        }

        expression.type = valid ? left_type
                                : types::make_type(TypeKind::Invalid);

        if (valid && binary.left->constant.has_value() &&
            binary.right->constant.has_value()) {
            fold_arithmetic(
                expression,
                op,
                left_type.kind,
                binary.left->constant,
                binary.right->constant
            );
        }

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    if (op == lexer::TokenType::Less ||
        op == lexer::TokenType::LessEqual ||
        op == lexer::TokenType::Greater ||
        op == lexer::TokenType::GreaterEqual) {
        const NumericPair pair = check_numeric_pair(
            *binary.left,
            *binary.right
        );

        bool valid = true;

        if (pair.left.kind != TypeKind::Invalid &&
            !types::is_numeric(pair.left.kind)) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires numeric operands, found '" +
                    std::string(types::type_name(pair.left.kind)) + "'",
                binary.left->span,
                "Relational operators are defined only for numeric types."
            );
            valid = false;
        }

        if (pair.right.kind != TypeKind::Invalid &&
            !types::is_numeric(pair.right.kind)) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires numeric operands, found '" +
                    std::string(types::type_name(pair.right.kind)) + "'",
                binary.right->span,
                "Relational operators are defined only for numeric types."
            );
            valid = false;
        }

        if (valid && pair.left != pair.right) {
            error(
                diagnostics::numeric_codes::invalid_type_combination,
                diagnostics::Phase::Numeric,
                "mixed numeric types '" +
                    std::string(types::type_name(pair.left.kind)) + "' and '" +
                    std::string(types::type_name(pair.right.kind)) +
                    "' in '" + operator_text(op) + "' expression",
                expression.span,
                "Both operands must have the same numeric type."
            );
            valid = false;
        }

        expression.type = valid ? types::make_type(TypeKind::Bool)
                                : types::make_type(TypeKind::Invalid);

        if (valid && binary.left->constant.has_value() &&
            binary.right->constant.has_value()) {
            fold_comparison(
                expression,
                op,
                pair.left.kind,
                binary.left->constant,
                binary.right->constant,
                false
            );
        }

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    if (op == lexer::TokenType::EqualEqual ||
        op == lexer::TokenType::BangEqual) {
        if (is_string_like(*binary.left) ||
            is_string_like(*binary.right)) {
            const ast::Type left_type = check_expr(*binary.left);
            const ast::Type right_type = check_expr(*binary.right);
            const bool valid =
                left_type.kind != TypeKind::Invalid &&
                right_type.kind != TypeKind::Invalid &&
                is_string_kind(left_type.kind) &&
                is_string_kind(right_type.kind);

            if (!valid) {
                error(
                    diagnostics::type_codes::invalid_operands,
                    diagnostics::Phase::TypeChecking,
                    "operator '" + operator_text(op) +
                        "' requires compatible string operands",
                    expression.span,
                    "Owned 'str' values and immutable '&str' references can "
                    "be compared for equality."
                );
            }

            expression.type = valid ? types::make_type(TypeKind::Bool)
                                    : types::make_type(TypeKind::Invalid);

            if (valid && binary.left->constant.has_value() &&
                binary.right->constant.has_value() &&
                left_type.kind == TypeKind::Str) {
                fold_comparison(
                    expression,
                    op,
                    left_type.kind,
                    binary.left->constant,
                    binary.right->constant,
                    true
                );
            }

            return finish_expr(
                expression,
                expression.type,
                expected,
                mismatch_code
            );
        }

        const NumericPair pair = check_numeric_pair(
            *binary.left,
            *binary.right
        );

        bool valid = pair.left.kind != TypeKind::Invalid &&
                     pair.right.kind != TypeKind::Invalid;

        if (valid && pair.left != pair.right) {
            if (types::is_numeric(pair.left.kind) &&
                types::is_numeric(pair.right.kind)) {
                error(
                    diagnostics::numeric_codes::invalid_type_combination,
                    diagnostics::Phase::Numeric,
                    "mixed numeric types '" +
                        std::string(types::type_name(pair.left.kind)) +
                        "' and '" +
                        std::string(types::type_name(pair.right.kind)) +
                        "' in '" + operator_text(op) + "' expression",
                    expression.span,
                    "Equality operands must have the same numeric type."
                );
            } else {
                error(
                    diagnostics::type_codes::invalid_operands,
                    diagnostics::Phase::TypeChecking,
                    "operator '" + operator_text(op) +
                        "' requires operands of the same type, found '" +
                        std::string(types::type_name(pair.left.kind)) +
                        "' and '" +
                        std::string(types::type_name(pair.right.kind)) + "'",
                    expression.span,
                    "SAOFARA 0.1.0 does not compare values of different "
                    "types."
                );
            }

            valid = false;
        }

        if (valid && !types::is_numeric(pair.left.kind) &&
            pair.left.kind != TypeKind::Bool &&
            pair.left.kind != TypeKind::Str) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "equality is not defined for type '" +
                    std::string(types::type_name(pair.left.kind)) + "'",
                expression.span,
                "Equality is defined for booleans, numbers and strings."
            );
            valid = false;
        }

        expression.type = valid ? types::make_type(TypeKind::Bool)
                                : types::make_type(TypeKind::Invalid);

        if (valid && binary.left->constant.has_value() &&
            binary.right->constant.has_value()) {
            fold_comparison(
                expression,
                op,
                pair.left.kind,
                binary.left->constant,
                binary.right->constant,
                true
            );
        }

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    if (op == lexer::TokenType::AndAnd ||
        op == lexer::TokenType::OrOr) {
        const ast::Type left_type = check_expr(*binary.left);
        const ast::Type right_type = check_expr(*binary.right);

        bool valid = true;

        if (left_type.kind != TypeKind::Invalid &&
            left_type.kind != TypeKind::Bool) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires 'bool' operands, found '" +
                    std::string(types::type_name(left_type.kind)) + "'",
                binary.left->span,
                "Logical operators are defined only for boolean values."
            );
            valid = false;
        }

        if (right_type.kind != TypeKind::Invalid &&
            right_type.kind != TypeKind::Bool) {
            error(
                diagnostics::type_codes::invalid_operands,
                diagnostics::Phase::TypeChecking,
                "operator '" + operator_text(op) +
                    "' requires 'bool' operands, found '" +
                    std::string(types::type_name(right_type.kind)) + "'",
                binary.right->span,
                "Logical operators are defined only for boolean values."
            );
            valid = false;
        }

        expression.type = valid ? types::make_type(TypeKind::Bool)
                                : types::make_type(TypeKind::Invalid);

        if (valid && binary.left->constant.has_value() &&
            binary.right->constant.has_value()) {
            fold_logical(
                expression,
                op,
                binary.left->constant,
                binary.right->constant
            );
        }

        return finish_expr(
            expression,
            expression.type,
            expected,
            mismatch_code
        );
    }

    expression.type = types::make_type(TypeKind::Invalid);
    return expression.type;
}


} // namespace saofara::sema
