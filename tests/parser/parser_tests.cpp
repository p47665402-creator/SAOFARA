#include "../support/test_support.hpp"

#include "saofara/ast/ast.hpp"
#include "saofara/ast/ast_printer.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/lexer/token.hpp"
#include "saofara/support/limits.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <variant>

namespace {

using namespace saofara::ast;

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

const Stmt& statement(const Program& program, std::size_t function_index,
                      std::size_t statement_index) {
    return *program.functions[function_index].body->statements[statement_index];
}

void test_empty_program() {
    auto compilation = test_support::compile_source("");

    require(!compilation.has_errors(), "Empty program must compile.");
    require(compilation.program.has_value(), "Empty program must produce an AST.");
    require(compilation.program->functions.empty(), "No functions expected.");
    require(compilation.program->globals.empty(), "No globals expected.");
}

void test_generic_function_signature_syntax() {
    const std::string source = R"(
fn identity<T>(value: T) -> T {
    return value;
}

fn pair<A, B>(first: A, second: B) -> A {
    return first;
}
)";
    saofara::lexer::Lexer lexer(source, "generic-functions.sao");
    auto tokens = lexer.tokenize();
    require(lexer.diagnostics().empty(),
            "Generic function signatures must tokenize without diagnostics.");

    saofara::parser::Parser parser(std::move(tokens), "generic-functions.sao");
    auto parsed = parser.parse();
    require(parsed.has_value(),
            "Generic function signatures must produce an AST.");
    require(parser.diagnostics().empty(),
            "Generic function signatures must parse without diagnostics.");
    require(parsed->functions.size() == 2,
            "Both generic function declarations must be retained.");

    const FunctionDecl& identity = parsed->functions[0];
    require(identity.type_parameters.size() == 1,
            "identity must retain one generic type parameter.");
    require(identity.type_parameters[0].name == "T",
            "identity type parameter name mismatch.");
    require(identity.parameters[0].type.kind ==
                saofara::types::TypeKind::Struct &&
            identity.parameters[0].type.struct_name == "T" &&
            identity.parameters[0].type.is_type_parameter,
            "identity parameter type must be marked as a generic type parameter.");

    const FunctionDecl& pair = parsed->functions[1];
    require(pair.type_parameters.size() == 2,
            "pair must retain both generic type parameters.");
    require(pair.type_parameters[0].name == "A" &&
            pair.type_parameters[1].name == "B",
            "Generic type parameter order must be preserved.");
    require(pair.parameters[0].type.is_type_parameter &&
            pair.parameters[1].type.is_type_parameter,
            "Each generic parameter type must retain its distinct marker.");

    const std::string printed = saofara::ast::dump_program(*parsed);
    require(printed.find("fn identity<T>(") != std::string::npos,
            "AST printer must preserve generic function syntax.");
    require(printed.find("fn pair<A, B>(") != std::string::npos,
            "AST printer must preserve multiple generic parameters.");
}

void test_function_signature() {
    auto compilation = test_support::compile_source(R"(
fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() {
    return;
}
)");

    require(!compilation.has_errors(), "Valid functions must parse.");
    const Program& program = *compilation.program;
    require(program.functions.size() == 2, "Two functions expected.");

    const FunctionDecl& add = program.functions[0];
    require(add.name == "add", "Function name mismatch.");
    require(add.parameters.size() == 2, "Two parameters expected.");
    require(add.parameters[0].name == "a", "First parameter name mismatch.");
    require(add.parameters[0].type.kind == saofara::types::TypeKind::I32,
            "First parameter type mismatch.");
    require(add.return_type.kind == saofara::types::TypeKind::I32,
            "Return type mismatch.");
    require(add.has_explicit_return_type, "Return type must be explicit.");
    require(add.body && add.body->statements.size() == 1,
            "Function body statement count mismatch.");

    const FunctionDecl& main_function = program.functions[1];
    require(main_function.name == "main", "Main name mismatch.");
    require(!main_function.has_explicit_return_type,
            "Main must have an implicit unit return type.");
    require(main_function.return_type.kind == saofara::types::TypeKind::Unit,
            "Implicit return type must be unit.");
}

void test_globals_and_calls() {
    auto compilation = test_support::compile_source(R"(
let mut total: i32 = 1;
let label: str = "ok";

fn identity(value: i64) -> i64 {
    return value;
}

fn main() -> i32 {
    let result: i64 = identity(7);
    return 0;
}
)");

    require(!compilation.has_errors(), "Globals and calls must compile.");
    const Program& program = *compilation.program;
    require(program.globals.size() == 2, "Two globals expected.");
    require(program.globals[0].name == "total", "Global name mismatch.");
    require(program.globals[0].mutable_, "Global must be mutable.");
    require(program.globals[1].type.kind == saofara::types::TypeKind::Str,
            "String global type mismatch.");

    const auto& declaration = std::get<LetStmt>(statement(program, 1, 0).node);
    const auto* call = std::get_if<CallExpr>(&declaration.initializer->node);
    require(call != nullptr, "Initializer must be a call.");
    require(call->callee == "identity", "Callee mismatch.");
    require(call->arguments.size() == 1, "One argument expected.");
}

void test_expression_precedence() {
    auto compilation = test_support::compile_source(R"(
fn main() -> i32 {
    return 1 + 2 * 3;
}
)");

    require(!compilation.has_errors(), "Precedence program must compile.");
    const auto& return_statement =
        std::get<ReturnStmt>(statement(*compilation.program, 0, 0).node);
    const auto* root = std::get_if<BinaryExpr>(&return_statement.value->node);
    require(root != nullptr, "Root expression must be binary.");
    require(root->op == saofara::lexer::TokenType::Plus,
            "Root operator must be '+'.");
    const auto* right = std::get_if<BinaryExpr>(&root->right->node);
    require(right != nullptr, "Right expression must be binary.");
    require(right->op == saofara::lexer::TokenType::Star,
            "Right operator must be '*'.");
}

void test_control_flow_ast() {
    auto compilation = test_support::compile_source(R"(
fn main() -> i32 {
    let mut index: i32 = 0;
    while index < 3 {
        index = index + 1;
    }
    if index == 3 {
        {
            return 3;
        }
    } else {
        return 0;
    }
}
)");

    require(!compilation.has_errors(), "Control-flow program must compile.");
    const Program& program = *compilation.program;
    const Block& body = *program.functions[0].body;
    require(body.statements.size() == 3, "Three body statements expected.");
    require(std::holds_alternative<LetStmt>(statement(program, 0, 0).node),
            "First statement must be a let.");
    require(std::holds_alternative<WhileStmt>(statement(program, 0, 1).node),
            "Second statement must be a while.");

    const auto& if_statement =
        std::get<IfStmt>(statement(program, 0, 2).node);
    require(if_statement.then_block != nullptr, "Then block expected.");
    require(if_statement.else_block != nullptr, "Else block expected.");
    require(std::holds_alternative<BlockStmt>(
                if_statement.then_block->statements[0]->node),
            "Nested block expected in then branch.");
}

void test_else_if_syntax() {
    auto compilation = test_support::compile_source(R"(
fn main() -> i32 {
    if false {
        return 1;
    } else if false {
        return 2;
    } else if true {
        return 3;
    } else {
        return 4;
    }
}
)");
    require(!compilation.has_errors(), "Else-if chain must parse and type-check.");
    const auto& first = std::get<IfStmt>(statement(*compilation.program, 0, 0).node);
    require(first.else_block != nullptr, "Else-if must create an else block.");
    require(first.else_block->statements.size() == 1,
            "Else-if must be represented by one nested statement.");
    const auto* second = std::get_if<IfStmt>(&first.else_block->statements[0]->node);
    require(second != nullptr, "Else-if must be represented as nested IfStmt.");
    require(second->else_block != nullptr, "Second else-if must retain its else branch.");
    const auto* third = std::get_if<IfStmt>(&second->else_block->statements[0]->node);
    require(third != nullptr, "Chained else-if must remain nested.");
}

void test_tuple_syntax() {
    auto compilation = test_support::compile_source(R"(
fn split(pair: (i32, i32)) -> (i32, i32) {
    return (pair.1, pair.0);
}

fn main() -> i32 {
    let nested: ((i32, i32), i32) = ((1, 2), 3);
    return nested.0.1 + nested.1;
}
)");

    require(!compilation.has_errors(), "Tuple syntax must parse.");
    const Program& program = *compilation.program;
    require(program.functions[0].parameters[0].type.kind ==
                saofara::types::TypeKind::Tuple,
            "Tuple parameter type expected.");
    require(program.functions[0].parameters[0].type.elements.size() == 2,
            "Tuple parameter must have two elements.");
    require(program.functions[0].return_type.kind ==
                saofara::types::TypeKind::Tuple,
            "Tuple return type expected.");

    const auto& returned =
        std::get<ReturnStmt>(statement(program, 0, 0).node);
    const auto* literal =
        std::get_if<TupleLiteralExpr>(&returned.value->node);
    require(literal != nullptr, "Tuple literal expected.");
    require(literal->elements.size() == 2, "Tuple literal arity mismatch.");
    require(std::holds_alternative<TupleAccessExpr>(
                literal->elements[0]->node),
            "First tuple element must be a field access.");

    const auto& declaration = std::get<LetStmt>(statement(program, 1, 0).node);
    require(declaration.type.kind == saofara::types::TypeKind::Tuple,
            "Local tuple type expected.");
    require(declaration.type.elements[0].kind ==
                saofara::types::TypeKind::Tuple,
            "Nested tuple element type expected.");
}

void test_array_syntax() {
    auto compilation = test_support::compile_source(R"(
fn sum(values: [i32; 3]) -> i32 {
    return values[0] + values[1] + values[2];
}

fn main() -> i32 {
    let matrix: [[i32; 2]; 2] = [[1, 2], [20, 20]];
    return matrix[1][0] + sum([10, 10, 11]);
}
)");

    require(!compilation.has_errors(), "Array syntax must parse.");
    const Program& program = *compilation.program;
    require(program.functions[0].parameters[0].type.kind ==
                saofara::types::TypeKind::Array,
            "Array parameter type expected.");
    require(program.functions[0].parameters[0].type.array_length == 3,
            "Array parameter length mismatch.");
    require(program.functions[0].parameters[0].type.elements[0].kind ==
                saofara::types::TypeKind::I32,
            "Array element type mismatch.");

    const auto& returned =
        std::get<ReturnStmt>(statement(program, 0, 0).node);
    require(std::holds_alternative<BinaryExpr>(returned.value->node),
            "Array indexing must compose with binary operators.");

    const auto& declaration = std::get<LetStmt>(statement(program, 1, 0).node);
    require(declaration.type.kind == saofara::types::TypeKind::Array,
            "Local array type expected.");
    require(declaration.type.array_length == 2,
            "Local array length mismatch.");
    require(declaration.type.elements[0].kind ==
                saofara::types::TypeKind::Array,
            "Nested array element type expected.");

    const auto* literal =
        std::get_if<ArrayLiteralExpr>(&declaration.initializer->node);
    require(literal != nullptr, "Array literal expected.");
    require(literal->elements.size() == 2, "Array literal arity mismatch.");
    require(std::holds_alternative<ArrayLiteralExpr>(
                literal->elements[0]->node),
            "Nested array literal expected.");
}

void test_struct_syntax() {
    auto compilation = test_support::compile_source(R"(
struct Point {
    x: i32,
    y: i32,
}

struct Segment {
    start: Point,
    end: Point,
    width: i32,
}

fn origin() -> Point {
    return Point { x: 0, y: 0 };
}

fn main() -> i32 {
    let segment: Segment = Segment {
        end: Point { x: 20, y: 20 },
        start: origin(),
        width: 2,
    };
    return segment.start.y + segment.end.x;
}
)");

    require(!compilation.has_errors(), "Struct syntax must parse.");
    const Program& program = *compilation.program;
    require(program.structs.size() == 2, "Two struct declarations expected.");
    require(program.structs[0].name == "Point", "First struct name mismatch.");
    require(program.structs[0].fields.size() == 2,
            "Point must declare two fields.");
    require(program.structs[0].fields[0].name == "x",
            "First Point field name mismatch.");
    require(program.structs[0].fields[0].type.kind ==
                saofara::types::TypeKind::I32,
            "First Point field type mismatch.");
    require(program.structs[1].fields[0].type.kind ==
                saofara::types::TypeKind::Struct,
            "Nested struct field type expected.");
    require(program.structs[1].fields[0].type.struct_name == "Point",
            "Nested struct field type name mismatch.");
    require(program.functions[0].return_type.kind ==
                saofara::types::TypeKind::Struct,
            "Struct return type expected.");
    require(program.functions[0].return_type.struct_name == "Point",
            "Struct return type name mismatch.");

    const auto& declaration = std::get<LetStmt>(statement(program, 1, 0).node);
    require(declaration.type.kind == saofara::types::TypeKind::Struct,
            "Local struct type expected.");
    require(declaration.type.field_names.size() == 3,
            "Local struct type must expose field names.");
    const auto* literal =
        std::get_if<StructLiteralExpr>(&declaration.initializer->node);
    require(literal != nullptr, "Struct literal expected.");
    require(literal->name == "Segment", "Struct literal name mismatch.");
    require(literal->fields.size() == 3, "Struct literal arity mismatch.");
    require(literal->fields[0].name == "end",
            "Struct literal must preserve source field order.");

    const auto& returned =
        std::get<ReturnStmt>(statement(program, 1, 1).node);
    const auto* root = std::get_if<BinaryExpr>(&returned.value->node);
    require(root != nullptr, "Field accesses must compose with '+'.");
    const auto* access = std::get_if<FieldAccessExpr>(&root->left->node);
    require(access != nullptr, "Field access expected.");
    require(access->field == "y", "Outer field name mismatch.");
    const auto* inner = std::get_if<FieldAccessExpr>(&access->base->node);
    require(inner != nullptr, "Nested field access expected.");
    require(inner->field == "start", "Inner field name mismatch.");
}

void test_struct_syntax_errors() {
    for (const char* source : {
        "struct Empty {} fn main() { return; }",
        "struct Point { x i32 } fn main() { return; }",
        "struct Point { x: } fn main() { return; }",
        "struct Point { x: i32, x: i32 } fn main() { return; }",
        "struct Point { x: i32 } fn main() { "
        "let point: Point = Point { x: 1 y: 2 }; return; }",
        "struct Point { x: i32 } fn main() { "
        "let point: Point = Point { x: 1, }; return point.; }",
    }) {
        auto compilation = test_support::compile_source(source);
        require(compilation.has_errors(), "Malformed struct syntax must fail.");
    }
}

void test_enum_syntax() {
    auto compilation = test_support::compile_source(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn make(radius: i32) -> Shape {
    let circle: Shape = Shape::Circle(radius);
    let empty: Shape = Shape::Empty;
    return circle;
}

fn main() -> i32 {
    let shape: Shape = Shape::Rect(3, 4);
    return 0;
}
)");

    require(!compilation.has_errors(), "Enum syntax must parse.");
    const Program& program = *compilation.program;
    require(program.enums.size() == 1, "One enum declaration expected.");
    require(program.enums[0].name == "Shape", "Enum name mismatch.");
    require(program.enums[0].variants.size() == 3,
            "Shape must declare three variants.");
    require(program.enums[0].variants[0].name == "Circle",
            "First variant name mismatch.");
    require(program.enums[0].variants[0].payload_types.size() == 1,
            "Circle must declare one payload type.");
    require(program.enums[0].variants[0].payload_types[0].kind ==
                saofara::types::TypeKind::I32,
            "Circle payload type mismatch.");
    require(program.enums[0].variants[1].payload_types.size() == 2,
            "Rect must declare two payload types.");
    require(program.enums[0].variants[2].payload_types.empty(),
            "Empty must declare no payload types.");

    require(program.functions[0].return_type.kind ==
                saofara::types::TypeKind::Enum,
            "Enum return type expected.");
    require(program.functions[0].return_type.enum_name == "Shape",
            "Enum return type name mismatch.");

    const auto& declaration =
        std::get<LetStmt>(statement(program, 0, 0).node);
    require(declaration.type.kind == saofara::types::TypeKind::Enum,
            "Local enum type expected.");
    require(declaration.type.enum_name == "Shape",
            "Local enum type name mismatch.");
    const auto* construction =
        std::get_if<EnumVariantExpr>(&declaration.initializer->node);
    require(construction != nullptr, "Enum variant construction expected.");
    require(construction->enum_name == "Shape",
            "Enum variant construction enum name mismatch.");
    require(construction->variant == "Circle",
            "Enum variant construction variant mismatch.");
    require(construction->arguments.size() == 1,
            "Enum variant construction arity mismatch.");

    const auto& empty_declaration =
        std::get<LetStmt>(statement(program, 0, 1).node);
    const auto* empty_construction =
        std::get_if<EnumVariantExpr>(&empty_declaration.initializer->node);
    require(empty_construction != nullptr,
            "Zero-payload enum variant construction expected.");
    require(empty_construction->variant == "Empty",
            "Zero-payload enum variant name mismatch.");
    require(empty_construction->arguments.empty(),
            "Zero-payload enum variant must take no arguments.");
}

void test_enum_syntax_errors() {
    for (const char* source : {
        "enum Empty {} fn main() { return; }",
        "enum Shape { Circle(i32 } fn main() { return; }",
        "enum Shape { Circle(i32) Rect } fn main() { return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::; return; }",
        "enum Shape { Circle } fn main() { "
        "let s: Shape = Shape::Circle(1,); return; }",
    }) {
        auto compilation = test_support::compile_source(source);
        require(compilation.has_errors(), "Malformed enum syntax must fail.");
    }
}

void test_match_syntax() {
    auto compilation = test_support::compile_source(R"(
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

fn fallback(shape: Shape) -> i32 {
    return match shape {
        Shape::Circle(r) => r,
        other => 0,
    };
}

fn wildcard(shape: Shape) -> i32 {
    return match shape {
        _ => 1,
    };
}
)");

    require(!compilation.has_errors(), "Match syntax must parse.");
    const Program& program = *compilation.program;
    require(program.functions.size() == 3, "Three functions expected.");

    const auto& area_return =
        std::get<ReturnStmt>(statement(program, 0, 0).node);
    const auto* match_expression =
        std::get_if<MatchExpr>(&area_return.value->node);
    require(match_expression != nullptr, "Match expression expected.");
    require(match_expression->scrutinee != nullptr,
            "Match expression must carry a scrutinee.");
    require(
        std::holds_alternative<IdentifierExpr>(
            match_expression->scrutinee->node),
        "Match scrutinee must be an identifier."
    );
    require(match_expression->arms.size() == 3, "Three match arms expected.");

    const auto* circle = match_expression->arms[0].pattern.get();
    require(circle != nullptr, "First arm must carry a pattern.");
    require(circle->kind == Pattern::Kind::Variant,
            "First arm must be a variant pattern.");
    require(circle->name == "Shape" && circle->variant == "Circle",
            "First arm variant mismatch.");
    require(circle->subpatterns.size() == 1,
            "First arm must bind one payload.");
    require(circle->subpatterns[0]->kind == Pattern::Kind::Binding,
            "First arm payload must be a binding pattern.");
    require(circle->subpatterns[0]->name == "r",
            "First arm binding name mismatch.");
    require(match_expression->arms[0].body != nullptr,
            "First arm must carry a body expression.");

    const auto* rect = match_expression->arms[1].pattern.get();
    require(rect != nullptr && rect->variant == "Rect",
            "Second arm variant mismatch.");
    require(rect->subpatterns.size() == 2,
            "Second arm must bind two payloads.");
    require(rect->subpatterns[0]->name == "w" &&
                rect->subpatterns[1]->name == "h",
            "Second arm binding names mismatch.");

    const auto* empty = match_expression->arms[2].pattern.get();
    require(empty != nullptr && empty->kind == Pattern::Kind::Variant,
            "Third arm must be a variant pattern.");
    require(empty->variant == "Empty" && empty->subpatterns.empty(),
            "Third arm must be a zero-payload variant pattern.");

    const auto& fallback_return =
        std::get<ReturnStmt>(statement(program, 1, 0).node);
    const auto* fallback_match =
        std::get_if<MatchExpr>(&fallback_return.value->node);
    require(fallback_match != nullptr, "Fallback match expression expected.");
    const auto* binding = fallback_match->arms[1].pattern.get();
    require(binding != nullptr && binding->kind == Pattern::Kind::Binding,
            "Catch-all arm must be a binding pattern.");
    require(binding->name == "other", "Catch-all binding name mismatch.");

    const auto& wildcard_return =
        std::get<ReturnStmt>(statement(program, 2, 0).node);
    const auto* wildcard_match =
        std::get_if<MatchExpr>(&wildcard_return.value->node);
    require(wildcard_match != nullptr, "Wildcard match expression expected.");
    const auto* wildcard = wildcard_match->arms[0].pattern.get();
    require(wildcard != nullptr && wildcard->kind == Pattern::Kind::Wildcard,
            "Wildcard arm must be a wildcard pattern.");
    require(wildcard->subpatterns.empty(),
            "Wildcard arm must not bind payloads.");
}

void test_match_syntax_errors() {
    for (const char* source : {
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match s { }; return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match s { Shape::Circle v }; return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match s { Shape::Circle => 1; return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match { Shape::Circle => 1 }; return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match s { Shape:: => 1 }; return; }",
        "enum Shape { Circle(i32) } fn main() { let s: Shape = Shape::Circle(1); "
        "let v: i32 = match s { Shape::Circle(r,) => r }; return; }",
        "enum Shape { Circle } fn main() { let s: Shape = Shape::Circle; "
        "let v: i32 = match s { _::Circle => 1 }; return; }",
    }) {
        auto compilation = test_support::compile_source(source);
        require(compilation.has_errors(), "Malformed match syntax must fail.");
    }
}

void test_array_syntax_errors() {
    for (const char* source : {
        "fn main() { let values: [i32; 0] = []; return; }",
        "fn main() { let values: [i32] = [1]; return; }",
        "fn main() { let values: [i32; 2] = []; return; }",
        "fn main() { let values: [i32; 2] = [1,]; return; }",
        "fn main() -> i32 { let values: [i32; 2] = [1, 2]; "
        "return values[0; }",
    }) {
        auto compilation = test_support::compile_source(source);
        require(compilation.has_errors(), "Malformed array syntax must fail.");
    }
}

void test_tuple_syntax_errors() {
    for (const char* source : {
        "fn main() { let pair: (i32, i32) = (); return; }",
        "fn main() { let pair: (i32,) = (1,); return; }",
        "fn main() -> i32 { return (1, 2).; }",
        "fn main() -> i32 { return (1, 2).x; }",
    }) {
        auto compilation = test_support::compile_source(source);
        require(compilation.has_errors(), "Malformed tuple syntax must fail.");
    }
}

void test_syntax_error_diagnostics() {
    const std::vector<std::pair<std::string, std::string_view>> cases = {
        {"fn main() { let x: i32 = 1 }", "SAO-PARSE-001"},
        {"let x: [i32;] = 1;", "SAO-PARSE-004"},
        {"fn main() { return 1 + ; }", "SAO-PARSE-005"},
        {"if true { }", "SAO-PARSE-003"},
        {"fn main() { return (1; }", "SAO-PARSE-001"},
        {"fn main() -> { return; }", "SAO-PARSE-004"},
        {"fn main() { while true { return; }", "SAO-PARSE-001"},
    };

    for (const auto& [source, code] : cases) {
        auto compilation = test_support::compile_source(source);

        require(!compilation.program.has_value(),
                "Invalid syntax must not produce an AST.");
        require(compilation.has_code(code),
                "Missing parser diagnostic " + std::string(code));
    }
}

void test_parser_recovers_across_top_level_declarations() {
    const std::string source = R"(
fn broken_expression() -> i32 {
    return 1 + ;

fn broken_signature( {
}

fn main() -> i32 {
    return 0;
}
)";
    auto compilation = test_support::compile_source(
        source,
        "parser-recovery.sao"
    );

    require(
        !compilation.program.has_value(),
        "A source file with syntax errors must not produce a usable AST."
    );
    require(
        compilation.diagnostics.size() >= 2,
        "Parser recovery must report more than the first syntax error."
    );
    require(
        compilation.has_code("SAO-PARSE-005") &&
            compilation.has_code("SAO-PARSE-001"),
        "Parser recovery must retain diagnostics from separate declarations."
    );
}

void test_hostile_nesting_limits() {
    saofara::support::ResourceLimits limits;
    limits.max_parse_depth = 64;

    const std::string deep_expression =
        "fn main() -> i32 { return " +
        std::string(256, '(') + "1" + std::string(256, ')') + "; }";
    auto expression_compilation = test_support::compile_source(
        deep_expression,
        "deep-expression.sao",
        limits
    );

    require(
        !expression_compilation.program.has_value() &&
            expression_compilation.has_code("SAO-PARSE-006"),
        "Deep expressions must be rejected with SAO-PARSE-006."
    );

    std::string nested_type = "i32";

    for (int index = 0; index < 128; ++index) {
        nested_type = "[" + nested_type + "; 1]";
    }

    auto type_compilation = test_support::compile_source(
        "fn main() { let value: " + nested_type +
            " = 1; return; }",
        "deep-type.sao",
        limits
    );

    require(
        !type_compilation.program.has_value() &&
            type_compilation.has_code("SAO-PARSE-006"),
        "Deep composite types must be rejected with SAO-PARSE-006."
    );
}

void test_default_nesting_limit_prevents_stack_overflow() {
    const std::string deep_expression =
        "fn main() -> i32 { return " +
        std::string(600, '(') + "1" + std::string(600, ')') + "; }";

    auto compilation = test_support::compile_source(
        deep_expression,
        "default-deep-expression.sao"
    );

    require(
        !compilation.program.has_value() &&
            compilation.has_code("SAO-PARSE-006"),
        "The default nesting limit must reject hostile nesting safely."
    );
}

void test_ast_node_limit() {
    saofara::support::ResourceLimits limits;
    limits.max_ast_nodes = 4;

    auto compilation = test_support::compile_source(
        "fn main() -> i32 { let value: i32 = 1 + 2; return value; }",
        "node-limit.sao",
        limits
    );

    require(
        !compilation.program.has_value() &&
            compilation.has_code("SAO-PARSE-007"),
        "AST node limit must produce SAO-PARSE-007."
    );
}

void test_semantic_depth_limit() {
    saofara::support::ResourceLimits limits;
    limits.max_parse_depth = 256;
    limits.max_semantic_depth = 8;

    std::string expression = "1";

    for (int index = 0; index < 32; ++index) {
        expression = "1 + (" + expression + ")";
    }

    auto compilation = test_support::compile_source(
        "fn main() -> i32 { return " + expression + "; }",
        "semantic-depth.sao",
        limits
    );

    require(
        compilation.has_code("SAO-SEM-004"),
        "Semantic depth limit must produce SAO-SEM-004."
    );
}

} // namespace

void test_postfix_numeric_cast_syntax() {
    const std::string source = R"(
fn main() -> i32 {
    let value: i64 = (1 + 2) as i64;
    let narrowed: i32 = value as i32;
    return narrowed;
}
)";
    saofara::lexer::Lexer lexer(source, "cast.sao");
    auto tokens = lexer.tokenize();
    require(lexer.diagnostics().empty(), "Cast source must lex without errors.");
    saofara::parser::Parser parser(std::move(tokens), "cast.sao");
    auto parsed = parser.parse();
    require(parsed.has_value(), "Postfix cast syntax must parse.");
    require(parser.diagnostics().empty(), "Cast syntax must not emit parser diagnostics.");

    const Program& program = *parsed;
    const auto& first = std::get<LetStmt>(statement(program, 0, 0).node);
    const auto* cast = std::get_if<CastExpr>(&first.initializer->node);
    require(cast != nullptr, "Cast expression node expected.");
    require(cast->target_type.kind == saofara::types::TypeKind::I64,
            "Cast target type must be retained in the AST.");
    require(cast->operand != nullptr, "Cast operand must be retained.");
    require(std::holds_alternative<BinaryExpr>(cast->operand->node),
            "Parenthesized arithmetic expression must be the cast operand.");

    const auto& second = std::get<LetStmt>(statement(program, 0, 1).node);
    const auto* chained = std::get_if<CastExpr>(&second.initializer->node);
    require(chained != nullptr, "Second cast expression expected.");
    require(chained->target_type.kind == saofara::types::TypeKind::I32,
            "Chained cast target type mismatch.");
}

int main() {
    test_empty_program();
    test_postfix_numeric_cast_syntax();
    test_function_signature();
    test_generic_function_signature_syntax();
    test_globals_and_calls();
    test_expression_precedence();
    test_control_flow_ast();
    test_else_if_syntax();
    test_tuple_syntax();
    test_tuple_syntax_errors();
    test_array_syntax();
    test_struct_syntax();
    test_enum_syntax();
    test_array_syntax_errors();
    test_struct_syntax_errors();
    test_enum_syntax_errors();
    test_match_syntax();
    test_match_syntax_errors();
    test_syntax_error_diagnostics();
    test_parser_recovers_across_top_level_declarations();
    test_hostile_nesting_limits();
    test_default_nesting_limit_prevents_stack_overflow();
    test_ast_node_limit();
    test_semantic_depth_limit();

    std::cout << "[PASS] parser tests\n";
    return EXIT_SUCCESS;
}
