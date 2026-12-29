#include "saofara/sema/semantic_analyzer.hpp"

#include "saofara/types/numeric.hpp"

#include <variant>

namespace saofara::sema {

using types::TypeKind;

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


} // namespace saofara::sema
