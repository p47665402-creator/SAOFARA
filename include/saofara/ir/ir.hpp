#ifndef SAOFARA_IR_IR_HPP
#define SAOFARA_IR_IR_HPP

#include "saofara/support/source.hpp"
#include "saofara/types/type.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::ir {

using types::Type;
using types::TypeKind;

using ValueId = std::uint32_t;
using BlockId = std::uint32_t;
using FunctionId = std::uint32_t;

inline constexpr ValueId invalid_value =
    std::numeric_limits<ValueId>::max();
inline constexpr BlockId invalid_block =
    std::numeric_limits<BlockId>::max();

enum class InstructionKind {
    Constant,
    Unary,
    Binary,
    Call,
    LoadGlobal,
    StoreGlobal,
    Alloca,
    LoadLocal,
    StoreLocal,
    StoreIndirect,
    Tuple,
    Extract,
    Array,
    ArrayGet,
    Struct,
    Field,
    EnumConstruct,
    EnumTag,
    EnumPayload,
    NumericCast,
    Phi
};

enum class TerminatorKind {
    None,
    Branch,
    ConditionalBranch,
    ConditionalTrap,
    Return,
    Unreachable
};

struct PhiIncoming {
    ValueId value = invalid_value;
    BlockId block = invalid_block;
};

struct LiteralValue {
    enum class Kind {
        None,
        Bool,
        SignedInteger,
        UnsignedInteger,
        Float,
        String
    };

    Kind kind = Kind::None;
    bool boolean = false;
    std::int64_t signed_integer = 0;
    std::uint64_t unsigned_integer = 0;
    double floating = 0.0;
    std::string string;

    [[nodiscard]] bool has_value() const noexcept {
        return kind != Kind::None;
    }
};

enum class Operator {
    Invalid,
    Add,
    Subtract,
    Multiply,
    Divide,
    Remainder,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    LogicalAnd,
    LogicalOr,
    LogicalNot,
    Borrow
};

struct Instruction {
    InstructionKind kind = InstructionKind::Constant;
    Type type{TypeKind::Invalid};
    ValueId result = invalid_value;
    Operator op = Operator::Invalid;
    LiteralValue literal;
    std::vector<ValueId> operands;
    std::string symbol;
    std::vector<PhiIncoming> incoming;
    support::SourceSpan span{};

    [[nodiscard]] bool has_result() const noexcept {
        return result != invalid_value;
    }
};

struct Terminator {
    TerminatorKind kind = TerminatorKind::None;
    ValueId condition = invalid_value;
    BlockId target = invalid_block;
    BlockId false_target = invalid_block;
    ValueId value = invalid_value;
    support::SourceSpan span{};
    std::string symbol;
};

struct BasicBlock {
    BlockId id = invalid_block;
    std::string name;
    std::vector<Instruction> instructions;
    Terminator terminator;
    support::SourceSpan span{};

    [[nodiscard]] bool terminated() const noexcept {
        return terminator.kind != TerminatorKind::None;
    }
};

struct Parameter {
    ValueId value = invalid_value;
    std::string name;
    Type type{TypeKind::Invalid};
};

struct Function {
    FunctionId id = 0;
    std::string name;
    std::vector<Parameter> parameters;
    Type return_type{TypeKind::Unit};
    std::vector<BasicBlock> blocks;
    BlockId entry = invalid_block;
    std::vector<Type> value_types;

    [[nodiscard]] ValueId add_value(Type type) {
        const ValueId value = static_cast<ValueId>(value_types.size());
        value_types.push_back(type);
        return value;
    }

    [[nodiscard]] BlockId add_block(std::string block_name) {
        const BlockId block = static_cast<BlockId>(blocks.size());
        BasicBlock basic_block;
        basic_block.id = block;
        basic_block.name = std::move(block_name);
        blocks.push_back(std::move(basic_block));

        if (entry == invalid_block) {
            entry = block;
        }

        return block;
    }

    [[nodiscard]] Type value_type(ValueId value) const {
        if (value >= value_types.size()) {
            return Type{TypeKind::Invalid};
        }

        return value_types[value];
    }

    [[nodiscard]] BasicBlock* find_block(BlockId block) {
        if (block >= blocks.size()) {
            return nullptr;
        }

        return &blocks[block];
    }

    [[nodiscard]] const BasicBlock* find_block(BlockId block) const {
        if (block >= blocks.size()) {
            return nullptr;
        }

        return &blocks[block];
    }
};

struct EnumVariant {
    std::string name;
    std::vector<Type> payload_types;
    support::SourceSpan span{};
};

struct EnumDefinition {
    std::string name;
    std::vector<EnumVariant> variants;
    support::SourceSpan span{};
};

struct Global {
    std::string name;
    Type type{TypeKind::Invalid};
    bool mutable_ = false;
    support::SourceSpan span{};
};

struct Module {
    std::string source_name;
    std::vector<EnumDefinition> enums;
    std::vector<Global> globals;
    std::vector<Function> functions;

    [[nodiscard]] const Global* find_global(std::string_view name) const {
        for (const auto& global : globals) {
            if (global.name == name) {
                return &global;
            }
        }

        return nullptr;
    }

    [[nodiscard]] Function* find_function(std::string_view name) {
        for (auto& function : functions) {
            if (function.name == name) {
                return &function;
            }
        }

        return nullptr;
    }

    [[nodiscard]] const Function* find_function(std::string_view name) const {
        for (const auto& function : functions) {
            if (function.name == name) {
                return &function;
            }
        }

        return nullptr;
    }
};

} // namespace saofara::ir

#endif // SAOFARA_IR_IR_HPP
