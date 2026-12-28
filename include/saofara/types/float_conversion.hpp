#ifndef SAOFARA_TYPES_FLOAT_CONVERSION_HPP
#define SAOFARA_TYPES_FLOAT_CONVERSION_HPP

#include "saofara/types/type.hpp"

#include <cmath>
#include <limits>

namespace saofara::types {

enum class FloatConversionError {
    None,
    InvalidType,
    Overflow,
    UnsupportedPlatform
};

struct FloatConversionResult {
    bool ok = false;
    double value = 0.0;
    FloatConversionError error = FloatConversionError::None;
};

// The input is carried as double by the current runtime value model. For an
// f32 source, quantize it to the source format before converting to the target.
[[nodiscard]] inline FloatConversionResult checked_convert_float(
    TypeKind source,
    TypeKind target,
    double value
) noexcept {
    if (!is_float(source) || !is_float(target)) {
        return {false, 0.0, FloatConversionError::InvalidType};
    }

    if (!std::numeric_limits<float>::is_iec559 ||
        !std::numeric_limits<double>::is_iec559) {
        return {false, 0.0, FloatConversionError::UnsupportedPlatform};
    }

    const double f32_max = static_cast<double>(
        std::numeric_limits<float>::max());

    if (source == TypeKind::F32 && std::isfinite(value) &&
        (value > f32_max || value < -f32_max)) {
        return {false, 0.0, FloatConversionError::InvalidType};
    }

    if (source == TypeKind::F32) {
        value = static_cast<double>(static_cast<float>(value));
    }

    if (target == TypeKind::F64) {
        return {true, value, FloatConversionError::None};
    }

    if (std::isfinite(value) &&
        (value > f32_max || value < -f32_max)) {
        return {false, 0.0, FloatConversionError::Overflow};
    }

    const float narrowed = static_cast<float>(value);

    return {
        true,
        static_cast<double>(narrowed),
        FloatConversionError::None
    };
}

} // namespace saofara::types

#endif // SAOFARA_TYPES_FLOAT_CONVERSION_HPP
