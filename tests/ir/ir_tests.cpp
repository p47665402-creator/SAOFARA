#include "../support/test_support.hpp"

#include "saofara/ir/lowerer.hpp"
#include "saofara/ir/printer.hpp"
#include "saofara/ir/validator.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

struct LoweredProgram {
    saofara::ir::Module module;
    std::string text;
};

LoweredProgram lower_valid(std::string_view source, const std::string& label) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors()) {
        std::cerr << "Diagnostics for " << label << ":\n";

        for (const auto& diagnostic : compilation.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected valid source: " + label);
    }

    require(compilation.program.has_value(),
            "Valid source must produce an AST: " + label);

    saofara::ir::Lowerer lowerer(*compilation.program);
    saofara::ir::LoweringResult lowered = lowerer.lower();

    if (!lowered.ok) {
        std::cerr << "Lowering diagnostics for " << label << ":\n";

        for (const auto& diagnostic : lowered.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected successful lowering: " + label);
    }

    const saofara::ir::ValidationResult validation =
        saofara::ir::validate_module(lowered.module);

    if (!validation.ok) {
        std::cerr << "Validation diagnostics for " << label << ":\n";

        for (const auto& diagnostic : validation.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected valid IR: " + label);
    }

    LoweredProgram result;
    result.text = saofara::ir::dump_module(lowered.module);
    result.module = std::move(lowered.module);
    return result;
}

bool has_diagnostic(
    const saofara::ir::ValidationResult& result,
    std::string_view code
) {
    for (const auto& diagnostic : result.diagnostics) {
        if (diagnostic.code == code) {
            return true;
        }
    }

    return false;
}

void expect_invalid(
    saofara::ir::Module module,
    const std::string& label
) {
    const saofara::ir::ValidationResult result =
        saofara::ir::validate_module(module);

    if (result.ok || !has_diagnostic(result, "SAO-IR-002")) {
        std::cerr << "Validation diagnostics for " << label << ":\n";

        for (const auto& diagnostic : result.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected SAO-IR-002: " + label);
    }
}

void test_straight_line_and_calls() {
    const LoweredProgram program = lower_valid(R"(
fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() -> i32 {
    return add(1, 2);
}
)", "straight-line lowering");

    require(program.text.find("fn @add") != std::string::npos,
            "IR must contain add");
    require(program.text.find("binary.add") != std::string::npos,
            "IR must contain an add instruction");
    require(program.text.find("call @add") != std::string::npos,
            "IR must contain a direct call");
    require(program.text.find("ret") != std::string::npos,
            "IR must contain a return");
}

void test_if_phi() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let mut value: i32 = 1;
    if true {
        value = 2;
    } else {
        value = 3;
    }
    return value;
}
)", "if merge lowering");

    require(program.text.find("condbr") != std::string::npos,
            "IR must contain a conditional branch");
    require(program.text.find("phi") != std::string::npos,
            "IR must contain a phi at the if merge");
}

void test_while_phi() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let mut index: i32 = 0;
    let mut total: i32 = 0;
    while index < 3 {
        total = total + index;
        index = index + 1;
    }
    return total;
}
)", "while lowering");

    require(program.text.find("while.header") != std::string::npos,
            "IR must contain a loop header");
    require(program.text.find("phi") != std::string::npos,
            "IR must contain loop phi nodes");
    require(program.text.find("binary.lt") != std::string::npos,
            "IR must contain a loop comparison");
}

void test_globals() {
    const LoweredProgram program = lower_valid(R"(
let mut counter: i32 = 1;

fn bump() -> i32 {
    counter = counter + 1;
    return counter;
}

fn main() -> i32 {
    bump();
    return counter;
}
)", "global lowering");

    require(program.text.find("global @counter") != std::string::npos,
            "IR must declare the global");
    require(program.text.find("load @counter") != std::string::npos,
            "IR must load the global");
    require(program.text.find("store @counter") != std::string::npos,
            "IR must store the global");
    require(program.text.find("__saofara_init_globals") != std::string::npos,
            "IR must contain the global initializer");
}

void test_negative_literals() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let minimum: i8 = -128;
    let negative: i32 = -5;
    let floating: f64 = -0.5;
    return negative;
}
)", "negative literal lowering");

    require(program.text.find("const.i8 -128") != std::string::npos,
            "IR must contain the minimum i8 literal");
    require(program.text.find("const.i32 -5") != std::string::npos,
            "IR must contain a negative i32 literal");
    require(program.text.find("const.f64 -0.5") != std::string::npos,
            "IR must contain a negative float literal");
}

void test_strings_and_floats() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let message: str = "hello";
    let value: f64 = 1.5;
    if message == "hello" {
        return 1;
    }
    return 0;
}
)", "string and float lowering");

    require(program.text.find("const.str \"hello\"") != std::string::npos,
            "IR must contain a string constant");
    require(program.text.find("const.f64 1.5") != std::string::npos,
            "IR must contain a float constant");
}

void test_deterministic_dump() {
    const std::string source = R"(
fn main() -> i32 {
    let mut value: i32 = 1;
    if value > 0 {
        value = value + 1;
    }
    return value;
}
)";

    const LoweredProgram first = lower_valid(source, "deterministic dump 1");
    const LoweredProgram second = lower_valid(source, "deterministic dump 2");
    require(first.text == second.text,
            "IR dump must be deterministic");
}

void test_invalid_modules() {
    {
        saofara::ir::Module module;
        module.source_name = "missing-terminator.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        (void)function.add_block("entry");
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "missing terminator");
    }

    {
        saofara::ir::Module module;
        module.source_name = "undefined-value.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = 99;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "undefined return value");
    }

    {
        saofara::ir::Module module;
        module.source_name = "dominance.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        const saofara::ir::BlockId then_block = function.add_block("then");
        const saofara::ir::BlockId else_block = function.add_block("else");
        const saofara::ir::BlockId merge = function.add_block("merge");

        const saofara::ir::ValueId condition = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::Bool)
        );
        const saofara::ir::ValueId then_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );
        const saofara::ir::ValueId else_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );
        const saofara::ir::ValueId merged_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        saofara::ir::Instruction bool_constant;
        bool_constant.kind = saofara::ir::InstructionKind::Constant;
        bool_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::Bool
        );
        bool_constant.result = condition;
        bool_constant.literal.kind = saofara::ast::LiteralValue::Kind::Bool;
        bool_constant.literal.boolean = true;
        function.blocks[entry].instructions.push_back(std::move(bool_constant));
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::ConditionalBranch;
        function.blocks[entry].terminator.condition = condition;
        function.blocks[entry].terminator.target = then_block;
        function.blocks[entry].terminator.false_target = else_block;

        saofara::ir::Instruction then_constant;
        then_constant.kind = saofara::ir::InstructionKind::Constant;
        then_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        then_constant.result = then_value;
        then_constant.literal.kind =
            saofara::ast::LiteralValue::Kind::SignedInteger;
        then_constant.literal.signed_integer = 1;
        function.blocks[then_block].instructions.push_back(
            std::move(then_constant)
        );
        function.blocks[then_block].terminator.kind =
            saofara::ir::TerminatorKind::Branch;
        function.blocks[then_block].terminator.target = merge;

        saofara::ir::Instruction else_constant;
        else_constant.kind = saofara::ir::InstructionKind::Constant;
        else_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        else_constant.result = else_value;
        else_constant.literal.kind =
            saofara::ast::LiteralValue::Kind::SignedInteger;
        else_constant.literal.signed_integer = 2;
        function.blocks[else_block].instructions.push_back(
            std::move(else_constant)
        );
        function.blocks[else_block].terminator.kind =
            saofara::ir::TerminatorKind::Branch;
        function.blocks[else_block].terminator.target = merge;

        saofara::ir::Instruction add;
        add.kind = saofara::ir::InstructionKind::Binary;
        add.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        add.result = merged_value;
        add.op = saofara::lexer::TokenType::Plus;
        add.operands = {then_value, else_value};
        function.blocks[merge].instructions.push_back(std::move(add));
        function.blocks[merge].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[merge].terminator.value = merged_value;

        module.functions.push_back(std::move(function));
        expect_invalid(std::move(module), "value does not dominate its use");
    }

    {
        saofara::ir::Module module;
        module.source_name = "wrong-literal.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        const saofara::ir::ValueId value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        saofara::ir::Instruction constant;
        constant.kind = saofara::ir::InstructionKind::Constant;
        constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        constant.result = value;
        constant.literal.kind = saofara::ast::LiteralValue::Kind::Bool;
        function.blocks[entry].instructions.push_back(std::move(constant));
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = value;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "literal type mismatch");
    }
}

} // namespace

int main() {
    test_straight_line_and_calls();
    test_if_phi();
    test_while_phi();
    test_globals();
    test_negative_literals();
    test_strings_and_floats();
    test_deterministic_dump();
    test_invalid_modules();

    std::cout << "[PASS] SAO-IR tests\n";
    return EXIT_SUCCESS;
}
