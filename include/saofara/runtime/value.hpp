#ifndef SAOFARA_RUNTIME_VALUE_HPP
#define SAOFARA_RUNTIME_VALUE_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace saofara::runtime {

struct Value {
    enum class Kind {
        Unit,
        Bool,
        SignedInteger,
        UnsignedInteger,
        Float,
        String,
        Reference,
        Tuple,
        Array,
        Struct,
        Enum
    };

    Kind kind = Kind::Unit;
    bool boolean = false;
    std::int64_t signed_integer = 0;
    std::uint64_t unsigned_integer = 0;
    double floating = 0.0;
    std::string string;
    std::shared_ptr<Value> reference;
    bool mutable_reference = false;
    std::vector<Value> tuple;
    std::vector<Value> array;
    std::vector<Value> structure;
    std::string enum_name;
    std::string enum_variant;
    std::vector<Value> enum_payload;

    // Validate payload requirements that are determined by the runtime tag.
    // Aggregate element counts remain the responsibility of typed construction.
    [[nodiscard]] bool has_valid_payload() const {
        // Use an explicit worklist so deeply nested aggregate values cannot
        // exhaust the native call stack during invariant validation.
        std::vector<const Value*> pending{this};

        while (!pending.empty()) {
            const Value& value = *pending.back();
            pending.pop_back();

            switch (value.kind) {
                case Kind::Unit:
                case Kind::Bool:
                case Kind::SignedInteger:
                case Kind::UnsignedInteger:
                case Kind::Float:
                case Kind::String:
                    break;
                case Kind::Tuple:
                    for (const auto& element : value.tuple) {
                        pending.push_back(&element);
                    }
                    break;
                case Kind::Array:
                    for (const auto& element : value.array) {
                        pending.push_back(&element);
                    }
                    break;
                case Kind::Struct:
                    for (const auto& field : value.structure) {
                        pending.push_back(&field);
                    }
                    break;
                case Kind::Reference:
                    if (!value.reference) return false;
                    break;
                case Kind::Enum:
                    if (value.enum_name.empty() || value.enum_variant.empty()) {
                        return false;
                    }
                    for (const auto& element : value.enum_payload) {
                        pending.push_back(&element);
                    }
                    break;
                default:
                    return false;
            }
        }

        return true;
    }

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

    [[nodiscard]] static Value make_tuple(std::vector<Value> values) {
        Value result;
        result.kind = Kind::Tuple;
        result.tuple = std::move(values);
        return result;
    }

    [[nodiscard]] static Value make_array(std::vector<Value> values) {
        Value result;
        result.kind = Kind::Array;
        result.array = std::move(values);
        return result;
    }

    [[nodiscard]] static Value make_struct(std::vector<Value> values) {
        Value result;
        result.kind = Kind::Struct;
        result.structure = std::move(values);
        return result;
    }

    [[nodiscard]] static Value make_enum(
        std::string name,
        std::string variant,
        std::vector<Value> payload
    ) {
        Value result;
        result.kind = Kind::Enum;
        result.enum_name = std::move(name);
        result.enum_variant = std::move(variant);
        result.enum_payload = std::move(payload);
        return result;
    }

    [[nodiscard]] static Value make_reference(
        std::shared_ptr<Value> target,
        bool mutable_reference
    ) {
        Value result;
        result.kind = Kind::Reference;
        result.reference = std::move(target);
        result.mutable_reference = mutable_reference;
        return result;
    }
};

// Write through a reference only when its ownership contract permits it.
// A false result leaves both the reference cell and its target unchanged.
[[nodiscard]] inline bool assign_through_reference(
    Value& reference_value,
    const Value& assigned_value
) {
    if (reference_value.kind != Value::Kind::Reference ||
        !reference_value.reference ||
        !reference_value.mutable_reference) {
        return false;
    }

    *reference_value.reference = assigned_value;
    return true;
}

[[nodiscard]] inline Value dereference(Value value) {
    // References are shared-owned and may be assembled into cycles by runtime
    // clients. Detect a repeated target and leave the cyclic reference intact;
    // downstream type checks then reject the invalid value instead of hanging.
    std::unordered_set<const Value*> visited;

    while (value.kind == Value::Kind::Reference && value.reference) {
        if (!visited.insert(value.reference.get()).second) {
            return value;
        }

        value = *value.reference;
    }

    return value;
}

} // namespace saofara::runtime

#endif // SAOFARA_RUNTIME_VALUE_HPP
