#include "saofara/ir/optimizer.hpp"

#include "saofara/types/numeric.hpp"
#include "saofara/ir/validator.hpp"

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace saofara::ir {

namespace {

using ast::LiteralValue;

[[nodiscard]] bool is_removable(const Instruction& instruction) {
    switch (instruction.kind) {
        case InstructionKind::Constant:
        case InstructionKind::Phi:
        case InstructionKind::Alloca:
        case InstructionKind::LoadLocal:
            return true;
        case InstructionKind::Unary:
            if (instruction.op == lexer::TokenType::Bang) {
                return true;
            }

            return instruction.op == lexer::TokenType::Minus &&
                   types::is_float(instruction.type.kind);
        case InstructionKind::Binary:
            if (types::is_float(instruction.type.kind)) {
                return true;
            }

            return instruction.type.kind == TypeKind::Bool;
        case InstructionKind::Cast:
        case InstructionKind::Call:
        case InstructionKind::LoadGlobal:
        case InstructionKind::StoreGlobal:
        case InstructionKind::StoreLocal:
        case InstructionKind::StoreIndirect:
        case InstructionKind::Tuple:
        case InstructionKind::Extract:
        case InstructionKind::Array:
        case InstructionKind::ArrayGet:
        case InstructionKind::Struct:
        case InstructionKind::Field:
        case InstructionKind::EnumConstruct:
        case InstructionKind::EnumPayload:
            return false;
        case InstructionKind::EnumTag:
            return true;
    }

    return false;
}

[[nodiscard]] std::optional<types::IntegerValue> to_integer(
    TypeKind kind,
    const LiteralValue& literal
) {
    const types::IntegerBounds bounds = types::integer_bounds(kind);

    if (!bounds.is_signed) {
        if (literal.kind == LiteralValue::Kind::UnsignedInteger) {
            return types::IntegerValue{true, 0, literal.unsigned_integer};
        }

        if (literal.kind == LiteralValue::Kind::SignedInteger &&
            literal.signed_integer >= 0) {
            return types::IntegerValue{
                true,
                0,
                static_cast<std::uint64_t>(literal.signed_integer)
            };
        }

        return std::nullopt;
    }

    if (literal.kind == LiteralValue::Kind::SignedInteger) {
        return types::IntegerValue{false, literal.signed_integer, 0};
    }

    if (literal.kind == LiteralValue::Kind::UnsignedInteger &&
        literal.unsigned_integer <=
            static_cast<std::uint64_t>(bounds.max_signed)) {
        return types::IntegerValue{
            false,
            static_cast<std::int64_t>(literal.unsigned_integer),
            0
        };
    }

    return std::nullopt;
}

[[nodiscard]] LiteralValue from_integer(
    TypeKind kind,
    types::IntegerValue value
) {
    LiteralValue literal;

    if (types::is_unsigned_integer(kind)) {
        literal.kind = LiteralValue::Kind::UnsignedInteger;
        literal.unsigned_integer = value.is_unsigned
            ? value.unsigned_value
            : static_cast<std::uint64_t>(value.signed_value);
    } else {
        literal.kind = LiteralValue::Kind::SignedInteger;
        literal.signed_integer = value.is_unsigned
            ? static_cast<std::int64_t>(value.unsigned_value)
            : value.signed_value;
    }

    return literal;
}

[[nodiscard]] std::optional<LiteralValue> fold_unary(
    const Instruction& instruction,
    const LiteralValue& operand
) {
    if (instruction.op == lexer::TokenType::Bang) {
        if (operand.kind != LiteralValue::Kind::Bool) {
            return std::nullopt;
        }

        LiteralValue result;
        result.kind = LiteralValue::Kind::Bool;
        result.boolean = !operand.boolean;
        return result;
    }

    if (instruction.op != lexer::TokenType::Minus) {
        return std::nullopt;
    }

    if (types::is_float(instruction.type.kind)) {
        if (operand.kind != LiteralValue::Kind::Float) {
            return std::nullopt;
        }

        double value = -operand.floating;

        if (instruction.type.kind == TypeKind::F32) {
            value = static_cast<double>(static_cast<float>(value));
        }

        LiteralValue result;
        result.kind = LiteralValue::Kind::Float;
        result.floating = value;
        return result;
    }

    if (!types::is_signed_integer(instruction.type.kind)) {
        return std::nullopt;
    }

    const auto integer = to_integer(instruction.type.kind, operand);

    if (!integer.has_value()) {
        return std::nullopt;
    }

    const types::ArithmeticResult folded = types::checked_negate(
        instruction.type.kind,
        *integer
    );

    if (!folded.ok) {
        return std::nullopt;
    }

    return from_integer(instruction.type.kind, folded.value);
}

[[nodiscard]] bool is_arithmetic(lexer::TokenType op) {
    return op == lexer::TokenType::Plus ||
           op == lexer::TokenType::Minus ||
           op == lexer::TokenType::Star ||
           op == lexer::TokenType::Slash ||
           op == lexer::TokenType::Percent;
}

[[nodiscard]] bool is_relational(lexer::TokenType op) {
    return op == lexer::TokenType::Less ||
           op == lexer::TokenType::LessEqual ||
           op == lexer::TokenType::Greater ||
           op == lexer::TokenType::GreaterEqual;
}

[[nodiscard]] bool is_equality(lexer::TokenType op) {
    return op == lexer::TokenType::EqualEqual ||
           op == lexer::TokenType::BangEqual;
}

[[nodiscard]] bool is_logical(lexer::TokenType op) {
    return op == lexer::TokenType::AndAnd ||
           op == lexer::TokenType::OrOr;
}

[[nodiscard]] std::optional<LiteralValue> fold_integer_binary(
    const Instruction& instruction,
    TypeKind kind,
    const LiteralValue& left_literal,
    const LiteralValue& right_literal
) {

    if (is_relational(instruction.op) || is_equality(instruction.op)) {
        const auto left = to_integer(kind, left_literal);
        const auto right = to_integer(kind, right_literal);

        if (!left.has_value() || !right.has_value()) {
            return std::nullopt;
        }

        const bool is_unsigned = types::is_unsigned_integer(kind);
        bool comparison = false;

        if (is_unsigned) {
            const std::uint64_t a = left->is_unsigned
                ? left->unsigned_value
                : static_cast<std::uint64_t>(left->signed_value);
            const std::uint64_t b = right->is_unsigned
                ? right->unsigned_value
                : static_cast<std::uint64_t>(right->signed_value);

            switch (instruction.op) {
                case lexer::TokenType::Less: comparison = a < b; break;
                case lexer::TokenType::LessEqual: comparison = a <= b; break;
                case lexer::TokenType::Greater: comparison = a > b; break;
                case lexer::TokenType::GreaterEqual: comparison = a >= b; break;
                case lexer::TokenType::EqualEqual: comparison = a == b; break;
                case lexer::TokenType::BangEqual: comparison = a != b; break;
                default: return std::nullopt;
            }
        } else {
            const std::int64_t a = left->is_unsigned
                ? static_cast<std::int64_t>(left->unsigned_value)
                : left->signed_value;
            const std::int64_t b = right->is_unsigned
                ? static_cast<std::int64_t>(right->unsigned_value)
                : right->signed_value;

            switch (instruction.op) {
                case lexer::TokenType::Less: comparison = a < b; break;
                case lexer::TokenType::LessEqual: comparison = a <= b; break;
                case lexer::TokenType::Greater: comparison = a > b; break;
                case lexer::TokenType::GreaterEqual: comparison = a >= b; break;
                case lexer::TokenType::EqualEqual: comparison = a == b; break;
                case lexer::TokenType::BangEqual: comparison = a != b; break;
                default: return std::nullopt;
            }
        }

        LiteralValue result;
        result.kind = LiteralValue::Kind::Bool;
        result.boolean = comparison;
        return result;
    }

    if (!is_arithmetic(instruction.op)) {
        return std::nullopt;
    }

    const auto left = to_integer(kind, left_literal);
    const auto right = to_integer(kind, right_literal);

    if (!left.has_value() || !right.has_value()) {
        return std::nullopt;
    }

    types::ArithmeticResult folded;

    switch (instruction.op) {
        case lexer::TokenType::Plus:
            folded = types::checked_add(kind, *left, *right);
            break;
        case lexer::TokenType::Minus:
            folded = types::checked_subtract(kind, *left, *right);
            break;
        case lexer::TokenType::Star:
            folded = types::checked_multiply(kind, *left, *right);
            break;
        case lexer::TokenType::Slash:
            folded = types::checked_divide(kind, *left, *right);
            break;
        case lexer::TokenType::Percent:
            folded = types::checked_remainder(kind, *left, *right);
            break;
        default:
            return std::nullopt;
    }

    if (!folded.ok) {
        return std::nullopt;
    }

    return from_integer(kind, folded.value);
}

[[nodiscard]] std::optional<LiteralValue> fold_float_binary(
    const Instruction& instruction,
    TypeKind kind,
    const LiteralValue& left_literal,
    const LiteralValue& right_literal
) {
    if (left_literal.kind != LiteralValue::Kind::Float ||
        right_literal.kind != LiteralValue::Kind::Float) {
        return std::nullopt;
    }

    const bool single_precision = kind == TypeKind::F32;
    const double left = single_precision
        ? static_cast<double>(static_cast<float>(left_literal.floating))
        : left_literal.floating;
    const double right = single_precision
        ? static_cast<double>(static_cast<float>(right_literal.floating))
        : right_literal.floating;

    if (is_relational(instruction.op) || is_equality(instruction.op)) {
        bool comparison = false;

        switch (instruction.op) {
            case lexer::TokenType::Less: comparison = left < right; break;
            case lexer::TokenType::LessEqual: comparison = left <= right; break;
            case lexer::TokenType::Greater: comparison = left > right; break;
            case lexer::TokenType::GreaterEqual: comparison = left >= right; break;
            case lexer::TokenType::EqualEqual: comparison = left == right; break;
            case lexer::TokenType::BangEqual: comparison = left != right; break;
            default: return std::nullopt;
        }

        LiteralValue result;
        result.kind = LiteralValue::Kind::Bool;
        result.boolean = comparison;
        return result;
    }

    if (!is_arithmetic(instruction.op) ||
        instruction.op == lexer::TokenType::Percent) {
        return std::nullopt;
    }

    double value = 0.0;

    switch (instruction.op) {
        case lexer::TokenType::Plus: value = left + right; break;
        case lexer::TokenType::Minus: value = left - right; break;
        case lexer::TokenType::Star: value = left * right; break;
        case lexer::TokenType::Slash: value = left / right; break;
        default: return std::nullopt;
    }

    if (single_precision) {
        value = static_cast<double>(static_cast<float>(value));
    }

    LiteralValue result;
    result.kind = LiteralValue::Kind::Float;
    result.floating = value;
    return result;
}

[[nodiscard]] std::optional<LiteralValue> fold_binary(
    const Instruction& instruction,
    TypeKind operand_type,
    const LiteralValue& left,
    const LiteralValue& right
) {
    if (types::is_integer(operand_type)) {
        return fold_integer_binary(instruction, operand_type, left, right);
    }

    if (types::is_float(operand_type)) {
        return fold_float_binary(instruction, operand_type, left, right);
    }

    if (is_logical(instruction.op)) {
        if (instruction.type.kind != TypeKind::Bool ||
            left.kind != LiteralValue::Kind::Bool ||
            right.kind != LiteralValue::Kind::Bool) {
            return std::nullopt;
        }

        LiteralValue result;
        result.kind = LiteralValue::Kind::Bool;
        result.boolean = instruction.op == lexer::TokenType::AndAnd
            ? left.boolean && right.boolean
            : left.boolean || right.boolean;
        return result;
    }

    if (is_equality(instruction.op)) {
        LiteralValue result;
        result.kind = LiteralValue::Kind::Bool;

        if (left.kind == LiteralValue::Kind::Bool &&
            right.kind == LiteralValue::Kind::Bool) {
            result.boolean = instruction.op == lexer::TokenType::EqualEqual
                ? left.boolean == right.boolean
                : left.boolean != right.boolean;
            return result;
        }

        if (left.kind == LiteralValue::Kind::String &&
            right.kind == LiteralValue::Kind::String) {
            result.boolean = instruction.op == lexer::TokenType::EqualEqual
                ? left.string == right.string
                : left.string != right.string;
            return result;
        }
    }

    return std::nullopt;
}

bool fold_constants(Function& function) {
    bool changed = false;
    std::map<ValueId, LiteralValue> constants;

    for (auto& block : function.blocks) {
        for (auto& instruction : block.instructions) {
            if (instruction.kind == InstructionKind::Constant) {
                if (instruction.has_result()) {
                    constants[instruction.result] = instruction.literal;
                }
                continue;
            }

            if (!instruction.has_result()) {
                continue;
            }

            std::optional<LiteralValue> folded;

            if (instruction.kind == InstructionKind::Unary &&
                instruction.operands.size() == 1) {
                const auto operand = constants.find(instruction.operands[0]);

                if (operand != constants.end()) {
                    folded = fold_unary(instruction, operand->second);
                }
            } else if (instruction.kind == InstructionKind::Binary &&
                       instruction.operands.size() == 2) {
                const auto left = constants.find(instruction.operands[0]);
                const auto right = constants.find(instruction.operands[1]);

                if (left != constants.end() && right != constants.end()) {
                    folded = fold_binary(
                        instruction,
                        function.value_type(instruction.operands[0]).kind,
                        left->second,
                        right->second
                    );
                }
            }

            if (!folded.has_value()) {
                continue;
            }

            instruction.kind = InstructionKind::Constant;
            instruction.literal = *folded;
            instruction.op = lexer::TokenType::Invalid;
            instruction.operands.clear();
            instruction.incoming.clear();
            constants[instruction.result] = *folded;
            changed = true;
        }
    }

    return changed;
}

bool eliminate_dead_instructions(Function& function) {
    struct Definition {
        BlockId block = invalid_block;
        std::size_t index = 0;
    };

    std::map<ValueId, Definition> definitions;

    for (const auto& block : function.blocks) {
        for (std::size_t index = 0; index < block.instructions.size(); ++index) {
            const Instruction& instruction = block.instructions[index];

            if (instruction.has_result()) {
                definitions[instruction.result] = Definition{block.id, index};
            }
        }
    }

    std::set<ValueId> live;
    std::vector<ValueId> worklist;

    auto mark = [&](ValueId value) {
        if (value != invalid_value && live.insert(value).second) {
            worklist.push_back(value);
        }
    };

    for (const auto& block : function.blocks) {
        if (block.terminator.kind == TerminatorKind::ConditionalBranch ||
            block.terminator.kind == TerminatorKind::ConditionalTrap) {
            mark(block.terminator.condition);
        }

        if (block.terminator.kind == TerminatorKind::Return) {
            mark(block.terminator.value);
        }
    }

    for (const auto& block : function.blocks) {
        for (const auto& instruction : block.instructions) {
            if (!is_removable(instruction)) {
                for (const ValueId operand : instruction.operands) {
                    mark(operand);
                }
            }
        }
    }

    while (!worklist.empty()) {
        const ValueId value = worklist.back();
        worklist.pop_back();

        const auto definition = definitions.find(value);

        if (definition == definitions.end()) {
            continue;
        }

        const Instruction& instruction =
            function.blocks[definition->second.block]
                .instructions[definition->second.index];

        for (const ValueId operand : instruction.operands) {
            mark(operand);
        }

        if (instruction.kind == InstructionKind::Phi) {
            for (const auto& incoming : instruction.incoming) {
                mark(incoming.value);
            }
        }
    }

    bool changed = false;

    for (auto& block : function.blocks) {
        std::vector<Instruction> kept;
        kept.reserve(block.instructions.size());

        for (auto& instruction : block.instructions) {
            const bool removable = is_removable(instruction);
            const bool used = instruction.has_result() &&
                              live.find(instruction.result) != live.end();

            if (removable && !used) {
                changed = true;
                continue;
            }

            kept.push_back(std::move(instruction));
        }

        block.instructions = std::move(kept);
    }

    return changed;
}

[[nodiscard]] ValueId resolve_value(
    ValueId value,
    const std::map<ValueId, ValueId>& replacements
) {
    std::set<ValueId> seen;

    while (true) {
        const auto replacement = replacements.find(value);

        if (replacement == replacements.end() || !seen.insert(value).second) {
            return value;
        }

        value = replacement->second;
    }
}

void replace_uses(
    Function& function,
    const std::map<ValueId, ValueId>& replacements
) {
    for (auto& block : function.blocks) {
        for (auto& instruction : block.instructions) {
            for (auto& operand : instruction.operands) {
                operand = resolve_value(operand, replacements);
            }

            for (auto& incoming : instruction.incoming) {
                incoming.value = resolve_value(incoming.value, replacements);
            }
        }

        block.terminator.condition = resolve_value(
            block.terminator.condition,
            replacements
        );
        block.terminator.value = resolve_value(
            block.terminator.value,
            replacements
        );
    }
}

bool simplify_phis(Function& function) {
    bool changed = false;

    while (true) {
        std::map<ValueId, ValueId> replacements;

        for (const auto& block : function.blocks) {
            for (const auto& instruction : block.instructions) {
                if (instruction.kind != InstructionKind::Phi ||
                    !instruction.has_result() ||
                    instruction.incoming.empty()) {
                    continue;
                }

                ValueId first = invalid_value;
                bool have_value = false;
                bool uniform = true;

                for (const auto& incoming : instruction.incoming) {
                    const ValueId value = resolve_value(
                        incoming.value,
                        replacements
                    );

                    if (value == instruction.result) {
                        continue;
                    }

                    if (!have_value) {
                        first = value;
                        have_value = true;
                    } else if (value != first) {
                        uniform = false;
                        break;
                    }
                }

                if (have_value && uniform && first != instruction.result) {
                    replacements[instruction.result] = first;
                }
            }
        }

        if (replacements.empty()) {
            break;
        }

        for (auto& [result, value] : replacements) {
            (void)result;
            value = resolve_value(value, replacements);
        }

        replace_uses(function, replacements);

        for (auto& block : function.blocks) {
            std::vector<Instruction> kept;
            kept.reserve(block.instructions.size());

            for (auto& instruction : block.instructions) {
                if (instruction.kind == InstructionKind::Phi &&
                    instruction.has_result() &&
                    replacements.find(instruction.result) != replacements.end()) {
                    continue;
                }

                kept.push_back(std::move(instruction));
            }

            block.instructions = std::move(kept);
        }

        changed = true;
    }

    return changed;
}

bool simplify_cfg(Function& function) {
    std::map<ValueId, bool> boolean_constants;

    for (const auto& block : function.blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind == InstructionKind::Constant &&
                instruction.has_result() &&
                instruction.literal.kind == LiteralValue::Kind::Bool) {
                boolean_constants[instruction.result] =
                    instruction.literal.boolean;
            }
        }
    }

    bool changed = false;

    for (auto& block : function.blocks) {
        Terminator& terminator = block.terminator;

        if (terminator.kind == TerminatorKind::ConditionalTrap) {
            const auto constant = boolean_constants.find(terminator.condition);

            if (constant != boolean_constants.end() && constant->second) {
                terminator.kind = TerminatorKind::Branch;
                terminator.condition = invalid_value;
                terminator.symbol.clear();
                changed = true;
            }

            continue;
        }

        if (terminator.kind != TerminatorKind::ConditionalBranch) {
            continue;
        }

        if (terminator.target == terminator.false_target) {
            terminator.kind = TerminatorKind::Branch;
            terminator.condition = invalid_value;
            terminator.false_target = invalid_block;
            changed = true;
            continue;
        }

        const auto constant = boolean_constants.find(terminator.condition);

        if (constant == boolean_constants.end()) {
            continue;
        }

        terminator.target = constant->second
            ? terminator.target
            : terminator.false_target;
        terminator.kind = TerminatorKind::Branch;
        terminator.condition = invalid_value;
        terminator.false_target = invalid_block;
        changed = true;
    }

    return changed;
}

bool bypass_empty_blocks(Function& function) {
    bool changed = false;

    while (true) {
        std::vector<std::vector<BlockId>> predecessors(function.blocks.size());

        for (const auto& block : function.blocks) {
            const Terminator& terminator = block.terminator;

            if ((terminator.kind == TerminatorKind::Branch ||
                 terminator.kind == TerminatorKind::ConditionalTrap) &&
                terminator.target < predecessors.size()) {
                predecessors[terminator.target].push_back(block.id);
            } else if (terminator.kind == TerminatorKind::ConditionalBranch) {
                if (terminator.target < predecessors.size()) {
                    predecessors[terminator.target].push_back(block.id);
                }

                if (terminator.false_target < predecessors.size()) {
                    predecessors[terminator.false_target].push_back(block.id);
                }
            }
        }

        bool applied = false;

        for (auto& block : function.blocks) {
            if (block.id == function.entry ||
                !block.instructions.empty() ||
                block.terminator.kind != TerminatorKind::Branch ||
                block.terminator.target >= function.blocks.size() ||
                block.terminator.target == block.id ||
                predecessors[block.id].size() != 1) {
                continue;
            }

            const BlockId predecessor = predecessors[block.id].front();
            const BlockId target = block.terminator.target;

            if (predecessor == block.id || predecessor == target) {
                continue;
            }

            Terminator& predecessor_terminator =
                function.blocks[predecessor].terminator;

            if (predecessor_terminator.target == target ||
                (predecessor_terminator.kind ==
                     TerminatorKind::ConditionalBranch &&
                 predecessor_terminator.false_target == target)) {
                continue;
            }

            if (predecessor_terminator.target == block.id) {
                predecessor_terminator.target = target;
            }

            if (predecessor_terminator.kind ==
                    TerminatorKind::ConditionalBranch &&
                predecessor_terminator.false_target == block.id) {
                predecessor_terminator.false_target = target;
            }

            for (auto& instruction : function.blocks[target].instructions) {
                if (instruction.kind != InstructionKind::Phi) {
                    continue;
                }

                for (auto& incoming : instruction.incoming) {
                    if (incoming.block == block.id) {
                        incoming.block = predecessor;
                    }
                }
            }

            changed = true;
            applied = true;
            break;
        }

        if (!applied) {
            break;
        }
    }

    return changed;
}

bool remove_unreachable_blocks(Function& function) {
    if (function.blocks.empty()) {
        return false;
    }

    std::vector<bool> reachable(function.blocks.size(), false);
    std::vector<BlockId> worklist;

    if (function.entry < function.blocks.size()) {
        reachable[function.entry] = true;
        worklist.push_back(function.entry);
    }

    auto add = [&](BlockId block) {
        if (block < function.blocks.size() && !reachable[block]) {
            reachable[block] = true;
            worklist.push_back(block);
        }
    };

    while (!worklist.empty()) {
        const BlockId block = worklist.back();
        worklist.pop_back();

        if (block >= function.blocks.size()) {
            continue;
        }

        const Terminator& terminator = function.blocks[block].terminator;

        if (terminator.kind == TerminatorKind::Branch ||
            terminator.kind == TerminatorKind::ConditionalTrap) {
            add(terminator.target);
        } else if (terminator.kind == TerminatorKind::ConditionalBranch) {
            add(terminator.target);
            add(terminator.false_target);
        }
    }

    bool all_reachable = true;

    for (const bool value : reachable) {
        all_reachable = all_reachable && value;
    }

    if (all_reachable) {
        return false;
    }

    std::vector<BlockId> remap(function.blocks.size(), invalid_block);
    BlockId next = 0;

    for (std::size_t index = 0; index < function.blocks.size(); ++index) {
        if (reachable[index]) {
            remap[index] = next++;
        }
    }

    std::vector<BasicBlock> kept;
    kept.reserve(next);

    for (std::size_t index = 0; index < function.blocks.size(); ++index) {
        if (!reachable[index]) {
            continue;
        }

        BasicBlock block = std::move(function.blocks[index]);
        block.id = remap[index];
        kept.push_back(std::move(block));
    }

    for (auto& block : kept) {
        Terminator& terminator = block.terminator;

        if (terminator.target != invalid_block) {
            terminator.target = terminator.target < remap.size()
                ? remap[terminator.target]
                : invalid_block;
        }

        if (terminator.false_target != invalid_block) {
            terminator.false_target = terminator.false_target < remap.size()
                ? remap[terminator.false_target]
                : invalid_block;
        }

        for (auto& instruction : block.instructions) {
            if (instruction.kind != InstructionKind::Phi) {
                continue;
            }

            std::vector<PhiIncoming> incoming;
            incoming.reserve(instruction.incoming.size());

            for (const auto& edge : instruction.incoming) {
                if (edge.block < remap.size() &&
                    remap[edge.block] != invalid_block) {
                    incoming.push_back(PhiIncoming{
                        edge.value,
                        remap[edge.block]
                    });
                }
            }

            instruction.incoming = std::move(incoming);
        }
    }

    if (function.entry < remap.size()) {
        function.entry = remap[function.entry];
    }

    function.blocks = std::move(kept);
    return true;
}

struct CseKey {
    InstructionKind kind = InstructionKind::Constant;
    lexer::TokenType op = lexer::TokenType::Invalid;
    TypeKind type = TypeKind::Invalid;
    std::vector<ValueId> operands;

    [[nodiscard]] bool operator<(const CseKey& other) const {
        return std::tie(kind, op, type, operands) <
               std::tie(other.kind, other.op, other.type, other.operands);
    }
};

bool eliminate_common_subexpressions(Function& function) {
    bool changed = false;
    std::map<ValueId, ValueId> replacements;

    for (auto& block : function.blocks) {
        std::map<CseKey, ValueId> available;
        std::vector<Instruction> kept;
        kept.reserve(block.instructions.size());

        for (auto& instruction : block.instructions) {
            if (instruction.kind != InstructionKind::Unary &&
                instruction.kind != InstructionKind::Binary) {
                kept.push_back(std::move(instruction));
                continue;
            }

            if (!instruction.has_result()) {
                kept.push_back(std::move(instruction));
                continue;
            }

            for (auto& operand : instruction.operands) {
                operand = resolve_value(operand, replacements);
            }

            CseKey key;
            key.kind = instruction.kind;
            key.op = instruction.op;
            key.type = instruction.type.kind;
            key.operands = instruction.operands;

            const auto existing = available.find(key);

            if (existing != available.end()) {
                replacements[instruction.result] = existing->second;
                changed = true;
                continue;
            }

            available.emplace(std::move(key), instruction.result);
            kept.push_back(std::move(instruction));
        }

        block.instructions = std::move(kept);
    }

    if (changed) {
        replace_uses(function, replacements);
    }

    return changed;
}

} // namespace

OptimizationResult optimize_module(
    Module module,
    const OptimizationOptions& options
) {
    OptimizationResult result;
    result.module = std::move(module);

    const ValidationOptions validation_options{options.limits};

    const auto validate = [&]() {
        ValidationResult validation = validate_module(
            result.module,
            validation_options
        );

        if (validation.ok) {
            return true;
        }

        result.ok = false;
        result.diagnostics = std::move(validation.diagnostics);
        return false;
    };

    const auto run_function_pass = [&](
        bool enabled,
        auto&& pass,
        bool& iteration_changed
    ) {
        if (!enabled) {
            return true;
        }

        bool changed = false;

        for (auto& function : result.module.functions) {
            changed = pass(function) || changed;
        }

        if (!changed) {
            return true;
        }

        iteration_changed = true;
        result.changed = true;
        return validate();
    };

    if (!validate()) {
        return result;
    }

    for (std::size_t iteration = 0;
         iteration < options.max_iterations;
         ++iteration) {
        bool iteration_changed = false;

        if (!run_function_pass(
                options.constant_folding,
                [](Function& function) { return fold_constants(function); },
                iteration_changed
            ) ||
            !run_function_pass(
                options.copy_propagation,
                [](Function& function) { return simplify_phis(function); },
                iteration_changed
            ) ||
            !run_function_pass(
                options.common_subexpression_elimination,
                [](Function& function) {
                    return eliminate_common_subexpressions(function);
                },
                iteration_changed
            ) ||
            !run_function_pass(
                options.cfg_simplification,
                [](Function& function) {
                    bool changed = simplify_cfg(function);
                    changed = bypass_empty_blocks(function) || changed;
                    changed = remove_unreachable_blocks(function) || changed;
                    return changed;
                },
                iteration_changed
            ) ||
            !run_function_pass(
                options.dead_block_elimination,
                [](Function& function) {
                    return remove_unreachable_blocks(function);
                },
                iteration_changed
            ) ||
            !run_function_pass(
                options.dead_code_elimination,
                [](Function& function) {
                    return eliminate_dead_instructions(function);
                },
                iteration_changed
            )) {
            return result;
        }

        if (!iteration_changed) {
            break;
        }
    }

    return result;
}

} // namespace saofara::ir
