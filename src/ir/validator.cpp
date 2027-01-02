#include "saofara/ir/validator.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::ir {

namespace {

[[nodiscard]] bool is_string_kind(TypeKind kind) noexcept {
    return kind == TypeKind::Str || types::is_reference(kind);
}

class Validator {
public:
    explicit Validator(
        const Module& module,
        const ValidationOptions& options
    )
        : module_(module),
          limits_(options.limits) {
        for (const auto& global : module_.globals) {
            globals_.emplace(global.name, &global);
        }

        for (const auto& function : module_.functions) {
            functions_.emplace(function.name, &function);
        }
    }

    [[nodiscard]] ValidationResult run() {
        if (!validate_resource_limits()) {
            ValidationResult result;
            result.ok = false;
            result.diagnostics = std::move(diagnostics_);
            return result;
        }

        validate_module_header();

        for (const auto& function : module_.functions) {
            validate_function(function);
        }

        ValidationResult result;
        result.ok = diagnostics_.empty();
        result.diagnostics = std::move(diagnostics_);
        return result;
    }

private:
    struct Definition {
        BlockId block = invalid_block;
        int index = -1;
    };

    const Module& module_;
    support::ResourceLimits limits_;
    std::vector<diagnostics::Diagnostic> diagnostics_;
    std::map<std::string, const Global*> globals_;
    std::map<std::string, const Function*> functions_;

    void error(
        std::string_view message,
        support::SourceSpan span,
        std::string_view explanation,
        std::string_view code = diagnostics::ir_codes::invalid_module
    ) {
        diagnostics_.push_back(diagnostics::make_diagnostic(
            code,
            diagnostics::Severity::Error,
            diagnostics::Phase::Verification,
            message,
            module_.source_name,
            span,
            explanation
        ));
    }

    [[nodiscard]] bool valid_struct_field_type(
        const Type& type,
        std::size_t depth
    ) const {
        if (type.kind == TypeKind::Invalid ||
            type.kind == TypeKind::Str ||
            types::is_reference(type.kind)) {
            return false;
        }

        if (type.kind == TypeKind::Tuple || type.kind == TypeKind::Array ||
            type.kind == TypeKind::Struct ||
            type.kind == TypeKind::Enum) {
            if (!valid_type(type, depth)) {
                return false;
            }

            for (const Type& element : type.elements) {
                if (!valid_struct_field_type(element, depth + 1)) {
                    return false;
                }
            }

            return true;
        }

        return types::is_copyable(type.kind);
    }

    [[nodiscard]] const EnumDefinition* find_enum(
        std::string_view name
    ) const {
        for (const auto& definition : module_.enums) {
            if (definition.name == name) {
                return &definition;
            }
        }
        return nullptr;
    }

    [[nodiscard]] bool valid_type(
        const Type& type,
        std::size_t depth = 0
    ) const {
        if (depth > limits_.max_parse_depth) {
            return false;
        }

        if (type.kind == TypeKind::Enum) {
            const EnumDefinition* definition = find_enum(type.enum_name);
            return definition != nullptr && !definition->variants.empty() &&
                   type.elements.empty() && type.field_names.empty();
        }

        if (type.kind == TypeKind::Struct) {
            if (type.struct_name.empty() || type.elements.empty() ||
                type.field_names.size() != type.elements.size()) {
                return false;
            }

            std::set<std::string> fields;

            for (const auto& name : type.field_names) {
                if (!fields.insert(name).second) {
                    return false;
                }
            }

            for (const Type& field : type.elements) {
                if (!valid_struct_field_type(field, depth + 1)) {
                    return false;
                }
            }

            return true;
        }

        if (type.kind == TypeKind::Array) {
            return type.array_length > 0 &&
                   type.elements.size() == 1 &&
                   valid_type(type.elements[0], depth + 1);
        }

        if (type.kind != TypeKind::Tuple) {
            return types::is_primitive(type.kind);
        }

        if (type.elements.size() < 2) {
            return false;
        }

        for (const Type& element : type.elements) {
            if (!valid_type(element, depth + 1)) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]] bool validate_resource_limits() {
        if (module_.functions.size() > limits_.max_ir_functions) {
            error(
                "IR function count exceeds the configured limit",
                support::SourceSpan{},
                "Reduce the module size or raise the configurable IR limit.",
                diagnostics::ir_codes::resource_limit
            );
            return false;
        }

        std::size_t blocks = 0;
        std::size_t values = 0;
        std::size_t instructions = 0;

        for (const auto& function : module_.functions) {
            if (function.blocks.size() >
                limits_.max_ir_blocks - blocks) {
                error(
                    "IR block count exceeds the configured limit",
                    function.blocks.empty()
                        ? support::SourceSpan{}
                        : function.blocks.front().span,
                    "Reduce the module size or raise the configurable IR "
                    "limit.",
                    diagnostics::ir_codes::resource_limit
                );
                return false;
            }

            blocks += function.blocks.size();

            if (function.value_types.size() >
                limits_.max_ir_values - values) {
                error(
                    "IR value count exceeds the configured limit",
                    function.blocks.empty()
                        ? support::SourceSpan{}
                        : function.blocks.front().span,
                    "Reduce the module size or raise the configurable IR "
                    "limit.",
                    diagnostics::ir_codes::resource_limit
                );
                return false;
            }

            values += function.value_types.size();

            for (const auto& block : function.blocks) {
                if (block.instructions.size() >
                    limits_.max_ir_instructions - instructions) {
                    error(
                        "IR instruction count exceeds the configured limit",
                        block.span,
                        "Reduce the module size or raise the configurable IR "
                        "limit.",
                        diagnostics::ir_codes::resource_limit
                    );
                    return false;
                }

                instructions += block.instructions.size();
            }
        }

        return true;
    }

    void validate_module_header() {
        std::set<std::string> enum_names;

        for (const auto& definition : module_.enums) {
            if (definition.name.empty() ||
                !enum_names.insert(definition.name).second) {
                error(
                    "enum definition has an empty or duplicate name",
                    definition.span,
                    "Enum names must be non-empty and unique within a module."
                );
            }

            if (definition.variants.empty()) {
                error(
                    "enum '" + definition.name + "' has no variants",
                    definition.span,
                    "Every enum must declare at least one variant."
                );
            }

            std::set<std::string> variant_names;
            for (const auto& variant : definition.variants) {
                if (variant.name.empty() ||
                    !variant_names.insert(variant.name).second) {
                    error(
                        "enum '" + definition.name +
                            "' has an empty or duplicate variant name",
                        variant.span,
                        "Variant names must be non-empty and unique within an enum."
                    );
                }

                for (const Type& payload : variant.payload_types) {
                    if (!valid_type(payload) ||
                        payload.kind == TypeKind::Str ||
                        types::is_reference(payload.kind)) {
                        error(
                            "enum variant has an unsupported payload type",
                            variant.span,
                            "The initial SAO-IR enum subset permits valid copyable "
                            "payload types only."
                        );
                    }
                }
            }
        }

        std::set<std::string> global_names;
        std::set<std::string> function_names;

        for (const auto& global : module_.globals) {
            if (!global_names.insert(global.name).second) {
                error(
                    "duplicate global '" + global.name + "'",
                    global.span,
                    "IR global names must be unique within a module."
                );
            }

            const bool valid_global_type =
                types::is_primitive(global.type.kind) ||
                (global.type.kind == TypeKind::Enum &&
                 valid_type(global.type));
            if (!valid_global_type) {
                error(
                    "global '" + global.name + "' has an invalid type",
                    global.span,
                    "IR globals must use a primitive type or a declared enum type."
                );
            }
        }

        for (const auto& function : module_.functions) {
            const support::SourceSpan span =
                function.blocks.empty() ? support::SourceSpan{}
                                        : function.blocks.front().span;

            if (!function_names.insert(function.name).second) {
                error(
                    "duplicate function '" + function.name + "'",
                    span,
                    "IR function names must be unique within a module."
                );
            }

            if (function.return_type.kind != TypeKind::Unit &&
                !valid_type(function.return_type)) {
                error(
                    "function '" + function.name + "' has an invalid return type",
                    span,
                    "IR function return types must be primitive, aggregate or "
                    "unit."
                );
            }
        }
    }

    void validate_function(const Function& function) {
        if (function.blocks.empty()) {
            error(
                "function '" + function.name + "' has no basic blocks",
                support::SourceSpan{},
                "Every IR function must contain an entry block."
            );
            return;
        }

        if (function.entry >= function.blocks.size()) {
            error(
                "function '" + function.name + "' has an invalid entry block",
                function.blocks.front().span,
                "The entry block must exist in the function."
            );
            return;
        }

        std::vector<std::vector<BlockId>> predecessors(function.blocks.size());

        for (std::size_t index = 0; index < function.blocks.size(); ++index) {
            const BasicBlock& block = function.blocks[index];

            if (block.id != index) {
                error(
                    "block identifier does not match its position in function '" +
                        function.name + "'",
                    block.span,
                    "Block identifiers must be contiguous and match their vector "
                    "position."
                );
            }

            if (block.terminator.kind == TerminatorKind::None) {
                error(
                    "block '" + block.name + "' has no terminator",
                    block.span,
                    "Every basic block must end with exactly one terminator."
                );
            }

            const Terminator& terminator = block.terminator;

            if (terminator.kind == TerminatorKind::Branch ||
                terminator.kind == TerminatorKind::ConditionalBranch ||
                terminator.kind == TerminatorKind::ConditionalTrap) {
                if (terminator.target >= function.blocks.size()) {
                    error(
                        "block '" + block.name + "' branches to an invalid target",
                        terminator.span,
                        "Every branch target must refer to a block in the same "
                        "function."
                    );
                } else {
                    predecessors[terminator.target].push_back(block.id);
                }

                if (terminator.kind == TerminatorKind::ConditionalBranch) {
                    if (terminator.false_target >= function.blocks.size()) {
                        error(
                            "block '" + block.name +
                                "' has an invalid false branch target",
                            terminator.span,
                            "Every conditional branch target must refer to a block "
                            "in the same function."
                        );
                    } else {
                        predecessors[terminator.false_target].push_back(block.id);
                    }
                }
            }
        }

        std::vector<bool> reachable(function.blocks.size(), false);
        std::vector<BlockId> pending{function.entry};
        reachable[function.entry] = true;

        while (!pending.empty()) {
            const BlockId current = pending.back();
            pending.pop_back();
            const Terminator& terminator = function.blocks[current].terminator;

            if ((terminator.kind == TerminatorKind::Branch ||
                 terminator.kind == TerminatorKind::ConditionalTrap) &&
                terminator.target < function.blocks.size() &&
                !reachable[terminator.target]) {
                reachable[terminator.target] = true;
                pending.push_back(terminator.target);
            }

            if (terminator.kind == TerminatorKind::ConditionalBranch) {
                if (terminator.target < function.blocks.size() &&
                    !reachable[terminator.target]) {
                    reachable[terminator.target] = true;
                    pending.push_back(terminator.target);
                }

                if (terminator.false_target < function.blocks.size() &&
                    !reachable[terminator.false_target]) {
                    reachable[terminator.false_target] = true;
                    pending.push_back(terminator.false_target);
                }
            }
        }

        for (std::size_t index = 0; index < function.blocks.size(); ++index) {
            if (!reachable[index]) {
                error(
                    "block '" + function.blocks[index].name +
                        "' is unreachable from the entry block",
                    function.blocks[index].span,
                    "Unreachable blocks must be removed or explicitly modeled."
                );
            }
        }

        std::vector<std::set<BlockId>> dominators(function.blocks.size());
        std::set<BlockId> all_blocks;

        for (std::size_t index = 0; index < function.blocks.size(); ++index) {
            all_blocks.insert(static_cast<BlockId>(index));
        }

        dominators[function.entry] = {function.entry};

        for (std::size_t index = 0; index < function.blocks.size(); ++index) {
            if (index != function.entry) {
                dominators[index] = all_blocks;
            }
        }

        bool changed = true;

        while (changed) {
            changed = false;

            for (std::size_t index = 0; index < function.blocks.size(); ++index) {
                if (index == function.entry) {
                    continue;
                }

                std::set<BlockId> next;

                if (!predecessors[index].empty()) {
                    next = dominators[predecessors[index].front()];

                    for (std::size_t p = 1; p < predecessors[index].size(); ++p) {
                        std::set<BlockId> intersection;
                        const auto& other = dominators[predecessors[index][p]];

                        std::set_intersection(
                            next.begin(),
                            next.end(),
                            other.begin(),
                            other.end(),
                            std::inserter(intersection, intersection.begin())
                        );
                        next = std::move(intersection);
                    }
                }

                next.insert(static_cast<BlockId>(index));

                if (next != dominators[index]) {
                    dominators[index] = std::move(next);
                    changed = true;
                }
            }
        }

        std::vector<std::optional<Definition>> definitions(
            function.value_types.size()
        );

        for (const auto& parameter : function.parameters) {
            if (parameter.value >= function.value_types.size()) {
                error(
                    "function '" + function.name +
                        "' has a parameter with an invalid value identifier",
                    parameter.type.span,
                    "Parameter values must be registered in the function value "
                    "table."
                );
                continue;
            }

            if (!valid_type(parameter.type)) {
                error(
                    "parameter '" + parameter.name + "' has an invalid type",
                    parameter.type.span,
                    "IR parameters must use a primitive SAOFARA type."
                );
            }

            if (definitions[parameter.value].has_value()) {
                error(
                    "function '" + function.name +
                        "' has a duplicate parameter value",
                    parameter.type.span,
                    "Every value must have exactly one definition."
                );
            }

            definitions[parameter.value] = Definition{function.entry, -1};

            if (function.value_types[parameter.value] != parameter.type) {
                error(
                    "parameter '" + parameter.name + "' type does not match its value",
                    parameter.type.span,
                    "The parameter declaration and value table must agree."
                );
            }
        }

        for (std::size_t index = 0; index < function.value_types.size(); ++index) {
            if (!valid_type(function.value_types[index])) {
                error(
                    "function '" + function.name +
                        "' contains a value with an invalid type",
                    function.blocks.front().span,
                    "IR values must use a primitive SAOFARA type."
                );
            }
        }

        for (std::size_t block_index = 0;
             block_index < function.blocks.size();
             ++block_index) {
            const BasicBlock& block = function.blocks[block_index];

            for (std::size_t instruction_index = 0;
                 instruction_index < block.instructions.size();
                 ++instruction_index) {
                const Instruction& instruction = block.instructions[instruction_index];

                if (!instruction.has_result()) {
                    continue;
                }

                if (instruction.result >= function.value_types.size()) {
                    error(
                        "instruction in block '" + block.name +
                            "' has an invalid result value",
                        instruction.span,
                        "Instruction results must be registered in the function "
                        "value table."
                    );
                    continue;
                }

                if (definitions[instruction.result].has_value()) {
                    error(
                        "value defined more than once in function '" +
                            function.name + "'",
                        instruction.span,
                        "Every IR value must have exactly one definition."
                    );
                }

                definitions[instruction.result] = Definition{
                    block.id,
                    static_cast<int>(instruction_index)
                };

                if (function.value_types[instruction.result] != instruction.type) {
                    error(
                        "instruction result type does not match the value table",
                        instruction.span,
                        "Instruction and value types must agree."
                    );
                }
            }
        }

        auto check_use = [&](ValueId value, BlockId use_block, int use_index,
                             support::SourceSpan span, std::string_view context) {
            if (value >= definitions.size() ||
                !definitions[value].has_value()) {
                error(
                    "undefined value used in " + std::string(context),
                    span,
                    "Every operand must refer to a parameter or instruction "
                    "result defined in the same function."
                );
                return;
            }

            const Definition& definition = *definitions[value];

            if (definition.block == use_block) {
                if (definition.index >= use_index) {
                    error(
                        "value used before its definition in " +
                            std::string(context),
                        span,
                        "SSA values must be defined before they are used in a "
                        "basic block."
                    );
                }
                return;
            }

            if (use_block >= dominators.size() ||
                dominators[use_block].find(definition.block) ==
                    dominators[use_block].end()) {
                error(
                    "value does not dominate its use in " +
                        std::string(context),
                    span,
                    "A definition must dominate every block where its value is "
                    "used."
                );
            }
        };

        for (std::size_t block_index = 0;
             block_index < function.blocks.size();
             ++block_index) {
            const BasicBlock& block = function.blocks[block_index];
            bool saw_non_phi_instruction = false;

            for (std::size_t instruction_index = 0;
                 instruction_index < block.instructions.size();
                 ++instruction_index) {
                const Instruction& instruction = block.instructions[instruction_index];

                if (instruction.kind == InstructionKind::Phi) {
                    if (saw_non_phi_instruction) {
                        error(
                            "phi instruction appears after a non-phi instruction",
                            instruction.span,
                            "All phi instructions must form a contiguous prefix "
                            "of their basic block."
                        );
                    }
                } else {
                    saw_non_phi_instruction = true;
                }

                for (const ValueId operand : instruction.operands) {
                    check_use(
                        operand,
                        block.id,
                        static_cast<int>(instruction_index),
                        instruction.span,
                        "instruction operand"
                    );
                }

                switch (instruction.kind) {
                    case InstructionKind::Constant: {
                        if (!instruction.has_result()) {
                            error(
                                "constant instruction has no result",
                                instruction.span,
                                "Constant instructions must define a value."
                            );
                            break;
                        }

                        if (!valid_type(instruction.type)) {
                            error(
                                "constant instruction has an invalid type",
                                instruction.span,
                                "Constants must use a primitive SAOFARA type."
                            );
                            break;
                        }

                        switch (instruction.literal.kind) {
                            case LiteralValue::Kind::Bool:
                                if (instruction.type.kind != TypeKind::Bool) {
                                    error(
                                        "boolean constant has a non-boolean type",
                                        instruction.span,
                                        "Literal kind and instruction type must agree."
                                    );
                                }
                                break;
                            case LiteralValue::Kind::SignedInteger:
                                if (!types::is_signed_integer(instruction.type.kind)) {
                                    error(
                                        "signed integer constant has a non-signed type",
                                        instruction.span,
                                        "Literal kind and instruction type must agree."
                                    );
                                }
                                break;
                            case LiteralValue::Kind::UnsignedInteger:
                                if (!types::is_unsigned_integer(instruction.type.kind)) {
                                    error(
                                        "unsigned integer constant has a non-unsigned type",
                                        instruction.span,
                                        "Literal kind and instruction type must agree."
                                    );
                                }
                                break;
                            case LiteralValue::Kind::Float:
                                if (!types::is_float(instruction.type.kind)) {
                                    error(
                                        "floating-point constant has a non-floating type",
                                        instruction.span,
                                        "Literal kind and instruction type must agree."
                                    );
                                }
                                break;
                            case LiteralValue::Kind::String:
                                if (instruction.type.kind != TypeKind::Str) {
                                    error(
                                        "string constant has a non-string type",
                                        instruction.span,
                                        "Literal kind and instruction type must agree."
                                    );
                                }
                                break;
                            case LiteralValue::Kind::None:
                                error(
                                    "constant instruction has no literal value",
                                    instruction.span,
                                    "Constant instructions must carry a typed literal."
                                );
                                break;
                        }
                        break;
                    }
                    case InstructionKind::Unary: {
                        if (!instruction.has_result()) {
                            error(
                                "unary instruction has no result",
                                instruction.span,
                                "Unary instructions must define a value."
                            );
                            break;
                        }

                        if (instruction.operands.size() != 1) {
                            error(
                                "unary instruction has the wrong operand count",
                                instruction.span,
                                "Unary instructions consume exactly one operand."
                            );
                            break;
                        }

                        const Type operand =
                            function.value_type(instruction.operands[0]);

                        if (instruction.op == Operator::LogicalNot) {
                            if (operand.kind != TypeKind::Bool ||
                                instruction.type.kind != TypeKind::Bool) {
                                error(
                                    "logical not requires bool operands and result",
                                    instruction.span,
                                    "The ! operator is defined only for booleans."
                                );
                            }
                        } else if (instruction.op == Operator::Subtract) {
                            if (!types::is_signed_integer(operand.kind) &&
                                !types::is_float(operand.kind)) {
                                error(
                                    "unary minus requires a signed numeric operand",
                                    instruction.span,
                                    "Unsigned integers, booleans and strings cannot "
                                    "be negated."
                                );
                            }

                            if (instruction.type != operand) {
                                error(
                                    "unary minus result type does not match its operand",
                                    instruction.span,
                                    "Unary minus preserves the numeric type."
                                );
                            }
                        } else if (instruction.op == Operator::Borrow) {
                            if (operand.kind != TypeKind::Str ||
                                instruction.type.kind != TypeKind::StrRef) {
                                error(
                                    "borrow requires a str operand and produces "
                                    "an '&str'",
                                    instruction.span,
                                    "Mutable references are produced by "
                                    "'alloca.str' slots, not by unary borrow."
                                );
                            }
                        } else {
                            error(
                                "unsupported unary operator in IR",
                                instruction.span,
                                "The IR unary instruction received an unknown "
                                "operator."
                            );
                        }
                        break;
                    }
                    case InstructionKind::NumericCast: {
                        if (!instruction.has_result()) {
                            error(
                                "numeric cast instruction has no result",
                                instruction.span,
                                "Numeric cast instructions must define a value."
                            );
                            break;
                        }
                        if (instruction.operands.size() != 1) {
                            error(
                                "numeric cast instruction has the wrong operand count",
                                instruction.span,
                                "Numeric cast instructions consume exactly one operand."
                            );
                            break;
                        }
                        const Type source =
                            function.value_type(instruction.operands[0]);
                        if (!types::is_numeric(source.kind) ||
                            !types::is_numeric(instruction.type.kind)) {
                            error(
                                "numeric cast requires numeric source and result types",
                                instruction.span,
                                "Only integer and floating-point types may participate in an explicit numeric cast."
                            );
                        }
                        break;
                    }
                    case InstructionKind::Binary: {
                        if (!instruction.has_result()) {
                            error(
                                "binary instruction has no result",
                                instruction.span,
                                "Binary instructions must define a value."
                            );
                            break;
                        }

                        if (instruction.operands.size() != 2) {
                            error(
                                "binary instruction has the wrong operand count",
                                instruction.span,
                                "Binary instructions consume exactly two operands."
                            );
                            break;
                        }

                        const Type left =
                            function.value_type(instruction.operands[0]);
                        const Type right =
                            function.value_type(instruction.operands[1]);

                        const auto op = instruction.op;
                        const bool equality =
                            op == Operator::Equal ||
                            op == Operator::NotEqual;

                        if (left != right &&
                            !(equality && is_string_kind(left.kind) &&
                              is_string_kind(right.kind))) {
                            error(
                                "binary instruction operands have different types",
                                instruction.span,
                                "SAOFARA 0.1.0 does not permit implicit conversions."
                            );
                            break;
                        }

                        const bool arithmetic =
                            op == Operator::Add ||
                            op == Operator::Subtract ||
                            op == Operator::Multiply ||
                            op == Operator::Divide ||
                            op == Operator::Remainder;

                        if (arithmetic) {
                            if (!types::is_numeric(left.kind)) {
                                error(
                                    "arithmetic instruction has non-numeric operands",
                                    instruction.span,
                                    "Arithmetic is defined only for numeric types."
                                );
                            }

                            if (op == Operator::Remainder &&
                                !types::is_integer(left.kind)) {
                                error(
                                    "remainder instruction has non-integer operands",
                                    instruction.span,
                                    "The remainder operator is restricted to integers."
                                );
                            }

                            if (instruction.type != left) {
                                error(
                                    "arithmetic result type does not match its operands",
                                    instruction.span,
                                    "Arithmetic preserves the operand type."
                                );
                            }
                            break;
                        }

                        const bool relational =
                            op == Operator::Less ||
                            op == Operator::LessEqual ||
                            op == Operator::Greater ||
                            op == Operator::GreaterEqual;

                        if (relational) {
                            if (!types::is_numeric(left.kind)) {
                                error(
                                    "relational instruction has non-numeric operands",
                                    instruction.span,
                                    "Relational operators require numeric operands."
                                );
                            }

                            if (instruction.type.kind != TypeKind::Bool) {
                                error(
                                    "relational instruction does not produce bool",
                                    instruction.span,
                                    "Every comparison produces a boolean."
                                );
                            }
                            break;
                        }

                        if (equality) {
                            if (!types::is_numeric(left.kind) &&
                                left.kind != TypeKind::Bool &&
                                !is_string_kind(left.kind)) {
                                error(
                                    "equality instruction has unsupported operand types",
                                    instruction.span,
                                    "Equality is defined for numeric, boolean and "
                                    "string values."
                                );
                            }

                            if (instruction.type.kind != TypeKind::Bool) {
                                error(
                                    "equality instruction does not produce bool",
                                    instruction.span,
                                    "Every comparison produces a boolean."
                                );
                            }
                            break;
                        }

                        const bool logical =
                            op == Operator::LogicalAnd ||
                            op == Operator::LogicalOr;

                        if (logical) {
                            if (left.kind != TypeKind::Bool ||
                                instruction.type.kind != TypeKind::Bool) {
                                error(
                                    "logical instruction requires bool operands and result",
                                    instruction.span,
                                    "Logical operators are defined only for booleans."
                                );
                            }
                            break;
                        }

                        error(
                            "unsupported binary operator in IR",
                            instruction.span,
                            "The IR binary instruction received an unknown operator."
                        );
                        break;
                    }
                    case InstructionKind::Call: {
                        const auto callee = functions_.find(instruction.symbol);

                        if (callee == functions_.end()) {
                            const bool string_output =
                                instruction.symbol == "print" ||
                                instruction.symbol == "println";
                            const bool integer_output =
                                instruction.symbol == "print_i32";
                            if (!string_output && !integer_output) {
                                error(
                                    "call refers to unknown function '" +
                                        instruction.symbol + "'",
                                    instruction.span,
                                    "Every call target must exist in the module."
                                );
                                break;
                            }

                            const TypeKind expected_argument = string_output
                                ? TypeKind::StrRef : TypeKind::I32;
                            if (instruction.operands.size() != 1) {
                                error(
                                    "output builtin requires exactly one argument",
                                    instruction.span,
                                    "print/println accept &str; print_i32 accepts i32."
                                );
                                break;
                            }
                            const Type actual = function.value_type(
                                instruction.operands.front()
                            );
                            if (actual.kind != expected_argument) {
                                error(
                                    "output builtin argument has an invalid type",
                                    instruction.span,
                                    "The output builtin signature must match its declared type."
                                );
                            }
                            if (instruction.has_result() ||
                                instruction.type.kind != TypeKind::Unit) {
                                error(
                                    "output builtin must return unit",
                                    instruction.span,
                                    "Output builtins are side-effecting unit calls."
                                );
                            }
                            break;
                        }

                        if (instruction.operands.size() !=
                            callee->second->parameters.size()) {
                            error(
                                "call to '" + instruction.symbol +
                                    "' has the wrong argument count",
                                instruction.span,
                                "Argument count must match the callee signature."
                            );
                            break;
                        }

                        for (std::size_t index = 0;
                             index < instruction.operands.size();
                             ++index) {
                            if (function.value_type(instruction.operands[index]) !=
                                callee->second->parameters[index].type) {
                                error(
                                    "call argument type does not match parameter type",
                                    instruction.span,
                                    "Arguments must match the callee signature exactly."
                                );
                            }
                        }

                        if (callee->second->return_type.kind == TypeKind::Unit) {
                            if (instruction.has_result()) {
                                error(
                                    "unit call defines a result value",
                                    instruction.span,
                                    "Calls to unit functions must not produce a value."
                                );
                            }

                            if (instruction.type.kind != TypeKind::Unit) {
                                error(
                                    "unit call has a non-unit instruction type",
                                    instruction.span,
                                    "Unit calls must be typed as unit."
                                );
                            }
                        } else {
                            if (!instruction.has_result()) {
                                error(
                                    "non-unit call has no result",
                                    instruction.span,
                                    "Calls to non-unit functions must define a value."
                                );
                            } else if (instruction.type !=
                                       callee->second->return_type) {
                                error(
                                    "call result type does not match the callee "
                                    "return type",
                                    instruction.span,
                                    "Call result and function signature must agree."
                                );
                            }
                        }
                        break;
                    }
                    case InstructionKind::LoadGlobal: {
                        const auto global = globals_.find(instruction.symbol);

                        if (global == globals_.end()) {
                            error(
                                "load refers to unknown global '" +
                                    instruction.symbol + "'",
                                instruction.span,
                                "Every global load must refer to a declared global."
                            );
                            break;
                        }

                        if (!instruction.has_result()) {
                            error(
                                "global load has no result",
                                instruction.span,
                                "Global loads must define a value."
                            );
                            break;
                        }

                        if (instruction.type != global->second->type) {
                            error(
                                "global load type does not match the global type",
                                instruction.span,
                                "The loaded value must preserve the global type."
                            );
                        }
                        break;
                    }
                    case InstructionKind::StoreGlobal: {
                        const auto global = globals_.find(instruction.symbol);

                        if (global == globals_.end()) {
                            error(
                                "store refers to unknown global '" +
                                    instruction.symbol + "'",
                                instruction.span,
                                "Every global store must refer to a declared global."
                            );
                            break;
                        }

                        if (instruction.has_result()) {
                            error(
                                "global store defines a result",
                                instruction.span,
                                "Stores do not produce a value."
                            );
                        }

                        if (instruction.operands.size() != 1) {
                            error(
                                "global store has the wrong operand count",
                                instruction.span,
                                "A global store consumes exactly one value."
                            );
                            break;
                        }

                        if (function.value_type(instruction.operands[0]) !=
                            global->second->type) {
                            error(
                                "global store value type does not match the global "
                                "type",
                                instruction.span,
                                "Stores must preserve the declared global type."
                            );
                        }
                        break;
                    }
                    case InstructionKind::Alloca: {
                        if (!instruction.has_result() ||
                            instruction.type.kind != TypeKind::StrMutRef) {
                            error(
                                "alloca must define a mutable string slot",
                                instruction.span,
                                "Addressable locals are represented as "
                                "'&mut str' slots."
                            );
                        }

                        if (!instruction.operands.empty()) {
                            error(
                                "alloca has unexpected operands",
                                instruction.span,
                                "Alloca instructions do not consume values."
                            );
                        }
                        break;
                    }
                    case InstructionKind::LoadLocal: {
                        if (!instruction.has_result() ||
                            instruction.type.kind != TypeKind::Str ||
                            instruction.operands.size() != 1 ||
                            function.value_type(instruction.operands[0]).kind !=
                                TypeKind::StrMutRef) {
                            error(
                                "invalid local load",
                                instruction.span,
                                "A local load consumes one '&mut str' slot and "
                                "produces a 'str' value."
                            );
                        }
                        break;
                    }
                    case InstructionKind::StoreLocal:
                    case InstructionKind::StoreIndirect: {
                        if (instruction.has_result()) {
                            error(
                                "local store defines a result",
                                instruction.span,
                                "Stores do not produce a value."
                            );
                        }

                        if (instruction.operands.size() != 2 ||
                            function.value_type(instruction.operands[0]).kind !=
                                TypeKind::StrMutRef ||
                            function.value_type(instruction.operands[1]).kind !=
                                TypeKind::Str) {
                            error(
                                "invalid local store",
                                instruction.span,
                                "A local store consumes a '&mut str' target and "
                                "a 'str' value."
                            );
                        }
                        break;
                    }
                    case InstructionKind::Tuple: {
                        if (!instruction.has_result()) {
                            error(
                                "tuple instruction has no result",
                                instruction.span,
                                "Tuple instructions must define a value."
                            );
                            break;
                        }

                        if (instruction.type.kind != TypeKind::Tuple ||
                            instruction.type.elements.size() !=
                                instruction.operands.size()) {
                            error(
                                "tuple instruction type does not match its operands",
                                instruction.span,
                                "Tuple values carry one element type per operand."
                            );
                            break;
                        }

                        for (std::size_t index = 0;
                             index < instruction.operands.size();
                             ++index) {
                            if (function.value_type(instruction.operands[index]) !=
                                instruction.type.elements[index]) {
                                error(
                                    "tuple element type does not match its operand",
                                    instruction.span,
                                    "Every tuple operand must match the "
                                    "corresponding element type."
                                );
                            }
                        }

                        break;
                    }
                    case InstructionKind::Extract: {
                        if (!instruction.has_result() ||
                            instruction.operands.size() != 1) {
                            error(
                                "tuple extract has an invalid shape",
                                instruction.span,
                                "Tuple extraction requires one aggregate operand "
                                "and one result value."
                            );
                            break;
                        }

                        const Type base =
                            function.value_type(instruction.operands[0]);

                        if (base.kind != TypeKind::Tuple) {
                            error(
                                "tuple extract operand is not a tuple",
                                instruction.span,
                                "The operand of a tuple extraction must be a "
                                "tuple value."
                            );
                            break;
                        }

                        if (instruction.literal.kind !=
                            LiteralValue::Kind::UnsignedInteger) {
                            error(
                                "tuple extract has no field index",
                                instruction.span,
                                "Tuple extraction requires a zero-based field "
                                "index."
                            );
                            break;
                        }

                        const std::uint64_t index =
                            instruction.literal.unsigned_integer;

                        if (index >= base.elements.size()) {
                            error(
                                "tuple extract index is out of range",
                                instruction.span,
                                "The field index must name an existing tuple "
                                "element."
                            );
                            break;
                        }

                        if (instruction.type !=
                            base.elements[static_cast<std::size_t>(index)]) {
                            error(
                                "tuple extract result type does not match the field",
                                instruction.span,
                                "The result type must equal the selected tuple "
                                "element type."
                            );
                        }

                        break;
                    }
                    case InstructionKind::Array: {
                        if (!instruction.has_result() ||
                            instruction.type.kind != TypeKind::Array ||
                            instruction.type.elements.size() != 1 ||
                            instruction.type.array_length !=
                                instruction.operands.size()) {
                            error(
                                "array instruction type does not match its operands",
                                instruction.span,
                                "Array values carry one element type and a "
                                "length matching their operands."
                            );
                            break;
                        }

                        for (const ValueId operand : instruction.operands) {
                            if (function.value_type(operand) !=
                                instruction.type.elements[0]) {
                                error(
                                    "array element type does not match its operand",
                                    instruction.span,
                                    "Every array operand must match the "
                                    "array element type."
                                );
                            }
                        }

                        break;
                    }
                    case InstructionKind::ArrayGet: {
                        if (!instruction.has_result() ||
                            instruction.operands.size() != 2) {
                            error(
                                "array get has an invalid shape",
                                instruction.span,
                                "Array access requires an array operand, an "
                                "integer index and a result value."
                            );
                            break;
                        }

                        const Type base =
                            function.value_type(instruction.operands[0]);
                        const Type index =
                            function.value_type(instruction.operands[1]);

                        if (base.kind != TypeKind::Array ||
                            base.elements.size() != 1) {
                            error(
                                "array get operand is not an array",
                                instruction.span,
                                "The first operand of array access must be an "
                                "array value."
                            );
                            break;
                        }

                        if (!types::is_integer(index.kind)) {
                            error(
                                "array index is not an integer",
                                instruction.span,
                                "The second operand of array access must be a "
                                "signed or unsigned integer."
                            );
                            break;
                        }

                        if (instruction.type != base.elements[0]) {
                            error(
                                "array get result type does not match the element",
                                instruction.span,
                                "The result type must equal the array element "
                                "type."
                            );
                        }

                        break;
                    }
                    case InstructionKind::Struct: {
                        if (!instruction.has_result() ||
                            instruction.type.kind != TypeKind::Struct ||
                            instruction.type.elements.empty() ||
                            instruction.type.field_names.size() !=
                                instruction.type.elements.size() ||
                            instruction.type.elements.size() !=
                                instruction.operands.size()) {
                            error(
                                "struct instruction type does not match its operands",
                                instruction.span,
                                "Struct values carry one field name and type "
                                "per operand."
                            );
                            break;
                        }

                        for (std::size_t index = 0;
                             index < instruction.operands.size();
                             ++index) {
                            if (function.value_type(instruction.operands[index]) !=
                                instruction.type.elements[index]) {
                                error(
                                    "struct field type does not match its operand",
                                    instruction.span,
                                    "Every struct operand must match the "
                                    "corresponding field type."
                                );
                            }
                        }

                        break;
                    }
                    case InstructionKind::EnumConstruct: {
                        if (!instruction.has_result() ||
                            instruction.type.kind != TypeKind::Enum ||
                            instruction.literal.kind !=
                                LiteralValue::Kind::UnsignedInteger) {
                            error(
                                "enum construction has an invalid shape",
                                instruction.span,
                                "Enum construction requires an enum result type and a variant tag."
                            );
                            break;
                        }

                        const EnumDefinition* definition =
                            find_enum(instruction.type.enum_name);
                        const std::uint64_t tag =
                            instruction.literal.unsigned_integer;
                        if (definition == nullptr ||
                            tag >= definition->variants.size()) {
                            error(
                                "enum construction references an unknown variant tag",
                                instruction.span,
                                "The variant tag must index a declared variant of the result enum."
                            );
                            break;
                        }

                        const EnumVariant& variant =
                            definition->variants[static_cast<std::size_t>(tag)];
                        if (instruction.symbol != variant.name ||
                            instruction.operands.size() !=
                                variant.payload_types.size()) {
                            error(
                                "enum construction does not match its variant signature",
                                instruction.span,
                                "The variant name and payload arity must match the selected enum declaration."
                            );
                            break;
                        }

                        for (std::size_t index = 0;
                             index < instruction.operands.size();
                             ++index) {
                            if (function.value_type(instruction.operands[index]) !=
                                variant.payload_types[index]) {
                                error(
                                    "enum payload operand has an invalid type",
                                    instruction.span,
                                    "Every enum payload operand must match its declared payload type."
                                );
                            }
                        }
                        break;
                    }
                    case InstructionKind::EnumTag: {
                        if (!instruction.has_result() ||
                            instruction.operands.size() != 1 ||
                            instruction.type.kind != TypeKind::U32) {
                            error(
                                "enum tag instruction has an invalid shape",
                                instruction.span,
                                "enum.tag requires one enum operand and produces u32."
                            );
                            break;
                        }

                        const Type source =
                            function.value_type(instruction.operands[0]);
                        if (source.kind != TypeKind::Enum ||
                            find_enum(source.enum_name) == nullptr) {
                            error(
                                "enum tag operand is not a declared enum",
                                instruction.span,
                                "enum.tag must read a value whose enum metadata exists in the module."
                            );
                        }
                        break;
                    }
                    case InstructionKind::EnumPayload: {
                        if (!instruction.has_result() ||
                            instruction.operands.size() != 1 ||
                            instruction.literal.kind !=
                                LiteralValue::Kind::UnsignedInteger ||
                            instruction.symbol.empty()) {
                            error(
                                "enum payload instruction has an invalid shape",
                                instruction.span,
                                "enum.payload requires one enum operand, a variant name, a payload index and a result."
                            );
                            break;
                        }

                        const Type source =
                            function.value_type(instruction.operands[0]);
                        if (source.kind != TypeKind::Enum) {
                            error(
                                "enum payload operand is not an enum",
                                instruction.span,
                                "enum.payload can only extract from an enum value."
                            );
                            break;
                        }

                        const EnumDefinition* definition =
                            find_enum(source.enum_name);
                        if (definition == nullptr) {
                            error(
                                "enum payload references an unknown enum",
                                instruction.span,
                                "The source enum must have a declaration in module metadata."
                            );
                            break;
                        }

                        const auto variant = std::find_if(
                            definition->variants.begin(),
                            definition->variants.end(),
                            [&](const EnumVariant& item) {
                                return item.name == instruction.symbol;
                            }
                        );
                        const std::uint64_t index =
                            instruction.literal.unsigned_integer;
                        if (variant == definition->variants.end() ||
                            index >= variant->payload_types.size()) {
                            error(
                                "enum payload references an unknown variant field",
                                instruction.span,
                                "The variant and payload index must exist in the source enum declaration."
                            );
                            break;
                        }

                        if (instruction.type !=
                            variant->payload_types[static_cast<std::size_t>(index)]) {
                            error(
                                "enum payload result type does not match its declaration",
                                instruction.span,
                                "The result type must equal the selected variant payload type."
                            );
                        }
                        break;
                    }
                    case InstructionKind::Field: {
                        if (!instruction.has_result() ||
                            instruction.operands.size() != 1) {
                            error(
                                "field instruction has an invalid shape",
                                instruction.span,
                                "Field access requires one struct operand and "
                                "one result value."
                            );
                            break;
                        }

                        const Type base =
                            function.value_type(instruction.operands[0]);

                        if (base.kind != TypeKind::Struct ||
                            base.field_names.size() != base.elements.size()) {
                            error(
                                "field operand is not a struct",
                                instruction.span,
                                "The operand of a field access must be a "
                                "struct value."
                            );
                            break;
                        }

                        if (instruction.literal.kind !=
                            LiteralValue::Kind::UnsignedInteger) {
                            error(
                                "field instruction has no field index",
                                instruction.span,
                                "Field access requires a zero-based field "
                                "index."
                            );
                            break;
                        }

                        const std::uint64_t index =
                            instruction.literal.unsigned_integer;

                        if (index >= base.elements.size()) {
                            error(
                                "field index is out of range",
                                instruction.span,
                                "The field index must name an existing struct "
                                "field."
                            );
                            break;
                        }

                        if (instruction.type !=
                            base.elements[static_cast<std::size_t>(index)]) {
                            error(
                                "field result type does not match the field",
                                instruction.span,
                                "The result type must equal the selected "
                                "struct field type."
                            );
                        }

                        break;
                    }
                    case InstructionKind::Phi: {
                        if (!instruction.has_result()) {
                            error(
                                "phi instruction has no result",
                                instruction.span,
                                "Phi instructions must define a value."
                            );
                            break;
                        }

                        if (block.id == function.entry) {
                            error(
                                "phi instruction appears in the entry block",
                                instruction.span,
                                "The entry block has no predecessor edge for a phi."
                            );
                        }

                        if (instruction.incoming.empty()) {
                            error(
                                "phi instruction has no incoming values",
                                instruction.span,
                                "A phi must merge at least one predecessor edge."
                            );
                            break;
                        }

                        std::set<BlockId> seen;

                        for (const auto& incoming : instruction.incoming) {
                            if (incoming.block >= function.blocks.size()) {
                                error(
                                    "phi incoming edge refers to an invalid block",
                                    instruction.span,
                                    "Every phi edge must refer to a predecessor "
                                    "block."
                                );
                                continue;
                            }

                            const auto& preds = predecessors[block.id];

                            if (std::find(preds.begin(), preds.end(),
                                          incoming.block) == preds.end()) {
                                error(
                                    "phi incoming edge is not a predecessor of its "
                                    "block",
                                    instruction.span,
                                    "Phi edges must correspond to control-flow "
                                    "predecessors."
                                );
                            }

                            if (!seen.insert(incoming.block).second) {
                                error(
                                    "phi has duplicate incoming edges for one block",
                                    instruction.span,
                                    "Each predecessor block must contribute exactly "
                                    "one value."
                                );
                            }

                            check_use(
                                incoming.value,
                                incoming.block,
                                static_cast<int>(
                                    function.blocks[incoming.block]
                                        .instructions.size()
                                ),
                                instruction.span,
                                "phi incoming value"
                            );

                            if (incoming.value < function.value_types.size() &&
                                function.value_types[incoming.value] !=
                                    instruction.type) {
                                error(
                                    "phi incoming value type does not match the phi "
                                    "result",
                                    instruction.span,
                                    "All phi inputs and its result must share one "
                                    "type."
                                );
                            }
                        }

                        if (seen.size() != predecessors[block.id].size()) {
                            error(
                                "phi does not cover every predecessor edge",
                                instruction.span,
                                "A phi must provide one incoming value per "
                                "predecessor block."
                            );
                        }
                        break;
                    }
                }
            }

            const Terminator& terminator = block.terminator;

            if (terminator.kind == TerminatorKind::ConditionalBranch ||
                terminator.kind == TerminatorKind::ConditionalTrap) {
                check_use(
                    terminator.condition,
                    block.id,
                    static_cast<int>(block.instructions.size()),
                    terminator.span,
                    "conditional branch condition"
                );

                if (terminator.condition < function.value_types.size() &&
                    function.value_types[terminator.condition].kind !=
                        TypeKind::Bool) {
                    error(
                        "conditional branch condition is not bool",
                        terminator.span,
                        "Conditional branches consume a boolean value."
                    );
                }

                if (terminator.kind == TerminatorKind::ConditionalTrap &&
                    terminator.symbol.empty()) {
                    error(
                        "contract check has no diagnostic message",
                        terminator.span,
                        "Conditional trap terminators must carry a message."
                    );
                }
            }

            if (terminator.kind == TerminatorKind::Return) {
                if (function.return_type.kind == TypeKind::Unit) {
                    if (terminator.value != invalid_value) {
                        error(
                            "unit function returns a value",
                            terminator.span,
                            "Unit functions must return without a value."
                        );
                    }
                } else if (terminator.value == invalid_value) {
                    error(
                        "non-unit function returns without a value",
                        terminator.span,
                        "Every return in a non-unit function must provide a value."
                    );
                } else {
                    check_use(
                        terminator.value,
                        block.id,
                        static_cast<int>(block.instructions.size()),
                        terminator.span,
                        "return value"
                    );

                    if (terminator.value < function.value_types.size() &&
                        function.value_types[terminator.value] !=
                            function.return_type) {
                        error(
                            "return value type does not match the function return "
                            "type",
                            terminator.span,
                            "Return values must have the declared return type."
                        );
                    }
                }
            }
        }
    }
};

} // namespace

ValidationResult validate_module(
    const Module& module,
    const ValidationOptions& options
) {
    return Validator(module, options).run();
}

} // namespace saofara::ir
