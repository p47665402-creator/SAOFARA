SAOFARA

Official Language Grammar

Version: 0.1.1
Status: Functional-language extension contract (implementation may lag)
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the initial syntax of the SAOFARA programming language.

It establishes the grammatical rules that the lexer and parser must recognize.

This grammar describes the initial language core. Advanced features will be introduced through future specification versions.

2. Lexical Rules

2.1 Identifiers

Identifiers must:

- Begin with a letter or underscore.
- Contain letters, digits or underscores.
- Be case-sensitive.
- Not use reserved keywords.

Examples:

name
user_id
calculate_total
_private

2.2 Comments

Single-line comments begin with "//".

// This is a comment

2.3 Reserved Keywords

Initial reserved keywords:

fn
let
mut
struct
enum
if
else
while
for
match
return
true
false
move
requires
ensures

`result` is a contextual name, not a reserved keyword. It is bound by the
semantic analyzer inside a postcondition and may be used as an ordinary
identifier elsewhere.

2.4 Primitive Types

Initial primitive types:

bool
i8
i16
i32
i64
u8
u16
u32
u64
f32
f64
str
&str
&mut str

Tuple types group two or more element types between parentheses:

(i32, i32)
((i32, i32), i32)

Tuple elements must be copyable non-reference primitive values. Version 0.1.0
rejects `str`, `&str` and `&mut str` elements until nested borrow tracking is
specified. Tuple variables are local values, parameters and return values; they
are not supported at global scope.

Fixed-size array types use "[T; N]" with a positive decimal length:

[i32; 4]
[[i32; 2]; 2]

Array elements must be copyable non-reference primitive values or nested
aggregates. Array variables are local values, parameters and return values; they
are not supported at global scope. Element assignment is not implemented yet.

Struct declarations introduce nominal aggregate types with at least one named
field:

struct Point { x: i32, y: i32 }

Struct literals initialize every field exactly once and field access uses dot
notation:

let point: Point = Point { y: 22, x: 20 };
let x: i32 = point.x;

Struct fields must be copyable non-reference values or nested aggregates.
Struct recursion and struct globals are not supported. The specified extension
allows direct assignment to a field of a mutable local struct (implementation pending): `let mut point: Point = Point { x: 1, y: 2 }; point.x = 3;`.
Only one direct named field selector is assignable; nested field paths,
globals and element assignment remain unsupported.

Enum declarations introduce nominal algebraic types with at least one variant.
Each variant carries zero or more payload types:

enum Shape { Circle(i32), Rect(i32, i32), Empty }

Variant values are constructed with the qualified form "Enum::Variant". The
parenthesized argument list is required only for variants with payload types;
it may also be written empty for zero-payload variants:

let circle: Shape = Shape::Circle(3);
let empty: Shape = Shape::Empty;
let unit: Shape = Shape::Empty();

Variant payload types must be copyable non-reference values or nested
aggregates, enums included. Enum recursion, enum globals and enum payloads that
are references are not supported in version 0.1.0.

Enum values are inspected with a match expression:

let area: i32 = match shape {
    Shape::Circle(r) => r,
    Shape::Rect(w, h) => w + h,
    Shape::Empty => 0,
};

A match expression names one scrutinee, which must have an enum type, and lists
one or more arms separated by commas. Each arm is a pattern followed by "=>" and
a result expression. Patterns are:

- a variant pattern `Enum::Variant`, optionally carrying one pattern per payload
  in parentheses, such as `Shape::Rect(w, h)`;
- a binding pattern, which is a bare identifier such as `other` that matches any
  value and binds it under that name for the arm body;
- the wildcard pattern `_`, which matches any value and binds nothing.

Variant patterns name the enum explicitly; unqualified variant names are not
patterns. A trailing comma is allowed after the last arm. The arms must cover
every variant of the matched enum, either directly or with a binding or wildcard
arm, and an arm that can never be selected is rejected. Pattern matching is
implemented through semantic analysis, reference-interpreter execution,
recursive SAO-IR lowering and the LLVM native backend. Payload extraction is
guarded by variant-tag checks; nested patterns refine payloads recursively.

`&str` is an immutable string reference and `&mut str` is an exclusive mutable
string reference. References are accepted as parameter types, local binding
types or expression types. References cannot be used as global types or return
types in version 0.1.0.

3. Program Structure

A SAOFARA program consists of declarations and function definitions.

Example:

fn main() -> i32 {
    return 0;
}

4. Variables

Immutable variables use "let".

let age: i32 = 20;

Mutable variables use "let mut".

let mut counter: i32 = 0;

Local variable declarations may include an explicit type annotation or infer the type from the initializer:

let count = 20;
let mut total: i64 = count;

An omitted local annotation is inferred from the initializer after expression
checking. Numeric literals without an expected type use the existing defaults
("i32" for integers and "f64" for floating-point literals). Global declarations
and function parameters still require explicit types.

5. Functions

Functions are declared using "fn".

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

The language specification reserves three compiler-prelude built-in calls
(they are identifiers, not reserved keywords; implementation is pending): `print(value: &str) -> unit`,
`println(value: &str) -> unit`, and `print_i32(value: i32) -> unit`.
They write to stdout; string arguments are borrowed and never consumed.
Their failure behavior and exact byte semantics are defined in
`IO_SPECIFICATION.md`.

Functions without a return value may omit the return type.

fn greet() {
    return;
}

6. Conditions

SAOFARA uses "if" and "else". An `else if` chain is permitted and is
semantically equivalent to a nested `if` in the preceding `else` block.

if age >= 18 {
    return true;
} else {
    return false;
}

Conditions must evaluate to "bool".

7. Loops

The grammar specifies `while` and a C-style `for` loop; implementation status is tracked separately. The `for` initializer
may declare a mutable local, the condition may be omitted (then it is always true),
and the update may be omitted. The initializer binding is scoped to the loop.
`break` and `continue` are not part of this extension.

let mut count: i32 = 0;

while count < 10 {
    count = count + 1;
}

8. Expressions and Operators

Arithmetic

+
-
*
/
%

Comparison

==
!=
<
>
<=
>=

Logical

&&
||
!
&

Assignment

=

Ownership transfer

move

Operator precedence, from highest to lowest:

1. Function calls, match expressions, field/index access, postfix `as` conversions and parentheses.
2. Unary operators, string borrows and ownership transfer.
3. Multiplication, division and remainder.
4. Addition and subtraction.
5. Comparisons.
6. Equality.
7. Logical AND.
8. Logical OR.
9. Assignment.

9. Formal Grammar (EBNF)

program        = { declaration } ;

declaration    = struct_decl
               | enum_decl
               | function_decl
               | variable_decl ;

struct_decl    = "struct", identifier, "{",
                 struct_field, { ",", struct_field },
                 [ "," ], "}" ;

struct_field   = identifier, ":", type ;

enum_decl      = "enum", identifier, "{",
                 enum_variant, { ",", enum_variant },
                 [ "," ], "}" ;

enum_variant   = identifier, [ "(", [ payload_types ], ")" ] ;

payload_types  = type, { ",", type } ;

function_decl  = "fn", identifier, "(",
                 [ parameters ], ")",
                 [ "->", type ], { contract_clause }, block ;

contract_clause = ("requires" | "ensures"), expression, ";" ;

parameters     = parameter, { ",", parameter } ;

parameter      = identifier, ":", type ;

variable_decl  = "let", [ "mut" ],
                 identifier, ":", type,
                 "=", expression, ";" ;

type           = primitive_type
               | named_type
               | reference_type
               | tuple_type
               | array_type ;

primitive_type = "bool"
               | "i8" | "i16" | "i32" | "i64"
               | "u8" | "u16" | "u32" | "u64"
               | "f32" | "f64"
               | "str" ;

named_type     = identifier ;

reference_type = "&", [ "mut" ], "str" ;

tuple_type     = "(", type, ",", type, { ",", type }, ")" ;

array_type     = "[", type, ";", integer, "]" ;

block          = "{", { statement }, "}" ;

statement      = variable_decl
               | assignment
               | return_stmt
               | if_stmt
               | while_stmt
               | for_stmt
               | expression_stmt
               | block ;

assignment     = assignment_place, "=", expression, ";" ;

assignment_place = identifier, [ ".", identifier ] ;

for_assignment = assignment_place, "=", expression ;

return_stmt    = "return", [ expression ], ";" ;

if_stmt        = "if", expression, block,
                 [ "else", ( block | if_stmt ) ] ;

while_stmt     = "while", expression, block ;

for_stmt       = "for", "(", [ for_initializer ], ";",
                 [ expression ], ";", [ for_update ], ")", block ;

for_initializer = variable_decl_no_semicolon ;

variable_decl_no_semicolon = "let", "mut", identifier, ":", type,
                              "=", expression ;

for_update     = for_assignment | expression ;

expression_stmt = expression, ";" ;

expression     = logical_or ;

logical_or     = logical_and,
                 { "||", logical_and } ;

logical_and    = equality,
                 { "&&", equality } ;

equality       = comparison,
                 { ("==" | "!="), comparison } ;

comparison     = additive,
                 { ("<" | ">" | "<=" | ">="), additive } ;

additive       = multiplicative,
                 { ("+" | "-"), multiplicative } ;

multiplicative = unary,
                 { ("*" | "/" | "%"), unary } ;

unary          = [ "!" | "-" ], cast_expression
               | "&", identifier
               | "move", identifier
               | cast_expression ;

cast_expression = primary, { "as", numeric_type } ;

numeric_type   = "i8" | "i16" | "i32" | "i64"
               | "u8" | "u16" | "u32" | "u64"
               | "f32" | "f64" ;

primary        = atom,
                 { ".", ( identifier | integer ) | "[", expression, "]" } ;

atom           = integer
               | float
               | string
               | boolean
               | identifier, [ call_suffix
                             | struct_literal
                             | enum_construction ]
               | "(", expression, ")"
               | tuple_literal
               | array_literal
               | match_expression ;

tuple_literal  = "(", expression, ",", expression,
                 { ",", expression }, ")" ;

array_literal  = "[", expression, { ",", expression }, "]" ;

struct_literal = identifier, "{", field_init,
                 { ",", field_init }, [ "," ], "}" ;

field_init     = identifier, ":", expression ;

call_suffix    = "(", [ arguments ], ")" ;

enum_construction = "::", identifier, [ call_suffix ] ;

match_expression = "match", expression, "{",
                   match_arm, { ",", match_arm }, [ "," ], "}" ;

match_arm      = pattern, "=>", expression ;

pattern        = "_"
               | identifier, "::", identifier,
                 [ "(", [ pattern, { ",", pattern } ], ")" ]
               | identifier ;

arguments      = expression, { ",", expression } ;

boolean        = "true" | "false" ;

identifier     = letter, { letter | digit | "_" } ;

integer        = digit, { digit } ;

float          = digit, { digit }, ".", digit, { digit } ;

string         = '"', { string_character }, '"' ;

letter         = "A"…"Z" | "a"…"z" | "_" ;

digit          = "0"…"9" ;

10. Syntax Restrictions

The initial language version requires:

- Explicit variable types.
- Semicolons after variable declarations and expression statements.
- Braces around function and control-flow blocks.
- Boolean conditions for "if", "while" and a non-omitted "for" condition.
- Explicit "return" statements where required.
- Mutable variables declared with "let mut".
- Explicit "move" for ownership transfer of non-copyable values.

Assignments to immutable variables must be rejected by semantic analysis.

10.1 Ownership Transfer

"str" is the first non-copyable type. A string variable can be transferred to
another owner with "move":

let first: str = "sao";
let second: str = move first;

After the transfer, "first" cannot be read or moved again. The compiler rejects
use-after-move.

A non-copyable value must also be moved when it is:

- used as a function argument;
- returned from a function;
- assigned to another variable.

String literals and function results are fresh values and do not require
"move". "move" is restricted to local variables. Global strings are read-only
shared values and cannot be moved. Contracts observe values without changing
ownership, so "move" is invalid inside "requires" and "ensures".

10.2 String Borrows

The `&` prefix creates an immutable string borrow and `&mut` creates an
exclusive mutable borrow:

let mut owner: str = "sao";
let view: &str = &owner;
let editor: &mut str = &mut owner;

A borrow bound by `let` is active until the end of its lexical scope; a
temporary borrow used as a call argument ends with the enclosing statement.
While an immutable borrow is active, the owner cannot be moved or assigned, but
other immutable borrows may coexist. A mutable borrow is exclusive: no other
immutable or mutable borrow may exist. The owner cannot be moved or assigned
while any borrow is active.

Only a mutable local string can be borrowed mutably. Writes through a mutable
reference use ordinary assignment to the reference binding:

fn replace(target: &mut str) -> i32 {
    target = "fara";
    return 0;
}

`&mut str` values are move-only. Immutable `&str` values are copyable. A `&str`
parameter accepts another `&str` value or a string literal; owned `str` values
must be borrowed explicitly with `&name`. A `&mut str` argument must be created
with `&mut name` or transferred with `move`.

References cannot be returned from functions, stored in global variables or
reassigned. Explicit lifetime annotations are not part of version 0.1.0;
lifetimes are inferred from lexical scopes and references are non-escaping.

11. Example Program

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() -> i32 {
    let mut result: i32 = add(10, 20);

    if result > 20 {
        result = result + 1;
    }

    return result;
}

12. Future Grammar Extensions

The following features are not part of the initial grammar:

- Enumerations and algebraic data types.
- Generics.
- Modules and imports.
- Explicit lifetime annotations.
- Error-handling expressions.
- Contract declarations.
- Effect declarations.
- Async programming.

These features require separate specifications before implementation.

13. Reference Implementation Notes

The 0.1.0 reference compiler implements the grammar above with these
non-normative choices:

- Top-level variable declarations are global variables. They are initialized in
  source order. A global initializer may only refer to globals declared before
  it; function bodies may refer to every global.
- Function declarations are hoisted, so a function may call a function declared
  later in the same module.
- The entry point is `fn main()` or `fn main() -> i32`. The `i32` result becomes
  the process exit status.
- String escape sequences recognized by the reference implementation are
  `\n`, `\r`, `\t`, `\0`, `\\` and `\"`. Unknown escapes keep the escaped
  character. A literal cannot span a line break.
- Integer literals are checked against their expected type. The literal `128`
  is rejected for `i8`, while `-128` is accepted because the unary minus is
  applied to the mathematical magnitude.
- Match expressions are parsed and type checked in version 0.1.1. The
  interpreter, SAO-IR lowering and native backend do not lower match expressions
  yet, so an executable program cannot contain one until the next milestone
  step.
- The reference runtime limits execution to 512 nested calls and 10,000,000
  steps. Integer overflow, underflow, division by zero and remainder by zero
  terminate execution with a runtime diagnostic.

These choices do not extend the syntax; they define deterministic behavior for
the reference implementation.

---

Project: SAOFARA
Document: Official Language Grammar
Version: 0.1.1
Status: Initial Draft