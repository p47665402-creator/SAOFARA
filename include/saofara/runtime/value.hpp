#ifndef SAOFARA_RUNTIME_VALUE_HPP
#define SAOFARA_RUNTIME_VALUE_HPP

#include <cstdint>
#include <string>
#include <utility>

namespace saofara::runtime {

struct Value {
    enum class Kind {
        Unit,
        Bool,
        SignedInteger,
        UnsignedInteger,
        Float,
        String
    };

    Kind kind = Kind::Unit;
    bool boolean = false;
    std::int64_t signed_integer = 0;
    std::uint64_t unsigned_integer = 0;
    double floating = 0.0;
    std::string string;

    [[nodiscard]] static Value unit() {
        return Value{};
    }

    [[nodiscard]] static Value make_bool(bool value) {
        Value result;
        result.kind = Kind::Bool;
        result.boolean = value;
        return result;
    }

    [[nodiscard]] static Value make_signed(std::int64_t value) {
        Value result;
        result.kind = Kind::SignedInteger;
        result.signed_integer = value;
        return result;
    }

    [[nodiscard]] static Value make_unsigned(std::uint64_t value) {
        Value result;
        result.kind = Kind::UnsignedInteger;
        result.unsigned_integer = value;
        return result;
    }

    [[nodiscard]] static Value make_float(double value) {
        Value result;
        result.kind = Kind::Float;
        result.floating = value;
        return result;
    }

    [[nodiscard]] static Value make_string(std::string value) {
        Value result;
        result.kind = Kind::String;
        result.string = std::move(value);
        return result;
    }
};

} // namespace saofara::runtime

#endif // SAOFARA_RUNTIME_VALUE_HPP
