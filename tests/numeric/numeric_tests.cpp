#include "saofara/types/numeric.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {

using saofara::types::ArithmeticError;
using saofara::types::ArithmeticResult;
using saofara::types::IntegerValue;
using saofara::types::TypeKind;

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

IntegerValue signed_value(std::int64_t value) {
    return IntegerValue{false, value, 0};
}

IntegerValue unsigned_value(std::uint64_t value) {
    return IntegerValue{true, 0, value};
}

void require_success(
    const ArithmeticResult& result,
    const IntegerValue& expected,
    const std::string& label
) {
    require(result.ok, label + " must succeed");
    require(result.error == ArithmeticError::None,
            label + " must not report an arithmetic error");
    require(result.value.is_unsigned == expected.is_unsigned,
            label + " must preserve signedness");
    require(
        expected.is_unsigned
            ? result.value.unsigned_value == expected.unsigned_value
            : result.value.signed_value == expected.signed_value,
        label + " must produce the expected value"
    );
}

void require_failure(
    const ArithmeticResult& result,
    ArithmeticError error,
    const std::string& label
) {
    require(!result.ok, label + " must fail");
    require(result.error == error, label + " must report the expected error");
}

void test_signed_boundaries() {
    constexpr std::int64_t minimum =
        std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t maximum =
        std::numeric_limits<std::int64_t>::max();

    require_failure(
        saofara::types::checked_add(
            TypeKind::I64,
            signed_value(maximum),
            signed_value(1)
        ),
        ArithmeticError::Overflow,
        "i64 maximum + 1"
    );
    require_failure(
        saofara::types::checked_add(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(-1)
        ),
        ArithmeticError::Underflow,
        "i64 minimum + -1"
    );
    require_success(
        saofara::types::checked_add(
            TypeKind::I64,
            signed_value(maximum),
            signed_value(-1)
        ),
        signed_value(maximum - 1),
        "i64 maximum + -1"
    );
    require_failure(
        saofara::types::checked_subtract(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(1)
        ),
        ArithmeticError::Underflow,
        "i64 minimum - 1"
    );
    require_failure(
        saofara::types::checked_subtract(
            TypeKind::I64,
            signed_value(maximum),
            signed_value(-1)
        ),
        ArithmeticError::Overflow,
        "i64 maximum - -1"
    );
    require_failure(
        saofara::types::checked_multiply(
            TypeKind::I64,
            signed_value(maximum),
            signed_value(2)
        ),
        ArithmeticError::Overflow,
        "i64 maximum * 2"
    );
    require_failure(
        saofara::types::checked_multiply(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(-1)
        ),
        ArithmeticError::Overflow,
        "i64 minimum * -1"
    );
    require_success(
        saofara::types::checked_multiply(
            TypeKind::I64,
            signed_value(-2),
            signed_value(-3)
        ),
        signed_value(6),
        "i64 -2 * -3"
    );
    require_success(
        saofara::types::checked_multiply(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(0)
        ),
        signed_value(0),
        "i64 minimum * 0"
    );
    require_success(
        saofara::types::checked_multiply(
            TypeKind::I64,
            signed_value(maximum),
            signed_value(-1)
        ),
        signed_value(-maximum),
        "i64 maximum * -1"
    );
}

void test_unsigned_boundaries() {
    constexpr std::uint64_t maximum =
        std::numeric_limits<std::uint64_t>::max();

    require_failure(
        saofara::types::checked_add(
            TypeKind::U64,
            unsigned_value(maximum),
            unsigned_value(1)
        ),
        ArithmeticError::Overflow,
        "u64 maximum + 1"
    );
    require_failure(
        saofara::types::checked_subtract(
            TypeKind::U64,
            unsigned_value(0),
            unsigned_value(1)
        ),
        ArithmeticError::Underflow,
        "u64 0 - 1"
    );
    require_success(
        saofara::types::checked_subtract(
            TypeKind::U64,
            unsigned_value(maximum),
            unsigned_value(maximum)
        ),
        unsigned_value(0),
        "u64 maximum - maximum"
    );
    require_failure(
        saofara::types::checked_multiply(
            TypeKind::U64,
            unsigned_value(maximum),
            unsigned_value(2)
        ),
        ArithmeticError::Overflow,
        "u64 maximum * 2"
    );
    require_success(
        saofara::types::checked_multiply(
            TypeKind::U64,
            unsigned_value(maximum),
            unsigned_value(0)
        ),
        unsigned_value(0),
        "u64 maximum * 0"
    );

    const auto bounds = saofara::types::integer_bounds(TypeKind::U32);
    require_failure(
        saofara::types::checked_add(
            TypeKind::U32,
            unsigned_value(bounds.max_unsigned),
            unsigned_value(1)
        ),
        ArithmeticError::Overflow,
        "u32 maximum + 1"
    );
}

void test_small_integer_boundaries() {
    const auto bounds = saofara::types::integer_bounds(TypeKind::I32);
    require_failure(
        saofara::types::checked_add(
            TypeKind::I32,
            signed_value(bounds.max_signed),
            signed_value(1)
        ),
        ArithmeticError::Overflow,
        "i32 maximum + 1"
    );
    require_failure(
        saofara::types::checked_negate(
            TypeKind::I32,
            signed_value(bounds.min_signed)
        ),
        ArithmeticError::Overflow,
        "negate i32 minimum"
    );
    require_success(
        saofara::types::checked_negate(
            TypeKind::I32,
            signed_value(-5)
        ),
        signed_value(5),
        "negate -5"
    );
}

void test_division_and_remainder_edges() {
    constexpr std::int64_t minimum =
        std::numeric_limits<std::int64_t>::min();

    require_failure(
        saofara::types::checked_divide(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(-1)
        ),
        ArithmeticError::Overflow,
        "i64 minimum / -1"
    );
    require_failure(
        saofara::types::checked_divide(
            TypeKind::I64,
            signed_value(1),
            signed_value(0)
        ),
        ArithmeticError::DivisionByZero,
        "i64 division by zero"
    );
    require_failure(
        saofara::types::checked_remainder(
            TypeKind::I64,
            signed_value(1),
            signed_value(0)
        ),
        ArithmeticError::RemainderByZero,
        "i64 remainder by zero"
    );
    require_success(
        saofara::types::checked_remainder(
            TypeKind::I64,
            signed_value(minimum),
            signed_value(-1)
        ),
        signed_value(0),
        "i64 minimum % -1"
    );
}

void test_checked_integer_conversions() {
    using saofara::types::ConversionError;
    const auto i8_min = saofara::types::integer_bounds(TypeKind::I8).min_signed;
    const auto i8_max = saofara::types::integer_bounds(TypeKind::I8).max_signed;
    const auto u8_max = saofara::types::integer_bounds(TypeKind::U8).max_unsigned;

    auto result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::I64, signed_value(127));
    require(result.ok && !result.value.is_unsigned &&
                result.value.signed_value == 127 &&
                result.value.unsigned_value == 0,
            "i32 to i64 widening must use the signed target representation");

    result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::I8, signed_value(i8_max));
    require(result.ok && result.value.signed_value == i8_max,
            "i32 to i8 must accept the maximum target value");

    result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::I8, signed_value(i8_max + 1));
    require(!result.ok && result.error == ConversionError::Overflow,
            "i32 to i8 must reject values above the target range");

    result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::I8, signed_value(i8_min - 1));
    require(!result.ok && result.error == ConversionError::Underflow,
            "i32 to i8 must reject values below the target range");

    result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::U8, signed_value(-1));
    require(!result.ok && result.error == ConversionError::Underflow,
            "negative signed to unsigned conversion must underflow");

    result = saofara::types::checked_convert_integer(
        TypeKind::U16, TypeKind::U8, unsigned_value(u8_max));
    require(result.ok && result.value.unsigned_value == u8_max,
            "unsigned narrowing must accept the maximum target value");

    result = saofara::types::checked_convert_integer(
        TypeKind::U16, TypeKind::U8, unsigned_value(u8_max + 1));
    require(!result.ok && result.error == ConversionError::Overflow,
            "unsigned narrowing must reject values above the target range");

    result = saofara::types::checked_convert_integer(
        TypeKind::U64, TypeKind::I64,
        unsigned_value(static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max()) + 1));
    require(!result.ok && result.error == ConversionError::Overflow,
            "u64 to i64 must reject values above signed maximum");

    result = saofara::types::checked_convert_integer(
        TypeKind::I64, TypeKind::U64, signed_value(42));
    require(result.ok && result.value.is_unsigned &&
                result.value.unsigned_value == 42 &&
                result.value.signed_value == 0,
            "non-negative i64 to u64 must use the unsigned target representation");

    result = saofara::types::checked_convert_integer(
        TypeKind::U64, TypeKind::I64, unsigned_value(42));
    require(result.ok && !result.value.is_unsigned &&
                result.value.signed_value == 42 &&
                result.value.unsigned_value == 0,
            "u64 to i64 must use the signed target representation");

    result = saofara::types::checked_convert_integer(
        TypeKind::I32, TypeKind::U32, signed_value(0));
    require(result.ok && result.value.is_unsigned &&
                result.value.unsigned_value == 0 &&
                result.value.signed_value == 0,
            "zero converted to unsigned must use the unsigned target representation");

    result = saofara::types::checked_convert_integer(
        TypeKind::F64, TypeKind::I32, signed_value(1));
    require(!result.ok && result.error == ConversionError::InvalidType,
            "non-integer source types must be rejected");

    result = saofara::types::checked_convert_integer(
        TypeKind::U32, TypeKind::U8, signed_value(1));
    require(!result.ok && result.error == ConversionError::InvalidType,
            "integer payload signedness must match its source type");
}

void test_integer_conversion_matrix() {
    using saofara::types::ConversionError;

    constexpr std::array<TypeKind, 8> integer_types{
        TypeKind::I8, TypeKind::I16, TypeKind::I32, TypeKind::I64,
        TypeKind::U8, TypeKind::U16, TypeKind::U32, TypeKind::U64
    };

    for (const TypeKind source : integer_types) {
        const auto bounds = saofara::types::integer_bounds(source);
        std::array<IntegerValue, 5> samples{};

        if (saofara::types::is_signed_integer(source)) {
            samples = {
                signed_value(bounds.min_signed),
                signed_value(-1),
                signed_value(0),
                signed_value(1),
                signed_value(bounds.max_signed)
            };
        } else {
            samples = {
                unsigned_value(0),
                unsigned_value(1),
                unsigned_value(bounds.max_unsigned / 2),
                unsigned_value(bounds.max_unsigned - 1),
                unsigned_value(bounds.max_unsigned)
            };
        }

        for (const TypeKind target : integer_types) {
            for (const IntegerValue sample : samples) {
                const auto converted =
                    saofara::types::checked_convert_integer(
                        source, target, sample
                    );
                const bool fits = saofara::types::integer_fits(
                    target, sample
                );

                if (!fits) {
                    require(!converted.ok,
                            "out-of-range conversion must fail");
                    const bool negative =
                        !sample.is_unsigned && sample.signed_value < 0;
                    const auto target_bounds =
                        saofara::types::integer_bounds(target);
                    const auto expected_error =
                        negative &&
                                (saofara::types::is_unsigned_integer(target) ||
                                 (target_bounds.is_signed &&
                                  sample.signed_value <
                                      target_bounds.min_signed))
                            ? ConversionError::Underflow
                            : ConversionError::Overflow;
                    require(converted.error == expected_error,
                            "out-of-range conversion must classify overflow "
                            "or underflow correctly");
                    continue;
                }

                require(converted.ok,
                        "representable integer conversion must succeed");
                if (saofara::types::is_signed_integer(target)) {
                    std::int64_t expected = 0;
                    require(saofara::types::as_signed(sample, expected),
                            "representable source must convert to signed");
                    require(!converted.value.is_unsigned &&
                                converted.value.signed_value == expected &&
                                converted.value.unsigned_value == 0,
                            "signed targets must receive normalized signed "
                            "payloads");
                } else {
                    std::uint64_t expected = 0;
                    require(saofara::types::as_unsigned(sample, expected),
                            "representable source must convert to unsigned");
                    require(converted.value.is_unsigned &&
                                converted.value.unsigned_value == expected &&
                                converted.value.signed_value == 0,
                            "unsigned targets must receive normalized "
                            "unsigned payloads");
                }
            }
        }
    }
}

void test_conversions() {
    constexpr std::int64_t maximum =
        std::numeric_limits<std::int64_t>::max();

    std::int64_t signed_result = 0;
    require(
        saofara::types::as_signed(unsigned_value(42), signed_result) &&
            signed_result == 42,
        "unsigned 42 must convert to signed"
    );
    require(
        !saofara::types::as_signed(
            unsigned_value(
                static_cast<std::uint64_t>(maximum) + 1
            ),
            signed_result
        ),
        "unsigned values above i64 maximum must not convert"
    );

    std::uint64_t unsigned_result = 0;
    require(
        saofara::types::as_unsigned(signed_value(42), unsigned_result) &&
            unsigned_result == 42,
        "signed 42 must convert to unsigned"
    );
    require(
        !saofara::types::as_unsigned(
            signed_value(-1),
            unsigned_result
        ),
        "negative signed values must not convert to unsigned"
    );
    require(
        saofara::types::integer_fits(
            TypeKind::U8,
            unsigned_value(255)
        ),
        "255 must fit u8"
    );
    require(
        !saofara::types::integer_fits(
            TypeKind::U8,
            unsigned_value(256)
        ),
        "256 must not fit u8"
    );
}

} // namespace

int main() {
    test_signed_boundaries();
    test_unsigned_boundaries();
    test_small_integer_boundaries();
    test_division_and_remainder_edges();
    test_conversions();
    test_checked_integer_conversions();
    test_integer_conversion_matrix();

    std::cout << "[PASS] numeric tests\n";
    return EXIT_SUCCESS;
}
