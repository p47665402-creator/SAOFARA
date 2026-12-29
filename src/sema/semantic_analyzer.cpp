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
    if (call.callee == "input") {
        if (call.arguments.size() != 1) {
            error(diagnostics::type_codes::invalid_call,
                diagnostics::Phase::TypeChecking,
                "function 'input' expects 1 argument, found " +
                    std::to_string(call.arguments.size()),
                expression.span,
                "input(prompt) reads one signed 32-bit integer.");
            for (auto& argument : call.arguments) check_expr(*argument);
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }
        const ast::Type prompt_expected = types::make_type(TypeKind::Str);
        check_expr(*call.arguments[0], &prompt_expected,
                   diagnostics::type_codes::invalid_argument);
        return finish_expr(expression, types::make_type(TypeKind::I32),
                           expected, mismatch_code);
    }

    if (call.callee == "print") {
        if (call.arguments.size() != 1) {
            error(diagnostics::type_codes::invalid_call,
                diagnostics::Phase::TypeChecking,
                "function 'print' expects 1 argument, found " +
                    std::to_string(call.arguments.size()),
                expression.span,
                "print accepts one string or i32 value.");
            for (auto& argument : call.arguments) check_expr(*argument);
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }
        const ast::Type argument_type = check_expr(*call.arguments[0]);
        if (argument_type.kind != TypeKind::Str &&
            argument_type.kind != TypeKind::I32) {
            error(diagnostics::type_codes::invalid_operation,
                diagnostics::Phase::TypeChecking,
                "print accepts only 'str' or 'i32', found '" +
                    types::format_type(argument_type) + "'",
                call.arguments[0]->span,
                "Convert the value to a supported printable type.");
            expression.type = types::make_type(TypeKind::Invalid);
            return expression.type;
        }
        return finish_expr(expression, types::make_type(TypeKind::Unit),
                           expected, mismatch_code);
    }

    const auto iterator = functions_.find(call.callee);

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
