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

[[nodiscard]] inline ArithmeticResult success(IntegerValue value) noexcept {
    return {true, value, ArithmeticError::None};
}

[[nodiscard]] inline ArithmeticResult failure(ArithmeticError error) noexcept {
    return {false, {}, error};
}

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

        if (__builtin_add_overflow(a, b, &result)) {
            return failure((a > 0 && b > 0) ? ArithmeticError::Overflow
                                           : ArithmeticError::Underflow);
        }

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

    if (__builtin_add_overflow(a, b, &result) ||
        result > bounds.max_unsigned) {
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

        if (__builtin_sub_overflow(a, b, &result)) {
            return failure(b > 0 ? ArithmeticError::Underflow
                                 : ArithmeticError::Overflow);
        }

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

    if (__builtin_sub_overflow(a, b, &result)) {
        return failure(ArithmeticError::Underflow);
    }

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

        if (__builtin_mul_overflow(a, b, &result)) {
            const bool same_sign = (a > 0) == (b > 0);
            return failure(same_sign ? ArithmeticError::Overflow
                                     : ArithmeticError::Underflow);
        }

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

    if (__builtin_mul_overflow(a, b, &result) ||
        result > bounds.max_unsigned) {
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
