#ifndef SAOFARA_TYPES_NUMERIC_HPP
#define SAOFARA_TYPES_NUMERIC_HPP

#include "saofara/types/type.hpp"

#include <cstdint>
#include <limits>

namespace saofara::types {

struct IntegerValue {
    bool is_unsigned = false;
    std::int64_t signed_value = 0;
    std::uint64_t unsigned_value = 0;
};

enum class ArithmeticError {
    None,
    Overflow,
    Underflow,
    DivisionByZero,
    RemainderByZero
};

struct ArithmeticResult {
    bool ok = false;
    IntegerValue value{};
    ArithmeticError error = ArithmeticError::None;
};


enum class ConversionError {
    None,
    InvalidType,
    Overflow,
    Underflow
};

struct IntegerConversionResult {
    bool ok = false;
    IntegerValue value{};
    ConversionError error = ConversionError::None;
};

[[nodiscard]] inline bool as_signed(IntegerValue value, std::int64_t& result) noexcept {
    if (!value.is_unsigned) {
        result = value.signed_value;
        return true;
    }

    if (value.unsigned_value > static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max())) {
        return false;
    }

    result = static_cast<std::int64_t>(value.unsigned_value);
    return true;
}

[[nodiscard]] inline bool as_unsigned(IntegerValue value, std::uint64_t& result) noexcept {
    if (value.is_unsigned) {
        result = value.unsigned_value;
        return true;
    }

    if (value.signed_value < 0) {
        return false;
    }

    result = static_cast<std::uint64_t>(value.signed_value);
    return true;
}

[[nodiscard]] inline bool integer_fits(TypeKind kind, IntegerValue value) noexcept {
    if (!is_integer(kind)) {
        return false;
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        if (value.is_unsigned) {
            return value.unsigned_value <=
                   static_cast<std::uint64_t>(bounds.max_signed);
        }

        return value.signed_value >= bounds.min_signed &&
               value.signed_value <= bounds.max_signed;
    }

    if (value.is_unsigned) {
        return value.unsigned_value <= bounds.max_unsigned;
    }

    return value.signed_value >= 0 &&
           static_cast<std::uint64_t>(value.signed_value) <= bounds.max_unsigned;
}

[[nodiscard]] inline IntegerConversionResult checked_convert_integer(
    TypeKind source,
    TypeKind target,
    IntegerValue value
) noexcept {
    if (!is_integer(source) || !is_integer(target) ||
        (is_signed_integer(source) == value.is_unsigned) ||
        !integer_fits(source, value)) {
        return {false, {}, ConversionError::InvalidType};
    }

    if (!integer_fits(target, value)) {
        const bool negative = !value.is_unsigned && value.signed_value < 0;
        const IntegerBounds target_bounds = integer_bounds(target);
        const bool below_minimum = target_bounds.is_signed && negative &&
            value.signed_value < target_bounds.min_signed;
        return {
            false,
            {},
            below_minimum || (!target_bounds.is_signed && negative)
                ? ConversionError::Underflow
                : ConversionError::Overflow
        };
    }

    // Store the converted value using the target type's representation.
    // The range check above guarantees these conversions are representable.
    if (is_signed_integer(target)) {
        std::int64_t converted = 0;
        if (!as_signed(value, converted)) {
            return {false, {}, ConversionError::InvalidType};
        }
        return {true, IntegerValue{false, converted, 0}, ConversionError::None};
    }

    std::uint64_t converted = 0;
    if (!as_unsigned(value, converted)) {
        return {false, {}, ConversionError::InvalidType};
    }
    return {true, IntegerValue{true, 0, converted}, ConversionError::None};
}

[[nodiscard]] inline ArithmeticResult success(IntegerValue value) noexcept {
    return {true, value, ArithmeticError::None};
}

[[nodiscard]] inline ArithmeticResult failure(ArithmeticError error) noexcept {
    return {false, {}, error};
}

namespace numeric_detail {

[[nodiscard]] inline bool signed_add_overflows(
    std::int64_t left,
    std::int64_t right
) noexcept {
    if (right > 0 &&
        left > std::numeric_limits<std::int64_t>::max() - right) {
        return true;
    }

    if (right < 0 &&
        left < std::numeric_limits<std::int64_t>::min() - right) {
        return true;
    }

    return false;
}

[[nodiscard]] inline bool signed_subtract_overflows(
    std::int64_t left,
    std::int64_t right
) noexcept {
    if (right > 0 &&
        left < std::numeric_limits<std::int64_t>::min() + right) {
        return true;
    }

    if (right < 0 &&
        left > std::numeric_limits<std::int64_t>::max() + right) {
        return true;
    }

    return false;
}

[[nodiscard]] inline bool signed_multiply_overflows(
    std::int64_t left,
    std::int64_t right
) noexcept {
    if (left == 0 || right == 0) {
        return false;
    }

    if ((left == -1 &&
         right == std::numeric_limits<std::int64_t>::min()) ||
        (right == -1 &&
         left == std::numeric_limits<std::int64_t>::min())) {
        return true;
    }

    if (left > 0) {
        if (right > 0 &&
            left > std::numeric_limits<std::int64_t>::max() / right) {
            return true;
        }

        if (right < 0 &&
            right < std::numeric_limits<std::int64_t>::min() / left) {
            return true;
        }

        return false;
    }

    if (right > 0 &&
        left < std::numeric_limits<std::int64_t>::min() / right) {
        return true;
    }

    if (right < 0 &&
        left < std::numeric_limits<std::int64_t>::max() / right) {
        return true;
    }

    return false;
}

} // namespace numeric_detail

[[nodiscard]] inline ArithmeticResult checked_negate(
    TypeKind kind,
    IntegerValue operand
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (!bounds.is_signed) {
        return failure(ArithmeticError::Overflow);
    }

    std::int64_t value = 0;

    if (!as_signed(operand, value)) {
        return failure(ArithmeticError::Overflow);
    }

    if (value == bounds.min_signed) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerValue result{false, -value, 0};
    return integer_fits(kind, result) ? success(result)
                                      : failure(ArithmeticError::Overflow);
}

[[nodiscard]] inline ArithmeticResult checked_add(
    TypeKind kind,
    IntegerValue left,
    IntegerValue right
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        std::int64_t a = 0;
        std::int64_t b = 0;

        if (!as_signed(left, a) || !as_signed(right, b)) {
            return failure(ArithmeticError::Overflow);
        }

        std::int64_t result = 0;

        if (numeric_detail::signed_add_overflows(a, b)) {
            return failure((a > 0 && b > 0) ? ArithmeticError::Overflow
                                           : ArithmeticError::Underflow);
        }

        result = a + b;

        const IntegerValue value{false, result, 0};

        if (!integer_fits(kind, value)) {
            return failure(result < bounds.min_signed
                               ? ArithmeticError::Underflow
                               : ArithmeticError::Overflow);
        }

        return success(value);
    }

    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (!as_unsigned(left, a) || !as_unsigned(right, b)) {
        return failure(ArithmeticError::Underflow);
    }

    std::uint64_t result = 0;

    if (b > std::numeric_limits<std::uint64_t>::max() - a) {
        return failure(ArithmeticError::Overflow);
    }

    result = a + b;

    if (result > bounds.max_unsigned) {
        return failure(ArithmeticError::Overflow);
    }

    return success(IntegerValue{true, 0, result});
}

[[nodiscard]] inline ArithmeticResult checked_subtract(
    TypeKind kind,
    IntegerValue left,
    IntegerValue right
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        std::int64_t a = 0;
        std::int64_t b = 0;

        if (!as_signed(left, a) || !as_signed(right, b)) {
            return failure(ArithmeticError::Overflow);
        }

        std::int64_t result = 0;

        if (numeric_detail::signed_subtract_overflows(a, b)) {
            return failure(b > 0 ? ArithmeticError::Underflow
                                 : ArithmeticError::Overflow);
        }

        result = a - b;

        const IntegerValue value{false, result, 0};

        if (!integer_fits(kind, value)) {
            return failure(result < bounds.min_signed
                               ? ArithmeticError::Underflow
                               : ArithmeticError::Overflow);
        }

        return success(value);
    }

    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (!as_unsigned(left, a) || !as_unsigned(right, b)) {
        return failure(ArithmeticError::Underflow);
    }

    std::uint64_t result = 0;

    if (a < b) {
        return failure(ArithmeticError::Underflow);
    }

    result = a - b;

    if (result > bounds.max_unsigned) {
        return failure(ArithmeticError::Overflow);
    }

    return success(IntegerValue{true, 0, result});
}

[[nodiscard]] inline ArithmeticResult checked_multiply(
    TypeKind kind,
    IntegerValue left,
    IntegerValue right
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        std::int64_t a = 0;
        std::int64_t b = 0;

        if (!as_signed(left, a) || !as_signed(right, b)) {
            return failure(ArithmeticError::Overflow);
        }

        std::int64_t result = 0;

        if (numeric_detail::signed_multiply_overflows(a, b)) {
            const bool same_sign = (a > 0) == (b > 0);
            return failure(same_sign ? ArithmeticError::Overflow
                                     : ArithmeticError::Underflow);
        }

        result = a * b;

        const IntegerValue value{false, result, 0};

        if (!integer_fits(kind, value)) {
            return failure(result < bounds.min_signed
                               ? ArithmeticError::Underflow
                               : ArithmeticError::Overflow);
        }

        return success(value);
    }

    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (!as_unsigned(left, a) || !as_unsigned(right, b)) {
        return failure(ArithmeticError::Underflow);
    }

    std::uint64_t result = 0;

    if (a != 0 &&
        b > std::numeric_limits<std::uint64_t>::max() / a) {
        return failure(ArithmeticError::Overflow);
    }

    result = a * b;

    if (result > bounds.max_unsigned) {
        return failure(ArithmeticError::Overflow);
    }

    return success(IntegerValue{true, 0, result});
}

[[nodiscard]] inline ArithmeticResult checked_divide(
    TypeKind kind,
    IntegerValue left,
    IntegerValue right
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        std::int64_t a = 0;
        std::int64_t b = 0;

        if (!as_signed(left, a) || !as_signed(right, b)) {
            return failure(ArithmeticError::Overflow);
        }

        if (b == 0) {
            return failure(ArithmeticError::DivisionByZero);
        }

        if (a == bounds.min_signed && b == -1) {
            return failure(ArithmeticError::Overflow);
        }

        const IntegerValue value{false, a / b, 0};
        return integer_fits(kind, value)
                   ? success(value)
                   : failure(ArithmeticError::Overflow);
    }

    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (!as_unsigned(left, a) || !as_unsigned(right, b)) {
        return failure(ArithmeticError::Underflow);
    }

    if (b == 0) {
        return failure(ArithmeticError::DivisionByZero);
    }

    return success(IntegerValue{true, 0, a / b});
}

[[nodiscard]] inline ArithmeticResult checked_remainder(
    TypeKind kind,
    IntegerValue left,
    IntegerValue right
) noexcept {
    if (!is_integer(kind)) {
        return failure(ArithmeticError::Overflow);
    }

    const IntegerBounds bounds = integer_bounds(kind);

    if (bounds.is_signed) {
        std::int64_t a = 0;
        std::int64_t b = 0;

        if (!as_signed(left, a) || !as_signed(right, b)) {
            return failure(ArithmeticError::Overflow);
        }

        if (b == 0) {
            return failure(ArithmeticError::RemainderByZero);
        }

        if (a == bounds.min_signed && b == -1) {
            return success(IntegerValue{false, 0, 0});
        }

        return success(IntegerValue{false, a % b, 0});
    }

    std::uint64_t a = 0;
    std::uint64_t b = 0;

    if (!as_unsigned(left, a) || !as_unsigned(right, b)) {
        return failure(ArithmeticError::Underflow);
    }

    if (b == 0) {
        return failure(ArithmeticError::RemainderByZero);
    }

    return success(IntegerValue{true, 0, a % b});
}

} // namespace saofara::types

#endif // SAOFARA_TYPES_NUMERIC_HPP
