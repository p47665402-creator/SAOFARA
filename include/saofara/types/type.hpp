#ifndef SAOFARA_TYPES_TYPE_HPP
#define SAOFARA_TYPES_TYPE_HPP

#include "saofara/support/source.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::types {

enum class TypeKind : std::uint8_t {
    Invalid,
    Unit,
    Bool,
    I8,
    I16,
    I32,
    I64,
    U8,
    U16,
    U32,
    U64,
    F32,
    F64,
    Str,
    StrRef,
    StrMutRef,
    Tuple,
    Array,
    Struct,
    Enum
};

struct Type {
    TypeKind kind = TypeKind::Invalid;
    support::SourceSpan span{};
    std::vector<Type> elements;
    std::vector<std::string> field_names;
    std::string struct_name;
    bool is_type_parameter = false;
    std::string enum_name;
    std::size_t array_length = 0;

    constexpr Type() noexcept = default;

    constexpr Type(TypeKind type_kind, support::SourceSpan source_span = {})
        noexcept
        : kind(type_kind),
          span(source_span) {
    }

    Type(
        TypeKind type_kind,
        support::SourceSpan source_span,
        std::vector<Type> element_types
    )
        : kind(type_kind),
          span(source_span),
          elements(std::move(element_types)) {
    }
};

[[nodiscard]] inline bool operator==(const Type& left, const Type& right) noexcept {
    return left.kind == right.kind &&
           left.array_length == right.array_length &&
           left.struct_name == right.struct_name &&
           left.is_type_parameter == right.is_type_parameter &&
           left.enum_name == right.enum_name &&
           left.elements == right.elements &&
           left.field_names == right.field_names;
}

[[nodiscard]] inline bool operator!=(const Type& left, const Type& right) noexcept {
    return !(left == right);
}

[[nodiscard]] constexpr Type make_type(TypeKind kind) noexcept {
    return Type{kind};
}

[[nodiscard]] constexpr std::string_view type_name(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::Invalid: return "invalid";
        case TypeKind::Unit: return "unit";
        case TypeKind::Bool: return "bool";
        case TypeKind::I8: return "i8";
        case TypeKind::I16: return "i16";
        case TypeKind::I32: return "i32";
        case TypeKind::I64: return "i64";
        case TypeKind::U8: return "u8";
        case TypeKind::U16: return "u16";
        case TypeKind::U32: return "u32";
        case TypeKind::U64: return "u64";
        case TypeKind::F32: return "f32";
        case TypeKind::F64: return "f64";
        case TypeKind::Str: return "str";
        case TypeKind::StrRef: return "&str";
        case TypeKind::StrMutRef: return "&mut str";
        case TypeKind::Tuple: return "tuple";
        case TypeKind::Array: return "array";
        case TypeKind::Struct: return "struct";
        case TypeKind::Enum: return "enum";
    }

    return "invalid";
}

[[nodiscard]] inline std::string format_type(const Type& type) {
    if (type.kind == TypeKind::Enum) {
        return type.enum_name.empty()
            ? std::string("<enum>")
            : type.enum_name;
    }

    if (type.kind == TypeKind::Struct) {
        return type.struct_name.empty()
            ? std::string("<struct>")
            : type.struct_name;
    }

    if (type.kind == TypeKind::Array) {
        if (type.elements.empty()) {
            return "[]";
        }

        return "[" + format_type(type.elements[0]) + "; " +
               std::to_string(type.array_length) + "]";
    }

    if (type.kind != TypeKind::Tuple) {
        return std::string(type_name(type.kind));
    }

    std::string result = "(";

    for (std::size_t index = 0; index < type.elements.size(); ++index) {
        if (index != 0) {
            result += ", ";
        }

        result += format_type(type.elements[index]);
    }

    result += ')';
    return result;
}

[[nodiscard]] constexpr bool is_integer(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::I8:
        case TypeKind::I16:
        case TypeKind::I32:
        case TypeKind::I64:
        case TypeKind::U8:
        case TypeKind::U16:
        case TypeKind::U32:
        case TypeKind::U64:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] constexpr bool is_signed_integer(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::I8:
        case TypeKind::I16:
        case TypeKind::I32:
        case TypeKind::I64:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] constexpr bool is_unsigned_integer(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::U8:
        case TypeKind::U16:
        case TypeKind::U32:
        case TypeKind::U64:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] constexpr bool is_float(TypeKind kind) noexcept {
    return kind == TypeKind::F32 || kind == TypeKind::F64;
}

[[nodiscard]] constexpr bool is_numeric(TypeKind kind) noexcept {
    return is_integer(kind) || is_float(kind);
}

[[nodiscard]] constexpr bool is_reference(TypeKind kind) noexcept {
    return kind == TypeKind::StrRef || kind == TypeKind::StrMutRef;
}

[[nodiscard]] constexpr bool is_aggregate(TypeKind kind) noexcept {
    return kind == TypeKind::Tuple || kind == TypeKind::Array ||
           kind == TypeKind::Struct || kind == TypeKind::Enum;
}

[[nodiscard]] constexpr bool is_primitive(TypeKind kind) noexcept {
    return kind == TypeKind::Bool || is_numeric(kind) ||
           kind == TypeKind::Str || is_reference(kind);
}

[[nodiscard]] constexpr bool is_move_only(TypeKind kind) noexcept {
    return kind == TypeKind::Str || kind == TypeKind::StrMutRef;
}

[[nodiscard]] constexpr bool is_copyable(TypeKind kind) noexcept {
    return is_primitive(kind) && !is_move_only(kind);
}

[[nodiscard]] constexpr std::optional<TypeKind>
primitive_type_from_name(std::string_view name) noexcept {
    if (name == "bool") return TypeKind::Bool;
    if (name == "i8") return TypeKind::I8;
    if (name == "i16") return TypeKind::I16;
    if (name == "i32") return TypeKind::I32;
    if (name == "i64") return TypeKind::I64;
    if (name == "u8") return TypeKind::U8;
    if (name == "u16") return TypeKind::U16;
    if (name == "u32") return TypeKind::U32;
    if (name == "u64") return TypeKind::U64;
    if (name == "f32") return TypeKind::F32;
    if (name == "f64") return TypeKind::F64;
    if (name == "str") return TypeKind::Str;

    return std::nullopt;
}

struct IntegerBounds {
    bool is_signed = true;
    std::int64_t min_signed = 0;
    std::int64_t max_signed = 0;
    std::uint64_t max_unsigned = 0;
};

[[nodiscard]] constexpr IntegerBounds integer_bounds(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::I8:
            return {true, std::numeric_limits<std::int8_t>::min(),
                    std::numeric_limits<std::int8_t>::max(), 0};
        case TypeKind::I16:
            return {true, std::numeric_limits<std::int16_t>::min(),
                    std::numeric_limits<std::int16_t>::max(), 0};
        case TypeKind::I32:
            return {true, std::numeric_limits<std::int32_t>::min(),
                    std::numeric_limits<std::int32_t>::max(), 0};
        case TypeKind::I64:
            return {true, std::numeric_limits<std::int64_t>::min(),
                    std::numeric_limits<std::int64_t>::max(), 0};
        case TypeKind::U8:
            return {false, 0, 0, std::numeric_limits<std::uint8_t>::max()};
        case TypeKind::U16:
            return {false, 0, 0, std::numeric_limits<std::uint16_t>::max()};
        case TypeKind::U32:
            return {false, 0, 0, std::numeric_limits<std::uint32_t>::max()};
        case TypeKind::U64:
            return {false, 0, 0, std::numeric_limits<std::uint64_t>::max()};
        default:
            return {};
    }
}

} // namespace saofara::types

#endif // SAOFARA_TYPES_TYPE_HPP
