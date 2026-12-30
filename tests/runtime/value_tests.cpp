#include "saofara/runtime/value.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main() {
    using saofara::runtime::Value;

    expect(Value::unit().has_valid_payload(), "unit payload");
    expect(Value::make_bool(true).has_valid_payload(), "boolean payload");
    expect(Value::make_signed(-7).has_valid_payload(), "signed integer payload");
    expect(Value::make_unsigned(7).has_valid_payload(), "unsigned integer payload");
    expect(Value::make_float(1.5).has_valid_payload(), "float payload");
    expect(Value::make_string("saofara").has_valid_payload(), "string payload");
    expect(Value::make_tuple({Value::make_signed(1)}).has_valid_payload(), "tuple payload");
    expect(Value::make_array({Value::make_signed(1)}).has_valid_payload(), "array payload");
    expect(Value::make_struct({Value::make_signed(1)}).has_valid_payload(), "struct payload");
    expect(Value::make_enum("Option", "Some", {Value::make_signed(1)}).has_valid_payload(), "enum payload");

    auto invalid_nested = Value::unit();
    invalid_nested.kind = static_cast<Value::Kind>(255);
    expect(!Value::make_tuple({invalid_nested}).has_valid_payload(),
           "tuple must reject invalid nested values");
    expect(!Value::make_array({invalid_nested}).has_valid_payload(),
           "array must reject invalid nested values");
    expect(!Value::make_struct({invalid_nested}).has_valid_payload(),
           "struct must reject invalid nested values");
    expect(!Value::make_enum("Option", "Some", {invalid_nested}).has_valid_payload(),
           "enum payload must reject invalid nested values");

    expect(!Value::make_reference(nullptr, false).has_valid_payload(),
           "null reference must be rejected");

    auto cyclic_target = std::make_shared<Value>();
    *cyclic_target = Value::make_reference(cyclic_target, false);
    const Value cyclic_result = saofara::runtime::dereference(*cyclic_target);
    expect(cyclic_result.kind == Value::Kind::Reference,
           "cyclic reference chains must terminate without fabricating a value");
    cyclic_target->reference.reset();
    expect(Value::make_reference(std::make_shared<Value>(Value::unit()), false)
               .has_valid_payload(),
           "non-null reference payload");

    Value immutable_target = Value::make_signed(10);
    Value immutable_reference = Value::make_reference(
        std::make_shared<Value>(immutable_target), false
    );
    expect(!saofara::runtime::assign_through_reference(
               immutable_reference, Value::make_signed(20)),
           "immutable references must reject writes");
    expect(immutable_reference.reference->signed_integer == 10,
           "rejected immutable writes must not mutate the referent");

    Value mutable_reference = Value::make_reference(
        std::make_shared<Value>(Value::make_signed(10)), true
    );
    expect(saofara::runtime::assign_through_reference(
               mutable_reference, Value::make_signed(20)),
           "mutable references must permit writes");
    expect(mutable_reference.reference->signed_integer == 20,
           "mutable writes must update the referent");

    Value null_reference = Value::make_reference(nullptr, true);
    expect(!saofara::runtime::assign_through_reference(
               null_reference, Value::make_signed(30)),
           "null references must reject writes");
    expect(!Value::make_enum("", "Some", {}).has_valid_payload(),
           "enum without a type name must be rejected");
    expect(!Value::make_enum("Option", "", {}).has_valid_payload(),
           "enum without a variant name must be rejected");

    Value deeply_nested = Value::make_signed(1);
    for (int depth = 0; depth < 2048; ++depth) {
        deeply_nested = Value::make_tuple({std::move(deeply_nested)});
    }
    expect(deeply_nested.has_valid_payload(),
           "deep aggregate validation must use bounded native stack space");

    auto invalid_kind = Value::unit();
    invalid_kind.kind = static_cast<Value::Kind>(255);
    expect(!invalid_kind.has_valid_payload(), "unknown value tag must be rejected");

    std::cout << "[PASS] runtime value payload tests\n";
    return EXIT_SUCCESS;
}
