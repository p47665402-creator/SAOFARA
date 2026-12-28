#ifndef SAOFARA_TESTS_FUZZ_IR_FUZZ_SUPPORT_HPP
#define SAOFARA_TESTS_FUZZ_IR_FUZZ_SUPPORT_HPP

#include "saofara/ir/ir.hpp"
#include "saofara/types/type.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace saofara::tests::fuzz {

class ByteCursor {
public:
    ByteCursor(const std::uint8_t* data, std::size_t size)
        : data_(data), size_(size) {
    }

    [[nodiscard]] std::uint8_t next() {
        if (size_ == 0) {
            return 0;
        }

        const std::uint8_t value = data_[index_ % size_];
        ++index_;
        return value;
    }

    [[nodiscard]] std::size_t bounded(std::size_t maximum) {
        return maximum == 0 ? 0 : static_cast<std::size_t>(next()) % maximum;
    }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t index_ = 0;
};

inline ir::Type fuzz_type(std::uint8_t selector) {
    switch (selector % 5U) {
        case 0: return types::make_type(types::TypeKind::I32);
        case 1: return types::make_type(types::TypeKind::I64);
        case 2: return types::make_type(types::TypeKind::Bool);
        case 3: return types::make_type(types::TypeKind::F64);
        default: return types::make_type(types::TypeKind::Invalid);
    }
}

inline ir::InstructionKind instruction_kind(std::uint8_t selector) {
    static constexpr std::array<ir::InstructionKind, 21> kinds{
        ir::InstructionKind::Constant,
        ir::InstructionKind::Unary,
        ir::InstructionKind::Binary,
        ir::InstructionKind::Call,
        ir::InstructionKind::LoadGlobal,
        ir::InstructionKind::StoreGlobal,
        ir::InstructionKind::Alloca,
        ir::InstructionKind::LoadLocal,
        ir::InstructionKind::StoreLocal,
        ir::InstructionKind::StoreIndirect,
        ir::InstructionKind::Tuple,
        ir::InstructionKind::Extract,
        ir::InstructionKind::Array,
        ir::InstructionKind::ArrayGet,
        ir::InstructionKind::Struct,
        ir::InstructionKind::Field,
        ir::InstructionKind::EnumConstruct,
        ir::InstructionKind::EnumTag,
        ir::InstructionKind::EnumPayload,
        ir::InstructionKind::Phi,
        ir::InstructionKind::Constant,
    };

    return kinds[selector % kinds.size()];
}

inline ir::TerminatorKind terminator_kind(std::uint8_t selector) {
    static constexpr std::array<ir::TerminatorKind, 6> kinds{
        ir::TerminatorKind::None,
        ir::TerminatorKind::Branch,
        ir::TerminatorKind::ConditionalBranch,
        ir::TerminatorKind::ConditionalTrap,
        ir::TerminatorKind::Return,
        ir::TerminatorKind::Unreachable,
    };

    return kinds[selector % kinds.size()];
}

inline ir::Module make_ir(const std::uint8_t* data, std::size_t size) {
    ByteCursor cursor(data, size);
    ir::Module module;
    module.source_name = "<fuzz-ir>";

    const std::size_t global_count = cursor.bounded(3);

    for (std::size_t index = 0; index < global_count; ++index) {
        ir::Global global;
        global.name = "g" + std::to_string(index);
        global.type = fuzz_type(cursor.next());
        global.mutable_ = (cursor.next() & 1U) != 0;
        module.globals.push_back(std::move(global));
    }

    const std::size_t function_count = 1 + cursor.bounded(3);

    for (std::size_t function_index = 0;
         function_index < function_count;
         ++function_index) {
        ir::Function function;
        function.id = static_cast<ir::FunctionId>(function_index);
        function.name = "f" + std::to_string(function_index);
        function.return_type = types::make_type(types::TypeKind::I32);

        const std::size_t parameter_count = cursor.bounded(3);
        for (std::size_t parameter_index = 0;
             parameter_index < parameter_count;
             ++parameter_index) {
            ir::Parameter parameter;
            parameter.value = function.add_value(
                types::make_type(types::TypeKind::I32)
            );
            parameter.name = "p" + std::to_string(parameter_index);
            parameter.type = function.value_type(parameter.value);
            function.parameters.push_back(std::move(parameter));
        }

        const std::size_t value_count = cursor.bounded(8);
        for (std::size_t value_index = 0;
             value_index < value_count;
             ++value_index) {
            (void)function.add_value(fuzz_type(cursor.next()));
        }

        const std::size_t block_count = 1 + cursor.bounded(4);

        for (std::size_t block_index = 0;
             block_index < block_count;
             ++block_index) {
            const ir::BlockId block = function.add_block(
                "bb" + std::to_string(block_index)
            );
            ir::BasicBlock& basic_block = function.blocks[block];
            const std::size_t instruction_count = cursor.bounded(8);

            for (std::size_t instruction_index = 0;
                 instruction_index < instruction_count;
                 ++instruction_index) {
                ir::Instruction instruction;
                instruction.kind = instruction_kind(cursor.next());
                instruction.type = fuzz_type(cursor.next());
                instruction.op = lexer::TokenType::Plus;

                if (cursor.next() & 1U) {
                    instruction.result = static_cast<ir::ValueId>(
                        cursor.bounded(function.value_types.size())
                    );
                }

                const std::size_t operand_count = cursor.bounded(4);
                for (std::size_t operand_index = 0;
                     operand_index < operand_count;
                     ++operand_index) {
                    instruction.operands.push_back(
                        static_cast<ir::ValueId>(cursor.bounded(
                            function.value_types.size() + 1
                        ))
                    );
                }

                if (cursor.next() & 1U) {
                    instruction.symbol = "g" +
                        std::to_string(cursor.bounded(4));
                }

                const std::size_t incoming_count = cursor.bounded(3);
                for (std::size_t incoming_index = 0;
                     incoming_index < incoming_count;
                     ++incoming_index) {
                    ir::PhiIncoming incoming;
                    incoming.value = static_cast<ir::ValueId>(
                        cursor.bounded(function.value_types.size() + 1)
                    );
                    incoming.block = static_cast<ir::BlockId>(
                        cursor.bounded(function.blocks.size() + 1)
                    );
                    instruction.incoming.push_back(incoming);
                }

                basic_block.instructions.push_back(std::move(instruction));
            }

            basic_block.terminator.kind = terminator_kind(cursor.next());
            basic_block.terminator.target = static_cast<ir::BlockId>(
                cursor.bounded(function.blocks.size() + 1)
            );
            basic_block.terminator.false_target = static_cast<ir::BlockId>(
                cursor.bounded(function.blocks.size() + 1)
            );
            basic_block.terminator.condition = static_cast<ir::ValueId>(
                cursor.bounded(function.value_types.size() + 1)
            );
            basic_block.terminator.value = static_cast<ir::ValueId>(
                cursor.bounded(function.value_types.size() + 1)
            );
        }

        function.entry = static_cast<ir::BlockId>(
            cursor.bounded(function.blocks.size())
        );
        module.functions.push_back(std::move(function));
    }

    return module;
}

} // namespace saofara::tests::fuzz

#endif // SAOFARA_TESTS_FUZZ_IR_FUZZ_SUPPORT_HPP
