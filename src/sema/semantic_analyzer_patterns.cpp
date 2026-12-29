#include "saofara/sema/semantic_analyzer.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace saofara::sema {

using types::TypeKind;

ast::Type SemanticAnalyzer::check_match(
    ast::Expr& expression,
    ast::MatchExpr& match_expression,
    const ast::Type* expected,
    std::string_view mismatch_code
) {
    if (!match_expression.scrutinee) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    const ast::Type scrutinee_type = check_expr(*match_expression.scrutinee);
    release_temporary_borrows();

    const auto info = scrutinee_type.kind == TypeKind::Enum
        ? resolved_enums_.find(scrutinee_type.enum_name)
        : resolved_enums_.end();

    const bool scrutinee_ok =
        scrutinee_type.kind == TypeKind::Enum &&
        !scrutinee_type.enum_name.empty() &&
        info != resolved_enums_.end();

    if (!scrutinee_ok && scrutinee_type.kind != TypeKind::Invalid) {
        error(
            diagnostics::type_codes::invalid_pattern,
            diagnostics::Phase::TypeChecking,
            "match requires an enum value, found '" +
                std::string(types::format_type(scrutinee_type)) + "'",
            match_expression.scrutinee->span,
            "Match expressions inspect enum values; bind other values with "
            "'let'."
        );
    }

    std::vector<const ast::Pattern*> seen_patterns;
    bool catch_all_seen = false;

    const ScopeSnapshot before = snapshot_scopes();
    ScopeSnapshot merged = before;
    std::optional<ast::Type> result_type;

    for (ast::MatchArm& arm : match_expression.arms) {
        if (!arm.pattern) {
            continue;
        }

        restore_scopes(before);
        push_scope();

        bool catch_all = false;
        const std::optional<std::size_t> variant_index = check_pattern(
            *arm.pattern,
            scrutinee_type,
            catch_all
        );

        if (catch_all_seen) {
            error(
                diagnostics::type_codes::unreachable_arm,
                diagnostics::Phase::TypeChecking,
                "unreachable match arm: an earlier arm already matches every "
                "value",
                arm.pattern->span,
                "Remove this arm or move it before the catch-all arm."
            );
        } else if (catch_all) {
            catch_all_seen = true;
        } else if (scrutinee_ok && variant_index &&
                   pattern_column_covers_variant(
                       seen_patterns,
                       scrutinee_type.enum_name,
                       *variant_index
                   )) {
            error(
                diagnostics::type_codes::unreachable_arm,
                diagnostics::Phase::TypeChecking,
                "unreachable match arm: variant '" + arm.pattern->name +
                    "::" + arm.pattern->variant +
                    "' is already covered by earlier arms",
                arm.pattern->span,
                "Every enum variant needs at most one exhaustive arm; remove "
                "the duplicate or refine the payload patterns."
            );
        }

        seen_patterns.push_back(arm.pattern.get());

        if (arm.body) {
            const ast::Type* arm_expected =
                result_type ? &*result_type : expected;
            const std::string_view arm_code = result_type
                ? diagnostics::type_codes::mismatch
                : mismatch_code;
            const ast::Type arm_type = check_expr(
                *arm.body,
                arm_expected,
                arm_code
            );
            release_temporary_borrows();

            if (!result_type && arm_type.kind != TypeKind::Invalid) {
                result_type = arm_type;
            }
        }

        pop_scope();
        const ScopeSnapshot arm_state = snapshot_scopes();
        restore_scopes(merged);
        merge_scopes(merged, arm_state);
        merged = snapshot_scopes();
    }

    restore_scopes(merged);

    if (scrutinee_ok &&
        !patterns_cover_enum(seen_patterns, scrutinee_type.enum_name)) {
        std::string missing;

        for (std::size_t index = 0;
             index < info->second.variant_names.size();
             ++index) {
            if (pattern_column_covers_variant(
                    seen_patterns,
                    scrutinee_type.enum_name,
                    index
                )) {
                continue;
            }

            if (!missing.empty()) {
                missing += ", ";
            }

            missing += "'" + scrutinee_type.enum_name + "::" +
                       info->second.variant_names[index] + "'";
        }

        error(
            diagnostics::type_codes::non_exhaustive_match,
            diagnostics::Phase::TypeChecking,
            "non-exhaustive match on enum '" + scrutinee_type.enum_name +
                "': missing " + (missing.empty() ? "arms" : missing),
            match_expression.match_span,
            "Cover every variant with an arm or add a '_' wildcard arm."
        );
    }

    if (!result_type) {
        expression.type = types::make_type(TypeKind::Invalid);
        return expression.type;
    }

    return finish_expr(expression, *result_type, expected, mismatch_code);
}

std::optional<std::size_t> SemanticAnalyzer::check_pattern(
    ast::Pattern& pattern,
    const ast::Type& scrutinee_type,
    bool& catch_all
) {
    if (pattern.kind == ast::Pattern::Kind::Wildcard) {
        catch_all = true;
        pattern.type = scrutinee_type;
        return std::nullopt;
    }

    if (pattern.kind == ast::Pattern::Kind::Binding) {
        catch_all = true;
        pattern.type = scrutinee_type;
        (void)declare_local(
            pattern.name,
            scrutinee_type,
            false,
            pattern.name_span
        );
        return std::nullopt;
    }

    const ast::Type enum_type = resolve_enum_type(
        pattern.name,
        pattern.name_span
    );
    const auto info = resolved_enums_.find(pattern.name);

    if (enum_type.kind != TypeKind::Enum || info == resolved_enums_.end()) {
        for (const auto& subpattern : pattern.subpatterns) {
            if (!subpattern) {
                continue;
            }

            bool ignored = false;
            (void)check_pattern(
                *subpattern,
                types::make_type(TypeKind::Invalid),
                ignored
            );
        }

        pattern.type = types::make_type(TypeKind::Invalid);
        return std::nullopt;
    }

    if (scrutinee_type.kind == TypeKind::Enum &&
        !scrutinee_type.enum_name.empty() &&
        enum_type.enum_name != scrutinee_type.enum_name) {
        error(
            diagnostics::type_codes::invalid_pattern,
            diagnostics::Phase::TypeChecking,
            "pattern matches enum '" + enum_type.enum_name +
                "' but the matched value has type '" +
                std::string(types::format_type(scrutinee_type)) + "'",
            pattern.name_span,
            "Match arms must pattern-match the enum type of the matched value."
        );
    }

    const auto position = std::find(
        info->second.variant_names.begin(),
        info->second.variant_names.end(),
        pattern.variant
    );

    if (position == info->second.variant_names.end()) {
        error(
            diagnostics::type_codes::invalid_pattern,
            diagnostics::Phase::TypeChecking,
            "enum '" + pattern.name + "' has no variant '" + pattern.variant +
                "'",
            pattern.variant_span,
            "Variant names are case-sensitive and must be declared by the "
            "enum type."
        );

        for (const auto& subpattern : pattern.subpatterns) {
            if (!subpattern) {
                continue;
            }

            bool ignored = false;
            (void)check_pattern(
                *subpattern,
                types::make_type(TypeKind::Invalid),
                ignored
            );
        }

        pattern.type = types::make_type(TypeKind::Invalid);
        return std::nullopt;
    }

    const std::size_t index = static_cast<std::size_t>(
        std::distance(info->second.variant_names.begin(), position)
    );
    const std::vector<ast::Type>& payloads = info->second.payloads[index];

    if (pattern.subpatterns.size() != payloads.size()) {
        error(
            diagnostics::type_codes::invalid_call,
            diagnostics::Phase::TypeChecking,
            "variant '" + pattern.name + "::" + pattern.variant + "' expects " +
                std::to_string(payloads.size()) + " pattern(s), found " +
                std::to_string(pattern.subpatterns.size()),
            pattern.span,
            "A variant pattern must bind one pattern per declared payload type."
        );
    }

    for (std::size_t subpattern_index = 0;
         subpattern_index < pattern.subpatterns.size();
         ++subpattern_index) {
        if (!pattern.subpatterns[subpattern_index]) {
            continue;
        }

        const ast::Type payload_type = subpattern_index < payloads.size()
            ? payloads[subpattern_index]
            : types::make_type(TypeKind::Invalid);
        bool ignored = false;
        (void)check_pattern(
            *pattern.subpatterns[subpattern_index],
            payload_type,
            ignored
        );
    }

    pattern.type = enum_type;
    return index;
}

bool SemanticAnalyzer::patterns_cover_enum(
    const std::vector<const ast::Pattern*>& patterns,
    const std::string& enum_name
) const {
    if (patterns.empty()) {
        return false;
    }

    for (const ast::Pattern* pattern : patterns) {
        if (pattern == nullptr) {
            continue;
        }

        if (pattern->kind != ast::Pattern::Kind::Variant) {
            return true;
        }
    }

    const auto info = resolved_enums_.find(enum_name);

    if (info == resolved_enums_.end()) {
        return true;
    }

    for (std::size_t index = 0;
         index < info->second.variant_names.size();
         ++index) {
        if (!pattern_column_covers_variant(patterns, enum_name, index)) {
            return false;
        }
    }

    return true;
}

bool SemanticAnalyzer::pattern_column_covers_variant(
    const std::vector<const ast::Pattern*>& patterns,
    const std::string& enum_name,
    std::size_t variant_index
) const {
    const auto info = resolved_enums_.find(enum_name);

    if (info == resolved_enums_.end() ||
        variant_index >= info->second.variant_names.size()) {
        return true;
    }

    const std::string& variant_name =
        info->second.variant_names[variant_index];
    const std::vector<ast::Type>& payloads =
        info->second.payloads[variant_index];

    std::vector<const ast::Pattern*> matching;

    for (const ast::Pattern* pattern : patterns) {
        if (pattern == nullptr ||
            pattern->kind != ast::Pattern::Kind::Variant) {
            continue;
        }

        if (pattern->name != enum_name || pattern->variant != variant_name) {
            continue;
        }

        if (pattern->subpatterns.size() != payloads.size()) {
            continue;
        }

        matching.push_back(pattern);
    }

    if (matching.empty()) {
        return false;
    }

    if (payloads.empty()) {
        return true;
    }

    for (std::size_t column = 0; column < payloads.size(); ++column) {
        std::vector<const ast::Pattern*> column_patterns;
        column_patterns.reserve(matching.size());

        for (const ast::Pattern* pattern : matching) {
            column_patterns.push_back(pattern->subpatterns[column].get());
        }

        if (payloads[column].kind == TypeKind::Enum &&
            !payloads[column].enum_name.empty()) {
            if (!patterns_cover_enum(
                    column_patterns,
                    payloads[column].enum_name
                )) {
                return false;
            }

            continue;
        }

        bool irrefutable = false;

        for (const ast::Pattern* subpattern : column_patterns) {
            if (subpattern == nullptr) {
                continue;
            }

            if (subpattern->kind != ast::Pattern::Kind::Variant) {
                irrefutable = true;
                break;
            }
        }

        if (!irrefutable) {
            return false;
        }
    }

    return true;
}


} // namespace saofara::sema
