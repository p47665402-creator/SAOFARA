#include "saofara/types/float_conversion.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {
using saofara::types::FloatConversionError;
using saofara::types::TypeKind;

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void test_widening_and_narrowing() {
    const auto widened = saofara::types::checked_convert_float(
        TypeKind::F32, TypeKind::F64, static_cast<double>(1.25F));
    require(widened.ok && widened.value == static_cast<double>(1.25F),
            "f32 to f64 must preserve the represented value");

    const auto rounded = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32, 1.0 + std::ldexp(1.0, -24));
    require(rounded.ok && rounded.value == 1.0,
            "f64 to f32 must use round-to-nearest ties-to-even");

    const auto overflow = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32,
        static_cast<double>(std::numeric_limits<float>::max()) * 2.0);
    require(!overflow.ok && overflow.error == FloatConversionError::Overflow,
            "finite f64 overflowing f32 must fail");
}

void test_special_values() {
    const double infinity = std::numeric_limits<double>::infinity();
    const auto positive = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32, infinity);
    require(positive.ok && std::isinf(positive.value) &&
                !std::signbit(positive.value),
            "positive infinity must preserve its class and sign");

    const auto negative = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32, -infinity);
    require(negative.ok && std::isinf(negative.value) &&
                std::signbit(negative.value),
            "negative infinity must preserve its class and sign");

    const auto nan = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32,
        std::numeric_limits<double>::quiet_NaN());
    require(nan.ok && std::isnan(nan.value),
            "NaN must remain NaN");

    const auto negative_zero = saofara::types::checked_convert_float(
        TypeKind::F64, TypeKind::F32, -0.0);
    require(negative_zero.ok && negative_zero.value == 0.0 &&
                std::signbit(negative_zero.value),
            "negative zero sign must be preserved");
}

void test_invalid_types_and_source_precision() {
    const auto invalid = saofara::types::checked_convert_float(
        TypeKind::I32, TypeKind::F32, 1.0);
    require(!invalid.ok && invalid.error == FloatConversionError::InvalidType,
            "non-floating source types must be rejected");

    const auto quantized = saofara::types::checked_convert_float(
        TypeKind::F32, TypeKind::F64, 1.0 + std::ldexp(1.0, -24));
    require(quantized.ok && quantized.value == 1.0,
            "f32 sources must be quantized before widening");
}
} // namespace

int main() {
    test_widening_and_narrowing();
    test_special_values();
    test_invalid_types_and_source_precision();
    std::cout << "[PASS] floating-point conversion tests\n";
    return EXIT_SUCCESS;
}
