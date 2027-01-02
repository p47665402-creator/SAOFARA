#include "saofara/sema/semantic_analyzer.hpp"

#include "saofara/types/numeric.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>

namespace saofara::sema {

using types::TypeKind;

ast::Type SemanticAnalyzer::check_tuple_literal(
    ast::Expr& expression,
    ast::TupleLiteralExpr& tuple,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    ast::Type actual;
    actual.kind = TypeKind::Tuple;
    actual.span = expression.span;

    const bool expected_tuple =
        expected != nullptr && expected->kind == TypeKind::Tuple;

    for (std::size_t index = 0; index < tuple.elements.size(); ++index) {
        const ast::Type* element_expected =
            expected_tuple && index < expected->elements.size()
                ? &expected->elements[index]
                : nullptr;
        const ast::Type element = check_expr(
            *tuple.elements[index],
            element_expected,
            mismatch_code
        );
        actual.elements.push_back(element);
    }

    if (expected_tuple &&
        actual.elements.size() != expected->elements.size()) {
        error(
            mismatch_code,
            diagnostics::Phase::TypeChecking,
            "tuple arity mismatch: expected '" +
                types::format_type(*expected) + "', found '" +
                types::format_type(actual) + "'",
            expression.span,
            "Tuple literals must supply exactly one expression per declared "
            "element."
        );
        expression.type = actual;
        return actual;
    }

    validate_declared_type(actual, expression.span, true);
    return finish_expr(expression, actual, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_array_literal(
    ast::Expr& expression,
    ast::ArrayLiteralExpr& array,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    ast::Type actual;
    actual.kind = TypeKind::Array;
    actual.span = expression.span;
    actual.array_length = array.elements.size();

    if (array.elements.empty()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "array literals require at least one element",
            expression.span,
            "Write array literals as '[a, b, c]'."
        );
        expression.type = actual;
        return actual;
    }

    const bool expected_array =
        expected != nullptr && expected->kind == TypeKind::Array &&
        expected->elements.size() == 1;

    ast::Type element_type;
    bool have_element = false;

    for (ast::ExprPtr& element : array.elements) {
        const ast::Type* element_expected = nullptr;

        if (expected_array) {
            element_expected = &expected->elements[0];
        } else if (have_element) {
            element_expected = &element_type;
        }

        const ast::Type checked =
            check_expr(*element, element_expected, mismatch_code);

        if (!have_element) {
            element_type = checked;
            have_element = true;
        }
    }

    actual.elements.push_back(element_type);

    if (expected_array &&
        actual.array_length != expected->array_length) {
        error(
            mismatch_code,
            diagnostics::Phase::TypeChecking,
            "array length mismatch: expected '" +
                types::format_type(*expected) + "', found '" +
                types::format_type(actual) + "'",
            expression.span,
            "Array literals must supply exactly one expression per declared "
            "element."
        );
        expression.type = actual;
        return actual;
    }

    validate_declared_type(actual, expression.span, true);
    return finish_expr(expression, actual, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_array_access(
    ast::Expr& expression,
    ast::ArrayAccessExpr& access,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!access.base || !access.index) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type base = check_expr(*access.base);

    if (base.kind == TypeKind::Invalid) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (base.kind != TypeKind::Array || base.elements.size() != 1) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "array indexing requires an array value, found '" +
                types::format_type(base) + "'",
            expression.span,
            "Array indexing uses the form 'values[index]'."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type index_type = check_expr(*access.index);

    if (index_type.kind == TypeKind::Invalid) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (!types::is_integer(index_type.kind)) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "array index must be an integer, found '" +
                types::format_type(index_type) + "'",
            access.index->span,
            "Use a signed or unsigned integer expression as the index."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    bool out_of_bounds = false;
    std::string index_text;

    if (access.index->constant.kind ==
        ast::LiteralValue::Kind::SignedInteger) {
        const std::int64_t index =
            access.index->constant.signed_integer;
        out_of_bounds = index < 0 ||
            static_cast<std::uint64_t>(index) >= base.array_length;
        index_text = std::to_string(index);
    } else if (access.index->constant.kind ==
               ast::LiteralValue::Kind::UnsignedInteger) {
        const std::uint64_t index =
            access.index->constant.unsigned_integer;
        out_of_bounds = index >= base.array_length;
        index_text = std::to_string(index);
    }

    if (out_of_bounds) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "array index " + index_text + " is out of bounds for '" +
                types::format_type(base) + "'",
            access.index->span,
            "Indices are zero-based and must be less than the array length."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    return finish_expr(
        expression,
        base.elements[0],
        expected,
        mismatch_code
    );
}

ast::Type SemanticAnalyzer::check_struct_literal(
    ast::Expr& expression,
    ast::StructLiteralExpr& literal,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const ast::Type actual = resolve_struct_type(
        literal.name,
        literal.name_span
    );

    if (actual.kind != TypeKind::Struct || actual.elements.empty() ||
        actual.field_names.size() != actual.elements.size()) {
        for (const ast::StructFieldInit& field : literal.fields) {
            if (field.value) {
                (void)check_expr(*field.value);
            }
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    std::vector<bool> initialized(actual.elements.size(), false);

    for (const ast::StructFieldInit& field : literal.fields) {
        const auto position = std::find(
            actual.field_names.begin(),
            actual.field_names.end(),
            field.name
        );

        if (position == actual.field_names.end()) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "struct '" + actual.struct_name + "' has no field '" +
                    field.name + "'",
                field.name_span,
                "Struct literal fields must name fields declared by the "
                "struct type."
            );

            if (field.value) {
                (void)check_expr(*field.value);
            }

            continue;
        }

        const std::size_t index = static_cast<std::size_t>(
            std::distance(actual.field_names.begin(), position)
        );

        if (initialized[index]) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "duplicate initializer for field '" + field.name + "'",
                field.name_span,
                "Each struct field must be initialized exactly once."
            );
        }

        initialized[index] = true;

        if (field.value) {
            (void)check_expr(
                *field.value,
                &actual.elements[index],
                mismatch_code
            );
        }
    }

    for (std::size_t index = 0; index < initialized.size(); ++index) {
        if (!initialized[index]) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "struct literal for '" + actual.struct_name +
                    "' is missing field '" + actual.field_names[index] + "'",
                literal.name_span,
                "Every struct field must be initialized exactly once."
            );
        }
    }

    return finish_expr(expression, actual, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_enum_variant(
    ast::Expr& expression,
    ast::EnumVariantExpr& variant,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const ast::Type enum_type = resolve_enum_type(
        variant.enum_name,
        variant.enum_span
    );

    const auto info = resolved_enums_.find(variant.enum_name);

    if (enum_type.kind != TypeKind::Enum || info == resolved_enums_.end()) {
        for (const auto& argument : variant.arguments) {
            if (argument) {
                (void)check_expr(*argument);
            }
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const auto position = std::find(
        info->second.variant_names.begin(),
        info->second.variant_names.end(),
        variant.variant
    );

    if (position == info->second.variant_names.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "enum '" + variant.enum_name + "' has no variant '" +
                variant.variant + "'",
            variant.variant_span,
            "Variant names are case-sensitive and must be declared by the "
            "enum type."
        );

        for (const auto& argument : variant.arguments) {
            if (argument) {
                (void)check_expr(*argument);
            }
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const std::size_t index = static_cast<std::size_t>(
        std::distance(info->second.variant_names.begin(), position)
    );
    const std::vector<ast::Type>& payloads = info->second.payloads[index];

    if (variant.arguments.size() != payloads.size()) {
        error(
            diagnostics::type_codes::invalid_call,
            diagnostics::Phase::TypeChecking,
            "variant '" + variant.enum_name + "::" + variant.variant +
                "' expects " + std::to_string(payloads.size()) +
                " argument(s), found " +
                std::to_string(variant.arguments.size()),
            expression.span,
            "An enum variant construction must supply exactly one value per "
            "declared payload type."
        );

        for (std::size_t argument_index = 0;
             argument_index < variant.arguments.size();
             ++argument_index) {
            if (!variant.arguments[argument_index]) {
                continue;
            }

            if (argument_index < payloads.size()) {
                (void)check_expr(
                    *variant.arguments[argument_index],
                    &payloads[argument_index],
                    diagnostics::type_codes::invalid_argument
                );
            } else {
                (void)check_expr(*variant.arguments[argument_index]);
            }
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    for (std::size_t argument_index = 0;
         argument_index < variant.arguments.size();
         ++argument_index) {
        if (!variant.arguments[argument_index]) {
            continue;
        }

        (void)check_expr(
            *variant.arguments[argument_index],
            &payloads[argument_index],
            diagnostics::type_codes::invalid_argument
        );
    }

    return finish_expr(expression, enum_type, expected, mismatch_code);
}

ast::Type SemanticAnalyzer::check_field_access(
    ast::Expr& expression,
    ast::FieldAccessExpr& access,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!access.base) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type base = check_expr(*access.base);

    if (base.kind == TypeKind::Invalid) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (base.kind != TypeKind::Struct ||
        base.field_names.size() != base.elements.size()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "field access requires a struct value, found '" +
                types::format_type(base) + "'",
            expression.span,
            "Named field access is available only on struct values."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const auto position = std::find(
        base.field_names.begin(),
        base.field_names.end(),
        access.field
    );

    if (position == base.field_names.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "struct '" + base.struct_name + "' has no field '" +
                access.field + "'",
            access.field_span,
            "Field names are case-sensitive and must be declared by the "
            "struct type."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const std::size_t index = static_cast<std::size_t>(
        std::distance(base.field_names.begin(), position)
    );

    return finish_expr(
        expression,
        base.elements[index],
        expected,
        mismatch_code
    );
}

ast::Type SemanticAnalyzer::check_tuple_access(
    ast::Expr& expression,
    ast::TupleAccessExpr& access,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!access.base) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type base = check_expr(*access.base);

    if (base.kind == TypeKind::Invalid) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (base.kind != TypeKind::Tuple) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "tuple field access requires a tuple value, found '" +
                types::format_type(base) + "'",
            expression.span,
            "Field access uses a zero-based index, as in 'value.0'."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (access.index >= base.elements.size()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "tuple index " + std::to_string(access.index) +
                " is out of range for '" + types::format_type(base) + "'",
            access.index_span,
            "Tuple indices are zero-based and must name an existing element."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    return finish_expr(
        expression,
        base.elements[access.index],
        expected,
        mismatch_code
    );
}

ast::Type SemanticAnalyzer::check_call(
    ast::Expr& expression,
    ast::CallExpr& call,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const auto iterator = functions_.find(call.callee);

    if (iterator == functions_.end() &&
        (call.callee == "print" || call.callee == "println" ||
         call.callee == "print_i32")) {
        const bool integer_builtin = call.callee == "print_i32";
        const std::size_t expected_count = 1;
        const ast::Type expected_type = types::make_type(
            integer_builtin ? TypeKind::I32 : TypeKind::StrRef
        );

        if (call.arguments.size() != expected_count) {
            error(
                diagnostics::type_codes::invalid_call,
                diagnostics::Phase::TypeChecking,
                "builtin '" + call.callee + "' expects one argument, found " +
                    std::to_string(call.arguments.size()),
                expression.span,
                integer_builtin
                    ? "Use print_i32(value: i32)."
                    : "Use print(value: &str) or println(value: &str)."
            );
            for (auto& argument : call.arguments) {
                if (argument) (void)check_expr(*argument);
            }
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }

        if (!call.arguments.front()) {
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }

        (void)check_expr(
            *call.arguments.front(),
            &expected_type,
            diagnostics::type_codes::invalid_argument
        );
        require_transfer(*call.arguments.front(), "argument");
        return finish_expr(
            expression,
            types::make_type(TypeKind::Unit),
            expected,
            mismatch_code
        );
    }

    if (iterator == functions_.end()) {
        error(
            diagnostics::semantic_codes::undeclared_identifier,
            diagnostics::Phase::Semantic,
            "call to undeclared function '" + call.callee + "'",
            call.callee_span,
            "Functions must be declared at module level before the module is "
            "executed."
        );

        for (auto& argument : call.arguments) {
            check_expr(*argument);
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::FunctionDecl& function = program_.functions[iterator->second];

    if (call.arguments.size() != function.parameters.size()) {
        error(
            diagnostics::type_codes::invalid_call,
            diagnostics::Phase::TypeChecking,
            "function '" + call.callee + "' expects " +
                std::to_string(function.parameters.size()) +
                " argument(s), found " +
                std::to_string(call.arguments.size()),
            expression.span,
            "A function call must supply exactly one argument per parameter."
        );

        for (std::size_t index = 0; index < call.arguments.size(); ++index) {
            if (index < function.parameters.size()) {
                check_expr(
                    *call.arguments[index],
                    &function.parameters[index].type,
                    diagnostics::type_codes::invalid_argument
                );
                require_transfer(*call.arguments[index], "argument");
            } else {
                check_expr(*call.arguments[index]);
            }
        }

        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    for (std::size_t index = 0; index < call.arguments.size(); ++index) {
        check_expr(
            *call.arguments[index],
            &function.parameters[index].type,
            diagnostics::type_codes::invalid_argument
        );
        require_transfer(*call.arguments[index], "argument");
    }

    return finish_expr(
        expression,
        function.return_type,
        expected,
        mismatch_code
    );
}


} // namespace saofara::sema
