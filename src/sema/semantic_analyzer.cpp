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

void SemanticAnalyzer::check_block(ast::Block& block, bool create_scope) {
    if (semantic_depth_ >= limits_.max_semantic_depth) {
        enter_depth(block.span);
        return;
    }

    DepthGuard guard(*this);

    if (create_scope) {
        push_scope();
    }

    for (auto& statement : block.statements) {
        check_statement(*statement);
    }

    if (create_scope) {
        pop_scope();
    }
}

void SemanticAnalyzer::check_statement(ast::Stmt& statement) {
    if (semantic_depth_ >= limits_.max_semantic_depth) {
        enter_depth(statement.span);
        return;
    }

    DepthGuard guard(*this);

    if (auto* declaration = std::get_if<ast::LetStmt>(&statement.node)) {
        const bool infer_type =
            declaration->type.kind == TypeKind::Invalid;

        if (!infer_type) {
            resolve_declared_type(
                declaration->type,
                declaration->name_span,
                true
            );
        }

        if (declaration->initializer) {
            const ast::Type inferred_or_expected = infer_type
                ? check_expr(*declaration->initializer)
                : check_expr(*declaration->initializer, &declaration->type);

            if (infer_type) {
                declaration->type = inferred_or_expected;
            }

            require_transfer(*declaration->initializer, "initializer");
            release_temporary_borrows();
        }

        if (declaration->type.kind == TypeKind::Invalid) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "cannot infer the type of local variable '" +
                    declaration->name + "'",
                declaration->name_span,
                "Provide an explicit type annotation or initialize the variable with an expression whose type can be determined."
            );
        }

        declare_local(
            declaration->name,
            declaration->type,
            declaration->mutable_,
            declaration->name_span
        );

        if (declaration->initializer) {
            record_reference_binding(
                declaration->name,
                *declaration->initializer
            );
        }

        return;
    }

    if (auto* assignment = std::get_if<ast::AssignStmt>(&statement.node)) {
        const auto variable = lookup_variable(assignment->name);

        if (!variable) {
            error(
                diagnostics::semantic_codes::undeclared_identifier,
                diagnostics::Phase::Semantic,
                "assignment to undeclared variable '" + assignment->name + "'",
                assignment->name_span,
                "Declare the variable with 'let' or 'let mut' before assigning it."
            );

            if (assignment->value) {
                check_expr(*assignment->value);
            }

            return;
        }

        const bool writes_through_reference =
            variable->type.kind == TypeKind::StrMutRef;

        if (variable->type.kind == TypeKind::StrRef) {
            error(
                diagnostics::ownership_codes::reference_assignment,
                diagnostics::Phase::Memory,
                "immutable reference variable '" + assignment->name +
                    "' cannot be reassigned",
                assignment->name_span,
                "Immutable borrows have a fixed lexical lifetime. Declare a "
                "new reference binding instead."
            );
        } else if (writes_through_reference) {
            if (variable->moved_) {
                error(
                    diagnostics::ownership_codes::use_after_move,
                    diagnostics::Phase::TypeChecking,
                    "use of moved mutable reference '" + assignment->name + "'",
                    assignment->name_span,
                    "A mutable reference can be transferred only once. "
                    "Reacquire the reference before writing through it."
                );
            }
        } else if (!variable->mutable_) {
            error(
                diagnostics::type_codes::immutable_assignment,
                diagnostics::Phase::TypeChecking,
                "cannot assign to immutable variable '" + assignment->name + "'",
                assignment->name_span,
                "Declare the variable with 'let mut' if it must be reassigned."
            );
        } else if (variable->has_borrows()) {
            error(
                diagnostics::ownership_codes::assign_borrowed,
                diagnostics::Phase::Memory,
                "cannot assign to '" + assignment->name +
                    "' while it is borrowed",
                assignment->name_span,
                "The value has an active reference. End the borrow before "
                "modifying the owner."
            );
        }

        if (assignment->value) {
            const ast::Type expected = writes_through_reference
                ? types::make_type(TypeKind::Str)
                : variable->type;

            check_expr(*assignment->value, &expected);
            release_temporary_borrows();

            if (const auto* move_expression =
                    std::get_if<ast::MoveExpr>(&assignment->value->node);
                move_expression != nullptr &&
                move_expression->name == assignment->name) {
                error(
                    diagnostics::ownership_codes::self_move,
                    diagnostics::Phase::TypeChecking,
                    "cannot move variable '" + assignment->name +
                        "' into itself",
                    move_expression->name_span,
                    "Assign a different value or another owned variable."
                );
            } else {
                require_transfer(*assignment->value, "assignment");
            }

            if (variable->mutable_ && !writes_through_reference) {
                mark_available(assignment->name);
            }
        }

        return;
    }

    if (auto* return_statement = std::get_if<ast::ReturnStmt>(&statement.node)) {
        if (!current_function_) {
            error(
                diagnostics::semantic_codes::undeclared_identifier,
                diagnostics::Phase::Semantic,
                "return statement outside a function",
                return_statement->keyword_span,
                "Return statements are only valid inside a function body."
            );
            return;
        }

        if (return_statement->value) {
            if (current_return_type_.kind == TypeKind::Unit) {
                error(
                    diagnostics::type_codes::invalid_return,
                    diagnostics::Phase::TypeChecking,
                    "unit function cannot return a value",
                    return_statement->value->span,
                    "Use 'return;' in a function that has no declared return type."
                );

                check_expr(*return_statement->value);
            } else {
                check_expr(
                    *return_statement->value,
                    &current_return_type_,
                    diagnostics::type_codes::invalid_return
                );

                release_temporary_borrows();

                if (types::is_reference(return_statement->value->type.kind) &&
                    current_return_type_.kind !=
                        return_statement->value->type.kind) {
                    error(
                        diagnostics::ownership_codes::reference_escape,
                        diagnostics::Phase::Memory,
                        "a reference cannot be returned from this function",
                        return_statement->value->span,
                        "The borrowed value may not outlive the function call. "
                        "Return an owned value instead."
                    );
                }

                require_transfer(*return_statement->value, "return");
            }

            return;
        }

        if (current_return_type_.kind != TypeKind::Unit) {
            return_value_error_ = true;
            error(
                diagnostics::type_codes::missing_return,
                diagnostics::Phase::TypeChecking,
                "return statement is missing a value",
                return_statement->keyword_span,
                "A function returning '" +
                    std::string(types::type_name(current_return_type_.kind)) +
                    "' must return a compatible value."
            );
        }

        return;
    }

    if (auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        const ast::Type bool_type = types::make_type(TypeKind::Bool);

        if (if_statement->condition) {
            check_expr(
                *if_statement->condition,
                &bool_type,
                diagnostics::type_codes::invalid_condition
            );
            release_temporary_borrows();
        }

        const ScopeSnapshot before = snapshot_scopes();
        ScopeSnapshot then_state = before;

        if (if_statement->then_block) {
            check_block(*if_statement->then_block, true);
            then_state = snapshot_scopes();

            if (block_definitely_returns(*if_statement->then_block)) {
                then_state = before;
            }
        }

        restore_scopes(before);
        ScopeSnapshot else_state = before;

        if (if_statement->else_block) {
            check_block(*if_statement->else_block, true);
            else_state = snapshot_scopes();

            if (block_definitely_returns(*if_statement->else_block)) {
                else_state = before;
            }
        }

        merge_scopes(then_state, else_state);

        return;
    }

    if (auto* while_statement = std::get_if<ast::WhileStmt>(&statement.node)) {
        const ast::Type bool_type = types::make_type(TypeKind::Bool);

        if (while_statement->condition) {
            check_expr(
                *while_statement->condition,
                &bool_type,
                diagnostics::type_codes::invalid_condition
            );
            release_temporary_borrows();
        }

        const ScopeSnapshot before = snapshot_scopes();

        if (while_statement->body) {
            check_block(*while_statement->body, true);

            const bool body_returns =
                block_definitely_returns(*while_statement->body);
            const ScopeSnapshot body_state = snapshot_scopes();

            if (body_returns) {
                restore_scopes(before);
            } else {
                if (while_statement->condition) {
                    check_ownership_reads(*while_statement->condition);
                }

                merge_scopes(before, body_state);
            }
        }

        return;
    }

    if (auto* expression_statement = std::get_if<ast::ExprStmt>(&statement.node)) {
        if (expression_statement->expression) {
            check_expr(*expression_statement->expression);
            release_temporary_borrows();
        }

        return;
    }

    if (auto* block_statement = std::get_if<ast::BlockStmt>(&statement.node)) {
        if (block_statement->block) {
            check_block(*block_statement->block, true);
        }

        return;
    }
}

bool SemanticAnalyzer::statement_definitely_returns(
    const ast::Stmt& statement
) const {
    if (std::holds_alternative<ast::ReturnStmt>(statement.node)) {
        return true;
    }

    if (const auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        return if_statement->then_block && if_statement->else_block &&
               block_definitely_returns(*if_statement->then_block) &&
               block_definitely_returns(*if_statement->else_block);
    }

    if (const auto* block_statement =
            std::get_if<ast::BlockStmt>(&statement.node)) {
        return block_statement->block &&
               block_definitely_returns(*block_statement->block);
    }

    return false;
}

bool SemanticAnalyzer::block_definitely_returns(
    const ast::Block& block
) const {
    for (const auto& statement : block.statements) {
        if (statement_definitely_returns(*statement)) {
            return true;
        }
    }

    return false;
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
