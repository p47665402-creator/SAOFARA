#ifndef SAOFARA_TESTS_IR_EVAL_HPP
#define SAOFARA_TESTS_IR_EVAL_HPP

#include "saofara/ir/ir.hpp"
#include "saofara/types/numeric.hpp"
#include "saofara/types/float_conversion.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <map>
#include <limits>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ir_test {

struct EvalResult {
    bool ok = false;
    std::int64_t exit_code = 0;
    std::string error;
};

namespace detail {

struct Value {
    enum class Kind {
        Bool,
        Signed,
        Unsigned,
        Float,
        String,
        Reference,
        Enum,
        Unit
    };

    Kind kind = Kind::Unit;
    bool boolean = false;
    std::int64_t signed_value = 0;
    std::uint64_t unsigned_value = 0;
    double floating = 0.0;
    std::string string;
    std::uint64_t cell = 0;
    std::string enum_name;
    std::string enum_variant;
    std::uint64_t enum_tag = 0;
    std::vector<Value> enum_payload;

    static Value make_bool(bool value) {
        Value result;
        result.kind = Kind::Bool;
        result.boolean = value;
        return result;
    }

    static Value make_signed(std::int64_t value) {
        Value result;
        result.kind = Kind::Signed;
        result.signed_value = value;
        return result;
    }

    static Value make_unsigned(std::uint64_t value) {
        Value result;
        result.kind = Kind::Unsigned;
        result.unsigned_value = value;
        return result;
    }

    static Value make_float(double value) {
        Value result;
        result.kind = Kind::Float;
        result.floating = value;
        return result;
    }

    static Value make_string(std::string value) {
        Value result;
        result.kind = Kind::String;
        result.string = std::move(value);
        return result;
    }

    static Value make_reference(std::uint64_t cell) {
        Value result;
        result.kind = Kind::Reference;
        result.cell = cell;
        return result;
    }

    static Value make_enum(
        std::string name,
        std::string variant,
        std::uint64_t tag,
        std::vector<Value> payload
    ) {
        Value result;
        result.kind = Kind::Enum;
        result.enum_name = std::move(name);
        result.enum_variant = std::move(variant);
        result.enum_tag = tag;
        result.enum_payload = std::move(payload);
        return result;
    }

    static Value make_unit() {
        return Value{};
    }
};

class Evaluator {
public:
    explicit Evaluator(const saofara::ir::Module& module)
        : module_(module) {}

    [[nodiscard]] EvalResult run() {
        const saofara::ir::Function* initializer =
            module_.find_function("__saofara_init_globals");

        if (initializer != nullptr) {
            const std::optional<Value> initialized = call(*initializer, {});

            if (!initialized.has_value()) {
                return failure();
            }
        }

        const saofara::ir::Function* main = module_.find_function("main");

        if (main == nullptr) {
            error_ = "missing main";
            return failure();
        }

        const std::optional<Value> result = call(*main, {});

        if (!result.has_value()) {
            return failure();
        }

        EvalResult evaluation;
        evaluation.ok = true;

        if (result->kind == Value::Kind::Unit) {
            evaluation.exit_code = 0;
        } else if (result->kind == Value::Kind::Signed) {
            evaluation.exit_code = result->signed_value;
        } else if (
            result->kind == Value::Kind::Unsigned &&
            result->unsigned_value <= static_cast<std::uint64_t>(
                std::numeric_limits<std::int64_t>::max()
            )
        ) {
            evaluation.exit_code = static_cast<std::int64_t>(
                result->unsigned_value
            );
        } else {
            error_ = "main returned a non-integer or out-of-range value";
            return failure();
        }

        return evaluation;
    }

private:
    static constexpr std::size_t max_steps = 1'000'000;
    static constexpr std::size_t max_call_depth = 1024;

    const saofara::ir::Module& module_;
    std::map<std::string, Value> globals_;
    std::map<std::string, bool> initialized_;
    std::map<std::uint64_t, Value> memory_;
    std::uint64_t next_cell_ = 1;
    std::string error_;
    std::size_t steps_ = 0;
    std::size_t call_depth_ = 0;

    [[nodiscard]] EvalResult failure() const {
        EvalResult result;
        result.ok = false;
        result.error = error_;
        return result;
    }

    bool fail(std::string message) {
        if (error_.empty()) {
            error_ = std::move(message);
        }

        return false;
    }

    [[nodiscard]] bool step() {
        if (++steps_ > max_steps) {
            return fail("execution step limit exceeded");
        }

        return true;
    }

    [[nodiscard]] std::optional<Value> call(
        const saofara::ir::Function& function,
        const std::vector<Value>& arguments
    ) {
        if (call_depth_ >= max_call_depth) {
            fail("call depth limit exceeded");
            return std::nullopt;
        }

        if (arguments.size() != function.parameters.size()) {
            fail("call argument count mismatch");
            return std::nullopt;
        }

        ++call_depth_;
        std::map<saofara::ir::ValueId, Value> values;

        for (std::size_t index = 0; index < function.parameters.size(); ++index) {
            values[function.parameters[index].value] = arguments[index];
        }

        const std::optional<Value> result = execute(function, std::move(values));
        --call_depth_;
        return result;
    }

    [[nodiscard]] std::optional<Value> execute(
        const saofara::ir::Function& function,
        std::map<saofara::ir::ValueId, Value> values
    ) {
        saofara::ir::BlockId current = function.entry;
        saofara::ir::BlockId previous = saofara::ir::invalid_block;

        while (true) {
            if (current >= function.blocks.size()) {
                fail("invalid basic block");
                return std::nullopt;
            }

            const saofara::ir::BasicBlock& block = function.blocks[current];

            for (const auto& instruction : block.instructions) {
                if (!step()) {
                    return std::nullopt;
                }

                if (instruction.kind == saofara::ir::InstructionKind::Phi) {
                    if (previous == saofara::ir::invalid_block) {
                        fail("phi executed without a predecessor");
                        return std::nullopt;
                    }

                    bool found = false;

                    for (const auto& incoming : instruction.incoming) {
                        if (incoming.block != previous) {
                            continue;
                        }

                        const auto value = values.find(incoming.value);

                        if (value == values.end()) {
                            fail("undefined phi incoming value");
                            return std::nullopt;
                        }

                        values[instruction.result] = value->second;
                        found = true;
                        break;
                    }

                    if (!found) {
                        fail("phi has no incoming edge for its predecessor");
                        return std::nullopt;
                    }

                    continue;
                }

                const std::optional<Value> result = evaluate(
                    instruction,
                    function,
                    values
                );

                if (!result.has_value()) {
                    return std::nullopt;
                }

                if (instruction.has_result()) {
                    values[instruction.result] = *result;
                }
            }

            if (!step()) {
                return std::nullopt;
            }

            const saofara::ir::Terminator& terminator = block.terminator;

            switch (terminator.kind) {
                case saofara::ir::TerminatorKind::Branch:
                    previous = current;
                    current = terminator.target;
                    break;
                case saofara::ir::TerminatorKind::ConditionalBranch: {
                    const auto condition = values.find(terminator.condition);

                    if (condition == values.end() ||
                        condition->second.kind != Value::Kind::Bool) {
                        fail("conditional branch requires a boolean");
                        return std::nullopt;
                    }

                    previous = current;
                    current = condition->second.boolean
                        ? terminator.target
                        : terminator.false_target;
                    break;
                }
                case saofara::ir::TerminatorKind::ConditionalTrap: {
                    const auto condition = values.find(terminator.condition);

                    if (condition == values.end() ||
                        condition->second.kind != Value::Kind::Bool) {
                        fail("contract trap requires a boolean");
                        return std::nullopt;
                    }

                    if (!condition->second.boolean) {
                        fail(
                            "contract violation: " + terminator.symbol
                        );
                        return std::nullopt;
                    }

                    previous = current;
                    current = terminator.target;
                    break;
                }
                case saofara::ir::TerminatorKind::Return:
                    if (terminator.value == saofara::ir::invalid_value) {
                        return Value::make_unit();
                    } else {
                        const auto value = values.find(terminator.value);

                        if (value == values.end()) {
                            fail("return value is undefined");
                            return std::nullopt;
                        }

                        return value->second;
                    }
                case saofara::ir::TerminatorKind::Unreachable:
                    fail("unreachable code executed");
                    return std::nullopt;
                case saofara::ir::TerminatorKind::None:
                    fail("block has no terminator");
                    return std::nullopt;
            }
        }
    }

    [[nodiscard]] std::optional<Value> evaluate(
        const saofara::ir::Instruction& instruction,
        const saofara::ir::Function& function,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        switch (instruction.kind) {
            case saofara::ir::InstructionKind::Constant:
                return literal_value(instruction);
            case saofara::ir::InstructionKind::Cast: {
                if (instruction.operands.size() != 1) {
                    fail("numeric cast has an invalid operand count");
                    return std::nullopt;
                }
                const auto source_value = values.find(instruction.operands[0]);
                if (source_value == values.end()) {
                    fail("numeric cast source is undefined");
                    return std::nullopt;
                }
                const auto source_kind = function.value_type(instruction.operands[0]).kind;
                const auto target_kind = instruction.type.kind;
                const Value& source = source_value->second;
                if (saofara::types::is_integer(source_kind) &&
                    saofara::types::is_integer(target_kind)) {
                    saofara::types::IntegerValue integer;
                    if (source.kind == Value::Kind::Signed) {
                        integer = {false, source.signed_value, 0};
                    } else if (source.kind == Value::Kind::Unsigned) {
                        integer = {true, 0, source.unsigned_value};
                    } else {
                        fail("integer cast received a non-integer value");
                        return std::nullopt;
                    }
                    const auto converted = saofara::types::checked_convert_integer(
                        source_kind, target_kind, integer
                    );
                    if (!converted.ok) {
                        fail("numeric conversion failed");
                        return std::nullopt;
                    }
                    return saofara::types::is_signed_integer(target_kind)
                        ? std::optional<Value>(Value::make_signed(converted.value.signed_value))
                        : std::optional<Value>(Value::make_unsigned(converted.value.unsigned_value));
                }
                if (saofara::types::is_integer(source_kind) &&
                    saofara::types::is_float(target_kind)) {
                    double converted = source.kind == Value::Kind::Unsigned
                        ? static_cast<double>(source.unsigned_value)
                        : static_cast<double>(source.signed_value);
                    if (source.kind != Value::Kind::Signed &&
                        source.kind != Value::Kind::Unsigned) {
                        fail("integer cast received a non-integer value");
                        return std::nullopt;
                    }
                    if (target_kind == saofara::types::TypeKind::F32) {
                        converted = static_cast<double>(static_cast<float>(converted));
                    }
                    return Value::make_float(converted);
                }
                if (saofara::types::is_float(source_kind) &&
                    saofara::types::is_integer(target_kind)) {
                    if (source.kind != Value::Kind::Float ||
                        !std::isfinite(source.floating)) {
                        fail("numeric conversion failed");
                        return std::nullopt;
                    }
                    const long double truncated = std::trunc(
                        static_cast<long double>(source.floating)
                    );
                    unsigned width = 0;
                    switch (target_kind) {
                        case saofara::types::TypeKind::I8:
                        case saofara::types::TypeKind::U8: width = 8; break;
                        case saofara::types::TypeKind::I16:
                        case saofara::types::TypeKind::U16: width = 16; break;
                        case saofara::types::TypeKind::I32:
                        case saofara::types::TypeKind::U32: width = 32; break;
                        case saofara::types::TypeKind::I64:
                        case saofara::types::TypeKind::U64: width = 64; break;
                        default:
                            fail("invalid integer cast target");
                            return std::nullopt;
                    }
                    const bool signed_target =
                        saofara::types::is_signed_integer(target_kind);
                    const long double exclusive_limit = std::ldexp(
                        1.0L, signed_target ? width - 1 : width
                    );
                    if (signed_target) {
                        if (truncated < -exclusive_limit ||
                            truncated >= exclusive_limit) {
                            fail("numeric conversion failed");
                            return std::nullopt;
                        }
                        return Value::make_signed(static_cast<std::int64_t>(truncated));
                    }
                    if (truncated < 0.0L || truncated >= exclusive_limit) {
                        fail("numeric conversion failed");
                        return std::nullopt;
                    }
                    return Value::make_unsigned(static_cast<std::uint64_t>(truncated));
                }
                if (saofara::types::is_float(source_kind) &&
                    saofara::types::is_float(target_kind)) {
                    const auto converted = saofara::types::checked_convert_float(
                        source_kind, target_kind, source.floating
                    );
                    if (!converted.ok) {
                        fail("numeric conversion failed");
                        return std::nullopt;
                    }
                    return Value::make_float(converted.value);
                }
                fail("unsupported numeric cast");
                return std::nullopt;
            }
            case saofara::ir::InstructionKind::Unary:
                return evaluate_unary(instruction, values);
            case saofara::ir::InstructionKind::Binary:
                return evaluate_binary(instruction, function, values);
            case saofara::ir::InstructionKind::Call:
                return evaluate_call(instruction, values);
            case saofara::ir::InstructionKind::LoadGlobal:
                return evaluate_load(instruction);
            case saofara::ir::InstructionKind::StoreGlobal:
                return evaluate_store(instruction, values);
            case saofara::ir::InstructionKind::Alloca:
                return Value::make_reference(next_cell_++);
            case saofara::ir::InstructionKind::LoadLocal:
                return evaluate_load_local(instruction, values);
            case saofara::ir::InstructionKind::StoreLocal:
            case saofara::ir::InstructionKind::StoreIndirect:
                return evaluate_store_local(instruction, values);
            case saofara::ir::InstructionKind::EnumConstruct:
                return evaluate_enum_construct(instruction, values);
            case saofara::ir::InstructionKind::EnumTag:
                return evaluate_enum_tag(instruction, values);
            case saofara::ir::InstructionKind::EnumPayload:
                return evaluate_enum_payload(instruction, values);
            case saofara::ir::InstructionKind::Tuple:
            case saofara::ir::InstructionKind::Extract:
            case saofara::ir::InstructionKind::Array:
            case saofara::ir::InstructionKind::ArrayGet:
            case saofara::ir::InstructionKind::Struct:
            case saofara::ir::InstructionKind::Field:
                fail("aggregate instruction is not supported by this evaluator");
                return std::nullopt;
            case saofara::ir::InstructionKind::Phi:
                fail("phi reached the generic evaluator");
                return std::nullopt;
        }

        fail("unknown instruction");
        return std::nullopt;
    }

    [[nodiscard]] const saofara::ir::EnumDefinition* find_enum(
        const std::string& name
    ) const {
        for (const auto& definition : module_.enums) {
            if (definition.name == name) {
                return &definition;
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::optional<Value> evaluate_enum_construct(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.type.kind != saofara::types::TypeKind::Enum ||
            instruction.literal.kind !=
                saofara::ast::LiteralValue::Kind::UnsignedInteger) {
            fail("enum construction has an invalid runtime representation");
            return std::nullopt;
        }
        const auto* definition = find_enum(instruction.type.enum_name);
        const std::uint64_t tag = instruction.literal.unsigned_integer;
        if (definition == nullptr || tag >= definition->variants.size()) {
            fail("enum construction references an unknown variant");
            return std::nullopt;
        }
        const auto& variant = definition->variants[static_cast<std::size_t>(tag)];
        if (variant.name != instruction.symbol ||
            variant.payload_types.size() != instruction.operands.size()) {
            fail("enum construction does not match its declared variant");
            return std::nullopt;
        }
        std::vector<Value> payload;
        payload.reserve(instruction.operands.size());
        for (const auto operand : instruction.operands) {
            const auto value = values.find(operand);
            if (value == values.end()) {
                fail("enum construction uses an undefined payload value");
                return std::nullopt;
            }
            payload.push_back(value->second);
        }
        return Value::make_enum(
            instruction.type.enum_name,
            variant.name,
            tag,
            std::move(payload)
        );
    }

    [[nodiscard]] std::optional<Value> evaluate_enum_tag(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 1) {
            fail("enum.tag has the wrong operand count");
            return std::nullopt;
        }
        const auto value = values.find(instruction.operands[0]);
        if (value == values.end() || value->second.kind != Value::Kind::Enum) {
            fail("enum.tag requires an enum runtime value");
            return std::nullopt;
        }
        if (find_enum(value->second.enum_name) == nullptr) {
            fail("enum.tag references unknown enum metadata");
            return std::nullopt;
        }
        return Value::make_unsigned(value->second.enum_tag);
    }

    [[nodiscard]] std::optional<Value> evaluate_enum_payload(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 1 ||
            instruction.literal.kind !=
                saofara::ast::LiteralValue::Kind::UnsignedInteger) {
            fail("enum.payload has an invalid runtime shape");
            return std::nullopt;
        }
        const auto value = values.find(instruction.operands[0]);
        if (value == values.end() || value->second.kind != Value::Kind::Enum) {
            fail("enum.payload requires an enum runtime value");
            return std::nullopt;
        }
        const auto* definition = find_enum(value->second.enum_name);
        if (definition == nullptr) {
            fail("enum.payload references unknown enum metadata");
            return std::nullopt;
        }
        const auto variant = std::find_if(
            definition->variants.begin(),
            definition->variants.end(),
            [&](const saofara::ir::EnumVariant& item) {
                return item.name == instruction.symbol;
            }
        );
        const std::uint64_t index = instruction.literal.unsigned_integer;
        if (variant == definition->variants.end() ||
            index >= variant->payload_types.size()) {
            fail("enum.payload references an invalid variant field");
            return std::nullopt;
        }
        if (value->second.enum_variant != instruction.symbol ||
            value->second.enum_tag != static_cast<std::uint64_t>(
                std::distance(definition->variants.begin(), variant))) {
            fail("enum.payload tag mismatch");
            return std::nullopt;
        }
        if (index >= value->second.enum_payload.size()) {
            fail("enum.payload field is absent from the runtime payload");
            return std::nullopt;
        }
        return value->second.enum_payload[static_cast<std::size_t>(index)];
    }

    [[nodiscard]] std::optional<Value> literal_value(
        const saofara::ir::Instruction& instruction
    ) {
        const auto& literal = instruction.literal;

        if (instruction.type.kind == saofara::types::TypeKind::Bool &&
            literal.kind == saofara::ast::LiteralValue::Kind::Bool) {
            return Value::make_bool(literal.boolean);
        }

        if (saofara::types::is_signed_integer(instruction.type.kind) &&
            literal.kind == saofara::ast::LiteralValue::Kind::SignedInteger) {
            return Value::make_signed(literal.signed_integer);
        }

        if (saofara::types::is_unsigned_integer(instruction.type.kind) &&
            literal.kind == saofara::ast::LiteralValue::Kind::UnsignedInteger) {
            return Value::make_unsigned(literal.unsigned_integer);
        }

        if (saofara::types::is_float(instruction.type.kind) &&
            literal.kind == saofara::ast::LiteralValue::Kind::Float) {
            double value = literal.floating;

            if (instruction.type.kind == saofara::types::TypeKind::F32) {
                value = static_cast<double>(static_cast<float>(value));
            }

            return Value::make_float(value);
        }

        if (instruction.type.kind == saofara::types::TypeKind::Str &&
            literal.kind == saofara::ast::LiteralValue::Kind::String) {
            return Value::make_string(literal.string);
        }

        fail("constant type does not match its literal");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<Value> evaluate_unary(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 1) {
            fail("unary instruction has the wrong operand count");
            return std::nullopt;
        }

        const auto operand = values.find(instruction.operands[0]);

        if (operand == values.end()) {
            fail("unary operand is undefined");
            return std::nullopt;
        }

        if (instruction.op == saofara::lexer::TokenType::Bang) {
            if (operand->second.kind != Value::Kind::Bool) {
                fail("boolean negation requires a boolean");
                return std::nullopt;
            }

            return Value::make_bool(!operand->second.boolean);
        }

        if (instruction.op != saofara::lexer::TokenType::Minus) {
            fail("unknown unary operator");
            return std::nullopt;
        }

        if (saofara::types::is_float(instruction.type.kind)) {
            if (operand->second.kind != Value::Kind::Float) {
                fail("floating-point negation requires a float");
                return std::nullopt;
            }

            double value = -operand->second.floating;

            if (instruction.type.kind == saofara::types::TypeKind::F32) {
                value = static_cast<double>(static_cast<float>(value));
            }

            return Value::make_float(value);
        }

        const auto integer = to_integer(instruction.type.kind, operand->second);

        if (!integer.has_value()) {
            fail("integer negation requires an integer");
            return std::nullopt;
        }

        const saofara::types::ArithmeticResult result =
            saofara::types::checked_negate(instruction.type.kind, *integer);

        if (!result.ok) {
            return arithmetic_failure(result.error);
        }

        return from_integer(instruction.type.kind, result.value);
    }

    [[nodiscard]] std::optional<Value> evaluate_binary(
        const saofara::ir::Instruction& instruction,
        const saofara::ir::Function& function,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 2) {
            fail("binary instruction has the wrong operand count");
            return std::nullopt;
        }

        const auto left = values.find(instruction.operands[0]);
        const auto right = values.find(instruction.operands[1]);

        if (left == values.end() || right == values.end()) {
            fail("binary operand is undefined");
            return std::nullopt;
        }

        const saofara::types::TypeKind operand_type =
            function.value_type(instruction.operands[0]).kind;

        if (saofara::types::is_integer(operand_type)) {
            return evaluate_integer_binary(
                instruction,
                operand_type,
                left->second,
                right->second
            );
        }

        if (saofara::types::is_float(operand_type)) {
            return evaluate_float_binary(
                instruction,
                operand_type,
                left->second,
                right->second
            );
        }

        if (instruction.op == saofara::lexer::TokenType::AndAnd ||
            instruction.op == saofara::lexer::TokenType::OrOr) {
            if (left->second.kind != Value::Kind::Bool ||
                right->second.kind != Value::Kind::Bool) {
                fail("logical operation requires booleans");
                return std::nullopt;
            }

            const bool result = instruction.op ==
                    saofara::lexer::TokenType::AndAnd
                ? left->second.boolean && right->second.boolean
                : left->second.boolean || right->second.boolean;
            return Value::make_bool(result);
        }

        if (instruction.op == saofara::lexer::TokenType::EqualEqual ||
            instruction.op == saofara::lexer::TokenType::BangEqual) {
            const bool equal = instruction.op ==
                saofara::lexer::TokenType::EqualEqual;

            const std::optional<Value> left_value =
                dereference(left->second);
            const std::optional<Value> right_value =
                dereference(right->second);

            if (!left_value.has_value() || !right_value.has_value()) {
                return std::nullopt;
            }

            if (left_value->kind == Value::Kind::Bool &&
                right_value->kind == Value::Kind::Bool) {
                return Value::make_bool(
                    equal ? left_value->boolean == right_value->boolean
                          : left_value->boolean != right_value->boolean
                );
            }

            if (left_value->kind == Value::Kind::String &&
                right_value->kind == Value::Kind::String) {
                return Value::make_bool(
                    equal ? left_value->string == right_value->string
                          : left_value->string != right_value->string
                );
            }
        }

        fail("unsupported binary operation");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<Value> evaluate_integer_binary(
        const saofara::ir::Instruction& instruction,
        saofara::types::TypeKind kind,
        const Value& left,
        const Value& right
    ) {
        const auto left_integer = to_integer(kind, left);
        const auto right_integer = to_integer(kind, right);

        if (!left_integer.has_value() || !right_integer.has_value()) {
            fail("integer operand type mismatch");
            return std::nullopt;
        }

        const bool relational =
            instruction.op == saofara::lexer::TokenType::Less ||
            instruction.op == saofara::lexer::TokenType::LessEqual ||
            instruction.op == saofara::lexer::TokenType::Greater ||
            instruction.op == saofara::lexer::TokenType::GreaterEqual;
        const bool equality =
            instruction.op == saofara::lexer::TokenType::EqualEqual ||
            instruction.op == saofara::lexer::TokenType::BangEqual;

        if (relational || equality) {
            bool result = false;

            if (saofara::types::is_unsigned_integer(kind)) {
                const std::uint64_t a = left_integer->is_unsigned
                    ? left_integer->unsigned_value
                    : static_cast<std::uint64_t>(left_integer->signed_value);
                const std::uint64_t b = right_integer->is_unsigned
                    ? right_integer->unsigned_value
                    : static_cast<std::uint64_t>(right_integer->signed_value);

                switch (instruction.op) {
                    case saofara::lexer::TokenType::Less: result = a < b; break;
                    case saofara::lexer::TokenType::LessEqual: result = a <= b; break;
                    case saofara::lexer::TokenType::Greater: result = a > b; break;
                    case saofara::lexer::TokenType::GreaterEqual: result = a >= b; break;
                    case saofara::lexer::TokenType::EqualEqual: result = a == b; break;
                    case saofara::lexer::TokenType::BangEqual: result = a != b; break;
                    default: break;
                }
            } else {
                const std::int64_t a = left_integer->is_unsigned
                    ? static_cast<std::int64_t>(left_integer->unsigned_value)
                    : left_integer->signed_value;
                const std::int64_t b = right_integer->is_unsigned
                    ? static_cast<std::int64_t>(right_integer->unsigned_value)
                    : right_integer->signed_value;

                switch (instruction.op) {
                    case saofara::lexer::TokenType::Less: result = a < b; break;
                    case saofara::lexer::TokenType::LessEqual: result = a <= b; break;
                    case saofara::lexer::TokenType::Greater: result = a > b; break;
                    case saofara::lexer::TokenType::GreaterEqual: result = a >= b; break;
                    case saofara::lexer::TokenType::EqualEqual: result = a == b; break;
                    case saofara::lexer::TokenType::BangEqual: result = a != b; break;
                    default: break;
                }
            }

            return Value::make_bool(result);
        }

        saofara::types::ArithmeticResult result;

        switch (instruction.op) {
            case saofara::lexer::TokenType::Plus:
                result = saofara::types::checked_add(
                    kind,
                    *left_integer,
                    *right_integer
                );
                break;
            case saofara::lexer::TokenType::Minus:
                result = saofara::types::checked_subtract(
                    kind,
                    *left_integer,
                    *right_integer
                );
                break;
            case saofara::lexer::TokenType::Star:
                result = saofara::types::checked_multiply(
                    kind,
                    *left_integer,
                    *right_integer
                );
                break;
            case saofara::lexer::TokenType::Slash:
                result = saofara::types::checked_divide(
                    kind,
                    *left_integer,
                    *right_integer
                );
                break;
            case saofara::lexer::TokenType::Percent:
                result = saofara::types::checked_remainder(
                    kind,
                    *left_integer,
                    *right_integer
                );
                break;
            default:
                fail("unknown integer operator");
                return std::nullopt;
        }

        if (!result.ok) {
            return arithmetic_failure(result.error);
        }

        return from_integer(kind, result.value);
    }

    [[nodiscard]] std::optional<Value> evaluate_float_binary(
        const saofara::ir::Instruction& instruction,
        saofara::types::TypeKind kind,
        const Value& left,
        const Value& right
    ) {
        if (left.kind != Value::Kind::Float ||
            right.kind != Value::Kind::Float) {
            fail("floating-point operand type mismatch");
            return std::nullopt;
        }

        const bool single_precision =
            kind == saofara::types::TypeKind::F32;
        const double a = single_precision
            ? static_cast<double>(static_cast<float>(left.floating))
            : left.floating;
        const double b = single_precision
            ? static_cast<double>(static_cast<float>(right.floating))
            : right.floating;

        bool comparison = false;
        bool is_comparison = true;

        switch (instruction.op) {
            case saofara::lexer::TokenType::Less: comparison = a < b; break;
            case saofara::lexer::TokenType::LessEqual: comparison = a <= b; break;
            case saofara::lexer::TokenType::Greater: comparison = a > b; break;
            case saofara::lexer::TokenType::GreaterEqual: comparison = a >= b; break;
            case saofara::lexer::TokenType::EqualEqual: comparison = a == b; break;
            case saofara::lexer::TokenType::BangEqual: comparison = a != b; break;
            default: is_comparison = false; break;
        }

        if (is_comparison) {
            return Value::make_bool(comparison);
        }

        double value = 0.0;

        switch (instruction.op) {
            case saofara::lexer::TokenType::Plus: value = a + b; break;
            case saofara::lexer::TokenType::Minus: value = a - b; break;
            case saofara::lexer::TokenType::Star: value = a * b; break;
            case saofara::lexer::TokenType::Slash: value = a / b; break;
            default:
                fail("unknown floating-point operator");
                return std::nullopt;
        }

        if (single_precision) {
            value = static_cast<double>(static_cast<float>(value));
        }

        return Value::make_float(value);
    }

    [[nodiscard]] std::optional<Value> evaluate_call(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.symbol == "input" || instruction.symbol == "print") {
            if (instruction.operands.size() != 1) {
                fail("invalid I/O builtin argument count");
                return std::nullopt;
            }
            const auto value = values.find(instruction.operands[0]);
            if (value == values.end()) {
                fail("I/O builtin argument is undefined");
                return std::nullopt;
            }
            if (instruction.symbol == "input") {
                if (value->second.kind != Value::Kind::String) {
                    fail("input prompt is not a string");
                    return std::nullopt;
                }
                std::cout << value->second.string;
                std::int32_t number = 0;
                if (!(std::cin >> number)) {
                    fail("failed to read i32 from standard input");
                    return std::nullopt;
                }
                return Value::make_signed(number);
            }
            if (value->second.kind == Value::Kind::String) {
                std::cout << value->second.string;
            } else if (value->second.kind == Value::Kind::SignedInteger) {
                std::cout << value->second.signed_integer;
            } else {
                fail("unsupported print value");
                return std::nullopt;
            }
            std::cout << '\n';
            return Value::make_unit();
        }
        const saofara::ir::Function* function =
            module_.find_function(instruction.symbol);

        if (function == nullptr) {
            fail("call target does not exist");
            return std::nullopt;
        }

        std::vector<Value> arguments;
        arguments.reserve(instruction.operands.size());

        for (const saofara::ir::ValueId operand : instruction.operands) {
            const auto value = values.find(operand);

            if (value == values.end()) {
                fail("call argument is undefined");
                return std::nullopt;
            }

            arguments.push_back(value->second);
        }

        const std::optional<Value> result = call(*function, arguments);

        if (!result.has_value()) {
            return std::nullopt;
        }

        if (instruction.has_result()) {
            return result;
        }

        return Value::make_unit();
    }

    [[nodiscard]] std::optional<Value> evaluate_load(
        const saofara::ir::Instruction& instruction
    ) {
        const auto initialized = initialized_.find(instruction.symbol);

        if (initialized == initialized_.end() || !initialized->second) {
            fail("load of an uninitialized global");
            return std::nullopt;
        }

        const auto value = globals_.find(instruction.symbol);

        if (value == globals_.end()) {
            fail("load of an unknown global");
            return std::nullopt;
        }

        return value->second;
    }

    [[nodiscard]] std::optional<Value> evaluate_store(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 1) {
            fail("store has the wrong operand count");
            return std::nullopt;
        }

        const auto value = values.find(instruction.operands[0]);

        if (value == values.end()) {
            fail("store value is undefined");
            return std::nullopt;
        }

        if (module_.find_global(instruction.symbol) == nullptr) {
            fail("store to an unknown global");
            return std::nullopt;
        }

        globals_[instruction.symbol] = value->second;
        initialized_[instruction.symbol] = true;
        return Value::make_unit();
    }

    [[nodiscard]] std::optional<Value> evaluate_load_local(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 1) {
            fail("local load has the wrong operand count");
            return std::nullopt;
        }

        const auto slot = values.find(instruction.operands[0]);

        if (slot == values.end() ||
            slot->second.kind != Value::Kind::Reference) {
            fail("local load requires a reference slot");
            return std::nullopt;
        }

        const auto value = memory_.find(slot->second.cell);

        if (value == memory_.end()) {
            fail("load of an uninitialized local");
            return std::nullopt;
        }

        return value->second;
    }

    [[nodiscard]] std::optional<Value> evaluate_store_local(
        const saofara::ir::Instruction& instruction,
        const std::map<saofara::ir::ValueId, Value>& values
    ) {
        if (instruction.operands.size() != 2) {
            fail("local store has the wrong operand count");
            return std::nullopt;
        }

        const auto slot = values.find(instruction.operands[0]);
        const auto value = values.find(instruction.operands[1]);

        if (slot == values.end() ||
            slot->second.kind != Value::Kind::Reference) {
            fail("local store requires a reference slot");
            return std::nullopt;
        }

        if (value == values.end()) {
            fail("local store value is undefined");
            return std::nullopt;
        }

        memory_[slot->second.cell] = value->second;
        return Value::make_unit();
    }

    [[nodiscard]] std::optional<Value> dereference(const Value& value) {
        if (value.kind != Value::Kind::Reference) {
            return value;
        }

        const auto stored = memory_.find(value.cell);

        if (stored == memory_.end()) {
            fail("reference points to uninitialized storage");
            return std::nullopt;
        }

        return stored->second;
    }

    [[nodiscard]] static std::optional<saofara::types::IntegerValue> to_integer(
        saofara::types::TypeKind kind,
        const Value& value
    ) {
        const saofara::types::IntegerBounds bounds =
            saofara::types::integer_bounds(kind);

        if (!bounds.is_signed) {
            if (value.kind == Value::Kind::Unsigned) {
                return saofara::types::IntegerValue{
                    true,
                    0,
                    value.unsigned_value
                };
            }

            if (value.kind == Value::Kind::Signed && value.signed_value >= 0) {
                return saofara::types::IntegerValue{
                    true,
                    0,
                    static_cast<std::uint64_t>(value.signed_value)
                };
            }

            return std::nullopt;
        }

        if (value.kind == Value::Kind::Signed) {
            return saofara::types::IntegerValue{
                false,
                value.signed_value,
                0
            };
        }

        if (value.kind == Value::Kind::Unsigned &&
            value.unsigned_value <=
                static_cast<std::uint64_t>(bounds.max_signed)) {
            return saofara::types::IntegerValue{
                false,
                static_cast<std::int64_t>(value.unsigned_value),
                0
            };
        }

        return std::nullopt;
    }

    [[nodiscard]] static Value from_integer(
        saofara::types::TypeKind kind,
        saofara::types::IntegerValue value
    ) {
        if (saofara::types::is_unsigned_integer(kind)) {
            return Value::make_unsigned(
                value.is_unsigned
                    ? value.unsigned_value
                    : static_cast<std::uint64_t>(value.signed_value)
            );
        }

        return Value::make_signed(
            value.is_unsigned
                ? static_cast<std::int64_t>(value.unsigned_value)
                : value.signed_value
        );
    }

    [[nodiscard]] std::optional<Value> arithmetic_failure(
        saofara::types::ArithmeticError error
    ) {
        switch (error) {
            case saofara::types::ArithmeticError::DivisionByZero:
                fail("integer division by zero");
                break;
            case saofara::types::ArithmeticError::RemainderByZero:
                fail("integer remainder by zero");
                break;
            case saofara::types::ArithmeticError::Underflow:
                fail("integer underflow");
                break;
            case saofara::types::ArithmeticError::Overflow:
                fail("integer overflow");
                break;
            case saofara::types::ArithmeticError::None:
                fail("integer arithmetic failure");
                break;
        }

        return std::nullopt;
    }
};

} // namespace detail

[[nodiscard]] inline EvalResult evaluate(const saofara::ir::Module& module) {
    detail::Evaluator evaluator(module);
    return evaluator.run();
}

} // namespace ir_test

#endif // SAOFARA_TESTS_IR_EVAL_HPP
