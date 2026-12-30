#include "saofara/sema/semantic_analyzer.hpp"

#include <algorithm>
#include <variant>

namespace saofara::sema {

namespace {

using types::TypeKind;

template <typename Predicate>
[[nodiscard]] bool contains_expr(const ast::Expr& expression, Predicate predicate) {
    if (predicate(expression)) {
        return true;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        return unary->operand && contains_expr(*unary->operand, predicate);
    }

    if (const auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        return (binary->left && contains_expr(*binary->left, predicate)) ||
               (binary->right && contains_expr(*binary->right, predicate));
    }

    if (const auto* tuple = std::get_if<ast::TupleLiteralExpr>(&expression.node)) {
        return std::any_of(
            tuple->elements.begin(),
            tuple->elements.end(),
            [&](const ast::ExprPtr& element) {
                return element && contains_expr(*element, predicate);
            }
        );
    }

    if (const auto* array = std::get_if<ast::ArrayLiteralExpr>(&expression.node)) {
        return std::any_of(
            array->elements.begin(),
            array->elements.end(),
            [&](const ast::ExprPtr& element) {
                return element && contains_expr(*element, predicate);
            }
        );
    }

    if (const auto* literal = std::get_if<ast::StructLiteralExpr>(&expression.node)) {
        return std::any_of(
            literal->fields.begin(),
            literal->fields.end(),
            [&](const ast::StructFieldInit& field) {
                return field.value && contains_expr(*field.value, predicate);
            }
        );
    }

    if (const auto* variant = std::get_if<ast::EnumVariantExpr>(
            &expression.node)) {
        return std::any_of(
            variant->arguments.begin(),
            variant->arguments.end(),
            [&](const ast::ExprPtr& argument) {
                return argument && contains_expr(*argument, predicate);
            }
        );
    }

    if (const auto* access = std::get_if<ast::TupleAccessExpr>(&expression.node)) {
        return access->base && contains_expr(*access->base, predicate);
    }

    if (const auto* access = std::get_if<ast::ArrayAccessExpr>(&expression.node)) {
        return (access->base && contains_expr(*access->base, predicate)) ||
               (access->index && contains_expr(*access->index, predicate));
    }

    if (const auto* access = std::get_if<ast::FieldAccessExpr>(&expression.node)) {
        return access->base && contains_expr(*access->base, predicate);
    }

    if (const auto* match_expression = std::get_if<ast::MatchExpr>(
            &expression.node)) {
        if (match_expression->scrutinee &&
            contains_expr(*match_expression->scrutinee, predicate)) {
            return true;
        }

        return std::any_of(
            match_expression->arms.begin(),
            match_expression->arms.end(),
            [&](const ast::MatchArm& arm) {
                return arm.body && contains_expr(*arm.body, predicate);
            }
        );
    }

    return false;
}

[[nodiscard]] bool contains_call(const ast::Expr& expression) {
    return contains_expr(expression, [](const ast::Expr& candidate) {
        return std::holds_alternative<ast::CallExpr>(candidate.node);
    });
}

[[nodiscard]] bool contains_move(const ast::Expr& expression) {
    return contains_expr(expression, [](const ast::Expr& candidate) {
        return std::holds_alternative<ast::MoveExpr>(candidate.node);
    });
}

} // namespace

void SemanticAnalyzer::check_global(
    ast::GlobalDecl& declaration,
    std::size_t index
) {
    checking_global_ = true;
    visible_globals_ = index;

    resolve_declared_type(
        declaration.type,
        declaration.name_span,
        true
    );
    if (types::is_aggregate(declaration.type.kind) &&
        declaration.type.kind != TypeKind::Enum) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "aggregate variables other than enums are not supported at global scope",
            declaration.name_span,
            "Global values may use enum types; structs, tuples and arrays " 
            "remain restricted to function parameters, returns and local variables."
        );
    }
    if (types::is_reference(declaration.type.kind)) {
        error(
            diagnostics::ownership_codes::reference_escape,
            diagnostics::Phase::Memory,
            "global reference '" + declaration.name +
                "' is not supported",
            declaration.name_span,
            "References are restricted to function-local lifetimes so they "
            "cannot outlive their owner."
        );
    }

    if (declaration.initializer) {
        check_expr(*declaration.initializer, &declaration.type);
        require_transfer(*declaration.initializer, "global initializer");
        release_temporary_borrows();
    }

    checking_global_ = false;
}

void SemanticAnalyzer::check_function(ast::FunctionDecl& function) {
    std::vector<std::string> declared_type_parameters;
    for (const ast::TypeParameter& parameter : function.type_parameters) {
        if (std::find(
                declared_type_parameters.begin(),
                declared_type_parameters.end(),
                parameter.name
            ) != declared_type_parameters.end()) {
            error(
                diagnostics::generic_codes::duplicate_type_parameter,
                diagnostics::Phase::Semantic,
                "duplicate generic type parameter '" + parameter.name +
                    "' in function '" + function.name + "'",
                parameter.span,
                "Every generic type parameter name must be unique within "
                "its function declaration. Rename or remove the duplicate."
            );
            continue;
        }
        declared_type_parameters.push_back(parameter.name);
    }

    resolve_declared_type(function.return_type, function.name_span, true);

    for (auto& parameter : function.parameters) {
        resolve_declared_type(parameter.type, parameter.span, true);
    }

    if (types::is_reference(function.return_type.kind)) {
        error(
            diagnostics::ownership_codes::reference_escape,
            diagnostics::Phase::Memory,
            "function '" + function.name +
                "' cannot return a reference",
            function.name_span,
            "A returned reference could outlive the value it borrows. "
            "Return an owned value or pass the reference to a function that "
            "uses it only during the call."
        );
    }

    push_scope();

    for (const auto& parameter : function.parameters) {
        declare_local(
            parameter.name,
            parameter.type,
            false,
            parameter.span
        );
    }

    current_function_ = &function;
    current_return_type_ = function.return_type;
    return_value_error_ = false;
    checking_global_ = false;
    visible_globals_ = program_.globals.size();

    for (auto& contract : function.contracts) {
        if (contract.kind == ast::ContractKind::Requires) {
            check_contract(contract);
        }
    }

    const bool has_ensures = std::any_of(
        function.contracts.begin(),
        function.contracts.end(),
        [](const ast::ContractClause& contract) {
            return contract.kind == ast::ContractKind::Ensures;
        }
    );

    if (has_ensures) {
        push_scope();
        declare_local(
            "result",
            function.return_type,
            false,
            function.name_span
        );
    }

    for (auto& contract : function.contracts) {
        if (contract.kind == ast::ContractKind::Ensures) {
            check_contract(contract);
        }
    }

    if (has_ensures) {
        pop_scope();
    }

    if (function.body) {
        check_block(*function.body, false);

        if (function.return_type.kind != TypeKind::Unit &&
            !return_value_error_ &&
            !block_definitely_returns(*function.body)) {
            error(
                diagnostics::type_codes::missing_return,
                diagnostics::Phase::TypeChecking,
                "non-unit function '" + function.name +
                    "' may complete without returning a value",
                function.name_span,
                "Every reachable execution path of a function returning '" +
                    std::string(types::type_name(function.return_type.kind)) +
                    "' must end with a return statement that produces a value."
            );
        }
    }

    current_function_ = nullptr;
    current_return_type_ = types::make_type(TypeKind::Unit);
    pop_scope();
}

void SemanticAnalyzer::check_contract(ast::ContractClause& contract) {
    if (!contract.condition) {
        return;
    }

    if (contains_call(*contract.condition)) {
        error(
            diagnostics::type_codes::invalid_contract,
            diagnostics::Phase::Verification,
            "contract expressions cannot call functions",
            contract.condition->span,
            "SAOFARA contracts are pure boolean expressions over parameters, "
            "globals and, for postconditions, 'result'."
        );
        return;
    }

    if (contains_move(*contract.condition)) {
        error(
            diagnostics::ownership_codes::move_in_contract,
            diagnostics::Phase::Verification,
            "contract expressions cannot move values",
            contract.condition->span,
            "Contracts observe values without changing ownership; move the "
            "value inside the function body instead."
        );
        return;
    }

    const ast::Type bool_type = types::make_type(TypeKind::Bool);
    (void)check_expr(
        *contract.condition,
        &bool_type,
        diagnostics::type_codes::invalid_contract
    );
    release_temporary_borrows();
}

void SemanticAnalyzer::validate_main() {
    const auto iterator = functions_.find("main");

    if (iterator == functions_.end()) {
        return;
    }

    const ast::FunctionDecl& main_function = program_.functions[iterator->second];

    if (!main_function.parameters.empty()) {
        error(
            diagnostics::semantic_codes::invalid_main,
            diagnostics::Phase::Semantic,
            "function 'main' must not declare parameters",
            main_function.name_span,
            "The SAOFARA 0.1.0 entry point takes no arguments."
        );
    }

    if (main_function.return_type.kind != TypeKind::Unit &&
        main_function.return_type.kind != TypeKind::I32) {
        error(
            diagnostics::semantic_codes::invalid_main,
            diagnostics::Phase::Semantic,
            "function 'main' must return 'i32' or unit, found '" +
                std::string(types::type_name(
                    main_function.return_type.kind
                )) + "'",
            main_function.name_span,
            "Use 'fn main() -> i32' for an exit status or 'fn main()' for a "
            "unit entry point."
        );
    }
}

} // namespace saofara::sema
