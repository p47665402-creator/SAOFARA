#include "saofara/backend/llvm_backend.hpp"

#include "saofara/ir/validator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::backend {

namespace {

using ir::BasicBlock;
using ir::BlockId;
using ir::Function;
using ir::Global;
using ir::Instruction;
using ir::InstructionKind;
using ir::Module;
using ir::TerminatorKind;
using ir::Type;
using ir::TypeKind;
using ir::ValueId;
using lexer::TokenType;

std::string sanitize(std::string_view name) {
    std::string result;
    result.reserve(name.size());

    for (const char character : name) {
        const unsigned char value = static_cast<unsigned char>(character);

        if ((value >= 'a' && value <= 'z') ||
            (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') ||
            character == '_') {
            result.push_back(character);
        } else {
            result.push_back('_');
        }
    }

    return result.empty() ? "anonymous" : result;
}

std::string escape_c_string(std::string_view text) {
    std::ostringstream out;

    for (const char character : text) {
        const unsigned char value = static_cast<unsigned char>(character);

        if (value >= 0x20 && value <= 0x7E &&
            character != '"' && character != '\\') {
            out << character;
        } else if (character == '"') {
            out << "\\22";
        } else if (character == '\\') {
            out << "\\5C";
        } else {
            out << '\\' << std::hex << std::uppercase << std::setw(2)
                << std::setfill('0') << static_cast<unsigned int>(value)
                << std::dec;
        }
    }

    out << "\\00";
    return out.str();
}

std::string escape_ir_string(std::string_view text) {
    std::string result;

    for (const char character : text) {
        if (character == '"' || character == '\\') {
            result.push_back('\\');
        }

        result.push_back(character);
    }

    return result;
}

std::string float_literal(TypeKind kind, double value) {
    if (std::isnan(value)) {
        return "0x7FF8000000000000";
    }

    if (std::isinf(value)) {
        return value < 0.0 ? "0xFFF0000000000000"
                           : "0x7FF0000000000000";
    }

    if (kind == TypeKind::F32) {
        value = static_cast<double>(static_cast<float>(value));
    }

    std::ostringstream out;
    out << std::showpoint
        << std::setprecision(kind == TypeKind::F32 ? 9 : 17)
        << value;
    return out.str();
}

class Emitter {
public:
    explicit Emitter(const Module& module)
        : module_(module) {}

    [[nodiscard]] EmitResult run() {
        collect_symbols();
        collect_array_load_helpers();
        collect_numeric_cast_helpers();

        if (failed_) {
            return failure();
        }

        emit_header();
        emit_runtime_declarations();
        emit_enum_type_definitions();
        emit_string_globals();
        emit_global_declarations();
        emit_trap_functions();
        emit_numeric_cast_helpers();
        emit_array_load_helpers();
        emit_load_helpers();
        emit_enum_global_load_helpers();
        emit_arithmetic_helpers();
        emit_enum_payload_helpers();

        for (const Function& function : module_.functions) {
            emit_function(function);

            if (failed_) {
                return failure();
            }
        }

        emit_main_wrapper();

        if (failed_) {
            return failure();
        }

        EmitResult result;
        result.ok = true;
        result.text = out_.str();
        return result;
    }

private:
    enum class IntegerOp {
        Add,
        Subtract,
        Multiply,
        Divide,
        Remainder,
        Negate
    };

    const Module& module_;
    std::ostringstream out_;
    std::map<std::string, std::string> function_symbols_;
    std::map<std::string, std::string> global_symbols_;
    std::map<std::string, std::string> string_symbols_;
    std::vector<std::pair<std::string, std::string>> string_globals_;
    std::map<ValueId, std::string> operands_;
    std::vector<std::pair<Type, std::string>> array_load_helpers_;
    std::vector<std::pair<TypeKind, TypeKind>> numeric_cast_helpers_;
    std::string error_;
    bool failed_ = false;

    void fail(std::string message) {
        if (!failed_) {
            failed_ = true;
            error_ = std::move(message);
        }
    }

    [[nodiscard]] EmitResult failure() const {
        EmitResult result;
        result.ok = false;
        result.error = error_;
        return result;
    }

    [[nodiscard]] std::string function_symbol(const std::string& name) const {
        const auto iterator = function_symbols_.find(name);
        return iterator == function_symbols_.end() ? std::string{} : iterator->second;
    }

    [[nodiscard]] std::string global_symbol(const std::string& name) const {
        const auto iterator = global_symbols_.find(name);
        return iterator == global_symbols_.end() ? std::string{} : iterator->second;
    }

    [[nodiscard]] static std::string initialized_symbol(
        const std::string& symbol
    ) {
        return symbol + ".init";
    }

    [[nodiscard]] static std::string reg(ValueId value) {
        return "%v" + std::to_string(value);
    }

    [[nodiscard]] static std::string block_label(BlockId block) {
        return "bb" + std::to_string(block);
    }

    [[nodiscard]] static std::string llvm_type(TypeKind kind) {
        switch (kind) {
            case TypeKind::Unit: return "void";
            case TypeKind::Bool: return "i1";
            case TypeKind::I8:
            case TypeKind::U8: return "i8";
            case TypeKind::I16:
            case TypeKind::U16: return "i16";
            case TypeKind::I32:
            case TypeKind::U32: return "i32";
            case TypeKind::I64:
            case TypeKind::U64: return "i64";
            case TypeKind::F32: return "float";
            case TypeKind::F64: return "double";
            case TypeKind::Str:
            case TypeKind::StrRef:
            case TypeKind::StrMutRef: return "ptr";
            case TypeKind::Enum: return "i32";
            case TypeKind::Tuple:
            case TypeKind::Array:
            case TypeKind::Struct:
            case TypeKind::Invalid: return "void";
        }

        return "void";
    }

    [[nodiscard]] static std::string integer_suffix(TypeKind kind) {
        switch (kind) {
            case TypeKind::I8: return "i8";
            case TypeKind::I16: return "i16";
            case TypeKind::I32: return "i32";
            case TypeKind::I64: return "i64";
            case TypeKind::U8: return "u8";
            case TypeKind::U16: return "u16";
            case TypeKind::U32: return "u32";
            case TypeKind::U64: return "u64";
            default: return {};
        }
    }

    [[nodiscard]] static std::string llvm_type(const Type& type) {
        if (type.kind == TypeKind::Enum) {
            return "%sao_enum_" + sanitize(type.enum_name);
        }

        if (type.kind == TypeKind::Array) {
            if (type.elements.size() != 1) {
                return "void";
            }

            return "[" + std::to_string(type.array_length) + " x " +
                   llvm_type(type.elements[0]) + "]";
        }

        if (type.kind != TypeKind::Tuple &&
            type.kind != TypeKind::Struct) {
            return llvm_type(type.kind);
        }

        std::string result = "{";

        for (std::size_t index = 0; index < type.elements.size(); ++index) {
            if (index != 0) {
                result += ", ";
            }

            result += llvm_type(type.elements[index]);
        }

        result += '}';
        return result;
    }

    [[nodiscard]] static std::string load_suffix(TypeKind kind) {
        switch (kind) {
            case TypeKind::Bool: return "bool";
            case TypeKind::I8: return "i8";
            case TypeKind::I16: return "i16";
            case TypeKind::I32: return "i32";
            case TypeKind::I64: return "i64";
            case TypeKind::U8: return "u8";
            case TypeKind::U16: return "u16";
            case TypeKind::U32: return "u32";
            case TypeKind::U64: return "u64";
            case TypeKind::F32: return "f32";
            case TypeKind::F64: return "f64";
            case TypeKind::Str: return "str";
            default: return {};
        }
    }

    [[nodiscard]] static bool is_signed(TypeKind kind) {
        return types::is_signed_integer(kind);
    }

    [[nodiscard]] static unsigned integer_width(TypeKind kind) {
        switch (kind) {
            case TypeKind::I8: case TypeKind::U8: return 8;
            case TypeKind::I16: case TypeKind::U16: return 16;
            case TypeKind::I32: case TypeKind::U32: return 32;
            case TypeKind::I64: case TypeKind::U64: return 64;
            default: return 0;
        }
    }

    [[nodiscard]] static std::string numeric_cast_helper_name(
        TypeKind source, TypeKind target
    ) {
        return "sao_cast_" + std::string(types::type_name(source)) + "_to_" +
               std::string(types::type_name(target));
    }

    [[nodiscard]] static std::string min_literal(TypeKind kind) {
        return std::to_string(types::integer_bounds(kind).min_signed);
    }

    void collect_symbols() {
        for (const Global& global : module_.globals) {
            global_symbols_[global.name] =
                "sao_global_" + sanitize(global.name);
        }

        for (const Function& function : module_.functions) {
            function_symbols_[function.name] =
                "sao_fn_" + sanitize(function.name);
        }

        for (const Function& function : module_.functions) {
            for (const BasicBlock& block : function.blocks) {
                for (const Instruction& instruction : block.instructions) {
                    if (instruction.kind == InstructionKind::Constant &&
                        instruction.type.kind == TypeKind::Str &&
                        instruction.literal.kind ==
                            ast::LiteralValue::Kind::String) {
                        (void)add_string(instruction.literal.string);
                    }
                }
            }
        }
    }

    [[nodiscard]] std::string add_string(const std::string& value) {
        const auto existing = string_symbols_.find(value);

        if (existing != string_symbols_.end()) {
            return existing->second;
        }

        const std::string symbol =
            "sao_string_" + std::to_string(string_globals_.size());
        string_symbols_[value] = symbol;
        string_globals_.push_back({symbol, value});
        return symbol;
    }

    [[nodiscard]] std::string array_load_helper(const Type& array) {
        for (const auto& [type, name] : array_load_helpers_) {
            if (type == array) {
                return name;
            }
        }

        std::string name =
            "sao_array_load_" + std::to_string(array_load_helpers_.size());
        array_load_helpers_.push_back({array, name});
        return name;
    }

    void collect_array_load_helpers() {
        for (const Function& function : module_.functions) {
            for (const BasicBlock& block : function.blocks) {
                for (const Instruction& instruction : block.instructions) {
                    if (instruction.kind != InstructionKind::ArrayGet ||
                        instruction.operands.empty()) {
                        continue;
                    }

                    (void)array_load_helper(
                        function.value_type(instruction.operands[0])
                    );
                }
            }
        }
    }

    void collect_numeric_cast_helpers() {
        for (const Function& function : module_.functions) {
            for (const BasicBlock& block : function.blocks) {
                for (const Instruction& instruction : block.instructions) {
                    if (instruction.kind != InstructionKind::Cast || instruction.operands.size() != 1) continue;
                    const auto pair = std::pair<TypeKind, TypeKind>{
                        function.value_type(instruction.operands[0]).kind, instruction.type.kind};
                    if (std::find(numeric_cast_helpers_.begin(), numeric_cast_helpers_.end(), pair) == numeric_cast_helpers_.end())
                        numeric_cast_helpers_.push_back(pair);
                }
            }
        }
    }

    void emit_numeric_cast_helpers() {
        for (const auto& [source, target] : numeric_cast_helpers_) {
            const std::string source_type = llvm_type(source);
            const std::string target_type = llvm_type(target);
            out_ << "define internal " << target_type << " @"
                 << numeric_cast_helper_name(source, target) << "("
                 << source_type << " %value) {\nentry:\n";
            if (types::is_integer(source) && types::is_integer(target)) {
                const unsigned sw = integer_width(source), tw = integer_width(target);
                if (sw < 64) out_ << "  %wide = " << (is_signed(source) ? "sext" : "zext") << " i" << sw << " %value to i64\n";
                const std::string wide = sw < 64 ? "%wide" : "%value";
                std::vector<std::string> checks;
                auto check = [&](const std::string& name, const std::string& pred, const std::string& bound) {
                    out_ << "  %" << name << " = icmp " << pred << " i64 " << wide << ", " << bound << '\n';
                    checks.push_back("%" + name);
                };
                if (types::is_signed_integer(target)) {
                    const auto b = types::integer_bounds(target);
                    if (types::is_signed_integer(source)) {
                        check("below", "slt", std::to_string(b.min_signed));
                        check("above", "sgt", std::to_string(b.max_signed));
                    } else check("above", "ugt", std::to_string(b.max_signed));
                } else {
                    if (types::is_signed_integer(source)) check("negative", "slt", "0");
                    if (tw < 64) check("above", "ugt", std::to_string(types::integer_bounds(target).max_unsigned));
                }
                if (checks.empty()) {
                    out_ << "  br label %ok\nok:\n";
                } else {
                    std::string invalid = checks.front();
                    for (std::size_t i=1;i<checks.size();++i) {
                        const std::string next="%invalid"+std::to_string(i);
                        out_ << "  " << next << " = or i1 " << invalid << ", " << checks[i] << '\n';
                        invalid=next;
                    }
                    out_ << "  br i1 " << invalid << ", label %bad, label %ok\nbad:\n  call void @sao_trap_numeric_conversion()\n  unreachable\nok:\n";
                }
                std::string value="%value";
                if(sw>tw){out_<<"  %converted = trunc i"<<sw<<" %value to i"<<tw<<'\n';value="%converted";}
                else if(sw<tw){out_<<"  %converted = "<<(is_signed(source)?"sext":"zext")<<" i"<<sw<<" %value to i"<<tw<<'\n';value="%converted";}
                out_ << "  ret " << target_type << ' ' << value << "\n}\n\n";
            } else if (types::is_integer(source) && types::is_float(target)) {
                if (target == TypeKind::F32) {
                    out_ << "  %as_double = " << (is_signed(source) ? "sitofp" : "uitofp")
                         << ' ' << source_type << " %value to double\n"
                         << "  %converted = fptrunc double %as_double to float\n";
                } else {
                    out_ << "  %converted = " << (is_signed(source) ? "sitofp" : "uitofp")
                         << ' ' << source_type << " %value to double\n";
                }
                out_ << "  ret " << target_type << " %converted\n}\n\n";
            } else if (types::is_float(source) && types::is_integer(target)) {
                if(source==TypeKind::F32) out_ << "  %wide = fpext float %value to double\n";
                const std::string wide=source==TypeKind::F32?"%wide":"%value";
                const unsigned width=integer_width(target); const bool sign=types::is_signed_integer(target);
                const double upper=std::ldexp(1.0,sign?width-1:width), lower=sign?-upper:0.0;
                std::ostringstream hi,lo; hi<<std::scientific<<std::setprecision(17)<<upper; lo<<std::scientific<<std::setprecision(17)<<lower;
                out_ << "  %ordered = fcmp ord double "<<wide<<", "<<wide<<'\n'
                     << "  %lower_ok = fcmp oge double "<<wide<<", "<<lo.str()<<'\n'
                     << "  %upper_ok = fcmp olt double "<<wide<<", "<<hi.str()<<'\n'
                     << "  %range_ok = and i1 %lower_ok, %upper_ok\n"
                     << "  %valid = and i1 %ordered, %range_ok\n"
                     << "  %invalid = xor i1 %valid, true\n"
                     << "  br i1 %invalid, label %bad, label %ok\nbad:\n  call void @sao_trap_numeric_conversion()\n  unreachable\nok:\n"
                     << "  %converted = "<<(sign?"fptosi":"fptoui")<<" double "<<wide<<" to "<<target_type<<'\n'
                     << "  ret "<<target_type<<" %converted\n}\n\n";
            } else if(types::is_float(source)&&types::is_float(target)&&source==TypeKind::F64&&target==TypeKind::F32) {
                constexpr const char* maxf="3.4028234663852886e+38";
                out_ << "  %hi = fcmp ogt double %value, "<<maxf<<'\n'
                     << "  %lo = fcmp olt double %value, -"<<maxf<<'\n'
                     << "  %pos_inf = fcmp oeq double %value, 0x7FF0000000000000\n"
                     << "  %neg_inf = fcmp oeq double %value, 0xFFF0000000000000\n"
                     << "  %is_inf = or i1 %pos_inf, %neg_inf\n"
                     << "  %out_of_range = or i1 %hi, %lo\n"
                     << "  %not_inf = xor i1 %is_inf, true\n"
                     << "  %invalid = and i1 %out_of_range, %not_inf\n"
                     << "  br i1 %invalid, label %bad, label %ok\nbad:\n  call void @sao_trap_numeric_conversion()\n  unreachable\nok:\n"
                     << "  %converted = fptrunc double %value to float\n  ret float %converted\n}\n\n";
            } else if(types::is_float(source)&&types::is_float(target)&&source==TypeKind::F32&&target==TypeKind::F64) {
                out_ << "  %converted = fpext float %value to double\n  ret double %converted\n}\n\n";
            } else { fail("unsupported numeric cast pair"); return; }
        }
    }

    void emit_array_load_helpers() {
        for (const auto& [array, name] : array_load_helpers_) {
            if (array.kind != TypeKind::Array ||
                array.elements.size() != 1) {
                fail("invalid array load helper type");
                return;
            }

            const std::string type = llvm_type(array);
            const std::string element = llvm_type(array.elements[0]);

            out_ << "define internal " << element << " @" << name
                 << "(ptr %slot, i64 %index) {\n";
            out_ << "entry:\n";
            out_ << "  %out_of_bounds = icmp uge i64 %index, "
                 << array.array_length << '\n';
            out_ << "  br i1 %out_of_bounds, label %fail, label %ok\n";
            out_ << "fail:\n";
            out_ << "  call void @sao_trap_bounds()\n";
            out_ << "  unreachable\n";
            out_ << "ok:\n";
            out_ << "  %element = getelementptr inbounds " << type
                 << ", ptr %slot, i64 0, i64 %index\n";
            out_ << "  %value = load " << element << ", ptr %element\n";
            out_ << "  ret " << element << " %value\n";
            out_ << "}\n\n";
        }
    }

    void emit_header() {
        out_ << "; ModuleID = 'saofara'\n";
        out_ << "source_filename = \""
             << escape_ir_string(module_.source_name) << "\"\n\n";
    }

    void emit_runtime_declarations() {
        out_ << "declare i64 @write(i32, ptr, i64)\n";
        out_ << "declare void @exit(i32)\n";
        out_ << "declare i32 @strcmp(ptr, ptr)\n";
        out_ << "declare i32 @printf(ptr, ...)\n";
        out_ << "declare i32 @scanf(ptr, ...)\n";
        out_ << "declare i64 @strtoll(ptr, ptr, i32)\n";
        out_ << "declare i32 @fflush(ptr)\n\n";
        string_globals_.emplace_back("sao_fmt_string", "%s\n");
        string_globals_.emplace_back("sao_fmt_prompt", "%s");
        string_globals_.emplace_back("sao_fmt_i32", "%d\n");
        string_globals_.emplace_back("sao_fmt_input_i32", "%127s");
    }

    void emit_c_string_global(
        const std::string& symbol,
        const std::string& text
    ) {
        out_ << '@' << symbol << " = private unnamed_addr constant ["
             << (text.size() + 1) << " x i8] c\""
             << escape_c_string(text) << "\"\n";
    }

    [[nodiscard]] static std::string enum_payload_helper(
        const std::string& enum_name,
        const std::string& variant_name,
        std::size_t payload_index
    ) {
        return "sao_enum_payload_" + sanitize(enum_name) + "_" +
               sanitize(variant_name) + "_" + std::to_string(payload_index);
    }

    [[nodiscard]] static std::size_t enum_payload_field_index(
        const ir::EnumDefinition& definition,
        std::size_t variant_index,
        std::size_t payload_index
    ) {
        std::size_t field = 1;
        for (std::size_t index = 0; index < variant_index; ++index) {
            field += definition.variants[index].payload_types.size();
        }
        return field + payload_index;
    }

    void emit_enum_type_definitions() {
        for (const ir::EnumDefinition& definition : module_.enums) {
            out_ << "%sao_enum_" << sanitize(definition.name)
                 << " = type { i32";
            for (const ir::EnumVariant& variant : definition.variants) {
                for (const Type& payload : variant.payload_types) {
                    out_ << ", " << llvm_type(payload);
                }
            }
            out_ << " }\n";
        }
        if (!module_.enums.empty()) {
            out_ << '\n';
        }
    }

    void emit_string_globals() {
        for (const auto& [symbol, value] : string_globals_) {
            emit_c_string_global(symbol, value);
        }

        if (!string_globals_.empty()) {
            out_ << '\n';
        }
    }

    void emit_global_declarations() {
        for (const Global& global : module_.globals) {
            const std::string symbol = global_symbol(global.name);

            if (global.type.kind == TypeKind::Str) {
                out_ << '@' << symbol << " = internal global ptr null\n";
            } else {
                out_ << '@' << symbol << " = internal global "
                     << llvm_type(global.type) << " zeroinitializer\n";
            }

            out_ << '@' << initialized_symbol(symbol)
                 << " = internal global i1 false\n";
        }

        if (!module_.globals.empty()) {
            out_ << '\n';
        }
    }

    void emit_trap_definition(
        const std::string& name,
        const std::string& message_symbol,
        const std::string& message
    ) {
        out_ << "define internal void @" << name << "() {\n";
        out_ << "entry:\n";
        out_ << "  %ignored = call i64 @write(i32 2, ptr @"
             << message_symbol << ", i64 " << message.size() << ")\n";
        out_ << "  call void @exit(i32 1)\n";
        out_ << "  unreachable\n";
        out_ << "}\n\n";
    }

    void emit_trap_functions() {
        const std::vector<std::pair<std::string, std::string>> traps = {
            {"sao_msg_overflow", "SAOFARA runtime error: integer overflow\n"},
            {"sao_msg_underflow", "SAOFARA runtime error: integer underflow\n"},
            {"sao_msg_division_by_zero", "SAOFARA runtime error: division by zero\n"},
            {"sao_msg_remainder_by_zero", "SAOFARA runtime error: remainder by zero\n"},
            {"sao_msg_uninitialized_global", "SAOFARA runtime error: load of an uninitialized global\n"},
            {"sao_msg_unreachable", "SAOFARA runtime error: unreachable code executed\n"},
            {"sao_msg_contract_violation", "SAOFARA runtime error: contract violation\n"},
            {"sao_msg_bounds", "SAOFARA runtime error: array index out of bounds\n"},
            {"sao_msg_enum_payload", "SAOFARA runtime error: invalid enum payload access\n"},
            {"sao_msg_numeric_conversion", "SAOFARA runtime error: numeric conversion failed\n"}
        };

        for (const auto& [symbol, message] : traps) {
            emit_c_string_global(symbol, message);
        }

        out_ << '\n';
        emit_trap_definition(
            "sao_trap_overflow",
            "sao_msg_overflow",
            traps[0].second
        );
        emit_trap_definition(
            "sao_trap_underflow",
            "sao_msg_underflow",
            traps[1].second
        );
        emit_trap_definition(
            "sao_trap_division_by_zero",
            "sao_msg_division_by_zero",
            traps[2].second
        );
        emit_trap_definition(
            "sao_trap_remainder_by_zero",
            "sao_msg_remainder_by_zero",
            traps[3].second
        );
        emit_trap_definition(
            "sao_trap_uninitialized_global",
            "sao_msg_uninitialized_global",
            traps[4].second
        );
        emit_trap_definition(
            "sao_trap_unreachable",
            "sao_msg_unreachable",
            traps[5].second
        );
        emit_trap_definition(
            "sao_trap_contract_violation",
            "sao_msg_contract_violation",
            traps[6].second
        );
        emit_trap_definition(
            "sao_trap_bounds",
            "sao_msg_bounds",
            traps[7].second
        );
        emit_trap_definition(
            "sao_trap_enum_payload",
            "sao_msg_enum_payload",
            traps[8].second
        );
        emit_trap_definition(
            "sao_trap_numeric_conversion",
            "sao_msg_numeric_conversion",
            traps[9].second
        );
    }

    void emit_enum_payload_helpers() {
        for (const ir::EnumDefinition& definition : module_.enums) {
            Type enum_type{TypeKind::Enum};
            enum_type.enum_name = definition.name;
            const std::string enum_llvm = llvm_type(enum_type);

            for (std::size_t variant_index = 0;
                 variant_index < definition.variants.size();
                 ++variant_index) {
                const ir::EnumVariant& variant =
                    definition.variants[variant_index];

                for (std::size_t payload_index = 0;
                     payload_index < variant.payload_types.size();
                     ++payload_index) {
                    const Type& payload_type =
                        variant.payload_types[payload_index];
                    const std::string payload_llvm = llvm_type(payload_type);
                    const std::string helper = enum_payload_helper(
                        definition.name, variant.name, payload_index
                    );
                    const std::size_t field = enum_payload_field_index(
                        definition, variant_index, payload_index
                    );

                    out_ << "define internal " << payload_llvm << " @"
                         << helper << "(" << enum_llvm << " %value) {\n";
                    out_ << "entry:\n";
                    out_ << "  %tag = extractvalue " << enum_llvm
                         << " %value, 0\n";
                    out_ << "  %matches = icmp eq i32 %tag, "
                         << variant_index << "\n";
                    out_ << "  br i1 %matches, label %ok, label %bad\n";
                    out_ << "bad:\n";
                    out_ << "  call void @sao_trap_enum_payload()\n";
                    out_ << "  unreachable\n";
                    out_ << "ok:\n";
                    out_ << "  %payload = extractvalue " << enum_llvm
                         << " %value, " << field << "\n";
                    out_ << "  ret " << payload_llvm << " %payload\n";
                    out_ << "}\n\n";
                }
            }
        }
    }

    void emit_load_helper(TypeKind kind) {
        const std::string suffix = load_suffix(kind);

        if (suffix.empty()) {
            return;
        }

        const std::string type = llvm_type(kind);
        out_ << "define internal " << type << " @sao_load_" << suffix
             << "(ptr %data, ptr %initialized) {\n";
        out_ << "entry:\n";
        out_ << "  %init = load i1, ptr %initialized\n";
        out_ << "  br i1 %init, label %ok, label %trap\n";
        out_ << "trap:\n";
        out_ << "  call void @sao_trap_uninitialized_global()\n";
        out_ << "  unreachable\n";
        out_ << "ok:\n";
        out_ << "  %value = load " << type << ", ptr %data\n";
        out_ << "  ret " << type << " %value\n";
        out_ << "}\n\n";
    }

    void emit_load_helpers() {
        const std::vector<TypeKind> kinds = {
            TypeKind::Bool,
            TypeKind::I8,
            TypeKind::I16,
            TypeKind::I32,
            TypeKind::I64,
            TypeKind::U8,
            TypeKind::U16,
            TypeKind::U32,
            TypeKind::U64,
            TypeKind::F32,
            TypeKind::F64,
            TypeKind::Str
        };

        for (const TypeKind kind : kinds) {
            emit_load_helper(kind);
        }
    }

    void emit_enum_global_load_helpers() {
        for (const ir::EnumDefinition& definition : module_.enums) {
            Type enum_type{TypeKind::Enum};
            enum_type.enum_name = definition.name;
            const std::string type = llvm_type(enum_type);
            const std::string helper = "sao_load_enum_" + sanitize(definition.name);

            out_ << "define internal " << type << " @" << helper
                 << "(ptr %data, ptr %initialized) {\n";
            out_ << "entry:\n";
            out_ << "  %init = load i1, ptr %initialized\n";
            out_ << "  br i1 %init, label %ok, label %trap\n";
            out_ << "trap:\n";
            out_ << "  call void @sao_trap_uninitialized_global()\n";
            out_ << "  unreachable\n";
            out_ << "ok:\n";
            out_ << "  %value = load " << type << ", ptr %data\n";
            out_ << "  ret " << type << " %value\n";
            out_ << "}\n\n";
        }
    }

    void emit_arithmetic_helper(TypeKind kind, IntegerOp op) {
        const std::string suffix = integer_suffix(kind);
        const std::string type = llvm_type(kind);
        const bool signed_kind = is_signed(kind);
        const std::string helper_name =
            "sao_" + suffix + "_" + [&]() {
                switch (op) {
                    case IntegerOp::Add: return "add";
                    case IntegerOp::Subtract: return "sub";
                    case IntegerOp::Multiply: return "mul";
                    case IntegerOp::Divide: return "div";
                    case IntegerOp::Remainder: return "rem";
                    case IntegerOp::Negate: return "neg";
                }
                return "unknown";
            }();

        if (op == IntegerOp::Negate) {
            if (!signed_kind) {
                return;
            }

            out_ << "define internal " << type << " @" << helper_name
                 << "(" << type << " %a) {\n";
            out_ << "entry:\n";
            out_ << "  %minimum = icmp eq " << type << " %a, "
                 << min_literal(kind) << "\n";
            out_ << "  br i1 %minimum, label %overflow, label %ok\n";
            out_ << "overflow:\n";
            out_ << "  call void @sao_trap_overflow()\n";
            out_ << "  unreachable\n";
            out_ << "ok:\n";
            out_ << "  %result = sub " << type << " 0, %a\n";
            out_ << "  ret " << type << " %result\n";
            out_ << "}\n\n";
            return;
        }

        out_ << "define internal " << type << " @" << helper_name
             << "(" << type << " %a, " << type << " %b) {\n";
        out_ << "entry:\n";

        if (op == IntegerOp::Divide || op == IntegerOp::Remainder) {
            out_ << "  %zero = icmp eq " << type << " %b, 0\n";
            out_ << "  br i1 %zero, label %div_zero, label %check\n";
            out_ << "div_zero:\n";
            out_ << "  call void @sao_trap_"
                 << (op == IntegerOp::Divide ? "division" : "remainder")
                 << "_by_zero()\n";
            out_ << "  unreachable\n";
            out_ << "check:\n";

            if (signed_kind) {
                out_ << "  %minimum = icmp eq " << type << " %a, "
                     << min_literal(kind) << "\n";
                out_ << "  %minus_one = icmp eq " << type << " %b, -1\n";
                out_ << "  %overflow = and i1 %minimum, %minus_one\n";

                if (op == IntegerOp::Divide) {
                    out_ << "  br i1 %overflow, label %overflow_trap, "
                            "label %ok\n";
                    out_ << "overflow_trap:\n";
                    out_ << "  call void @sao_trap_overflow()\n";
                    out_ << "  unreachable\n";
                    out_ << "ok:\n";
                    out_ << "  %result = sdiv " << type << " %a, %b\n";
                } else {
                    out_ << "  br i1 %overflow, label %special, label %ok\n";
                    out_ << "special:\n";
                    out_ << "  ret " << type << " 0\n";
                    out_ << "ok:\n";
                    out_ << "  %result = srem " << type << " %a, %b\n";
                }
            } else {
                out_ << "  br label %ok\n";
                out_ << "ok:\n";
                out_ << "  %result = "
                     << (op == IntegerOp::Divide ? "udiv" : "urem")
                     << " " << type << " %a, %b\n";
            }

            out_ << "  ret " << type << " %result\n";
            out_ << "}\n\n";
            return;
        }

        const std::string intrinsic = signed_kind
            ? (op == IntegerOp::Add ? "sadd"
               : op == IntegerOp::Subtract ? "ssub"
                                           : "smul")
            : (op == IntegerOp::Add ? "uadd"
               : op == IntegerOp::Subtract ? "usub"
                                           : "umul");

        out_ << "  %pair = call { " << type << ", i1 } @llvm."
             << intrinsic << ".with.overflow." << type << "("
             << type << " %a, " << type << " %b)\n";
        out_ << "  %result = extractvalue { " << type
             << ", i1 } %pair, 0\n";
        out_ << "  %overflow = extractvalue { " << type
             << ", i1 } %pair, 1\n";

        if (signed_kind) {
            out_ << "  br i1 %overflow, label %overflow_check, label %ok\n";
            out_ << "overflow_check:\n";

            if (op == IntegerOp::Add) {
                out_ << "  %a_negative = icmp slt " << type << " %a, 0\n";
                out_ << "  %b_negative = icmp slt " << type << " %b, 0\n";
                out_ << "  %underflow = and i1 %a_negative, %b_negative\n";
            } else if (op == IntegerOp::Subtract) {
                out_ << "  %underflow = icmp sgt " << type << " %b, 0\n";
            } else {
                out_ << "  %a_negative = icmp slt " << type << " %a, 0\n";
                out_ << "  %b_negative = icmp slt " << type << " %b, 0\n";
                out_ << "  %same_sign = icmp eq i1 %a_negative, %b_negative\n";
                out_ << "  br i1 %same_sign, label %overflow_trap, "
                        "label %underflow_trap\n";
                out_ << "underflow_trap:\n";
                out_ << "  call void @sao_trap_underflow()\n";
                out_ << "  unreachable\n";
                out_ << "overflow_trap:\n";
                out_ << "  call void @sao_trap_overflow()\n";
                out_ << "  unreachable\n";
                out_ << "ok:\n";
                out_ << "  ret " << type << " %result\n";
                out_ << "}\n\n";
                return;
            }

            out_ << "  br i1 %underflow, label %underflow_trap, "
                    "label %overflow_trap\n";
            out_ << "underflow_trap:\n";
            out_ << "  call void @sao_trap_underflow()\n";
            out_ << "  unreachable\n";
            out_ << "overflow_trap:\n";
            out_ << "  call void @sao_trap_overflow()\n";
            out_ << "  unreachable\n";
        } else if (op == IntegerOp::Subtract) {
            out_ << "  br i1 %overflow, label %underflow_trap, label %ok\n";
            out_ << "underflow_trap:\n";
            out_ << "  call void @sao_trap_underflow()\n";
            out_ << "  unreachable\n";
        } else {
            out_ << "  br i1 %overflow, label %overflow_trap, label %ok\n";
            out_ << "overflow_trap:\n";
            out_ << "  call void @sao_trap_overflow()\n";
            out_ << "  unreachable\n";
        }

        out_ << "ok:\n";
        out_ << "  ret " << type << " %result\n";
        out_ << "}\n\n";
    }

    void emit_arithmetic_helpers() {
        const std::vector<TypeKind> kinds = {
            TypeKind::I8,
            TypeKind::I16,
            TypeKind::I32,
            TypeKind::I64,
            TypeKind::U8,
            TypeKind::U16,
            TypeKind::U32,
            TypeKind::U64
        };

        for (const TypeKind kind : kinds) {
            for (const IntegerOp op : {
                     IntegerOp::Add,
                     IntegerOp::Subtract,
                     IntegerOp::Multiply,
                     IntegerOp::Divide,
                     IntegerOp::Remainder,
                     IntegerOp::Negate
                 }) {
                emit_arithmetic_helper(kind, op);
            }
        }
    }

    [[nodiscard]] std::string operand(ValueId value) {
        const auto iterator = operands_.find(value);

        if (iterator != operands_.end()) {
            return iterator->second;
        }

        return reg(value);
    }

    [[nodiscard]] std::string typed_operand(
        ValueId value,
        TypeKind kind
    ) {
        return llvm_type(kind) + " " + operand(value);
    }

    [[nodiscard]] std::string typed_operand(
        ValueId value,
        const Type& type
    ) {
        return llvm_type(type) + " " + operand(value);
    }

    [[nodiscard]] std::string string_operand(
        ValueId value,
        TypeKind kind,
        ValueId result,
        std::string_view tag
    ) {
        if (kind != TypeKind::StrMutRef) {
            return typed_operand(value, kind);
        }

        const std::string loaded =
            "%sload" + std::to_string(result) + "." + std::string(tag);
        out_ << "  " << loaded << " = load ptr, ptr "
             << operand(value) << '\n';
        return "ptr " + loaded;
    }

    [[nodiscard]] std::string constant_operand(const Instruction& instruction) {
        const TypeKind kind = instruction.type.kind;
        const auto& literal = instruction.literal;

        switch (kind) {
            case TypeKind::Bool:
                if (literal.kind != ast::LiteralValue::Kind::Bool) {
                    fail("bool constant has the wrong literal kind");
                    return {};
                }
                return literal.boolean ? "true" : "false";
            case TypeKind::I8:
            case TypeKind::I16:
            case TypeKind::I32:
            case TypeKind::I64:
                if (literal.kind !=
                    ast::LiteralValue::Kind::SignedInteger) {
                    fail("signed constant has the wrong literal kind");
                    return {};
                }
                return std::to_string(literal.signed_integer);
            case TypeKind::U8:
            case TypeKind::U16:
            case TypeKind::U32:
            case TypeKind::U64:
                if (literal.kind !=
                    ast::LiteralValue::Kind::UnsignedInteger) {
                    fail("unsigned constant has the wrong literal kind");
                    return {};
                }
                return std::to_string(literal.unsigned_integer);
            case TypeKind::F32:
            case TypeKind::F64:
                if (literal.kind != ast::LiteralValue::Kind::Float) {
                    fail("float constant has the wrong literal kind");
                    return {};
                }
                return float_literal(kind, literal.floating);
            case TypeKind::Str:
                if (literal.kind != ast::LiteralValue::Kind::String) {
                    fail("string constant has the wrong literal kind");
                    return {};
                }
                return "@" + add_string(literal.string);
            case TypeKind::StrRef:
            case TypeKind::StrMutRef:
                fail("reference constant is not supported");
                return {};
            case TypeKind::Tuple:
            case TypeKind::Array:
            case TypeKind::Struct:
            case TypeKind::Enum:
            case TypeKind::Unit:
            case TypeKind::Invalid:
                fail("constant has an invalid type");
                return {};
        }

        fail("unknown constant type");
        return {};
    }

    void collect_constants(const Function& function) {
        for (const BasicBlock& block : function.blocks) {
            for (const Instruction& instruction : block.instructions) {
                if (instruction.kind != InstructionKind::Constant ||
                    !instruction.has_result()) {
                    continue;
                }

                const std::string value = constant_operand(instruction);

                if (failed_) {
                    return;
                }

                operands_[instruction.result] = value;
            }
        }
    }

    [[nodiscard]] std::string integer_compare_predicate(
        TokenType op,
        bool signed_kind
    ) {
        switch (op) {
            case TokenType::Less: return signed_kind ? "slt" : "ult";
            case TokenType::LessEqual: return signed_kind ? "sle" : "ule";
            case TokenType::Greater: return signed_kind ? "sgt" : "ugt";
            case TokenType::GreaterEqual: return signed_kind ? "sge" : "uge";
            case TokenType::EqualEqual: return "eq";
            case TokenType::BangEqual: return "ne";
            default: return {};
        }
    }

    [[nodiscard]] std::string float_compare_predicate(TokenType op) {
        switch (op) {
            case TokenType::Less: return "olt";
            case TokenType::LessEqual: return "ole";
            case TokenType::Greater: return "ogt";
            case TokenType::GreaterEqual: return "oge";
            case TokenType::EqualEqual: return "oeq";
            case TokenType::BangEqual: return "une";
            default: return {};
        }
    }

    [[nodiscard]] std::string arithmetic_helper_name(
        TypeKind kind,
        TokenType op
    ) {
        const std::string suffix = integer_suffix(kind);
        std::string operation;

        switch (op) {
            case TokenType::Plus: operation = "add"; break;
            case TokenType::Minus: operation = "sub"; break;
            case TokenType::Star: operation = "mul"; break;
            case TokenType::Slash: operation = "div"; break;
            case TokenType::Percent: operation = "rem"; break;
            default: break;
        }

        if (suffix.empty() || operation.empty()) {
            return {};
        }

        return "sao_" + suffix + "_" + operation;
    }

    void emit_instruction(
        const Function& function,
        const Instruction& instruction
    ) {
        switch (instruction.kind) {
            case InstructionKind::Constant:
                return;
            case InstructionKind::Tuple: {
                if (instruction.operands.empty() ||
                    instruction.type.kind != TypeKind::Tuple ||
                    instruction.type.elements.size() !=
                        instruction.operands.size()) {
                    fail("invalid tuple instruction");
                    return;
                }

                std::string aggregate = "undef";

                for (std::size_t index = 0;
                     index < instruction.operands.size();
                     ++index) {
                    const std::string target =
                        index + 1 == instruction.operands.size()
                            ? reg(instruction.result)
                            : "%vt" + std::to_string(instruction.result) +
                                  "." + std::to_string(index);
                    out_ << "  " << target << " = insertvalue "
                         << llvm_type(instruction.type) << ' ' << aggregate
                         << ", "
                         << typed_operand(
                                instruction.operands[index],
                                instruction.type.elements[index]
                            )
                         << ", " << index << '\n';
                    aggregate = target;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Extract: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1) {
                    fail("invalid tuple extract instruction");
                    return;
                }

                const Type base =
                    function.value_type(instruction.operands[0]);

                if (base.kind != TypeKind::Tuple ||
                    instruction.literal.kind !=
                        ast::LiteralValue::Kind::UnsignedInteger ||
                    instruction.literal.unsigned_integer >=
                        base.elements.size()) {
                    fail("invalid tuple extract index");
                    return;
                }

                out_ << "  " << reg(instruction.result)
                     << " = extractvalue " << llvm_type(base) << ' '
                     << operand(instruction.operands[0]) << ", "
                     << instruction.literal.unsigned_integer << '\n';
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Array: {
                if (!instruction.has_result() ||
                    instruction.type.kind != TypeKind::Array ||
                    instruction.type.elements.size() != 1 ||
                    instruction.type.array_length !=
                        instruction.operands.size()) {
                    fail("invalid array instruction");
                    return;
                }

                std::string aggregate = "undef";

                for (std::size_t index = 0;
                     index < instruction.operands.size();
                     ++index) {
                    const std::string target =
                        index + 1 == instruction.operands.size()
                            ? reg(instruction.result)
                            : "%va" + std::to_string(instruction.result) +
                                  "." + std::to_string(index);
                    out_ << "  " << target << " = insertvalue "
                         << llvm_type(instruction.type) << ' ' << aggregate
                         << ", "
                         << typed_operand(
                                instruction.operands[index],
                                instruction.type.elements[0]
                            )
                         << ", " << index << '\n';
                    aggregate = target;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::ArrayGet: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 2) {
                    fail("invalid array get instruction");
                    return;
                }

                const Type base =
                    function.value_type(instruction.operands[0]);
                const Type index =
                    function.value_type(instruction.operands[1]);

                if (base.kind != TypeKind::Array ||
                    base.elements.size() != 1 ||
                    !types::is_integer(index.kind)) {
                    fail("invalid array get operands");
                    return;
                }

                std::string index_value = operand(instruction.operands[1]);

                if (index.kind != TypeKind::I64 &&
                    index.kind != TypeKind::U64) {
                    const std::string cast =
                        "%ai" + std::to_string(instruction.result);
                    out_ << "  " << cast << " = "
                         << (is_signed(index.kind) ? "sext" : "zext") << ' '
                         << llvm_type(index) << ' ' << index_value
                         << " to i64\n";
                    index_value = cast;
                }

                const std::string slot =
                    "%aslot" + std::to_string(instruction.result);

                out_ << "  store " << llvm_type(base) << ' '
                     << operand(instruction.operands[0]) << ", ptr "
                     << slot << '\n';
                out_ << "  " << reg(instruction.result) << " = call "
                     << llvm_type(base.elements[0]) << " @"
                     << array_load_helper(base) << "(ptr " << slot
                     << ", i64 " << index_value << ")\n";
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Struct: {
                if (!instruction.has_result() ||
                    instruction.type.kind != TypeKind::Struct ||
                    instruction.type.elements.size() !=
                        instruction.operands.size()) {
                    fail("invalid struct instruction");
                    return;
                }

                std::string aggregate = "undef";

                for (std::size_t index = 0;
                     index < instruction.operands.size();
                     ++index) {
                    const std::string target =
                        index + 1 == instruction.operands.size()
                            ? reg(instruction.result)
                            : "%vs" + std::to_string(instruction.result) +
                                  "." + std::to_string(index);
                    out_ << "  " << target << " = insertvalue "
                         << llvm_type(instruction.type) << ' ' << aggregate
                         << ", "
                         << typed_operand(
                                instruction.operands[index],
                                instruction.type.elements[index]
                            )
                         << ", " << index << '\n';
                    aggregate = target;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::EnumConstruct: {
                if (!instruction.has_result() ||
                    instruction.type.kind != TypeKind::Enum ||
                    instruction.literal.kind !=
                        ast::LiteralValue::Kind::UnsignedInteger) {
                    fail("invalid enum construction instruction");
                    return;
                }

                const auto definition = std::find_if(
                    module_.enums.begin(),
                    module_.enums.end(),
                    [&](const ir::EnumDefinition& candidate) {
                        return candidate.name == instruction.type.enum_name;
                    }
                );
                if (definition == module_.enums.end() ||
                    instruction.literal.unsigned_integer >=
                        definition->variants.size()) {
                    fail("LLVM backend cannot find the enum variant definition");
                    return;
                }

                const std::size_t variant_index =
                    static_cast<std::size_t>(instruction.literal.unsigned_integer);
                const ir::EnumVariant& variant =
                    definition->variants[variant_index];
                if (variant.name != instruction.symbol ||
                    variant.payload_types.size() != instruction.operands.size()) {
                    fail("LLVM enum construction has an invalid variant or payload arity");
                    return;
                }

                const std::string enum_llvm = llvm_type(instruction.type);
                std::string aggregate = "undef";
                std::string target = instruction.operands.empty()
                    ? reg(instruction.result)
                    : "%ve" + std::to_string(instruction.result) + ".tag";
                out_ << "  " << target << " = insertvalue " << enum_llvm
                     << " " << aggregate << ", i32 " << variant_index
                     << ", 0\n";
                aggregate = target;

                for (std::size_t index = 0;
                     index < instruction.operands.size();
                     ++index) {
                    const ValueId payload = instruction.operands[index];
                    if (function.value_type(payload) !=
                        variant.payload_types[index]) {
                        fail("LLVM enum payload operand type does not match its declaration");
                        return;
                    }
                    const std::size_t field = enum_payload_field_index(
                        *definition, variant_index, index
                    );
                    target = index + 1 == instruction.operands.size()
                        ? reg(instruction.result)
                        : "%ve" + std::to_string(instruction.result) + "." +
                              std::to_string(index);
                    out_ << "  " << target << " = insertvalue " << enum_llvm
                         << " " << aggregate << ", "
                         << typed_operand(payload, variant.payload_types[index])
                         << ", " << field << '\n';
                    aggregate = target;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::EnumTag: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1) {
                    fail("invalid enum tag instruction");
                    return;
                }

                const Type enum_type =
                    function.value_type(instruction.operands[0]);
                if (enum_type.kind != TypeKind::Enum) {
                    fail("enum tag operand is not an enum");
                    return;
                }

                out_ << "  " << reg(instruction.result) << " = extractvalue "
                     << llvm_type(enum_type) << " "
                     << operand(instruction.operands[0]) << ", 0\n";
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::EnumPayload: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1 ||
                    instruction.literal.kind !=
                        ast::LiteralValue::Kind::UnsignedInteger) {
                    fail("invalid enum payload extraction instruction");
                    return;
                }

                const Type enum_type =
                    function.value_type(instruction.operands[0]);
                if (enum_type.kind != TypeKind::Enum) {
                    fail("enum payload operand is not an enum");
                    return;
                }
                const auto definition = std::find_if(
                    module_.enums.begin(),
                    module_.enums.end(),
                    [&](const ir::EnumDefinition& candidate) {
                        return candidate.name == enum_type.enum_name;
                    }
                );
                if (definition == module_.enums.end()) {
                    fail("enum payload extraction references an unknown enum");
                    return;
                }
                const auto variant = std::find_if(
                    definition->variants.begin(),
                    definition->variants.end(),
                    [&](const ir::EnumVariant& candidate) {
                        return candidate.name == instruction.symbol;
                    }
                );
                if (variant == definition->variants.end() ||
                    instruction.literal.unsigned_integer >=
                        variant->payload_types.size() ||
                    variant->payload_types[
                        instruction.literal.unsigned_integer
                    ] != instruction.type) {
                    fail("enum payload extraction does not match its variant declaration");
                    return;
                }

                const std::string helper = enum_payload_helper(
                    enum_type.enum_name,
                    instruction.symbol,
                    static_cast<std::size_t>(
                        instruction.literal.unsigned_integer
                    )
                );
                out_ << "  " << reg(instruction.result) << " = call "
                     << llvm_type(instruction.type) << " @" << helper << "("
                     << typed_operand(instruction.operands[0], enum_type)
                     << ")\n";
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Field: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1) {
                    fail("invalid struct field instruction");
                    return;
                }

                const Type base =
                    function.value_type(instruction.operands[0]);

                if (base.kind != TypeKind::Struct ||
                    instruction.literal.kind !=
                        ast::LiteralValue::Kind::UnsignedInteger ||
                    instruction.literal.unsigned_integer >=
                        base.elements.size()) {
                    fail("invalid struct field index");
                    return;
                }

                out_ << "  " << reg(instruction.result)
                     << " = extractvalue " << llvm_type(base) << ' '
                     << operand(instruction.operands[0]) << ", "
                     << instruction.literal.unsigned_integer << '\n';
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Phi: {
                if (!instruction.has_result() ||
                    instruction.incoming.empty()) {
                    fail("invalid phi instruction");
                    return;
                }

                out_ << "  " << reg(instruction.result) << " = phi "
                     << llvm_type(instruction.type) << " ";

                for (std::size_t index = 0;
                     index < instruction.incoming.size();
                     ++index) {
                    if (index != 0) {
                        out_ << ", ";
                    }

                    const auto& incoming = instruction.incoming[index];
                    out_ << '[' << operand(incoming.value) << ", %"
                         << block_label(incoming.block) << ']';
                }

                out_ << '\n';
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Cast: {
                if (!instruction.has_result() || instruction.operands.size() != 1) { fail("invalid numeric cast instruction"); return; }
                const TypeKind source=function.value_type(instruction.operands[0]).kind;
                const TypeKind target=instruction.type.kind;
                out_ << "  " << reg(instruction.result) << " = call " << llvm_type(target)
                     << " @" << numeric_cast_helper_name(source,target) << '(' 
                     << typed_operand(instruction.operands[0],source) << ")\n";
                operands_[instruction.result]=reg(instruction.result);
                return;
            }
            case InstructionKind::Unary: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1) {
                    fail("invalid unary instruction");
                    return;
                }

                const std::string value = typed_operand(
                    instruction.operands[0],
                    instruction.type.kind
                );

                if (instruction.op == TokenType::Bang) {
                    out_ << "  " << reg(instruction.result)
                         << " = xor " << value << ", true\n";
                } else if (instruction.op == TokenType::Minus) {
                    if (instruction.type.kind == TypeKind::F32 ||
                        instruction.type.kind == TypeKind::F64) {
                        out_ << "  " << reg(instruction.result)
                             << " = fneg " << value << '\n';
                    } else {
                        const std::string helper =
                            "sao_" + integer_suffix(instruction.type.kind) +
                            "_neg";

                        if (integer_suffix(instruction.type.kind).empty()) {
                            fail("integer negation on a non-integer type");
                            return;
                        }

                        out_ << "  " << reg(instruction.result) << " = call "
                             << llvm_type(instruction.type.kind) << " @"
                             << helper << '(' << value << ")\n";
                    }
                } else if (instruction.op == TokenType::Amp) {
                    operands_[instruction.result] =
                        operand(instruction.operands[0]);
                    return;
                } else {
                    fail("unsupported unary operator");
                    return;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Binary: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 2) {
                    fail("invalid binary instruction");
                    return;
                }

                const TypeKind operand_kind =
                    function.value_type(instruction.operands[0]).kind;
                const std::string left = typed_operand(
                    instruction.operands[0],
                    operand_kind
                );
                const std::string right =
                    operand(instruction.operands[1]);
                const std::string right_typed = typed_operand(
                    instruction.operands[1],
                    operand_kind
                );

                if (types::is_integer(operand_kind)) {
                    const std::string predicate =
                        integer_compare_predicate(
                            instruction.op,
                            is_signed(operand_kind)
                        );

                    if (!predicate.empty()) {
                        out_ << "  " << reg(instruction.result)
                             << " = icmp " << predicate << ' '
                             << left << ", " << right << '\n';
                    } else {
                        const std::string helper = arithmetic_helper_name(
                            operand_kind,
                            instruction.op
                        );

                        if (helper.empty()) {
                            fail("unsupported integer binary operator");
                            return;
                        }

                        out_ << "  " << reg(instruction.result) << " = call "
                             << llvm_type(instruction.type.kind) << " @"
                             << helper << '(' << left << ", "
                             << right_typed << ")\n";
                    }
                } else if (types::is_float(operand_kind)) {
                    const std::string predicate =
                        float_compare_predicate(instruction.op);

                    if (!predicate.empty()) {
                        out_ << "  " << reg(instruction.result)
                             << " = fcmp " << predicate << ' '
                             << left << ", " << right << '\n';
                    } else {
                        std::string operation;

                        switch (instruction.op) {
                            case TokenType::Plus: operation = "fadd"; break;
                            case TokenType::Minus: operation = "fsub"; break;
                            case TokenType::Star: operation = "fmul"; break;
                            case TokenType::Slash: operation = "fdiv"; break;
                            default: break;
                        }

                        if (operation.empty()) {
                            fail("unsupported floating-point operator");
                            return;
                        }

                        out_ << "  " << reg(instruction.result) << " = "
                             << operation << ' ' << left << ", " << right
                             << '\n';
                    }
                } else if (operand_kind == TypeKind::Bool) {
                    if (instruction.op == TokenType::AndAnd) {
                        out_ << "  " << reg(instruction.result)
                             << " = and " << left << ", " << right
                             << '\n';
                    } else if (instruction.op == TokenType::OrOr) {
                        out_ << "  " << reg(instruction.result)
                             << " = or " << left << ", " << right
                             << '\n';
                    } else if (instruction.op == TokenType::EqualEqual ||
                               instruction.op == TokenType::BangEqual) {
                        out_ << "  " << reg(instruction.result)
                             << " = icmp "
                             << (instruction.op == TokenType::EqualEqual
                                     ? "eq"
                                     : "ne")
                             << ' ' << left << ", " << right << '\n';
                    } else {
                        fail("unsupported boolean binary operator");
                        return;
                    }
                } else if (types::is_reference(operand_kind) ||
                           operand_kind == TypeKind::Str) {
                    const TypeKind left_kind =
                        function.value_type(instruction.operands[0]).kind;
                    const TypeKind right_kind =
                        function.value_type(instruction.operands[1]).kind;
                    const std::string left_string = string_operand(
                        instruction.operands[0],
                        left_kind,
                        instruction.result,
                        "l"
                    );
                    const std::string right_string = string_operand(
                        instruction.operands[1],
                        right_kind,
                        instruction.result,
                        "r"
                    );

                    out_ << "  %cmp" << instruction.result
                         << " = call i32 @strcmp(" << left_string << ", "
                         << right_string << ")\n";

                    if (instruction.op == TokenType::EqualEqual ||
                        instruction.op == TokenType::BangEqual) {
                        out_ << "  " << reg(instruction.result)
                             << " = icmp "
                             << (instruction.op == TokenType::EqualEqual
                                     ? "eq"
                                     : "ne")
                             << " i32 %cmp" << instruction.result
                             << ", 0\n";
                    } else {
                        const std::string predicate =
                            integer_compare_predicate(instruction.op, true);

                        if (predicate.empty()) {
                            fail("unsupported string comparison");
                            return;
                        }

                        out_ << "  " << reg(instruction.result)
                             << " = icmp " << predicate << " i32 %cmp"
                             << instruction.result << ", 0\n";
                    }
                } else {
                    fail("unsupported binary operand type");
                    return;
                }

                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::Call: {
                if (instruction.symbol == "input") {
                    if (instruction.operands.size() != 1 ||
                        !instruction.has_result() ||
                        instruction.type.kind != TypeKind::I32) {
                        fail("invalid input builtin instruction");
                        return;
                    }
                    const std::string buffer = "%io.buffer" +
                        std::to_string(instruction.result);
                    const std::string token = "%io.token" +
                        std::to_string(instruction.result);
                    const std::string end_pointer = "%io.end" +
                        std::to_string(instruction.result);
                    const std::string parsed = "%io.parsed" +
                        std::to_string(instruction.result);
                    const std::string prompt = "%io.prompt" +
                        std::to_string(instruction.result);
                    const std::string scan = "%io.scan" +
                        std::to_string(instruction.result);
                    const std::string scan_ok = "%io.scan_ok" +
                        std::to_string(instruction.result);
                    const std::string has_digits = "%io.has_digits" +
                        std::to_string(instruction.result);
                    const std::string last_char = "%io.last_char" +
                        std::to_string(instruction.result);
                    const std::string terminated = "%io.terminated" +
                        std::to_string(instruction.result);
                    const std::string lower = "%io.lower" +
                        std::to_string(instruction.result);
                    const std::string upper = "%io.upper" +
                        std::to_string(instruction.result);
                    const std::string range_ok = "%io.range_ok" +
                        std::to_string(instruction.result);
                    const std::string syntax_ok = "%io.syntax_ok" +
                        std::to_string(instruction.result);
                    const std::string valid = "%io.valid" +
                        std::to_string(instruction.result);
                    const std::string ok_label = "io.ok." +
                        std::to_string(instruction.result);
                    const std::string fail_label = "io.fail." +
                        std::to_string(instruction.result);
                    out_ << "  " << prompt
                         << " = call i32 (ptr, ...) @printf(ptr @sao_fmt_prompt, "
                         << typed_operand(instruction.operands[0], TypeKind::Str)
                         << ")\\n";
                    out_ << "  call i32 @fflush(ptr null)\\n";
                    out_ << "  " << buffer << " = alloca [128 x i8]\\n";
                    out_ << "  " << token << " = getelementptr inbounds [128 x i8], ptr "
                         << buffer << ", i64 0, i64 0\\n";
                    out_ << "  store i8 0, ptr " << token << "\\n";
                    out_ << "  " << scan
                         << " = call i32 (ptr, ...) @scanf(ptr @sao_fmt_input_i32, ptr "
                         << token << ")\\n";
                    out_ << "  " << end_pointer << " = alloca ptr\\n";
                    out_ << "  " << parsed << " = call i64 @strtoll(ptr " << token
                         << ", ptr " << end_pointer << ", i32 10)\\n";
                    const std::string end_value = "%io.end_value" +
                        std::to_string(instruction.result);
                    out_ << "  " << end_value << " = load ptr, ptr "
                         << end_pointer << "\\n";
                    out_ << "  " << has_digits << " = icmp ne ptr "
                         << end_value << ", " << token << "\\n";
                    out_ << "  " << last_char << " = load i8, ptr "
                         << end_value << "\\n";
                    out_ << "  " << terminated << " = icmp eq i8 "
                         << last_char << ", 0\\n";
                    out_ << "  " << lower << " = icmp sge i64 " << parsed
                         << ", -2147483648\\n";
                    out_ << "  " << upper << " = icmp sle i64 " << parsed
                         << ", 2147483647\\n";
                    out_ << "  " << range_ok << " = and i1 " << lower
                         << ", " << upper << "\\n";
                    const std::string syntax_digits = "%io.syntax_digits" +
                        std::to_string(instruction.result);
                    out_ << "  " << syntax_digits << " = and i1 " << has_digits
                         << ", " << terminated << "\\n";
                    out_ << "  " << scan_ok << " = icmp eq i32 " << scan
                         << ", 1\\n";
                    out_ << "  " << syntax_ok << " = and i1 " << syntax_digits
                         << ", " << scan_ok << "\\n";
                    const std::string all_valid = "%io.all_valid" +
                        std::to_string(instruction.result);
                    out_ << "  " << all_valid << " = and i1 " << syntax_ok
                         << ", " << range_ok << "\\n";
                    out_ << "  " << valid << " = icmp eq i1 " << all_valid
                         << ", true\\n";
                    out_ << "  br i1 " << valid << ", label %" << ok_label
                         << ", label %" << fail_label << "\\n";
                    out_ << fail_label << ":\\n";
                    out_ << "  call void @exit(i32 1)\\n";
                    out_ << "  unreachable\\n";
                    out_ << ok_label << ":\\n";
                    out_ << "  " << reg(instruction.result) << " = trunc i64 "
                         << parsed << " to i32\\n";
                    operands_[instruction.result] = reg(instruction.result);
                    return;
                }
                if (instruction.symbol == "print") {
                    if (instruction.operands.size() != 1 ||
                        instruction.has_result()) {
                        fail("invalid print builtin instruction");
                        return;
                    }
                    const TypeKind argument_kind =
                        function.value_type(instruction.operands[0]).kind;
                    if (argument_kind == TypeKind::Str) {
                        out_ << "  call i32 (ptr, ...) @printf(ptr @sao_fmt_string, "
                             << typed_operand(instruction.operands[0], TypeKind::Str)
                             << ")\n";
                    } else if (argument_kind == TypeKind::I32) {
                        out_ << "  call i32 (ptr, ...) @printf(ptr @sao_fmt_i32, "
                             << typed_operand(instruction.operands[0], TypeKind::I32)
                             << ")\n";
                    } else {
                        fail("print builtin supports only str and i32");
                    }
                    return;
                }
                const std::string symbol = function_symbol(instruction.symbol);

                if (symbol.empty()) {
                    fail("call to an unknown function '" +
                         instruction.symbol + "'");
                    return;
                }

                const Function* callee =
                    module_.find_function(instruction.symbol);

                if (callee == nullptr) {
                    fail("call target is missing from the module");
                    return;
                }

                std::string arguments;

                for (std::size_t index = 0;
                     index < instruction.operands.size();
                     ++index) {
                    if (index != 0) {
                        arguments += ", ";
                    }

                    if (index >= callee->parameters.size()) {
                        fail("call argument count does not match the callee");
                        return;
                    }

                    arguments += typed_operand(
                        instruction.operands[index],
                        callee->parameters[index].type
                    );
                }

                const std::string return_type =
                    llvm_type(callee->return_type);

                if (instruction.has_result()) {
                    out_ << "  " << reg(instruction.result) << " = call "
                         << return_type << " @" << symbol << '('
                         << arguments << ")\n";
                    operands_[instruction.result] = reg(instruction.result);
                } else {
                    out_ << "  call " << return_type << " @" << symbol
                         << '(' << arguments << ")\n";
                }

                return;
            }
            case InstructionKind::LoadGlobal: {
                const std::string symbol = global_symbol(instruction.symbol);

                if (symbol.empty()) {
                    fail("load from an unknown global '" +
                         instruction.symbol + "'");
                    return;
                }

                if (instruction.type.kind == TypeKind::Enum) {
                    const std::string helper =
                        "sao_load_enum_" + sanitize(instruction.type.enum_name);
                    out_ << "  " << reg(instruction.result) << " = call "
                         << llvm_type(instruction.type) << " @" << helper
                         << "(ptr @" << symbol << ", ptr @"
                         << initialized_symbol(symbol) << ")\n";
                    operands_[instruction.result] = reg(instruction.result);
                    return;
                }

                const std::string suffix = load_suffix(instruction.type.kind);

                if (suffix.empty()) {
                    fail("load from a global with an invalid type");
                    return;
                }

                out_ << "  " << reg(instruction.result) << " = call "
                     << llvm_type(instruction.type.kind) << " @sao_load_"
                     << suffix << "(ptr @" << symbol << ", ptr @"
                     << initialized_symbol(symbol) << ")\n";
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::StoreGlobal: {
                const std::string symbol = global_symbol(instruction.symbol);

                if (symbol.empty() || instruction.operands.size() != 1) {
                    fail("invalid store to global");
                    return;
                }

                out_ << "  store "
                     << typed_operand(
                            instruction.operands[0],
                            instruction.type
                        )
                     << ", ptr @" << symbol << '\n';
                out_ << "  store i1 true, ptr @"
                     << initialized_symbol(symbol) << '\n';
                return;
            }
            case InstructionKind::Alloca:
                return;
            case InstructionKind::LoadLocal: {
                if (!instruction.has_result() ||
                    instruction.operands.size() != 1) {
                    fail("invalid local load");
                    return;
                }

                out_ << "  " << reg(instruction.result)
                     << " = load ptr, ptr "
                     << operand(instruction.operands[0]) << '\n';
                operands_[instruction.result] = reg(instruction.result);
                return;
            }
            case InstructionKind::StoreLocal:
            case InstructionKind::StoreIndirect: {
                if (instruction.operands.size() != 2) {
                    fail("invalid local store");
                    return;
                }

                out_ << "  store ptr " << operand(instruction.operands[1])
                     << ", ptr " << operand(instruction.operands[0])
                     << '\n';
                return;
            }
        }

        fail("unknown instruction kind");
    }

    void emit_block(
        const Function& function,
        const BasicBlock& block
    ) {
        out_ << block_label(block.id) << ":\n";

        if (block.id == function.entry) {
            for (const BasicBlock& candidate : function.blocks) {
                for (const Instruction& instruction : candidate.instructions) {
                    if (instruction.kind == InstructionKind::ArrayGet) {
                        if (!instruction.has_result() ||
                            instruction.operands.empty()) {
                            fail("array get instruction has no base");
                            return;
                        }

                        const Type base =
                            function.value_type(instruction.operands[0]);
                        out_ << "  %aslot" << instruction.result
                             << " = alloca " << llvm_type(base) << '\n';
                        continue;
                    }

                    if (instruction.kind != InstructionKind::Alloca) {
                        continue;
                    }

                    if (!instruction.has_result()) {
                        fail("alloca instruction has no result");
                        return;
                    }

                    out_ << "  " << reg(instruction.result)
                         << " = alloca ptr\n";
                    operands_[instruction.result] = reg(instruction.result);
                }
            }
        }

        for (const Instruction& instruction : block.instructions) {
            if (instruction.kind == InstructionKind::Phi) {
                emit_instruction(function, instruction);
            }
        }

        for (const Instruction& instruction : block.instructions) {
            if (instruction.kind != InstructionKind::Phi) {
                emit_instruction(function, instruction);
            }
        }

        const ir::Terminator& terminator = block.terminator;

        switch (terminator.kind) {
            case TerminatorKind::Branch:
                out_ << "  br label %" << block_label(terminator.target)
                     << '\n';
                break;
            case TerminatorKind::ConditionalBranch:
                out_ << "  br i1 " << operand(terminator.condition)
                     << ", label %" << block_label(terminator.target)
                     << ", label %" << block_label(terminator.false_target)
                     << '\n';
                break;
            case TerminatorKind::ConditionalTrap:
                out_ << "  br i1 " << operand(terminator.condition)
                     << ", label %" << block_label(terminator.target)
                     << ", label %contract.fail." << block.id << '\n';
                out_ << "contract.fail." << block.id << ":\n";
                out_ << "  call void @sao_trap_contract_violation()\n";
                out_ << "  unreachable\n";
                break;
            case TerminatorKind::Return:
                if (function.return_type.kind == TypeKind::Unit) {
                    out_ << "  ret void\n";
                } else {
                    out_ << "  ret "
                         << typed_operand(
                                terminator.value,
                                function.return_type
                            )
                         << '\n';
                }
                break;
            case TerminatorKind::Unreachable:
                out_ << "  call void @sao_trap_unreachable()\n";
                out_ << "  unreachable\n";
                break;
            case TerminatorKind::None:
                fail("basic block has no terminator");
                break;
        }

        out_ << '\n';
    }

    void emit_function(const Function& function) {
        const std::string symbol = function_symbol(function.name);

        if (symbol.empty()) {
            fail("missing function symbol for '" + function.name + "'");
            return;
        }

        if (function.entry >= function.blocks.size()) {
            fail("function '" + function.name + "' has an invalid entry block");
            return;
        }

        operands_.clear();
        collect_constants(function);

        if (failed_) {
            return;
        }

        out_ << "define internal "
             << llvm_type(function.return_type) << " @" << symbol
             << '(';

        for (std::size_t index = 0;
             index < function.parameters.size();
             ++index) {
            if (index != 0) {
                out_ << ", ";
            }

            const ir::Parameter& parameter = function.parameters[index];
            out_ << llvm_type(parameter.type) << ' '
                 << reg(parameter.value);
            operands_[parameter.value] = reg(parameter.value);
        }

        out_ << ") {\n";

        emit_block(function, function.blocks[function.entry]);

        for (std::size_t index = 0;
             index < function.blocks.size();
             ++index) {
            if (index == function.entry) {
                continue;
            }

            emit_block(function, function.blocks[index]);
        }

        out_ << "}\n\n";
    }

    [[nodiscard]] const Function* initializer_function() const {
        for (auto iterator = module_.functions.rbegin();
             iterator != module_.functions.rend();
             ++iterator) {
            if (iterator->name.rfind("__saofara_init_globals", 0) == 0) {
                return &*iterator;
            }
        }

        return nullptr;
    }

    void emit_main_wrapper() {
        const Function* main_function = module_.find_function("main");

        if (main_function == nullptr) {
            fail("module has no main function");
            return;
        }

        if (!main_function->parameters.empty()) {
            fail("main must not take parameters");
            return;
        }

        if (main_function->return_type.kind != TypeKind::I32 &&
            main_function->return_type.kind != TypeKind::Unit) {
            fail("main must return i32 or unit");
            return;
        }

        const Function* initializer = module_.globals.empty()
            ? nullptr
            : initializer_function();

        if (!module_.globals.empty() && initializer == nullptr) {
            fail("module has globals but no global initializer");
            return;
        }

        out_ << "define i32 @main() {\n";
        out_ << "entry:\n";

        if (initializer != nullptr) {
            out_ << "  call void @"
                 << function_symbol(initializer->name) << "()\n";
        }

        if (main_function->return_type.kind == TypeKind::Unit) {
            out_ << "  call void @"
                 << function_symbol(main_function->name) << "()\n";
            out_ << "  ret i32 0\n";
        } else {
            out_ << "  %result = call i32 @"
                 << function_symbol(main_function->name) << "()\n";
            out_ << "  ret i32 %result\n";
        }

        out_ << "}\n";
    }
};

} // namespace

EmitResult emit_llvm(const Module& module) {
    const ir::ValidationResult validation = ir::validate_module(module);

    if (!validation.ok) {
        EmitResult result;
        result.ok = false;
        result.error = "refusing to emit LLVM for invalid SAO-IR";

        if (!validation.diagnostics.empty()) {
            result.error += ": " + validation.diagnostics.front().message;
        }

        return result;
    }

    Emitter emitter(module);
    return emitter.run();
}

} // namespace saofara::backend
