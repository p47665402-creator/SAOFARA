#include "saofara/sema/semantic_analyzer.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::sema {

using types::TypeKind;

namespace {

[[nodiscard]] bool is_supported_struct_field_type(const ast::Type& type) {
    if (type.kind == TypeKind::Invalid ||
        type.kind == TypeKind::Str ||
        types::is_reference(type.kind)) {
        return false;
    }

    if (type.kind == TypeKind::Tuple) {
        return std::all_of(
            type.elements.begin(),
            type.elements.end(),
            [](const ast::Type& element) {
                return is_supported_struct_field_type(element);
            }
        );
    }

    if (type.kind == TypeKind::Array) {
        return type.elements.size() == 1 &&
               is_supported_struct_field_type(type.elements[0]);
    }

    if (type.kind == TypeKind::Struct) {
        return !type.struct_name.empty() && !type.elements.empty() &&
               type.field_names.size() == type.elements.size() &&
               std::all_of(
                   type.elements.begin(),
                   type.elements.end(),
                   [](const ast::Type& element) {
                       return is_supported_struct_field_type(element);
                   }
               );
    }

    if (type.kind == TypeKind::Enum) {
        return !type.enum_name.empty();
    }

    return types::is_copyable(type.kind);
}

} // namespace

void SemanticAnalyzer::collect_globals() {
    for (std::size_t index = 0; index < program_.globals.size(); ++index) {
        const ast::GlobalDecl& declaration = program_.globals[index];

        if (globals_.contains(declaration.name)) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate global variable '" + declaration.name + "'",
                declaration.name_span,
                "Two global variables cannot share a name in the same module."
            );
            continue;
        }

        globals_.emplace(declaration.name, index);
    }
}

void SemanticAnalyzer::collect_functions() {
    for (std::size_t index = 0; index < program_.functions.size(); ++index) {
        const ast::FunctionDecl& function = program_.functions[index];

        if (functions_.contains(function.name)) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate function '" + function.name + "'",
                function.name_span,
                "SAOFARA 0.1.0 does not support function overloading; "
                "function names must be unique in a module."
            );
            continue;
        }

        functions_.emplace(function.name, index);
    }
}

void SemanticAnalyzer::collect_structs() {
    for (std::size_t index = 0; index < program_.structs.size(); ++index) {
        const ast::StructDecl& declaration = program_.structs[index];

        if (structs_.contains(declaration.name)) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate struct '" + declaration.name + "'",
                declaration.name_span,
                "Struct names must be unique within a module."
            );
            continue;
        }

        structs_.emplace(declaration.name, index);
    }
}

void SemanticAnalyzer::collect_enums() {
    for (std::size_t index = 0; index < program_.enums.size(); ++index) {
        const ast::EnumDecl& declaration = program_.enums[index];

        if (enums_.contains(declaration.name) ||
            structs_.contains(declaration.name)) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate enum '" + declaration.name + "'",
                declaration.name_span,
                "Enum names must be unique within a module and cannot reuse "
                "a struct name."
            );
            continue;
        }

        enums_.emplace(declaration.name, index);
    }
}

void SemanticAnalyzer::resolve_all_structs() {
    for (const ast::StructDecl& declaration : program_.structs) {
        (void)resolve_struct_type(declaration.name, declaration.name_span);
    }
}

void SemanticAnalyzer::resolve_all_enums() {
    for (const ast::EnumDecl& declaration : program_.enums) {
        (void)resolve_enum_type(declaration.name, declaration.name_span);
    }
}

ast::Type SemanticAnalyzer::resolve_type(
    const ast::Type& type,
    support::SourceSpan span
) {
    if (semantic_depth_ >= limits_.max_semantic_depth) {
        enter_depth(span);
        return types::make_type(TypeKind::Invalid);
    }

    DepthGuard guard(*this);

    if (type.kind == TypeKind::Struct) {
        if (type.is_type_parameter) {
            return type;
        }

        if (type.struct_name.empty()) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "invalid anonymous struct type",
                span,
                "Struct types must name a declared struct."
            );
            return types::make_type(TypeKind::Invalid);
        }

        if (!structs_.contains(type.struct_name) &&
            enums_.contains(type.struct_name)) {
            return resolve_enum_type(type.struct_name, span);
        }

        return resolve_struct_type(type.struct_name, span);
    }

    if (type.kind == TypeKind::Enum) {
        if (type.enum_name.empty()) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "invalid anonymous enum type",
                span,
                "Enum types must name a declared enum."
            );
            return types::make_type(TypeKind::Invalid);
        }

        return resolve_enum_type(type.enum_name, span);
    }

    if (type.kind == TypeKind::Array) {
        if (type.elements.size() != 1) {
            return types::make_type(TypeKind::Invalid);
        }

        ast::Type resolved = type;
        resolved.elements[0] = resolve_type(type.elements[0], span);
        return resolved;
    }

    if (type.kind == TypeKind::Tuple) {
        ast::Type resolved = type;

        for (ast::Type& element : resolved.elements) {
            element = resolve_type(element, span);
        }

        return resolved;
    }

    return type;
}

ast::Type SemanticAnalyzer::resolve_struct_type(
    std::string_view name,
    support::SourceSpan span
) {
    const auto resolved = resolved_structs_.find(std::string(name));

    if (resolved != resolved_structs_.end()) {
        return resolved->second;
    }

    const auto declaration_index = structs_.find(std::string(name));

    if (declaration_index == structs_.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "unknown type '" + std::string(name) + "'",
            span,
            "Declare the type with 'struct Name { field: Type, ... }' or "
            "'enum Name { Variant, ... }' before using it in a type "
            "annotation."
        );
        return types::make_type(TypeKind::Invalid);
    }

    if (std::find(
            resolving_structs_.begin(),
            resolving_structs_.end(),
            name
        ) != resolving_structs_.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "recursive struct type '" + std::string(name) + "' is not supported",
            span,
            "Structs are value types and cannot contain themselves directly "
            "or through another struct. Allocation is not available in "
            "version 0.1.0."
        );
        return types::make_type(TypeKind::Invalid);
    }

    const ast::StructDecl& declaration =
        program_.structs[declaration_index->second];

    if (declaration.fields.empty()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "struct '" + declaration.name + "' has no fields",
            declaration.name_span,
            "Structs must declare at least one field in version 0.1.0."
        );
        return types::make_type(TypeKind::Invalid);
    }

    resolving_structs_.emplace_back(name);

    ast::Type result;
    result.kind = TypeKind::Struct;
    result.struct_name = declaration.name;
    result.span = declaration.name_span;

    for (const ast::StructFieldDecl& field : declaration.fields) {
        const bool duplicate = std::find(
            result.field_names.begin(),
            result.field_names.end(),
            field.name
        ) != result.field_names.end();

        if (duplicate) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate field '" + field.name + "' in struct '" +
                    declaration.name + "'",
                field.name_span,
                "Every field name in a struct must be unique."
            );
            continue;
        }

        ast::Type field_type = resolve_type(field.type, field.span);

        if (!is_supported_struct_field_type(field_type)) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "struct field type '" +
                    std::string(types::format_type(field_type)) +
                    "' is not supported",
                field.span,
                "Struct fields must be copyable non-reference primitive "
                "values or nested structs, tuples and arrays; 'str', '&str' "
                "and '&mut str' are not supported yet."
            );
            continue;
        }

        result.elements.push_back(std::move(field_type));
        result.field_names.push_back(field.name);
    }

    resolving_structs_.pop_back();
    resolved_structs_.emplace(result.struct_name, result);
    return result;
}

ast::Type SemanticAnalyzer::resolve_enum_type(
    std::string_view name,
    support::SourceSpan span
) {
    const std::string key(name);
    const auto resolved = resolved_enums_.find(key);

    if (resolved != resolved_enums_.end()) {
        return resolved->second.type;
    }

    const auto declaration_index = enums_.find(key);

    if (declaration_index == enums_.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "unknown enum type '" + key + "'",
            span,
            "Declare the enum with 'enum Name { Variant, ... }' before using "
            "it in a type annotation."
        );
        return types::make_type(TypeKind::Invalid);
    }

    if (std::find(
            resolving_enums_.begin(),
            resolving_enums_.end(),
            name
        ) != resolving_enums_.end()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "recursive enum type '" + key + "' is not supported",
            span,
            "Enums are value types and cannot contain themselves directly "
            "or through another type. Allocation is not available in "
            "version 0.1.0."
        );
        return types::make_type(TypeKind::Invalid);
    }

    const ast::EnumDecl& declaration =
        program_.enums[declaration_index->second];

    if (declaration.variants.empty()) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "enum '" + declaration.name + "' has no variants",
            declaration.name_span,
            "Enums must declare at least one variant in version 0.1.0."
        );
        return types::make_type(TypeKind::Invalid);
    }

    resolving_enums_.emplace_back(key);

    EnumInfo info;
    info.type.kind = TypeKind::Enum;
    info.type.enum_name = declaration.name;
    info.type.span = declaration.name_span;

    for (const ast::EnumVariantDecl& variant : declaration.variants) {
        const bool duplicate = std::find(
            info.variant_names.begin(),
            info.variant_names.end(),
            variant.name
        ) != info.variant_names.end();

        if (duplicate) {
            error(
                diagnostics::semantic_codes::duplicate_declaration,
                diagnostics::Phase::Semantic,
                "duplicate variant '" + variant.name + "' in enum '" +
                    declaration.name + "'",
                variant.name_span,
                "Every variant name in an enum must be unique."
            );
            continue;
        }

        std::vector<ast::Type> payloads;

        for (const ast::Type& payload : variant.payload_types) {
            ast::Type resolved_payload = resolve_type(payload, payload.span);

            if (resolved_payload.kind == TypeKind::Invalid) {
                continue;
            }

            if (!is_supported_struct_field_type(resolved_payload)) {
                error(
                    diagnostics::type_codes::invalid_operation,
                    diagnostics::Phase::TypeChecking,
                    "variant payload type '" +
                        std::string(types::format_type(resolved_payload)) +
                        "' is not supported",
                    payload.span,
                    "Variant payloads must be copyable non-reference "
                    "primitive values or nested structs, tuples, arrays and "
                    "enums; 'str', '&str' and '&mut str' are not supported "
                    "yet."
                );
                continue;
            }

            payloads.push_back(std::move(resolved_payload));
        }

        info.variant_names.push_back(variant.name);
        info.payloads.push_back(std::move(payloads));
    }

    resolving_enums_.pop_back();

    ast::Type result = info.type;
    resolved_enums_.emplace(key, std::move(info));
    return result;
}

void SemanticAnalyzer::resolve_declared_type(
    ast::Type& type,
    support::SourceSpan span,
    bool allow_aggregate
) {
    type = resolve_type(type, span);
    validate_declared_type(type, span, allow_aggregate);
}

void SemanticAnalyzer::validate_declared_type(
    const ast::Type& type,
    support::SourceSpan span,
    bool allow_aggregate
) {
    if (type.kind == TypeKind::Struct && type.is_type_parameter) {
        return;
    }

    if (!types::is_aggregate(type.kind)) {
        return;
    }

    if (!allow_aggregate) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "aggregate variables are not supported at global scope",
            span,
            "Struct, enum, tuple and array values are currently restricted "
            "to function parameters, returns and local variables."
        );
        return;
    }

    if (type.kind == TypeKind::Enum) {
        if (type.enum_name.empty()) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "invalid enum type '" + types::format_type(type) + "'",
                span,
                "Enum types must name a declared enum."
            );
        }

        return;
    }

    if (type.kind == TypeKind::Struct) {
        if (type.struct_name.empty() || type.elements.empty() ||
            type.field_names.size() != type.elements.size()) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "invalid struct type '" + types::format_type(type) + "'",
                span,
                "Struct types must name a declared struct with at least one "
                "resolved field."
            );
            return;
        }

        for (const ast::Type& field : type.elements) {
            if (!is_supported_struct_field_type(field)) {
                error(
                    diagnostics::type_codes::invalid_operation,
                    diagnostics::Phase::TypeChecking,
                    "struct field type '" +
                        std::string(types::format_type(field)) +
                        "' is not supported",
                    span,
                    "Struct fields must be copyable non-reference values or "
                    "nested aggregates."
                );
            }
        }

        return;
    }

    if (type.kind == TypeKind::Array) {
        if (type.elements.size() != 1 || type.array_length == 0) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "invalid array type '" + types::format_type(type) + "'",
                span,
                "Write array types as '[T; N]' with a positive length."
            );
            return;
        }

        const ast::Type& element = type.elements[0];

        if (types::is_aggregate(element.kind)) {
            validate_declared_type(element, span, true);
            return;
        }

        if (!types::is_copyable(element.kind) ||
            types::is_reference(element.kind)) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "array element type '" +
                    std::string(types::format_type(element)) +
                    "' is not supported",
                span,
                "Array elements must be copyable non-reference primitive "
                "values or nested aggregates; 'str', '&str' and '&mut str' "
                "are not supported yet."
            );
        }

        return;
    }

    if (type.elements.size() < 2) {
        error(
            diagnostics::type_codes::invalid_operation,
            diagnostics::Phase::TypeChecking,
            "a tuple type requires at least two elements",
            span,
            "Write tuple types as '(T1, T2, ...)'."
        );
        return;
    }

    for (const ast::Type& element : type.elements) {
        if (types::is_aggregate(element.kind)) {
            validate_declared_type(element, span, true);
            continue;
        }

        if (!types::is_copyable(element.kind) ||
            types::is_reference(element.kind)) {
            error(
                diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "tuple element type '" +
                    std::string(types::format_type(element)) +
                    "' is not supported",
                span,
                "Tuple and array elements must be copyable non-reference "
                "primitive values or nested aggregates; 'str', '&str' and "
                "'&mut str' are not supported yet."
            );
        }
    }
}


} // namespace saofara::sema
