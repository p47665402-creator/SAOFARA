#include "../support/test_support.hpp"

#include "saofara/diagnostics/diagnostic.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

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

void expect_valid(std::string_view source, const std::string& label) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors()) {
        std::cerr << "Diagnostics for " << label << ":\n";

        for (const auto& diagnostic : compilation.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected valid program: " + label);
    }

    require(compilation.program.has_value(),
            "Valid program must produce an AST: " + label);
}

void expect_error(
    std::string_view source,
    std::string_view code,
    const std::string& label
) {
    auto compilation = test_support::compile_source(std::string(source));

    if (!compilation.has_code(code)) {
        std::cerr << "Diagnostics for " << label << ":\n";

        for (const auto& diagnostic : compilation.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Expected diagnostic " + std::string(code) + ": " + label);
    }
}

void test_valid_programs() {
    expect_valid(R"(
fn recursive(value: i32) -> i32 {
    if value <= 1 {
        return 1;
    } else {
        return value * recursive(value - 1);
    }
}

fn main() -> i32 {
    let mut total: i64 = 0;
    let base: i32 = 2;
    while base > 0 {
        total = total + 1;
    }
    return recursive(5);
}
)", "recursion and control flow");

    expect_valid(R"(
let mut counter: i32 = 0;
let name: str = "SAOFARA";
let ready: bool = true;

fn bump(amount: i32) -> i32 {
    counter = counter + amount;
    return counter;
}

fn main() -> i32 {
    let first: i32 = bump(2);
    {
        let first: i32 = 99;
        counter = counter + first;
    }
    if ready && name == "SAOFARA" {
        return first;
    } else {
        return 0;
    }
}
)", "globals, shadowing and strings");

    expect_valid(R"(
fn unit_function() {
    return;
}

fn numeric() -> f64 {
    let a: f32 = 1.5;
    let b: f64 = 0.0 / 0.0;
    if b != b {
        return 2.0;
    }
    return 0.0;
}

fn main() -> i32 {
    unit_function();
    let value: f64 = numeric();
    if value > 1.0 {
        return 1;
    }
    return 0;
}
)", "unit functions and floating point");

    expect_valid(R"(
fn main() -> i32 {
    let wide: i64 = 1;
    let maximum: u64 = 0;
    if wide == 9223372036854775807 {
        return 1;
    }
    if 18446744073709551615 == maximum {
        return 2;
    }
    let first: i64 = 4294967296 + wide;
    let second: i64 = wide + 4294967296;
    if first > 0 && second > 0 {
        return 3;
    }
    return 0;
}
)", "wide contextual literals");

    expect_valid(R"(
fn main() -> i32 {
    let small: i8 = 1;
    let single: i8 = 2;
    let real: f32 = 1.0;
    if small == -1 {
        return 1;
    }
    if single == 1 + 1 {
        return 2;
    }
    if real == -1.0 {
        return 3;
    }
    return 0;
}
)", "contextual literal expressions");

    expect_valid(R"(
fn main() -> i32 {
    let a: i8 = -128;
    let b: i8 = 127;
    let c: u8 = 255;
    let d: u64 = 18446744073709551615;
    let e: i64 = -9223372036854775808;
    if a < b && c > 0 {
        return 1;
    }
    return 0;
}
)", "integer boundaries");
}

void test_scope_and_declaration_errors() {
    expect_error(
        "fn main() -> i32 { return missing; }",
        "SAO-SEM-001",
        "undeclared variable"
    );

    expect_error(
        "fn main() -> i32 { missing(); return 0; }",
        "SAO-SEM-001",
        "undeclared function"
    );

    expect_error(
        "fn duplicate() {}\nfn duplicate() {}",
        "SAO-SEM-002",
        "duplicate function"
    );

    expect_error(
        "let value: i32 = 1;\nlet value: i32 = 2;",
        "SAO-SEM-002",
        "duplicate global"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1; let value: i32 = 2; return 0; }",
        "SAO-SEM-002",
        "duplicate local"
    );

    expect_error(
        "fn f(value: i32, value: i32) { }",
        "SAO-SEM-002",
        "duplicate parameter"
    );

    expect_error(
        "let first: i32 = second + 1;\nlet second: i32 = 2;",
        "SAO-SEM-001",
        "global used before declaration"
    );
}

void test_mutability_and_type_errors() {
    expect_error(
        "fn main() -> i32 { let value: i32 = 1; value = 2; return value; }",
        "SAO-TYPE-003",
        "immutable local assignment"
    );

    expect_error(
        "fn f(value: i32) { value = 2; }",
        "SAO-TYPE-003",
        "immutable parameter assignment"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = true; return 0; }",
        "SAO-TYPE-001",
        "let initializer mismatch"
    );

    expect_error(
        "let value: i32 = 1;\nfn main() -> i32 { value = 2; return value; }",
        "SAO-TYPE-003",
        "immutable global assignment"
    );

    expect_error(
        "fn main() -> i32 { missing = 1; return 0; }",
        "SAO-SEM-001",
        "assignment to undeclared variable"
    );

    expect_error(
        "fn main() -> i32 { let mut value: i32 = 1; value = 1.0; return 0; }",
        "SAO-TYPE-001",
        "assignment mismatch"
    );

    expect_error(
        "fn f() -> i32 { return true; }",
        "SAO-TYPE-005",
        "return mismatch"
    );

    expect_error(
        "fn main() -> i32 { if 1 { return 1; } return 0; }",
        "SAO-TYPE-007",
        "non-boolean condition"
    );

    expect_error(
        "fn main() -> i32 { while 1 { return 1; } return 0; }",
        "SAO-TYPE-007",
        "non-boolean while condition"
    );

    expect_error(
        "fn add(a: i32, b: i32) -> i32 { return a + b; }\nfn main() -> i32 { return add(1); }",
        "SAO-TYPE-009",
        "wrong argument count"
    );

    expect_error(
        "fn add(a: i32, b: i32) -> i32 { return a + b; }\nfn main() -> i32 { return add(1, true); }",
        "SAO-TYPE-004",
        "wrong argument type"
    );

    expect_error(
        "fn value() { return; }\nfn main() -> i32 { let x: i32 = value(); return 0; }",
        "SAO-TYPE-001",
        "unit value used as i32"
    );
}

void test_numeric_cast_types() {
    expect_valid(R"(
fn main() -> i32 {
    let narrow: i16 = 42 as i16;
    let wide: i64 = narrow as i64;
    let real: f64 = wide as f64;
    let single: f32 = real as f32;
    let signed: i32 = single as i32;
    return signed;
}
)", "numeric cast chains");

    expect_valid(
        "fn main() -> i32 { let value: i32 = (1 + 2) as i32; return value; }",
        "numeric cast over arithmetic expression"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = true as i32; return value; }",
        "SAO-TYPE-008",
        "boolean source is not numeric"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1 as str; return value; }",
        "SAO-TYPE-008",
        "string target is not numeric"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1 as i64; return value; }",
        "SAO-TYPE-001",
        "cast result still obeys expected type"
    );
}

void test_numeric_cast_constants() {
    expect_valid(R"(
fn main() -> i32 {
    let narrow: i8 = 127 as i8;
    let truncated: i8 = 127.9 as i8;
    let unsigned: u8 = 255 as u8;
    let rounded: f32 = 16777217 as f32;
    let widened: f64 = 1.25 as f32 as f64;
    return narrow as i32 + truncated as i32 + unsigned as i32;
}
)", "valid constant numeric casts");

    expect_error(
        "fn main() -> i32 { let value: i8 = 128 as i8; return 0; }",
        "SAO-NUM-001",
        "constant integer cast overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = (-1) as u8; return 0; }",
        "SAO-NUM-002",
        "constant signed-to-unsigned underflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i8 = 128.0 as i8; return 0; }",
        "SAO-NUM-001",
        "constant float-to-integer overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = (-1.0) as u8; return 0; }",
        "SAO-NUM-002",
        "constant negative float-to-unsigned underflow"
    );

    expect_error(
        "fn main() -> i32 { let value: f32 = 340282400000000000000000000000000000000.0 as f32; return 0; }",
        "SAO-NUM-001",
        "constant f64-to-f32 overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 10000000000000000000000000000000000000000.0 as i32; return 0; }",
        "SAO-NUM-001",
        "constant large float-to-integer overflow"
    );
}

void test_operator_errors() {
    expect_error(
        "fn main() -> i32 { let a: i32 = 1; let b: f64 = 2.0; let c: i32 = a + b; return 0; }",
        "SAO-NUM-006",
        "mixed numeric operands"
    );

    expect_error(
        "fn main() -> i32 { let value: f64 = 1.0 % 2.0; return 0; }",
        "SAO-TYPE-002",
        "floating-point remainder"
    );

    expect_error(
        "fn main() -> i32 { let value: bool = !1; return 0; }",
        "SAO-TYPE-002",
        "logical not on integer"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = 1; let other: u8 = -value; return 0; }",
        "SAO-TYPE-002",
        "unary minus on unsigned value"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = -1; return 0; }",
        "SAO-TYPE-002",
        "unary minus literal for unsigned type"
    );

    expect_error(
        "fn main() -> i32 { let value: str = \"a\" + \"b\"; return 0; }",
        "SAO-TYPE-008",
        "arithmetic on strings"
    );

    expect_error(
        "fn main() -> i32 { if 1 == true { return 1; } return 0; }",
        "SAO-TYPE-008",
        "equality across types"
    );

    expect_error(
        "fn main() -> i32 { if 1 && true { return 1; } return 0; }",
        "SAO-TYPE-008",
        "logical operator on integer"
    );
}

void test_numeric_errors() {
    expect_error(
        "fn main() -> i32 { let value: i8 = 128; return 0; }",
        "SAO-TYPE-006",
        "positive literal out of range"
    );

    expect_error(
        "fn main() -> i32 { let value: i8 = -129; return 0; }",
        "SAO-TYPE-006",
        "negative literal out of range"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = 255 + 1; return 0; }",
        "SAO-NUM-001",
        "constant unsigned overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i8 = 127 + 1; return 0; }",
        "SAO-NUM-001",
        "constant signed overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i8 = 100 * 2; return 0; }",
        "SAO-NUM-001",
        "constant multiplication overflow"
    );

    expect_error(
        "fn main() -> i32 { let value: u8 = 0 - 1; return 0; }",
        "SAO-NUM-002",
        "constant unsigned underflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i8 = -128 - 1; return 0; }",
        "SAO-NUM-002",
        "constant signed underflow"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1 / 0; return 0; }",
        "SAO-NUM-003",
        "division by zero"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1 % 0; return 0; }",
        "SAO-NUM-004",
        "remainder by zero"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = -2147483648 / -1; return 0; }",
        "SAO-NUM-001",
        "minimum divided by minus one"
    );
}

void test_local_type_inference() {
    auto compilation = test_support::compile_source(R"(
struct Point { x: i32, y: i32 }
enum Choice { Some(i32), None }
fn main() -> i32 {
    let inferred = 40;
    let mut total = inferred + 2;
    let flag = true;
    let pair = (total, flag);
    let point = Point { x: pair.0, y: 0 };
    let values = [1, 2, 3];
    let selected = Choice::Some(values[0]);
    let empty = Choice::None;
    total = total + point.x;
    return total;
}
)");
    require(!compilation.has_errors(),
            "Local variables without annotations must infer their initializer type.");
    require(compilation.program.has_value(),
            "Inferred local declarations must produce an AST.");

    const auto& statements = compilation.program->functions[0].body->statements;
    const auto& inferred = std::get<saofara::ast::LetStmt>(statements[0]->node);
    const auto& total = std::get<saofara::ast::LetStmt>(statements[1]->node);
    const auto& flag = std::get<saofara::ast::LetStmt>(statements[2]->node);
    const auto& pair = std::get<saofara::ast::LetStmt>(statements[3]->node);
    const auto& point = std::get<saofara::ast::LetStmt>(statements[4]->node);
    const auto& values = std::get<saofara::ast::LetStmt>(statements[5]->node);
    const auto& selected = std::get<saofara::ast::LetStmt>(statements[6]->node);
    const auto& empty = std::get<saofara::ast::LetStmt>(statements[7]->node);

    require(inferred.type.kind == saofara::types::TypeKind::I32,
            "Integer literal inference must default to i32.");
    require(total.type.kind == saofara::types::TypeKind::I32,
            "Binary expression inference must preserve its resolved type.");
    require(flag.type.kind == saofara::types::TypeKind::Bool,
            "Boolean literal inference must produce bool.");
    require(pair.type.kind == saofara::types::TypeKind::Tuple &&
                pair.type.elements.size() == 2,
            "Tuple initializer inference must preserve its structural type.");
    require(point.type.kind == saofara::types::TypeKind::Struct &&
                point.type.struct_name == "Point",
            "Struct initializer inference must preserve its nominal type.");
    require(values.type.kind == saofara::types::TypeKind::Array &&
                values.type.array_length == 3 &&
                values.type.elements.size() == 1 &&
                values.type.elements[0].kind == saofara::types::TypeKind::I32,
            "Array initializer inference must preserve its element type and length.");
    require(selected.type.kind == saofara::types::TypeKind::Enum &&
                selected.type.enum_name == "Choice",
            "Payload-bearing enum initializer inference must preserve its nominal type.");
    require(empty.type.kind == saofara::types::TypeKind::Enum &&
                empty.type.enum_name == "Choice",
            "Payload-free enum initializer inference must preserve its nominal type.");

    expect_error(
        "fn main() -> i32 { let value: i64 = true; return 0; }",
        "SAO-TYPE-001",
        "explicit annotations remain authoritative"
    );
}

void test_tuple_types() {
    expect_valid(R"(
fn swap(pair: (i32, i32)) -> (i32, i32) {
    return (pair.1, pair.0);
}

fn main() -> i32 {
    let pair: (i32, i32) = (20, 22);
    let swapped: (i32, i32) = swap(pair);
    let nested: ((i32, i32), i32) = (swapped, 5);
    return nested.0.0 + nested.0.1 + nested.1 - 5;
}
)", "tuple values and field access");

    expect_error(
        "let pair: (i32, i32) = (1, 2); fn main() -> i32 { return 0; }",
        "SAO-TYPE-002",
        "tuple globals"
    );

    expect_error(
        "fn main() { let pair: (str, i32) = (\"a\", 1); return; }",
        "SAO-TYPE-002",
        "owned string tuple element"
    );

    expect_error(
        "fn main() { let owner: str = \"a\"; "
        "let pair: (i32, &str) = (1, &owner); return; }",
        "SAO-TYPE-002",
        "string reference tuple element"
    );

    expect_error(
        "fn main() -> i32 { let pair: (i32, i32) = (1, 2); return pair.2; }",
        "SAO-TYPE-002",
        "tuple index out of range"
    );

    expect_error(
        "fn main() -> i32 { let pair: (i32, i32) = (1, 2, 3); return 0; }",
        "SAO-TYPE-001",
        "tuple arity mismatch"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1; return value.0; }",
        "SAO-TYPE-002",
        "field access on a scalar"
    );

    expect_error(
        "fn main() { let pair: (i32, i32) = (1, 2); let flag: bool = pair.0; return; }",
        "SAO-TYPE-001",
        "tuple field type mismatch"
    );
}

void test_array_types() {
    expect_valid(R"(
fn sum(values: [i32; 4]) -> i32 {
    let mut index: i32 = 0;
    let mut total: i32 = 0;
    while index < 4 {
        total = total + values[index];
        index = index + 1;
    }
    return total;
}

fn main() -> i32 {
    let matrix: [[i32; 2]; 2] = [[1, 2], [20, 20]];
    let pair: ([i32; 2], i32) = ([10, 10], 2);
    return sum([matrix[0][0], matrix[1][0], pair.0[0], pair.1]);
}
)", "array values, indexing and nested aggregates");

    expect_error(
        "let values: [i32; 2] = [1, 2]; fn main() -> i32 { return 0; }",
        "SAO-TYPE-002",
        "array globals"
    );

    expect_error(
        "fn main() -> i32 { let values: [i32; 2] = [1, 2, 3]; return 0; }",
        "SAO-TYPE-001",
        "array length mismatch"
    );

    expect_error(
        "fn main() -> i32 { let values: [i32; 2] = [1, true]; return 0; }",
        "SAO-TYPE-001",
        "array element type mismatch"
    );

    expect_error(
        "fn main() { let values: [str; 2] = [\"a\", \"b\"]; return; }",
        "SAO-TYPE-002",
        "owned string array element"
    );

    expect_error(
        "fn main() -> i32 { let values: [i32; 2] = [1, 2]; "
        "return values[2]; }",
        "SAO-TYPE-002",
        "constant array index out of bounds"
    );

    expect_error(
        "fn main() -> i32 { let values: [i32; 2] = [1, 2]; "
        "return values[true]; }",
        "SAO-TYPE-002",
        "non-integer array index"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1; return value[0]; }",
        "SAO-TYPE-002",
        "indexing a scalar"
    );
}

void test_struct_types() {
    expect_valid(R"(
struct Point {
    x: i32,
    y: i32,
}

struct Segment {
    start: Point,
    end: Point,
    labels: [i32; 2],
    bounds: (Point, i32),
}

fn mirror(point: Point) -> Point {
    return Point { y: point.y, x: point.x };
}

fn shift(segment: Segment, delta: i32) -> Segment {
    return Segment {
        end: Point { x: segment.end.x + delta, y: segment.end.y },
        labels: [segment.labels[1], segment.labels[0]],
        start: mirror(segment.start),
        bounds: (segment.start, delta),
    };
}

fn main() -> i32 {
    let segment: Segment = shift(Segment {
        start: Point { x: 1, y: 2 },
        end: Point { x: 3, y: 4 },
        labels: [5, 6],
        bounds: (Point { x: 7, y: 8 }, 9),
    }, 10);
    let points: [Point; 2] = [segment.start, segment.end];
    return points[0].x + points[1].y + segment.bounds.0.y;
}
)", "nested structs, arrays and tuples");

    expect_valid(R"(
struct Counter {
    value: i32,
}

fn main() -> i32 {
    let mut counter: Counter = Counter { value: 1 };
    let mut index: i32 = 0;
    while index < 3 {
        counter = Counter { value: counter.value + 1 };
        index = index + 1;
    }
    return counter.value;
}
)", "whole-struct reassignment");
}

void test_enum_types() {
    expect_valid(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

struct Holder {
    shape: Shape,
    weight: i32,
}

fn area(shape: Shape) -> i32 {
    return 0;
}

fn build(radius: i32) -> Shape {
    let circle: Shape = Shape::Circle(radius);
    let rect: Shape = Shape::Rect(radius, radius + 1);
    let empty: Shape = Shape::Empty;
    let copy: Shape = circle;
    return copy;
}

fn main() -> i32 {
    let shape: Shape = build(3);
    let other: Shape = Shape::Circle(1);
    let holder: Holder = Holder { shape: shape, weight: 2 };
    let shapes: [Shape; 2] = [shape, other];
    let pair: (Shape, i32) = (holder.shape, holder.weight);
    return area(shapes[0]) + area(pair.0);
}
)", "enum declarations and variant constructions");

    expect_valid(R"(
enum Value {
    Single(i32),
    Group((i32, i32), [i32; 2]),
    Nothing,
}

enum Wrapped {
    Inner(Value),
}

fn main() -> i32 {
    let value: Value = Value::Group((1, 2), [3, 4]);
    let wrapped: Wrapped = Wrapped::Inner(value);
    let nothing: Value = Value::Nothing();
    return 0;
}
)", "nested payloads and explicit empty argument list");

    expect_valid(R"(
enum Shape {
    Circle(i32),
}

fn pick(shape: Shape) -> Shape {
    return shape;
}

fn main() -> i32 {
    let mut shape: Shape = Shape::Circle(1);
    shape = pick(shape);
    return 0;
}
)", "enum reassignment");
}

void test_enum_errors() {
    expect_error(
        "enum Shape { Circle } enum Shape { Rect } fn main() { return; }",
        "SAO-SEM-002",
        "duplicate enum declaration"
    );

    expect_error(
        "enum Shape { Circle, Circle } fn main() { return; }",
        "SAO-SEM-002",
        "duplicate enum variant"
    );

    expect_error(
        "struct Shape { x: i32 } enum Shape { Circle } "
        "fn main() { return; }",
        "SAO-SEM-002",
        "enum reusing a struct name"
    );

    expect_error(
        "enum Shape { Circle(i32) } "
        "fn main() { let shape: Shape = Shape::Tri(1); return; }",
        "SAO-TYPE-002",
        "unknown enum variant"
    );

    expect_error(
        "enum Shape { Circle(i32) } "
        "fn main() { let shape: Shape = Shape::Circle(1, 2); return; }",
        "SAO-TYPE-009",
        "enum variant arity mismatch"
    );

    expect_error(
        "enum Shape { Empty } "
        "fn main() { let shape: Shape = Shape::Empty(1); return; }",
        "SAO-TYPE-009",
        "payload supplied to a zero-payload variant"
    );

    expect_error(
        "enum Shape { Circle(i32) } "
        "fn main() { let shape: Shape = Shape::Circle(true); return; }",
        "SAO-TYPE-004",
        "enum variant payload type mismatch"
    );

    expect_error(
        "enum Shape { Circle(i32) } "
        "fn main() { let shape: Shape = 1; return; }",
        "SAO-TYPE-001",
        "integer assigned to an enum variable"
    );

    expect_error(
        "enum Shape { Circle(i32) } enum Other { Empty } "
        "fn main() { let shape: Shape = Other::Empty; return; }",
        "SAO-TYPE-001",
        "enum variant of a different enum"
    );

    expect_error(
        "enum Shape { Circle(i32) } "
        "fn main() { let shape: Missing = Shape::Circle(1); return; }",
        "SAO-TYPE-002",
        "unknown enum type annotation"
    );

    expect_error(
        "fn main() { let shape: Missing = Missing::Empty; return; }",
        "SAO-TYPE-002",
        "unknown enum in a variant construction"
    );

    expect_error(
        "enum Node { Next(Node) } fn main() { return; }",
        "SAO-TYPE-002",
        "recursive enum"
    );

    expect_error(
        "enum Bad { Text(str) } fn main() { return; }",
        "SAO-TYPE-002",
        "unsupported string variant payload"
    );

    expect_valid(
        "enum Shape { Empty } "
        "let global: Shape = Shape::Empty; fn main() { return; }",
        "enum value at global scope"
    );

    expect_error(
        "struct Point { x: i32 } "
        "let global: Point = Point { x: 1 }; fn main() { return; }",
        "SAO-TYPE-002",
        "struct value at global scope remains unsupported"
    );
}

void test_struct_errors() {
    expect_error(
        "fn main() -> i32 { let point: Missing = Missing { value: 1 }; "
        "return 0; }",
        "SAO-TYPE-002",
        "unknown struct type"
    );

    expect_error(
        "struct Point { x: i32 } struct Point { y: i32 } "
        "fn main() { return; }",
        "SAO-SEM-002",
        "duplicate struct declaration"
    );

    expect_error(
        "struct Point { x: i32, x: i32 } fn main() { return; }",
        "SAO-SEM-002",
        "duplicate struct field"
    );

    expect_error(
        "struct Bad { text: str } fn main() { return; }",
        "SAO-TYPE-002",
        "unsupported string struct field"
    );

    expect_error(
        "struct Bad { nested: (i32, str) } fn main() { return; }",
        "SAO-TYPE-002",
        "unsupported string field inside a tuple"
    );

    expect_error(
        "struct Node { next: Node } fn main() { return; }",
        "SAO-TYPE-002",
        "recursive struct"
    );

    expect_error(
        "struct Point { x: i32, y: i32 } "
        "fn main() { let point: Point = Point { x: 1 }; return; }",
        "SAO-TYPE-002",
        "missing struct field"
    );

    expect_error(
        "struct Point { x: i32 } "
        "fn main() { let point: Point = Point { y: 1 }; return; }",
        "SAO-TYPE-002",
        "unknown struct literal field"
    );

    expect_error(
        "struct Point { x: i32 } "
        "fn main() { let point: Point = Point { x: 1, x: 2 }; return; }",
        "SAO-TYPE-002",
        "duplicate struct field initializer"
    );

    expect_error(
        "struct Point { x: i32 } "
        "fn main() { let point: Point = Point { x: true }; return; }",
        "SAO-TYPE-001",
        "struct field value type mismatch"
    );

    expect_error(
        "struct Point { x: i32 } "
        "fn main() -> i32 { return Point { x: 1 }.y; }",
        "SAO-TYPE-002",
        "unknown field access"
    );

    expect_error(
        "fn main() -> i32 { return 1.value; }",
        "SAO-TYPE-002",
        "field access on a primitive"
    );

    expect_error(
        "struct Point { x: i32 } let point: Point = Point { x: 1 }; "
        "fn main() { return; }",
        "SAO-TYPE-002",
        "struct global variable"
    );

    expect_error(
        "struct Point { x: i32 } struct Other { y: i32 } "
        "fn main() { let point: Other = Point { x: 1 }; return; }",
        "SAO-TYPE-001",
        "nominal struct mismatch"
    );
}

void test_return_errors() {
    expect_error(
        "fn value() -> i32 { }",
        "SAO-TYPE-010",
        "missing return"
    );

    expect_error(
        "fn value(flag: bool) -> i32 { if flag { return 1; } }",
        "SAO-TYPE-010",
        "not all paths return"
    );

    expect_error(
        "fn value() -> i32 { return; }",
        "SAO-TYPE-010",
        "missing return value"
    );

    expect_error(
        "fn value() { return 1; }",
        "SAO-TYPE-005",
        "unit function returning a value"
    );
}

void test_generic_parameter_validation() {
    expect_valid(R"(
fn identity<T>(value: T) -> T {
    return value;
}

fn main() -> i32 {
    return 0;
}
)", "unique generic type parameter");

    expect_error(
        "fn identity<T, T>(value: T) -> T { return value; } "
        "fn main() -> i32 { return 0; }",
        "SAO-GEN-001",
        "duplicate generic type parameter"
    );

    expect_error(
        "fn identity<T>(value: U) -> T { return value; } "
        "fn main() -> i32 { return 0; }",
        "SAO-TYPE-002",
        "undeclared generic type name"
    );
}

void test_entry_point_errors() {
    expect_error(
        "fn main(value: i32) -> i32 { return value; }",
        "SAO-SEM-003",
        "main with parameters"
    );

    expect_error(
        "fn main() -> bool { return true; }",
        "SAO-SEM-003",
        "main with invalid return type"
    );
}

void test_match_types() {
    expect_valid(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn area(shape: Shape) -> i32 {
    return match shape {
        Shape::Circle(r) => r,
        Shape::Rect(w, h) => w + h,
        Shape::Empty => 0,
    };
}

fn label(shape: Shape) -> i32 {
    return match shape {
        Shape::Circle(r) => r + 1,
        _ => 0,
    };
}

fn catch_all(shape: Shape) -> i32 {
    return match shape {
        other => 0,
    };
}

fn nested(inner: Inner) -> i32 {
    return match inner {
        Inner::Wrap(Shape::Circle(r)) => r,
        Inner::Wrap(Shape::Rect(w, h)) => w + h,
        Inner::Wrap(Shape::Empty) => 0,
        Inner::Nothing => 1,
    };
}

enum Inner {
    Wrap(Shape),
    Nothing,
}

fn main() -> i32 {
    let shape: Shape = Shape::Circle(2);
    let value: i32 = match shape {
        Shape::Circle(r) => r,
        Shape::Rect(w, h) => w * h,
        Shape::Empty => 0,
    };
    match shape {
        Shape::Circle(r) => r,
        Shape::Rect(w, h) => w + h,
        Shape::Empty => 0,
    };
    return area(shape) + label(shape) + catch_all(shape) + value;
}
)", "match expressions over enums");
}

void test_match_errors() {
    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Circle(r) => r }; }",
        "SAO-TYPE-012",
        "non-exhaustive match"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { _ => 1, Shape::Empty => 0 }; }",
        "SAO-TYPE-013",
        "arm after a wildcard is unreachable"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Empty => 0, Shape::Empty => 1, _ => 2 }; }",
        "SAO-TYPE-013",
        "duplicate variant arm is unreachable"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Circle(r) => r, Shape::Empty => true }; }",
        "SAO-TYPE-001",
        "match arms must share one type"
    );

    expect_error(
        "fn main() -> i32 { let value: i32 = 1; "
        "return match value { _ => 0 }; }",
        "SAO-TYPE-014",
        "match requires an enum value"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } enum Other { Unit } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Other::Unit => 0, _ => 1 }; }",
        "SAO-TYPE-014",
        "pattern from a different enum"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Tri(r) => r, _ => 0 }; }",
        "SAO-TYPE-014",
        "unknown variant in a pattern"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Circle(r, w) => r, _ => 0 }; }",
        "SAO-TYPE-009",
        "variant pattern arity mismatch"
    );

    expect_error(
        "enum Shape { Circle(i32), Rect(i32, i32) } "
        "fn main() -> i32 { let s: Shape = Shape::Circle(1); "
        "return match s { Shape::Rect(w, w) => w, _ => 0 }; }",
        "SAO-SEM-002",
        "duplicate binding in one pattern"
    );

    expect_error(
        "enum Shape { Circle(i32), Empty } "
        "fn main() -> i32 { let s: Shape = Shape::Empty; "
        "return match s { Shape::Circle(r) => r, Shape::Empty => r }; }",
        "SAO-SEM-001",
        "binding is not visible in another arm"
    );
}

} // namespace

int main() {
    test_valid_programs();
    test_scope_and_declaration_errors();
    test_mutability_and_type_errors();
    test_numeric_cast_types();
    test_numeric_cast_constants();
    test_operator_errors();
    test_numeric_errors();
    test_local_type_inference();
    test_tuple_types();
    test_array_types();
    test_struct_types();
    test_enum_types();
    test_enum_errors();
    test_match_types();
    test_match_errors();
    test_struct_errors();
    test_return_errors();
    test_entry_point_errors();
    test_generic_parameter_validation();

    std::cout << "[PASS] semantic tests\n";
    return EXIT_SUCCESS;
}
