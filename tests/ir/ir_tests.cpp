#include "../support/test_support.hpp"
#include "ir_eval.hpp"

#include "saofara/ir/lowerer.hpp"
#include "saofara/ir/optimizer.hpp"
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

struct OptimizedProgram {
    saofara::ir::Module module;
    std::string text;
    bool changed = false;
};

OptimizedProgram optimize_valid(LoweredProgram program, const std::string& label) {
    saofara::ir::OptimizationResult optimized =
        saofara::ir::optimize_module(std::move(program.module));

    const saofara::ir::ValidationResult validation =
        saofara::ir::validate_module(optimized.module);

    if (!validation.ok) {
        std::cerr << "Optimized IR diagnostics for " << label << ":\n";

        for (const auto& diagnostic : validation.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Optimized IR must stay valid: " + label);
    }

    OptimizedProgram result;
    result.text = saofara::ir::dump_module(optimized.module);
    result.module = std::move(optimized.module);
    result.changed = optimized.changed;
    return result;
}

void require_optimizer_preserves(
    std::string_view source,
    const std::string& label
) {
    auto compilation = test_support::compile_source(
        std::string(source),
        label
    );

    if (compilation.has_errors()) {
        fail("Expected valid source: " + label);
    }

    require(compilation.program.has_value(),
            "Valid source must produce an AST: " + label);

    const saofara::runtime::Interpreter::Result interpreted =
        test_support::run(*compilation.program, label);

    LoweredProgram lowered = lower_valid(source, label);
    const ir_test::EvalResult original = ir_test::evaluate(lowered.module);

    require(original.ok == interpreted.ok,
            "Unoptimized IR must match the interpreter: " + label);

    if (original.ok) {
        require(original.exit_code == interpreted.exit_code,
                "Unoptimized IR exit status must match the interpreter: " +
                    label);
    }

    const OptimizedProgram optimized =
        optimize_valid(std::move(lowered), label);
    const ir_test::EvalResult evaluated = ir_test::evaluate(optimized.module);

    require(evaluated.ok == original.ok,
            "Optimization must preserve success or failure: " + label);

    if (original.ok) {
        require(evaluated.exit_code == original.exit_code,
                "Optimization must preserve the exit status: " + label);
    } else {
        require(evaluated.error == original.error,
                "Optimization must preserve the runtime failure: " + label);
    }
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

void test_generic_templates_are_not_lowered() {
    const LoweredProgram program = lower_valid(R"(
fn identity<T>(value: T) -> T {
    return value;
}

fn main() -> i32 {
    return 0;
}
)", "generic templates excluded from IR");

    require(program.module.find_function("main") != nullptr,
            "Ordinary functions must still be lowered.");
    require(program.module.find_function("identity") == nullptr,
            "Uninstantiated generic templates must not be emitted into SAO-IR.");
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

void test_output_builtins_lower_to_ir() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let message: str = "SAOFARA";
    print("Hello ");
    print(&message);
    println("!");
    print_i32(-2048);
    return 0;
}
)", "output builtin lowering");

    require(program.text.find("call @print") != std::string::npos,
            "SAO-IR must preserve print calls");
    require(program.text.find("call @println") != std::string::npos,
            "SAO-IR must preserve println calls");
    require(program.text.find("call @print_i32") != std::string::npos,
            "SAO-IR must preserve print_i32 calls");

    auto optimized = optimize_valid(
        lower_valid(R"(
fn main() -> i32 {
    print("observable");
    println("output");
    print_i32(7);
    return 0;
}
)", "output builtin optimizer preservation"),
        "output builtin optimizer preservation"
    );
    require(optimized.text.find("call @print") != std::string::npos &&
            optimized.text.find("call @println") != std::string::npos &&
            optimized.text.find("call @print_i32") != std::string::npos,
            "Optimizer must preserve every output side effect");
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

void test_short_circuit_lowering() {
    const LoweredProgram program = lower_valid(R"(
fn main() -> i32 {
    let value: i32 = 0;
    if false && (1 / value > 0) {
        return 1;
    }
    if true || (1 / value > 0) {
        return 0;
    }
    return 2;
}
)", "short-circuit lowering");

    require(program.text.find("logic.short") != std::string::npos,
            "IR must contain a short-circuit block");
    require(program.text.find("logic.rhs") != std::string::npos,
            "IR must contain a right-hand-side block");
    require(program.text.find("binary.and") == std::string::npos,
            "logical and must not be lowered as a binary instruction");
    require(program.text.find("binary.or") == std::string::npos,
            "logical or must not be lowered as a binary instruction");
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

void test_enum_globals() {
    const LoweredProgram program = lower_valid(R"(
enum Status {
    Waiting,
    Ready(i32),
}

let mut current: Status = Status::Ready(40);

fn current_value() -> i32 {
    return match current {
        Status::Waiting => 0,
        Status::Ready(value) => value,
    };
}

fn main() -> i32 {
    let before: i32 = current_value();
    current = Status::Ready(42);
    return before + current_value();
}
)", "enum global validation");

    require(program.module.globals.size() == 1,
            "IR must preserve the enum global declaration");
    require(program.module.globals.front().type.kind ==
                saofara::types::TypeKind::Enum,
            "IR enum global must retain its enum type");

    const OptimizedProgram optimized =
        optimize_valid(program, "enum global optimization");
    require(optimized.module.globals.front().type.kind ==
                saofara::types::TypeKind::Enum,
            "Optimization must preserve enum global type");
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

void test_tuple_lowering() {
    const LoweredProgram program = lower_valid(R"(
fn swap(pair: (i32, i32)) -> (i32, i32) {
    return (pair.1, pair.0);
}

fn main() -> i32 {
    let pair: (i32, i32) = swap((20, 22));
    return pair.0 + pair.1;
}
)", "tuple lowering");

    require(program.text.find("= tuple.(i32, i32)") != std::string::npos,
            "Tuple literal must lower to a tuple instruction.");
    require(program.text.find("= extract ") != std::string::npos,
            "Tuple access must lower to an extract instruction.");
    require(program.text.find("fn @swap(%v0: (i32, i32)) -> (i32, i32)") !=
                std::string::npos,
            "Tuple signature must be printed in full.");

    const saofara::ir::Function* swap = program.module.find_function("swap");
    require(swap != nullptr, "Swap function must be lowered.");
    require(swap->return_type.kind == saofara::types::TypeKind::Tuple,
            "Swap must return a tuple.");
    require(swap->return_type.elements.size() == 2,
            "Swap tuple must have two elements.");

    const OptimizedProgram loop = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let mut pair: (i32, i32) = (1, 2);
    let mut count: i32 = 0;
    while count < 3 {
        pair = (pair.1, pair.0);
        count = count + 1;
    }
    return pair.0 * 10 + pair.1;
}
)", "tuple loop lowering"), "tuple loop lowering");

    const saofara::ir::Function* loop_main =
        loop.module.find_function("main");
    require(loop_main != nullptr, "Loop main function must be lowered.");

    bool tuple_phi = false;

    for (const auto& block : loop_main->blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind == saofara::ir::InstructionKind::Phi &&
                instruction.type.kind == saofara::types::TypeKind::Tuple) {
                tuple_phi = true;
            }
        }
    }

    require(tuple_phi,
            "Tuple loop variables must use aggregate phi nodes.");
}

void test_array_lowering() {
    const LoweredProgram program = lower_valid(R"(
fn sum(values: [i32; 3]) -> i32 {
    return values[0] + values[1] + values[2];
}

fn main() -> i32 {
    let values: [i32; 3] = [20, 21, 1];
    return sum(values);
}
)", "array lowering");

    require(program.text.find("= array.[i32; 3]") != std::string::npos,
            "Array literal must lower to an array instruction.");
    require(program.text.find("= array.get ") != std::string::npos,
            "Array indexing must lower to an array get instruction.");
    require(program.text.find("fn @sum(%v0: [i32; 3]) -> i32") !=
                std::string::npos,
            "Array signature must be printed in full.");

    const saofara::ir::Function* sum = program.module.find_function("sum");
    require(sum != nullptr, "Sum function must be lowered.");
    require(sum->parameters[0].type.kind == saofara::types::TypeKind::Array,
            "Sum parameter must be an array.");
    require(sum->parameters[0].type.array_length == 3,
            "Sum parameter array length mismatch.");

    const OptimizedProgram loop = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let mut values: [i32; 2] = [1, 2];
    let mut count: i32 = 0;
    while count < 3 {
        values = [values[1], values[0]];
        count = count + 1;
    }
    return values[0] * 10 + values[1];
}
)", "array loop lowering"), "array loop lowering");

    const saofara::ir::Function* loop_main =
        loop.module.find_function("main");
    require(loop_main != nullptr, "Loop main function must be lowered.");

    bool array_phi = false;

    for (const auto& block : loop_main->blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind == saofara::ir::InstructionKind::Phi &&
                instruction.type.kind == saofara::types::TypeKind::Array) {
                array_phi = true;
            }
        }
    }

    require(array_phi,
            "Array loop variables must use aggregate phi nodes.");
}

void test_struct_lowering() {
    const LoweredProgram program = lower_valid(R"(
struct Point {
    x: i32,
    y: i32,
}

struct Segment {
    start: Point,
    end: Point,
}

fn length(segment: Segment) -> i32 {
    return segment.end.x - segment.start.x +
        segment.end.y - segment.start.y;
}

fn main() -> i32 {
    let segment: Segment = Segment {
        end: Point { x: 20, y: 18 },
        start: Point { x: 1, y: 2 },
    };
    return length(segment);
}
)", "struct lowering");

    require(program.text.find("= struct.Point(") != std::string::npos,
            "Struct literal must lower to a struct instruction.");
    require(program.text.find("= struct.Segment(") != std::string::npos,
            "Nested struct literal must lower to a struct instruction.");
    require(program.text.find("= field ") != std::string::npos,
            "Struct access must lower to a field instruction.");
    require(program.text.find("fn @length(%v0: Segment) -> i32") !=
                std::string::npos,
            "Struct signature must be printed by name.");

    const saofara::ir::Function* length =
        program.module.find_function("length");
    require(length != nullptr, "Length function must be lowered.");
    require(length->parameters[0].type.kind ==
                saofara::types::TypeKind::Struct,
            "Length parameter must be a struct.");
    require(length->parameters[0].type.field_names.size() == 2,
            "Struct parameter must expose field names.");
    require(length->parameters[0].type.field_names[0] == "start",
            "Struct parameter field order mismatch.");

    const OptimizedProgram loop = optimize_valid(lower_valid(R"(
struct Point {
    x: i32,
    y: i32,
}

fn main() -> i32 {
    let mut point: Point = Point { x: 1, y: 2 };
    let mut count: i32 = 0;
    while count < 3 {
        point = Point { x: point.x + 1, y: point.y + 2 };
        count = count + 1;
    }
    return point.x * 10 + point.y;
}
)", "struct loop lowering"), "struct loop lowering");

    const saofara::ir::Function* loop_main =
        loop.module.find_function("main");
    require(loop_main != nullptr, "Loop main function must be lowered.");

    bool struct_phi = false;

    for (const auto& block : loop_main->blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind == saofara::ir::InstructionKind::Phi &&
                instruction.type.kind == saofara::types::TypeKind::Struct) {
                struct_phi = true;
            }
        }
    }

    require(struct_phi,
            "Struct loop variables must use aggregate phi nodes.");
}

void test_enum_metadata_lowering() {
    const LoweredProgram program = lower_valid(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn main() -> i32 {
    return 0;
}
)", "enum metadata lowering");

    require(
        program.module.enums.size() == 1,
        "SAO-IR module must retain enum definitions"
    );
    require(
        program.module.enums[0].name == "Shape" &&
            program.module.enums[0].variants.size() == 3,
        "SAO-IR enum metadata must preserve ordered variants"
    );
    require(
        program.module.enums[0].variants[0].payload_types.size() == 1 &&
            program.module.enums[0].variants[1].payload_types.size() == 2,
        "SAO-IR enum metadata must preserve payload signatures"
    );
    require(
        program.text.find("enum Shape") != std::string::npos &&
            program.text.find("Circle(i32)") != std::string::npos,
        "SAO-IR dump must print enum declarations and payload types"
    );
}

void test_enum_construction_lowering() {
    LoweredProgram program = lower_valid(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn main() -> i32 {
    let circle: Shape = Shape::Circle(7);
    let rect: Shape = Shape::Rect(3, 4);
    let empty: Shape = Shape::Empty;
    return 0;
}
)", "enum construction lowering");

    std::vector<const saofara::ir::Instruction*> constructions;
    for (const auto& function : program.module.functions) {
        for (const auto& block : function.blocks) {
            for (const auto& instruction : block.instructions) {
                if (instruction.kind ==
                    saofara::ir::InstructionKind::EnumConstruct) {
                    constructions.push_back(&instruction);
                }
            }
        }
    }

    require(constructions.size() == 3,
            "Each enum variant expression must lower to enum.construct.");
    require(constructions[0]->symbol == "Circle" &&
                constructions[0]->literal.unsigned_integer == 0 &&
                constructions[0]->operands.size() == 1,
            "Single-payload variant must preserve its tag and payload.");
    require(constructions[1]->symbol == "Rect" &&
                constructions[1]->literal.unsigned_integer == 1 &&
                constructions[1]->operands.size() == 2,
            "Multi-payload variant must preserve its tag and payload.");
    require(constructions[2]->symbol == "Empty" &&
                constructions[2]->literal.unsigned_integer == 2 &&
                constructions[2]->operands.empty(),
            "Unit variant must lower with an empty payload.");
    require(program.text.find("enum.construct Shape::Circle#0") !=
                std::string::npos,
            "IR dump must expose enum construction instructions.");

    auto* function = program.module.find_function("main");
    require(function != nullptr, "Enum test function must exist.");
    saofara::ir::ValueId circle = saofara::ir::invalid_value;
    saofara::ir::BasicBlock* owner = nullptr;
    for (auto& block : function->blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind ==
                    saofara::ir::InstructionKind::EnumConstruct &&
                instruction.symbol == "Circle") {
                circle = instruction.result;
                owner = &block;
                break;
            }
        }
        if (owner != nullptr) {
            break;
        }
    }
    require(circle != saofara::ir::invalid_value && owner != nullptr,
            "Circle construction must be available for extraction tests.");

    saofara::ir::Instruction tag;
    tag.kind = saofara::ir::InstructionKind::EnumTag;
    tag.type = saofara::types::make_type(saofara::types::TypeKind::U32);
    tag.result = function->add_value(tag.type);
    tag.operands = {circle};
    owner->instructions.push_back(tag);

    saofara::ir::Instruction payload;
    payload.kind = saofara::ir::InstructionKind::EnumPayload;
    payload.type = saofara::types::make_type(saofara::types::TypeKind::I32);
    payload.result = function->add_value(payload.type);
    payload.operands = {circle};
    payload.symbol = "Circle";
    payload.literal.kind =
        saofara::ir::LiteralValue::Kind::UnsignedInteger;
    payload.literal.unsigned_integer = 0;
    owner->instructions.push_back(payload);

    const auto validation = saofara::ir::validate_module(program.module);
    require(validation.ok,
            "Well-formed enum tag and checked payload instructions must validate.");
    const std::string extracted_dump =
        saofara::ir::dump_module(program.module);
    require(extracted_dump.find("enum.tag") != std::string::npos &&
                extracted_dump.find("enum.payload") != std::string::npos,
            "IR dump must expose enum tag and checked payload extraction.");

    owner->terminator.value = payload.result;
    const auto executed = ir_test::evaluate(program.module);
    require(executed.ok && executed.exit_code == 7,
            "IR evaluator must construct an enum and extract its payload.");

    auto tag_program = program.module;
    auto* tag_function = tag_program.find_function("main");
    require(tag_function != nullptr, "Enum tag test function must exist.");
    for (auto& block : tag_function->blocks) {
        for (const auto& instruction : block.instructions) {
            if (instruction.kind ==
                saofara::ir::InstructionKind::EnumTag) {
                block.terminator.value = instruction.result;
                break;
            }
        }
    }
    const auto tag_result = ir_test::evaluate(tag_program);
    require(tag_result.ok && tag_result.exit_code == 0,
            "IR evaluator must return the active enum variant tag.");

    auto mismatched_payload = program.module;
    auto* mismatched_function =
        mismatched_payload.find_function("main");
    require(mismatched_function != nullptr,
            "Mismatched-tag test function must exist.");
    bool changed_variant = false;
    for (auto& block : mismatched_function->blocks) {
        for (auto& instruction : block.instructions) {
            if (instruction.kind ==
                saofara::ir::InstructionKind::EnumPayload) {
                instruction.symbol = "Rect";
                changed_variant = true;
                break;
            }
        }
        if (changed_variant) {
            break;
        }
    }
    require(changed_variant, "Payload extraction must exist for mismatch test.");
    const auto mismatch_result = ir_test::evaluate(mismatched_payload);
    require(!mismatch_result.ok &&
                mismatch_result.error.find("tag mismatch") != std::string::npos,
            "IR evaluator must trap when payload extraction uses the wrong tag.");

    auto invalid_payload = program.module;
    auto* invalid_function = invalid_payload.find_function("main");
    require(invalid_function != nullptr,
            "Invalid extraction test function must exist.");
    bool corrupted = false;
    for (auto& block : invalid_function->blocks) {
        for (auto& instruction : block.instructions) {
            if (instruction.kind ==
                saofara::ir::InstructionKind::EnumPayload) {
                instruction.literal.unsigned_integer = 99;
                corrupted = true;
                break;
            }
        }
        if (corrupted) {
            break;
        }
    }
    require(corrupted, "Payload extraction instruction must be present.");
    require(!saofara::ir::validate_module(invalid_payload).ok,
            "Validator must reject an out-of-range enum payload index.");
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
        module.source_name = "phi-after-instruction.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const auto entry = function.add_block("entry");
        const auto merge = function.add_block("merge");
        const auto incoming_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );
        const auto intervening_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );
        const auto merged_value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        saofara::ir::Instruction incoming_constant;
        incoming_constant.kind = saofara::ir::InstructionKind::Constant;
        incoming_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        incoming_constant.result = incoming_value;
        incoming_constant.literal.kind =
            saofara::ir::LiteralValue::Kind::SignedInteger;
        incoming_constant.literal.signed_integer = 7;
        function.blocks[entry].instructions.push_back(
            std::move(incoming_constant)
        );
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Branch;
        function.blocks[entry].terminator.target = merge;

        saofara::ir::Instruction intervening_constant;
        intervening_constant.kind = saofara::ir::InstructionKind::Constant;
        intervening_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        intervening_constant.result = intervening_value;
        intervening_constant.literal.kind =
            saofara::ir::LiteralValue::Kind::SignedInteger;
        intervening_constant.literal.signed_integer = 9;
        function.blocks[merge].instructions.push_back(
            std::move(intervening_constant)
        );

        saofara::ir::Instruction phi;
        phi.kind = saofara::ir::InstructionKind::Phi;
        phi.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        phi.result = merged_value;
        phi.incoming.push_back({incoming_value, entry});
        function.blocks[merge].instructions.push_back(std::move(phi));
        function.blocks[merge].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[merge].terminator.value = merged_value;

        module.functions.push_back(std::move(function));
        expect_invalid(std::move(module), "phi after non-phi instruction");
    }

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
        bool_constant.literal.kind = saofara::ir::LiteralValue::Kind::Bool;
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
            saofara::ir::LiteralValue::Kind::SignedInteger;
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
            saofara::ir::LiteralValue::Kind::SignedInteger;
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
        add.op = saofara::ir::Operator::Add;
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
        constant.literal.kind = saofara::ir::LiteralValue::Kind::Bool;
        function.blocks[entry].instructions.push_back(std::move(constant));
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = value;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "literal type mismatch");
    }

    {
        saofara::ir::Module module;
        module.source_name = "invalid-branch.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Branch;
        function.blocks[entry].terminator.target = 99;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "invalid branch target");
    }

    {
        saofara::ir::Module module;
        module.source_name = "missing-return-value.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "missing return value");
    }

    {
        saofara::ir::Module module;
        module.source_name = "duplicate-value.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        const saofara::ir::ValueId value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        for (int index = 0; index < 2; ++index) {
            saofara::ir::Instruction constant;
            constant.kind = saofara::ir::InstructionKind::Constant;
            constant.type = saofara::types::make_type(
                saofara::types::TypeKind::I32
            );
            constant.result = value;
            constant.literal.kind =
                saofara::ir::LiteralValue::Kind::SignedInteger;
            constant.literal.signed_integer = index;
            function.blocks[entry].instructions.push_back(
                std::move(constant)
            );
        }

        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = value;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "duplicate value definition");
    }

    {
        saofara::ir::Module module;
        module.source_name = "unreachable-block.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        const saofara::ir::BlockId orphan = function.add_block("orphan");
        const saofara::ir::ValueId value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        saofara::ir::Instruction constant;
        constant.kind = saofara::ir::InstructionKind::Constant;
        constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        constant.result = value;
        constant.literal.kind =
            saofara::ir::LiteralValue::Kind::SignedInteger;
        constant.literal.signed_integer = 0;
        function.blocks[entry].instructions.push_back(std::move(constant));
        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = value;
        function.blocks[orphan].terminator.kind =
            saofara::ir::TerminatorKind::Unreachable;

        module.functions.push_back(std::move(function));
        expect_invalid(std::move(module), "unreachable block");
    }

    {
        saofara::ir::Module module;
        module.source_name = "invalid-local-store.sao";

        saofara::ir::Function function;
        function.name = "main";
        function.return_type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        const saofara::ir::BlockId entry = function.add_block("entry");
        const saofara::ir::ValueId slot = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::StrMutRef)
        );
        const saofara::ir::ValueId value = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );
        const saofara::ir::ValueId result = function.add_value(
            saofara::types::make_type(saofara::types::TypeKind::I32)
        );

        saofara::ir::Instruction alloca;
        alloca.kind = saofara::ir::InstructionKind::Alloca;
        alloca.type = saofara::types::make_type(
            saofara::types::TypeKind::StrMutRef
        );
        alloca.result = slot;
        function.blocks[entry].instructions.push_back(std::move(alloca));

        saofara::ir::Instruction constant;
        constant.kind = saofara::ir::InstructionKind::Constant;
        constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        constant.result = value;
        constant.literal.kind =
            saofara::ir::LiteralValue::Kind::SignedInteger;
        constant.literal.signed_integer = 0;
        function.blocks[entry].instructions.push_back(std::move(constant));

        saofara::ir::Instruction store;
        store.kind = saofara::ir::InstructionKind::StoreLocal;
        store.operands = {value, value};
        function.blocks[entry].instructions.push_back(std::move(store));

        saofara::ir::Instruction result_constant;
        result_constant.kind = saofara::ir::InstructionKind::Constant;
        result_constant.type = saofara::types::make_type(
            saofara::types::TypeKind::I32
        );
        result_constant.result = result;
        result_constant.literal.kind =
            saofara::ir::LiteralValue::Kind::SignedInteger;
        result_constant.literal.signed_integer = 0;
        function.blocks[entry].instructions.push_back(
            std::move(result_constant)
        );

        function.blocks[entry].terminator.kind =
            saofara::ir::TerminatorKind::Return;
        function.blocks[entry].terminator.value = result;
        module.functions.push_back(std::move(function));

        expect_invalid(std::move(module), "invalid local store");
    }
}

void test_constant_folding_and_dce() {
    OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let a: i32 = 2;
    let b: i32 = 3;
    let c: i32 = a * b;
    return c;
}
)", "constant folding"), "constant folding");

    require(program.changed, "constant folding must report a change");
    require(program.text.find("const.i32 6") != std::string::npos,
            "constant folding must produce 6");
    require(program.text.find("binary.mul") == std::string::npos,
            "constant multiplication must be folded away");
    require(program.text.find("const.i32 2") == std::string::npos,
            "unused constants must be eliminated");
    require(program.text.find("const.i32 3") == std::string::npos,
            "unused constants must be eliminated");
}

void test_dce_removes_unused_pure_instruction() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let unused: i32 = 42;
    return 0;
}
)", "unused pure value"), "unused pure value");

    require(program.text.find("const.i32 42") == std::string::npos,
            "unused pure constants must be removed");
}

void test_dce_preserves_side_effects() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn side() -> i32 {
    return 1;
}

fn main() -> i32 {
    side();
    return 0;
}
)", "call side effects"), "call side effects");

    require(program.text.find("call @side") != std::string::npos,
            "unused calls must not be removed");
}

void test_optimizer_preserves_integer_traps() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let maximum: i32 = 2147483647;
    let one: i32 = 1;
    let overflow: i32 = maximum + one;
    return 0;
}
)", "overflow preservation"), "overflow preservation");

    require(program.text.find("binary.add") != std::string::npos,
            "a potentially trapping addition must not be removed");
}

void test_optimizer_preserves_division_by_zero() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    let value: i32 = 1 / zero;
    return 0;
}
)", "division by zero preservation"), "division by zero preservation");

    require(program.text.find("binary.div") != std::string::npos,
            "a division by zero must remain in the IR");
}

void test_optimizer_folds_comparisons() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let left: i32 = 1;
    let right: i32 = 2;
    if left < right {
        return 0;
    }
    return 1;
}
)", "comparison folding"), "comparison folding");

    require(program.text.find("binary.lt") == std::string::npos,
            "folded comparisons must disappear");
    require(program.text.find("const.i32 0") != std::string::npos,
            "the taken branch must survive optimization");
}

void test_cse_eliminates_duplicate_arithmetic() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn add(x: i32, y: i32) -> i32 {
    let first: i32 = x + y;
    let second: i32 = x + y;
    return second;
}

fn main() -> i32 {
    return add(1, 2);
}
)", "common subexpression elimination"), "common subexpression elimination");

    const std::size_t first = program.text.find("binary.add");
    require(first != std::string::npos,
            "the common addition must survive");
    require(program.text.find("binary.add", first + 1) == std::string::npos,
            "the duplicate addition must be eliminated");
}

void test_constant_cfg_and_dead_blocks() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn main() -> i32 {
    let mut value: i32 = 1;
    if false {
        value = 2;
    }
    return value;
}
)", "constant cfg simplification"), "constant cfg simplification");

    require(program.text.find("condbr") == std::string::npos,
            "a constant condition must become a direct branch");
    require(program.text.find("if.then") == std::string::npos,
            "the unreachable branch must be removed");
    require(program.text.find("if.else") == std::string::npos,
            "the empty else block must be bypassed");
    require(program.text.find("phi") == std::string::npos,
            "the single-incoming phi must be removed");
    require(program.text.find("const.i32 1") != std::string::npos,
            "the surviving value must remain");
}

void test_optimizer_semantic_preservation() {
    require_optimizer_preserves(R"(
fn fact(n: i32) -> i32 {
    if n <= 1 {
        return 1;
    }
    return n * fact(n - 1);
}

fn main() -> i32 {
    let mut sum: i32 = 0;
    let mut index: i32 = 0;
    while index < 5 {
        sum = sum + fact(index);
        index = index + 1;
    }
    return sum;
}
)", "recursive loop preservation");

    require_optimizer_preserves(R"(
fn choose(flag: bool) -> i32 {
    let mut value: i32 = 0;
    if flag {
        value = 7;
    } else {
        value = 9;
    }
    return value;
}

fn main() -> i32 {
    return choose(true);
}
)", "branch phi preservation");

    require_optimizer_preserves(R"(
let mut counter: i32 = 1;

fn bump() -> i32 {
    counter = counter + 2;
    return counter;
}

fn main() -> i32 {
    bump();
    return counter;
}
)", "global preservation");

    require_optimizer_preserves(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    if false && (1 / zero > 0) {
        return 1;
    }
    if true || (1 / zero > 0) {
        return 0;
    }
    return 2;
}
)", "short-circuit preservation");

    require_optimizer_preserves(R"(
fn main() -> i32 {
    let a: f64 = 1.5;
    let b: f64 = 2.0;
    let c: f64 = a + b;
    if c == 3.5 {
        return 0;
    }
    return 1;
}
)", "float preservation");

    require_optimizer_preserves(R"(
fn checked(value: i32) -> i32
    requires value > 0;
    ensures result == value;
{
    return value;
}

fn main() -> i32 {
    return checked(3) - 3;
}
)", "contract success preservation");

    require_optimizer_preserves(R"(
fn checked(value: i32) -> i32
    requires value > 0;
{
    return value;
}

fn main() -> i32 {
    return checked(0);
}
)", "precondition failure preservation");

    require_optimizer_preserves(R"(
fn broken(value: i32) -> i32
    ensures result == value;
{
    return value + 1;
}

fn main() -> i32 {
    return broken(3);
}
)", "postcondition failure preservation");

    require_optimizer_preserves(R"(
fn add(x: i32, y: i32) -> i32 {
    let first: i32 = x + y;
    let second: i32 = x + y;
    return second;
}

fn main() -> i32 {
    return add(20, 22);
}
)", "cse preservation");

    require_optimizer_preserves(R"(
fn main() -> i32 {
    let maximum: i32 = 2147483647;
    let one: i32 = 1;
    return maximum + one;
}
)", "overflow preservation");

    require_optimizer_preserves(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    let first: i32 = 1 / zero;
    let second: i32 = 1 / zero;
    return first + second;
}
)", "cse trap preservation");

    require_optimizer_preserves(R"(
let mut count: i32 = 0;

fn side() -> i32 {
    count = count + 1;
    return count;
}

fn main() -> i32 {
    side();
    side();
    return count;
}
)", "call side-effect preservation");

    require_optimizer_preserves(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    return 1 / zero;
}
)", "division-by-zero preservation");
}

void test_contract_lowering() {
    const LoweredProgram lowered = lower_valid(R"(
fn checked(value: i32) -> i32
    requires value > 0;
    ensures result == value;
{
    return value;
}

fn main() -> i32 {
    return checked(1) - 1;
}
)", "contract lowering");

    require(lowered.text.find("contracttrap") != std::string::npos,
            "contracts must lower to contract traps");
    require(lowered.text.find("precondition") != std::string::npos,
            "precondition trap label must be present");
    require(lowered.text.find("postcondition") != std::string::npos,
            "postcondition trap label must be present");

    const OptimizedProgram optimized =
        optimize_valid(lowered, "contract lowering");

    require(optimized.text.find("contracttrap") != std::string::npos,
            "dynamic contract traps must survive optimization");

    const OptimizedProgram proved = optimize_valid(
        lower_valid(R"(
fn checked() -> i32
    requires true;
    ensures true;
{
    return 0;
}

fn main() -> i32 {
    return checked();
}
)", "constant contract lowering"),
        "constant contract lowering"
    );

    require(proved.text.find("contracttrap") == std::string::npos,
            "constant-true contract traps must simplify away");
}

void test_move_lowering() {
    const LoweredProgram lowered = lower_valid(R"(
fn pass(value: str) -> str {
    return move value;
}

fn main() -> i32 {
    let source: str = "sao";
    let result: str = pass(move source);

    if result == "sao" {
        return 0;
    }

    return 1;
}
)", "move lowering");

    require(lowered.text.find("move") == std::string::npos,
            "ownership moves must not survive in SAO-IR");

    require_optimizer_preserves(R"(
fn pass(value: str) -> str {
    return move value;
}

fn main() -> i32 {
    let source: str = "sao";
    let result: str = pass(move source);

    if result == "sao" {
        return 0;
    }

    return 1;
}
)", "move lowering preservation");
}

void test_optimizer_float_folding() {
    const OptimizedProgram program = optimize_valid(lower_valid(R"(
fn consume(value: f64) -> i32 {
    return 0;
}

fn main() -> i32 {
    let a: f64 = 1.5;
    let b: f64 = 2.0;
    let c: f64 = a + b;
    return consume(c);
}
)", "float folding"), "float folding");

    require(program.text.find("const.f64 3.5") != std::string::npos,
            "floating-point constants must be folded");
}

void test_borrow_lowering() {
    const LoweredProgram program = lower_valid(R"(
fn same(left: &str, right: &str) -> bool {
    return left == right;
}

fn main() -> i32 {
    let owner: str = "sao";
    let view: &str = &owner;

    if same(view, &owner) && view == "sao" {
        return 0;
    }

    return 1;
}
)", "borrow lowering");

    require(program.text.find("unary.borrow") != std::string::npos,
            "borrow expressions must lower to unary.borrow");
    require(program.text.find("&str") != std::string::npos,
            "borrow parameters must preserve the &str type");

    const OptimizedProgram optimized =
        optimize_valid(program, "borrow lowering");

    require(optimized.text.find("unary.borrow") != std::string::npos,
            "optimization must preserve borrow instructions");
}

void test_mutable_borrow_lowering() {
    const LoweredProgram program = lower_valid(R"(
fn replace(target: &mut str) -> i32 {
    target = "fara";

    if target != "fara" {
        return 1;
    }

    return 0;
}

fn forward(target: &mut str) -> i32 {
    return replace(move target);
}

fn main() -> i32 {
    let mut owner: str = "sao";
    forward(&mut owner);

    {
        let view: &mut str = &mut owner;
        view = "fara";

        if view != "fara" {
            return 1;
        }
    }

    {
        let scoped: &mut str = &mut owner;
        scoped = "sao";
    }

    owner = "fara";

    let choice: &mut str = &mut owner;

    if true {
        choice = "fara";
    } else {
        choice = "sao";
    }

    if choice != "fara" {
        return 1;
    }

    let mut index: i32 = 0;

    while index < 3 {
        let mut local: str = "sao";
        let editor: &mut str = &mut local;
        editor = "fara";

        if local != "fara" {
            return 1;
        }

        index = index + 1;
    }

    if owner == "fara" {
        return 0;
    }

    return 1;
}
)", "mutable borrow lowering");

    require(program.text.find("alloca.str") != std::string::npos,
            "mutable borrows must allocate an addressable slot");
    require(program.text.find("store.local") != std::string::npos,
            "mutable borrow declarations must initialize their slot");
    require(program.text.find("store.indirect") != std::string::npos,
            "writes through mutable references must use store.indirect");
    require(program.text.find("load.local") != std::string::npos,
            "reads after mutable writes must load from the slot");

    require_optimizer_preserves(R"(
fn replace(target: &mut str) -> i32 {
    target = "fara";
    return 0;
}

fn main() -> i32 {
    let mut owner: str = "sao";
    replace(&mut owner);

    if owner == "fara" {
        return 0;
    }

    return 1;
}
)", "mutable borrow preservation");

    require_optimizer_preserves(R"(
fn write(target: &mut str) -> i32 {
    target = "fara";
    return 0;
}

fn main() -> i32 {
    let mut owner: str = "sao";
    let mut index: i32 = 0;

    while index < 2 {
        write(&mut owner);
        index = index + 1;
    }

    if index == 2 {
        write(&mut owner);
    } else {
        write(&mut owner);
    }

    if owner == "fara" {
        return 0;
    }

    return 1;
}
)", "mutable borrow slot preservation");
}

void test_branch_shadowing() {
    require_optimizer_preserves(R"(
fn main() -> i32 {
    let value: i32 = 1;

    if true {
        let value: i32 = 2;
        if value != 2 {
            return 9;
        }
    } else {
        let value: i32 = 3;
        if value != 3 {
            return 9;
        }
    }

    if value == 1 {
        return 0;
    }

    return 1;
}
)", "branch-local shadowing");
}

void test_security_limits_and_optimizer_validation() {
    LoweredProgram lowered = lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "security limits");

    saofara::ir::ValidationOptions validation_options;
    validation_options.limits.max_ir_instructions = 0;
    const saofara::ir::ValidationResult limited =
        saofara::ir::validate_module(lowered.module, validation_options);

    require(
        !limited.ok && has_diagnostic(limited, "SAO-IR-004"),
        "IR instruction limit must produce SAO-IR-004."
    );

    saofara::ir::OptimizationOptions no_iterations;
    no_iterations.max_iterations = 0;
    const saofara::ir::OptimizationResult bounded =
        saofara::ir::optimize_module(lowered.module, no_iterations);

    require(
        bounded.ok && !bounded.changed,
        "The optimizer must honor a zero iteration budget without invalid IR."
    );

    saofara::ir::Module invalid;
    invalid.source_name = "optimizer-invalid.sao";

    saofara::ir::Function function;
    function.name = "main";
    function.return_type = saofara::types::make_type(
        saofara::types::TypeKind::I32
    );
    (void)function.add_block("entry");
    invalid.functions.push_back(std::move(function));

    const saofara::ir::OptimizationResult rejected =
        saofara::ir::optimize_module(std::move(invalid));

    require(
        !rejected.ok && has_diagnostic(
            saofara::ir::ValidationResult{false, rejected.diagnostics},
            "SAO-IR-002"
        ),
        "The optimizer must reject invalid input IR."
    );

    saofara::ir::Module deep_type_module;
    deep_type_module.source_name = "deep-ir-type.sao";

    saofara::ir::Function deep_type_function;
    deep_type_function.name = "main";
    saofara::types::Type nested = saofara::types::make_type(
        saofara::types::TypeKind::I32
    );

    for (int index = 0; index < 16; ++index) {
        saofara::types::Type array(saofara::types::TypeKind::Array);
        array.array_length = 1;
        array.elements.push_back(nested);
        nested = std::move(array);
    }

    deep_type_function.return_type = std::move(nested);
    (void)deep_type_function.add_block("entry");
    deep_type_function.blocks[0].terminator.kind =
        saofara::ir::TerminatorKind::Unreachable;
    deep_type_module.functions.push_back(std::move(deep_type_function));

    saofara::ir::ValidationOptions shallow_types;
    shallow_types.limits.max_parse_depth = 4;
    const saofara::ir::ValidationResult deep_result =
        saofara::ir::validate_module(deep_type_module, shallow_types);

    require(
        !deep_result.ok,
        "IR type validation must reject nesting beyond its configured depth."
    );
}

void test_ir_resource_limits_and_malformed_references() {
    LoweredProgram lowered = lower_valid(R"(
fn main() -> i32 {
    let value: i32 = 1 + 2;
    return value;
}
)", "IR resource limit fixture");

    saofara::ir::ValidationOptions function_limit;
    function_limit.limits.max_ir_functions = 0;
    const auto functions = saofara::ir::validate_module(
        lowered.module,
        function_limit
    );
    require(
        !functions.ok && has_diagnostic(functions, "SAO-IR-004"),
        "IR function limit must produce SAO-IR-004."
    );

    saofara::ir::ValidationOptions block_limit;
    block_limit.limits.max_ir_blocks = 0;
    const auto blocks = saofara::ir::validate_module(
        lowered.module,
        block_limit
    );
    require(
        !blocks.ok && has_diagnostic(blocks, "SAO-IR-004"),
        "IR block limit must produce SAO-IR-004."
    );

    saofara::ir::ValidationOptions value_limit;
    value_limit.limits.max_ir_values = 0;
    const auto values = saofara::ir::validate_module(
        lowered.module,
        value_limit
    );
    require(
        !values.ok && has_diagnostic(values, "SAO-IR-004"),
        "IR value limit must produce SAO-IR-004."
    );

    saofara::ir::OptimizationOptions many_iterations;
    many_iterations.max_iterations = 64;
    const saofara::ir::OptimizationResult optimized =
        saofara::ir::optimize_module(lowered.module, many_iterations);
    require(optimized.ok, "The optimizer must stay valid with many iterations.");
    require(
        saofara::ir::validate_module(optimized.module).ok,
        "Many optimizer iterations must preserve IR validity."
    );

    saofara::ir::Module bad_operand;
    bad_operand.source_name = "bad-operand.sao";
    saofara::ir::Function bad_operand_function;
    bad_operand_function.name = "main";
    bad_operand_function.return_type = saofara::types::make_type(
        saofara::types::TypeKind::I32
    );
    (void)bad_operand_function.add_value(
        saofara::types::make_type(saofara::types::TypeKind::I32)
    );
    const saofara::ir::BlockId bad_operand_block =
        bad_operand_function.add_block("entry");
    saofara::ir::Instruction binary;
    binary.kind = saofara::ir::InstructionKind::Binary;
    binary.op = saofara::ir::Operator::Add;
    binary.type = saofara::types::make_type(
        saofara::types::TypeKind::I32
    );
    binary.result = 0;
    binary.operands = {0, 999};
    bad_operand_function.blocks[bad_operand_block]
        .instructions.push_back(std::move(binary));
    bad_operand_function.blocks[bad_operand_block]
        .terminator.kind = saofara::ir::TerminatorKind::Return;
    bad_operand_function.blocks[bad_operand_block].terminator.value = 0;
    bad_operand.functions.push_back(std::move(bad_operand_function));
    require(
        !saofara::ir::validate_module(bad_operand).ok,
        "An undefined SSA operand must be rejected."
    );

    saofara::ir::Module bad_phi;
    bad_phi.source_name = "bad-phi.sao";
    saofara::ir::Function bad_phi_function;
    bad_phi_function.name = "main";
    bad_phi_function.return_type = saofara::types::make_type(
        saofara::types::TypeKind::I32
    );
    (void)bad_phi_function.add_value(
        saofara::types::make_type(saofara::types::TypeKind::I32)
    );
    const saofara::ir::BlockId bad_phi_block =
        bad_phi_function.add_block("entry");
    saofara::ir::Instruction phi;
    phi.kind = saofara::ir::InstructionKind::Phi;
    phi.type = saofara::types::make_type(saofara::types::TypeKind::I32);
    phi.result = 0;
    phi.incoming.push_back(saofara::ir::PhiIncoming{0, 123});
    bad_phi_function.blocks[bad_phi_block].instructions.push_back(
        std::move(phi)
    );
    bad_phi_function.blocks[bad_phi_block].terminator.kind =
        saofara::ir::TerminatorKind::Return;
    bad_phi_function.blocks[bad_phi_block].terminator.value = 0;
    bad_phi.functions.push_back(std::move(bad_phi_function));
    require(
        !saofara::ir::validate_module(bad_phi).ok,
        "A phi referencing an unknown block must be rejected."
    );
}

void test_numeric_cast_lowering_and_evaluation() {
    require_optimizer_preserves(R"(
fn widen(value: i8) -> i32 { return value as i32; }
fn main() -> i32 { return widen(42); }
)", "dynamic signed integer cast");

    require_optimizer_preserves(R"(
fn narrow(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return narrow(42) as i32; }
)", "dynamic checked integer narrowing");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 { return convert(-3.9); }
)", "dynamic float-to-integer truncation");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> i8 { return value as i8; }
fn main() -> i32 { return convert(-128.9) as i32; }
)", "dynamic signed float conversion at lower boundary");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> i64 { return value as i64; }
fn main() -> i32 {
    if convert(-9223372036854775808.0) < 0 { return 19; }
    return 0;
}
)", "dynamic signed 64-bit float conversion at exact lower boundary");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let result: f32 = convert(1.5);
    if result == 1.5 { return 11; }
    return 0;
}
)", "dynamic checked floating conversion");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let positive_infinity: f64 = 1.0 / zero;
    if convert(positive_infinity) > 0.0 { return 0; }
    return 1;
}
)", "dynamic f64 to f32 preserves positive infinity");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let not_a_number: f64 = zero / zero;
    if convert(not_a_number) != convert(not_a_number) { return 0; }
    return 1;
}
)", "dynamic f64 to f32 preserves NaN");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let mut value: f64 = 1.0;
    let mut index: i32 = 0;
    while index < 128 {
        value = value * 2.0;
        index = index + 1;
    }
    return convert(value) as i32;
}
)", "dynamic finite f64 to f32 overflow trap");

    require_optimizer_preserves(R"(
fn convert(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return convert(128) as i32; }
)", "dynamic integer conversion overflow trap");

    require_optimizer_preserves(R"(
fn convert(value: f64) -> u32 { return value as u32; }
fn main() -> i32 { return convert(-0.5) as i32; }
)", "dynamic negative float to unsigned trap");
}

void test_enum_match_lowering() {
    require_optimizer_preserves(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn main() -> i32 {
    let shape: Shape = Shape::Circle(6);
    return match shape {
        Shape::Circle(radius) => radius * radius,
        Shape::Rect(width, height) => width + height,
        Shape::Empty => 0,
    };
}
)", "enum match CFG lowering and phi merge");

    require_optimizer_preserves(R"(
enum Shape {
    Circle(i32),
    Empty,
}

fn main() -> i32 {
    let shape: Shape = Shape::Empty;
    return match shape {
        Shape::Circle(radius) => radius,
        _ => 23,
    };
}
)", "enum match wildcard fallback");
}


void test_nested_enum_pattern_lowering() {
    require_optimizer_preserves(R"(
enum Inner {
    Some(i32),
    None,
}

enum Outer {
    Wrapped(Inner),
    Empty,
}

fn main() -> i32 {
    let inner: Inner = Inner::Some(42);
    let outer_value: Outer = Outer::Wrapped(inner);
    return match outer_value {
        Outer::Wrapped(Inner::Some(number)) => number,
        Outer::Wrapped(Inner::None) => 0,
        Outer::Empty => -1,
    };
}
)", "nested enum pattern lowering and payload binding");

    require_optimizer_preserves(R"(
enum Inner {
    Some(i32),
    None,
}

enum Outer {
    Wrapped(Inner),
    Empty,
}

fn main() -> i32 {
    let inner: Inner = Inner::None;
    let outer_value: Outer = Outer::Wrapped(inner);
    return match outer_value {
        Outer::Wrapped(Inner::Some(number)) => number,
        Outer::Wrapped(Inner::None) => 17,
        Outer::Empty => -1,
    };
}
)", "nested enum tag mismatch falls through safely");
}

} // namespace

int main() {
    test_generic_templates_are_not_lowered();
    test_straight_line_and_calls();
    test_output_builtins_lower_to_ir();
    test_if_phi();
    test_while_phi();
    test_short_circuit_lowering();
    test_globals();
    test_enum_globals();
    test_negative_literals();
    test_strings_and_floats();
    test_tuple_lowering();
    test_array_lowering();
    test_struct_lowering();
    test_enum_metadata_lowering();
    test_enum_construction_lowering();
    test_numeric_cast_lowering_and_evaluation();
    test_enum_match_lowering();
    test_nested_enum_pattern_lowering();
    test_deterministic_dump();
    test_invalid_modules();
    test_constant_folding_and_dce();
    test_dce_removes_unused_pure_instruction();
    test_dce_preserves_side_effects();
    test_optimizer_preserves_integer_traps();
    test_optimizer_preserves_division_by_zero();
    test_optimizer_folds_comparisons();
    test_cse_eliminates_duplicate_arithmetic();
    test_constant_cfg_and_dead_blocks();
    test_optimizer_semantic_preservation();
    test_contract_lowering();
    test_move_lowering();
    test_optimizer_float_folding();
    test_borrow_lowering();
    test_mutable_borrow_lowering();
    test_branch_shadowing();
    test_security_limits_and_optimizer_validation();
    test_ir_resource_limits_and_malformed_references();

    std::cout << "[PASS] SAO-IR tests\n";
    return EXIT_SUCCESS;
}
