#include "saofara/ir/printer.hpp"

#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace saofara::ir {

namespace {

std::string value_name(ValueId value) {
    return "%v" + std::to_string(value);
}

std::string block_name(BlockId block) {
    return "bb" + std::to_string(block);
}

std::string quote(std::string_view text) {
    std::string result;
    result.push_back('"');

    for (const char character : text) {
        switch (character) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result.push_back(character); break;
        }
    }

    result.push_back('"');
    return result;
}

std::string literal_text(const Instruction& instruction) {
    const auto& literal = instruction.literal;

    switch (literal.kind) {
        case ast::LiteralValue::Kind::Bool:
            return literal.boolean ? "true" : "false";
        case ast::LiteralValue::Kind::SignedInteger:
            return std::to_string(literal.signed_integer);
        case ast::LiteralValue::Kind::UnsignedInteger:
            return std::to_string(literal.unsigned_integer);
        case ast::LiteralValue::Kind::Float: {
            std::ostringstream output;
            output << std::setprecision(17) << literal.floating;
            return output.str();
        }
        case ast::LiteralValue::Kind::String:
            return quote(literal.string);
        case ast::LiteralValue::Kind::None:
            return "<none>";
    }

    return "<none>";
}

std::string_view operator_name(lexer::TokenType op) {
    switch (op) {
        case lexer::TokenType::Plus: return "add";
        case lexer::TokenType::Minus: return "sub";
        case lexer::TokenType::Star: return "mul";
        case lexer::TokenType::Slash: return "div";
        case lexer::TokenType::Percent: return "rem";
        case lexer::TokenType::EqualEqual: return "eq";
        case lexer::TokenType::BangEqual: return "ne";
        case lexer::TokenType::Less: return "lt";
        case lexer::TokenType::LessEqual: return "le";
        case lexer::TokenType::Greater: return "gt";
        case lexer::TokenType::GreaterEqual: return "ge";
        case lexer::TokenType::AndAnd: return "and";
        case lexer::TokenType::OrOr: return "or";
        case lexer::TokenType::Bang: return "not";
        case lexer::TokenType::Amp: return "borrow";
        default: return "invalid";
    }
}

void print_instruction(std::ostringstream& output, const Instruction& instruction) {
    switch (instruction.kind) {
        case InstructionKind::Constant:
            output << "  " << value_name(instruction.result)
                   << " = const." << types::format_type(instruction.type)
                   << ' ' << literal_text(instruction) << '\n';
            break;
        case InstructionKind::Cast:
            output << "  " << value_name(instruction.result)
                   << " = cast." << types::format_type(instruction.type)
                   << ' ' << value_name(instruction.operands[0]) << '\n';
            break;
        case InstructionKind::Unary:
            output << "  " << value_name(instruction.result)
                   << " = unary." << operator_name(instruction.op) << ' '
                   << value_name(instruction.operands[0]) << '\n';
            break;
        case InstructionKind::Binary:
            output << "  " << value_name(instruction.result)
                   << " = binary." << operator_name(instruction.op) << ' '
                   << value_name(instruction.operands[0]) << ", "
                   << value_name(instruction.operands[1]) << '\n';
            break;
        case InstructionKind::Call:
            output << "  ";

            if (instruction.has_result()) {
                output << value_name(instruction.result) << " = ";
            }

            output << "call @" << instruction.symbol << '(';

            for (std::size_t index = 0; index < instruction.operands.size(); ++index) {
                if (index != 0) {
                    output << ", ";
                }

                output << value_name(instruction.operands[index]);
            }

            output << ")\n";
            break;
        case InstructionKind::LoadGlobal:
            output << "  " << value_name(instruction.result)
                   << " = load @" << instruction.symbol << '\n';
            break;
        case InstructionKind::StoreGlobal:
            output << "  store @" << instruction.symbol << ", "
                   << value_name(instruction.operands[0]) << '\n';
            break;
        case InstructionKind::Alloca:
            output << "  " << value_name(instruction.result)
                   << " = alloca.str\n";
            break;
        case InstructionKind::LoadLocal:
            output << "  " << value_name(instruction.result)
                   << " = load.local "
                   << value_name(instruction.operands[0]) << '\n';
            break;
        case InstructionKind::StoreLocal:
            output << "  store.local "
                   << value_name(instruction.operands[0]) << ", "
                   << value_name(instruction.operands[1]) << '\n';
            break;
        case InstructionKind::StoreIndirect:
            output << "  store.indirect "
                   << value_name(instruction.operands[0]) << ", "
                   << value_name(instruction.operands[1]) << '\n';
            break;
        case InstructionKind::Tuple:
            output << "  " << value_name(instruction.result) << " = tuple."
                   << types::format_type(instruction.type) << '(';

            for (std::size_t index = 0;
                 index < instruction.operands.size();
                 ++index) {
                if (index != 0) {
                    output << ", ";
                }

                output << value_name(instruction.operands[index]);
            }

            output << ")\n";
            break;
        case InstructionKind::Extract:
            output << "  " << value_name(instruction.result)
                   << " = extract " << value_name(instruction.operands[0])
                   << '[' << instruction.literal.unsigned_integer << "]\n";
            break;
        case InstructionKind::Array:
            output << "  " << value_name(instruction.result) << " = array."
                   << types::format_type(instruction.type) << '(';

            for (std::size_t index = 0;
                 index < instruction.operands.size();
                 ++index) {
                if (index != 0) {
                    output << ", ";
                }

                output << value_name(instruction.operands[index]);
            }

            output << ")\n";
            break;
        case InstructionKind::ArrayGet:
            output << "  " << value_name(instruction.result)
                   << " = array.get " << value_name(instruction.operands[0])
                   << '[' << value_name(instruction.operands[1]) << "]\n";
            break;
        case InstructionKind::Struct:
            output << "  " << value_name(instruction.result) << " = struct."
                   << types::format_type(instruction.type) << '(';

            for (std::size_t index = 0;
                 index < instruction.operands.size();
                 ++index) {
                if (index != 0) {
                    output << ", ";
                }

                output << value_name(instruction.operands[index]);
            }

            output << ")\n";
            break;
        case InstructionKind::EnumConstruct:
            output << "  " << value_name(instruction.result) << " = enum.construct "
                   << instruction.type.enum_name << "::" << instruction.symbol
                   << "#" << instruction.literal.unsigned_integer << '(';
            for (std::size_t index = 0; index < instruction.operands.size(); ++index) {
                if (index != 0) {
                    output << ", ";
                }
                output << value_name(instruction.operands[index]);
            }
            output << ")\n";
            break;
        case InstructionKind::EnumTag:
            output << "  " << value_name(instruction.result)
                   << " = enum.tag " << value_name(instruction.operands[0])
                   << '\n';
            break;
        case InstructionKind::EnumPayload:
            output << "  " << value_name(instruction.result)
                   << " = enum.payload " << value_name(instruction.operands[0])
                   << ", " << instruction.symbol << '['
                   << instruction.literal.unsigned_integer << "] checked" << '\n';
            break;
        case InstructionKind::Field:
            output << "  " << value_name(instruction.result)
                   << " = field " << value_name(instruction.operands[0])
                   << '[' << instruction.literal.unsigned_integer << "]\n";
            break;
        case InstructionKind::Phi:
            output << "  " << value_name(instruction.result) << " = phi";

            for (const auto& incoming : instruction.incoming) {
                output << " [ " << value_name(incoming.value) << ", "
                       << block_name(incoming.block) << " ]";
            }

            output << '\n';
            break;
    }
}

void print_terminator(std::ostringstream& output, const Terminator& terminator) {
    switch (terminator.kind) {
        case TerminatorKind::None:
            output << "  <missing terminator>\n";
            break;
        case TerminatorKind::Branch:
            output << "  br " << block_name(terminator.target) << '\n';
            break;
        case TerminatorKind::ConditionalBranch:
            output << "  condbr " << value_name(terminator.condition) << ", "
                   << block_name(terminator.target) << ", "
                   << block_name(terminator.false_target) << '\n';
            break;
        case TerminatorKind::ConditionalTrap:
            output << "  contracttrap " << value_name(terminator.condition)
                   << ", " << block_name(terminator.target);

            if (!terminator.symbol.empty()) {
                output << " ; " << terminator.symbol;
            }

            output << '\n';
            break;
        case TerminatorKind::Return:
            output << "  ret";

            if (terminator.value != invalid_value) {
                output << ' ' << value_name(terminator.value);
            }

            output << '\n';
            break;
        case TerminatorKind::Unreachable:
            output << "  unreachable\n";
            break;
    }
}

} // namespace

std::string dump_function(const Function& function) {
    std::ostringstream output;
    output << "fn @" << function.name << '(';

    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            output << ", ";
        }

        const auto& parameter = function.parameters[index];
        output << value_name(parameter.value) << ": "
               << types::format_type(parameter.type);
    }

    output << ')';

    if (function.return_type.kind != TypeKind::Unit) {
        output << " -> " << types::format_type(function.return_type);
    }

    output << " {\n";

    for (const auto& block : function.blocks) {
        output << block_name(block.id) << ": ; " << block.name << '\n';

        for (const auto& instruction : block.instructions) {
            print_instruction(output, instruction);
        }

        print_terminator(output, block.terminator);
    }

    output << "}\n";
    return output.str();
}

std::string dump_module(const Module& module) {
    std::ostringstream output;
    output << "module saofara-ir 0.1.0\n";

    if (!module.source_name.empty()) {
        output << "source " << quote(module.source_name) << '\n';
    }

    output << '\n';

    for (const auto& definition : module.enums) {
        output << "enum " << definition.name << " {\n";

        for (const auto& variant : definition.variants) {
            output << "  " << variant.name;

            if (!variant.payload_types.empty()) {
                output << '(';
                for (std::size_t index = 0;
                     index < variant.payload_types.size();
                     ++index) {
                    if (index != 0) {
                        output << ", ";
                    }
                    output << types::format_type(variant.payload_types[index]);
                }
                output << ')';
            }

            output << '\n';
        }

        output << "}\n\n";
    }

    for (const auto& global : module.globals) {
        output << "global @" << global.name << " : "
               << types::format_type(global.type);

        if (global.mutable_) {
            output << " mut";
        }

        output << '\n';
    }

    if (!module.globals.empty()) {
        output << '\n';
    }

    for (std::size_t index = 0; index < module.functions.size(); ++index) {
        if (index != 0) {
            output << '\n';
        }

        output << dump_function(module.functions[index]);
    }

    return output.str();
}

} // namespace saofara::ir
