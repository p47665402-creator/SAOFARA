#include "saofara/sema/semantic_analyzer.hpp"

#include <string>
#include <string_view>

namespace saofara::sema {

void SemanticAnalyzer::push_scope() {
    scopes_.emplace_back();
}

void SemanticAnalyzer::pop_scope() {
    if (scopes_.empty()) {
        return;
    }

    for (const Symbol& symbol : scopes_.back()) {
        if (symbol.borrowed_owner_id_ != 0) {
            release_borrow(symbol.borrowed_owner_id_, symbol.borrowed_kind_);
        }
    }

    scopes_.pop_back();
}

SemanticAnalyzer::ScopeSnapshot SemanticAnalyzer::snapshot_scopes() const {
    return scopes_;
}

void SemanticAnalyzer::restore_scopes(const ScopeSnapshot& snapshot) {
    scopes_ = snapshot;
}

void SemanticAnalyzer::merge_scopes(
    const ScopeSnapshot& then_state,
    const ScopeSnapshot& else_state
) {
    for (std::size_t scope = 0; scope < scopes_.size(); ++scope) {
        for (std::size_t index = 0; index < scopes_[scope].size(); ++index) {
            const bool moved_in_then =
                scope < then_state.size() &&
                index < then_state[scope].size() &&
                then_state[scope][index].moved_;
            const bool moved_in_else =
                scope < else_state.size() &&
                index < else_state[scope].size() &&
                else_state[scope][index].moved_;

            scopes_[scope][index].moved_ = moved_in_then || moved_in_else;
        }
    }
}

SemanticAnalyzer::Symbol* SemanticAnalyzer::find_local_symbol(
    std::string_view name
) {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        for (auto symbol = scope->rbegin(); symbol != scope->rend(); ++symbol) {
            if (symbol->name == name) {
                return &*symbol;
            }
        }
    }

    return nullptr;
}

void SemanticAnalyzer::mark_available(std::string_view name) {
    if (Symbol* symbol = find_local_symbol(name)) {
        symbol->moved_ = false;
    }
}

bool SemanticAnalyzer::declare_local(
    std::string_view name,
    const ast::Type& type,
    bool mutable_,
    support::SourceSpan span
) {
    if (scopes_.empty()) {
        push_scope();
    }

    for (const auto& symbol : scopes_.back()) {
        if (symbol.name == name) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate declaration of '" + std::string(name) +
                    "' in the same scope",
                span,
                "Shadowing an outer variable is allowed, but two variables "
                "cannot share a name in the same scope."
            );
            return false;
        }
    }

    scopes_.back().push_back(Symbol{
        std::string(name),
        type,
        span,
        next_symbol_id_++,
        mutable_,
        false,
        0,
        false,
        0,
        BorrowKind::Immutable
    });

    return true;
}

std::optional<SemanticAnalyzer::VariableInfo>
SemanticAnalyzer::lookup_variable(std::string_view name) const {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        for (const auto& symbol : *scope) {
            if (symbol.name == name) {
                return VariableInfo{symbol.type, symbol.mutable_, symbol.span,
                                     symbol.moved_, false,
                                     symbol.immutable_borrows_,
                                     symbol.mutable_borrow_};
            }
        }
    }

    const auto iterator = globals_.find(std::string(name));

    if (iterator == globals_.end()) {
        return std::nullopt;
    }

    if (checking_global_ && iterator->second >= visible_globals_) {
        return std::nullopt;
    }

    const ast::GlobalDecl& declaration = program_.globals[iterator->second];

    return VariableInfo{declaration.type, declaration.mutable_,
                        declaration.name_span, false, true, 0, false};
}


} // namespace saofara::sema
