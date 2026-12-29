#include "saofara/sema/semantic_analyzer.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace saofara::sema {

using types::TypeKind;

ast::Type SemanticAnalyzer::check_move(
    ast::Expr& expression,
    ast::MoveExpr& move_expression,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const auto variable = lookup_variable(move_expression.name);

    if (!variable) {
        error(
            diagnostics::semantic_codes::undeclared_identifier,
            diagnostics::Phase::Semantic,
            "move of undeclared variable '" + move_expression.name + "'",
            move_expression.name_span,
            "Declare the variable before transferring its ownership."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (!types::is_move_only(variable->type.kind)) {
        error(
            diagnostics::ownership_codes::move_copyable,
            diagnostics::Phase::TypeChecking,
            "cannot move copyable value '" + move_expression.name + "'",
            move_expression.name_span,
            "'" + std::string(types::type_name(variable->type.kind)) +
                "' is copyable; use the value directly instead of 'move'."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->global_) {
        error(
            diagnostics::ownership_codes::move_global,
            diagnostics::Phase::TypeChecking,
            "cannot move global variable '" + move_expression.name + "'",
            move_expression.name_span,
            "Global strings are shared read-only values. Copy the value into "
            "a local with a string literal or a function result."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->has_borrows()) {
        error(
            diagnostics::ownership_codes::move_borrowed,
            diagnostics::Phase::Memory,
            "cannot move '" + move_expression.name +
                "' while it is borrowed",
            move_expression.name_span,
            "A reference is still active. Let the borrow end before "
            "transferring ownership."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->moved_) {
        error(
            diagnostics::ownership_codes::use_after_move,
            diagnostics::Phase::TypeChecking,
            "use of moved value '" + move_expression.name + "'",
            move_expression.name_span,
            "A non-copyable value can be moved only once. Reinitialize the "
            "variable before using it again."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (Symbol* symbol = find_local_symbol(move_expression.name)) {
        symbol->moved_ = true;
    }

    return finish_expr(
        expression,
        variable->type,
        expected,
        mismatch_code
    );
}

ast::Type SemanticAnalyzer::check_borrow(
    ast::Expr& expression,
    ast::BorrowExpr& borrow_expression,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    const auto variable = lookup_variable(borrow_expression.name);

    if (!variable) {
        error(
            diagnostics::semantic_codes::undeclared_identifier,
            diagnostics::Phase::Semantic,
            "borrow of undeclared variable '" + borrow_expression.name + "'",
            borrow_expression.name_span,
            "Declare the variable before borrowing it."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->moved_) {
        error(
            diagnostics::ownership_codes::use_after_move,
            diagnostics::Phase::TypeChecking,
            "borrow of moved value '" + borrow_expression.name + "'",
            borrow_expression.name_span,
            "A moved value is no longer available. Reinitialize the variable "
            "before borrowing it."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->type.kind != TypeKind::Str) {
        error(
            diagnostics::ownership_codes::invalid_borrow,
            diagnostics::Phase::Memory,
            "only string values can be borrowed, found '" +
                std::string(types::type_name(variable->type.kind)) + "'",
            borrow_expression.name_span,
            "The current borrowing model supports immutable '&str' and "
            "mutable '&mut str' references to local strings."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const BorrowKind kind = borrow_expression.mutable_
        ? BorrowKind::Mutable
        : BorrowKind::Immutable;

    if (kind == BorrowKind::Mutable) {
        if (variable->global_) {
            error(
                diagnostics::ownership_codes::mutable_borrow_global,
                diagnostics::Phase::Memory,
                "cannot mutably borrow global '" +
                    borrow_expression.name + "'",
                borrow_expression.name_span,
                "Mutable global access has no single owner. Copy the global "
                "into a local before borrowing it mutably."
            );
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }

        if (!variable->mutable_) {
            error(
                diagnostics::ownership_codes::mutable_borrow_immutable,
                diagnostics::Phase::Memory,
                "cannot mutably borrow immutable variable '" +
                    borrow_expression.name + "'",
                borrow_expression.name_span,
                "Declare the owner with 'let mut' before taking '&mut'."
            );
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }
    }

    if (variable->mutable_borrow_ ||
        (kind == BorrowKind::Mutable && variable->immutable_borrows_ > 0)) {
        const std::string active = variable->mutable_borrow_
            ? "a mutable borrow"
            : "an immutable borrow";
        error(
            diagnostics::ownership_codes::borrow_conflict,
            diagnostics::Phase::Memory,
            "cannot borrow '" + borrow_expression.name +
                "' as " +
                (kind == BorrowKind::Mutable ? "mutable" : "immutable") +
                " while " + active + " is active",
            borrow_expression.name_span,
            kind == BorrowKind::Mutable
                ? "A mutable borrow must be exclusive. End other borrows "
                  "before taking '&mut'."
                : "A mutable borrow suppresses shared access. End the "
                  "mutable borrow before taking '&'."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (variable->global_ && variable->mutable_) {
        error(
            diagnostics::ownership_codes::invalid_borrow,
            diagnostics::Phase::Memory,
            "cannot borrow mutable global '" + borrow_expression.name +
                "' immutably",
            borrow_expression.name_span,
            "Mutable globals may be modified through another path. Copy the "
            "global into a local before borrowing it."
        );
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    if (Symbol* owner = find_local_symbol(borrow_expression.name)) {
        add_borrow(*owner, kind);
        temporary_borrows_.push_back(TemporaryBorrow{owner->id_, kind});
    }

    return finish_expr(
        expression,
        types::make_type(
            kind == BorrowKind::Mutable ? TypeKind::StrMutRef
                                        : TypeKind::StrRef
        ),
        expected,
        mismatch_code
    );
}

void SemanticAnalyzer::record_reference_binding(
    std::string_view name,
    const ast::Expr& initializer
) {
    Symbol* reference = find_local_symbol(name);

    if (reference == nullptr ||
        !types::is_reference(reference->type.kind)) {
        return;
    }

    const auto* borrow = std::get_if<ast::BorrowExpr>(&initializer.node);

    if (borrow == nullptr) {
        return;
    }

    Symbol* owner = find_local_symbol(borrow->name);

    if (owner == nullptr || owner->type.kind != TypeKind::Str) {
        return;
    }

    const BorrowKind kind = reference->type.kind == TypeKind::StrMutRef
        ? BorrowKind::Mutable
        : BorrowKind::Immutable;

    add_borrow(*owner, kind);
    reference->borrowed_owner_id_ = owner->id_;
    reference->borrowed_kind_ = kind;
}

void SemanticAnalyzer::add_borrow(Symbol& owner, BorrowKind kind) {
    if (kind == BorrowKind::Mutable) {
        owner.mutable_borrow_ = true;
    } else {
        ++owner.immutable_borrows_;
    }
}

void SemanticAnalyzer::release_borrow(
    std::size_t owner_id,
    BorrowKind kind
) {
    for (auto& scope : scopes_) {
        for (Symbol& symbol : scope) {
            if (symbol.id_ != owner_id) {
                continue;
            }

            if (kind == BorrowKind::Mutable) {
                symbol.mutable_borrow_ = false;
            } else if (symbol.immutable_borrows_ > 0) {
                --symbol.immutable_borrows_;
            }

            return;
        }
    }
}

void SemanticAnalyzer::release_temporary_borrows() {
    for (const TemporaryBorrow& borrow : temporary_borrows_) {
        release_borrow(borrow.owner_id, borrow.kind);
    }

    temporary_borrows_.clear();
}

void SemanticAnalyzer::require_transfer(
    ast::Expr& expression,
    std::string_view context
) {
    if (!types::is_move_only(expression.type.kind)) {
        return;
    }

    if (std::holds_alternative<ast::MoveExpr>(expression.node) ||
        std::holds_alternative<ast::StringLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::CallExpr>(expression.node) ||
        std::holds_alternative<ast::BorrowExpr>(expression.node)) {
        return;
    }

    error(
        diagnostics::ownership_codes::requires_move,
        diagnostics::Phase::TypeChecking,
        "non-copyable value used without 'move' in " +
            std::string(context),
        expression.span,
        "'" + std::string(types::type_name(expression.type.kind)) +
            "' values are move-only. Write 'move name' to transfer ownership "
            "explicitly."
    );
}

void SemanticAnalyzer::check_ownership_reads(const ast::Expr& expression) {
    if (const auto* identifier = std::get_if<ast::IdentifierExpr>(
            &expression.node)) {
        const auto variable = lookup_variable(identifier->name);

        if (variable && variable->moved_) {
            error(
                diagnostics::ownership_codes::use_after_move,
                diagnostics::Phase::TypeChecking,
                "use of moved value '" + identifier->name + "'",
                expression.span,
                "This read can execute after a previous loop iteration moved "
                "the value. Reinitialize or restructure the loop."
            );
        }

        return;
    }

    if (const auto* borrow_expression = std::get_if<ast::BorrowExpr>(
            &expression.node)) {
        const auto variable = lookup_variable(borrow_expression->name);

        if (variable && variable->moved_) {
            error(
                diagnostics::ownership_codes::use_after_move,
                diagnostics::Phase::TypeChecking,
                "borrow of moved value '" + borrow_expression->name + "'",
                expression.span,
                "This borrow can execute after a previous loop iteration "
                "moved the value. Reinitialize or restructure the loop."
            );
        }

        return;
    }

    if (const auto* move_expression = std::get_if<ast::MoveExpr>(
            &expression.node)) {
        const auto variable = lookup_variable(move_expression->name);

        if (variable && variable->moved_) {
            error(
                diagnostics::ownership_codes::use_after_move,
                diagnostics::Phase::TypeChecking,
                "use of moved value '" + move_expression->name + "'",
                expression.span,
                "This move can execute after a previous loop iteration moved "
                "the value. Reinitialize or restructure the loop."
            );
        }

        return;
    }

    if (const auto* tuple = std::get_if<ast::TupleLiteralExpr>(
            &expression.node)) {
        for (const auto& element : tuple->elements) {
            if (element) {
                check_ownership_reads(*element);
            }
        }

        return;
    }

    if (const auto* access = std::get_if<ast::TupleAccessExpr>(
            &expression.node)) {
        if (access->base) {
            check_ownership_reads(*access->base);
        }

        return;
    }

    if (const auto* array = std::get_if<ast::ArrayLiteralExpr>(
            &expression.node)) {
        for (const auto& element : array->elements) {
            if (element) {
                check_ownership_reads(*element);
            }
        }

        return;
    }

    if (const auto* access = std::get_if<ast::ArrayAccessExpr>(
            &expression.node)) {
        if (access->base) {
            check_ownership_reads(*access->base);
        }

        if (access->index) {
            check_ownership_reads(*access->index);
        }

        return;
    }

    if (const auto* literal = std::get_if<ast::StructLiteralExpr>(
            &expression.node)) {
        for (const auto& field : literal->fields) {
            if (field.value) {
                check_ownership_reads(*field.value);
            }
        }

        return;
    }

    if (const auto* variant = std::get_if<ast::EnumVariantExpr>(
            &expression.node)) {
        for (const auto& argument : variant->arguments) {
            if (argument) {
                check_ownership_reads(*argument);
            }
        }

        return;
    }

    if (const auto* access = std::get_if<ast::FieldAccessExpr>(
            &expression.node)) {
        if (access->base) {
            check_ownership_reads(*access->base);
        }

        return;
    }

    if (const auto* match_expression = std::get_if<ast::MatchExpr>(
            &expression.node)) {
        if (match_expression->scrutinee) {
            check_ownership_reads(*match_expression->scrutinee);
        }

        for (const auto& arm : match_expression->arms) {
            if (arm.body) {
                check_ownership_reads(*arm.body);
            }
        }

        return;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        if (unary->operand) {
            check_ownership_reads(*unary->operand);
        }

        return;
    }

    if (const auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        if (binary->left) {
            check_ownership_reads(*binary->left);
        }

        if (binary->right) {
            check_ownership_reads(*binary->right);
        }

        return;
    }

    if (const auto* call = std::get_if<ast::CallExpr>(&expression.node)) {
        for (const auto& argument : call->arguments) {
            if (argument) {
                check_ownership_reads(*argument);
            }
        }
    }
}


} // namespace saofara::sema
