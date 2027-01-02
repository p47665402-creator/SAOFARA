SAOFARA

Official Type System Specification

Version: 0.1.1
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the static type system of the SAOFARA programming language.

Its purpose is to establish predictable, explicit and verifiable typing rules for both human developers and AI coding agents.

The type system must prevent invalid operations before code generation.

2. Design Principles

SAOFARA uses the following type system principles:

1. Static Typing: Types are checked at compile time.
2. Strong Typing: Incompatible types cannot be mixed implicitly.
3. Explicit Declarations: Function parameters and globals require explicit types; local bindings may use deterministic initializer-based inference.
4. Type Safety: Invalid operations must be rejected.
5. Predictable Semantics: Typing rules must be deterministic.
6. Agent Readability: Type information must be easy for AI agents to inspect.
7. Structured Diagnostics: Type errors must have stable identifiers.
8. No Silent Conversion: Implicit narrowing and incompatible conversions are forbidden.

3. Primitive Types

SAOFARA 0.1.0 defines the following primitive types.

3.1 Boolean

Type| Description
"bool"| Boolean value: "true" or "false"

3.2 Signed Integers

Type| Width
"i8"| 8 bits
"i16"| 16 bits
"i32"| 32 bits
"i64"| 64 bits

3.3 Unsigned Integers

Type| Width
"u8"| 8 bits
"u16"| 16 bits
"u32"| 32 bits
"u64"| 64 bits

3.4 Floating-Point Types

Type| Width
"f32"| 32 bits
"f64"| 64 bits

3.5 String

Type| Description
"str"| String value; move-only
"&str"| Immutable string reference; copyable
"&mut str"| Exclusive mutable string reference; move-only

3.6 Tuples

A tuple type is written as two or more comma-separated types between
parentheses, for example "(i32, i32)" or "((i32, i32), bool)". Tuple types
cannot be empty and must contain at least two elements.

Tuple literals use the same syntax: "(1, 2)" has type "(i32, i32)" when the
expected type is known. Fields are selected with a zero-based decimal index:

let pair: (i32, i32) = (20, 22);
let first: i32 = pair.0;

Version 0.1.0 restricts tuple elements to copyable non-reference primitive
types or nested structs, tuples and arrays. "str", "&str" and "&mut str"
elements are rejected until nested borrow tracking is specified. Tuples cannot
be declared at global scope, and field assignment is not implemented yet.

3.7 Fixed-size arrays

An array type is written "[T; N]", where "T" is the element type and "N" is a
positive decimal length. Arrays are fixed-size value types:

let values: [i32; 4] = [10, 11, 12, 9];
let matrix: [[i32; 2]; 2] = [[1, 2], [3, 4]];

Array literals use square brackets and must supply exactly one expression per
declared element. Indexing is zero-based and requires an integer index:

let first: i32 = values[0];

Constant indices outside "[0, N)" are rejected during type checking with
"SAO-TYPE-002". Non-constant indices are checked at runtime; an out-of-bounds
read traps with "SAO-RUN-006".

Version 0.1.0 restricts array elements to copyable non-reference primitive
types or nested structs, tuples and arrays. "str", "&str" and "&mut str"
elements are rejected. Arrays cannot be declared at global scope, and element
assignment is not implemented yet; a whole local array may be reassigned. Array
types may appear inside tuples, structs and other arrays.

3.8 Structures

A struct declaration names a nominal aggregate type and its fields:

struct Point {
    x: i32,
    y: i32,
}

struct Segment {
    start: Point,
    end: Point,
    weights: [i32; 2],
}

Struct types are nominal: two structs with identical field types are still
different types. A struct must declare at least one field, field names must be
unique, and recursion through a struct is rejected because structs are value
types in version 0.1.0. Declarations may appear in any order; named types are
resolved before function bodies are checked.

Struct values are built with a struct literal. Every field must be initialized
exactly once; source order is irrelevant:

let point: Point = Point { y: 22, x: 20 };
let segment: Segment = Segment {
    start: point,
    end: Point { x: 21, y: 22 },
    weights: [1, 2],
};

Fields are read with dot notation and can be nested:

let x: i32 = segment.start.x;
let weight: i32 = segment.weights[1];

A direct field assignment is permitted only when the base is a mutable local
struct binding:

```sao
let mut point: Point = Point { x: 1, y: 2 };
point.x = 7;
```

The selected field must exist and the assigned expression must have exactly
the declared field type. No implicit numeric conversion is performed. The
base place and right-hand expression are evaluated exactly once. Only one
direct named field selector is assignable in this extension; nested paths
such as `segment.start.x = 7`, global structs, tuple/array elements and
writes through references are rejected. A field cannot be written while the
struct is immutably borrowed; exclusive access must be established by the
existing borrow checker.

Unknown field names, missing initializers, duplicate initializers and field
value type mismatches are rejected during type checking. Constant out-of-bounds
array indices inside fields use the normal array rules.

Struct fields must be copyable non-reference primitive values or nested
structs, tuples and arrays. "str", "&str" and "&mut str" fields are rejected
until aggregate ownership is specified. Struct values cannot be declared at
global scope. Direct assignment to one field of a mutable local struct is
specified above; implementation remains pending. A whole local struct may
also be reassigned. Structs can be parameters, return values and elements of
tuples and arrays.

3.9 Enumerations

An enum declaration names a nominal algebraic type and its variants:

enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

Each variant carries zero or more payload types. Enum types are nominal: two
enums with identical variant lists are still different types, and an enum name
must be unique within a module and cannot reuse a struct name. An enum must
declare at least one variant, variant names must be unique, and recursion
through an enum payload is rejected because enums are value types in version
0.1.0. Declarations may appear in any order; named types are resolved before
function bodies are checked.

Variant values are constructed with the qualified form "Enum::Variant":

let circle: Shape = Shape::Circle(3);
let rect: Shape = Shape::Rect(3, 4);
let empty: Shape = Shape::Empty;

The construction has the enum type. Every payload type must be supplied
exactly once, in declaration order, and the argument types must match the
payload types. The empty argument list may be written explicitly for
zero-payload variants, as in `Shape::Empty()`.

Type checking rejects, with the usual identifiers:

- an unknown enum type in a type annotation or construction ("SAO-TYPE-002");
- an unknown variant name ("SAO-TYPE-002");
- a construction whose argument count differs from the payload count
  ("SAO-TYPE-009");
- a payload argument whose type does not match ("SAO-TYPE-004");
- an enum value used where another type is expected ("SAO-TYPE-001");
- duplicate enum names or duplicate variant names ("SAO-SEM-002").

Variant payloads must be copyable non-reference primitive values or nested
structs, tuples, arrays and enums. "str", "&str" and "&mut str" payloads are
rejected until aggregate ownership is specified. Enum values cannot be declared
at global scope; they can be function parameters, return values, local
variables and elements of tuples, arrays and structs. Enum values are inspected
with match expressions, specified in section 3.10.

3.10 Pattern Matching

A match expression inspects one scrutinee value, which must have an enum type,
and selects the first arm whose pattern matches:

let area: i32 = match shape {
    Shape::Circle(r) => r,
    Shape::Rect(w, h) => w + h,
    Shape::Empty => 0,
};

Patterns are:

- a wildcard `_`, which matches every value and binds nothing;
- a binding pattern, a bare identifier such as `other`, which matches every
  value and binds it under that name;
- a variant pattern `Enum::Variant` with one sub-pattern per payload, such as
  `Shape::Rect(w, h)`. The sub-patterns are themselves patterns, so nested
  enums can be refined, as in `Inner::Wrap(Shape::Circle(r))`.

Typing rules:

- The scrutinee must have an enum type ("SAO-TYPE-014" otherwise).
- A variant pattern must name the enum of the scrutinee ("SAO-TYPE-014" for a
  different enum or an unknown variant) and must supply exactly one
  sub-pattern per payload type ("SAO-TYPE-009" otherwise).
- A sub-pattern is typed against the payload type at the same position, so a
  binding inside a variant pattern receives that payload's type.
- Bindings are immutable and visible only in their own arm body; a duplicate
  binding name in one arm is rejected ("SAO-SEM-002") and a binding is not
  visible in another arm ("SAO-SEM-001").
- Every arm body must have the same type. The first arm fixes the arm type,
  which is also the type of the match expression ("SAO-TYPE-001" when a later
  arm differs). When the context supplies an expected type, the first arm is
  checked against it.
- The match must be exhaustive: every variant of the matched enum must be
  covered by a variant pattern, a binding or a wildcard, or by a set of
  variant patterns whose sub-patterns cover the payload exhaustively
  ("SAO-TYPE-012" otherwise). The diagnostic lists the missing variants.
- An arm that can never be selected is rejected ("SAO-TYPE-013"): an arm after
  a catch-all binding or wildcard arm, and a variant arm whose variant is
  already fully covered by earlier arms.

Match expressions are lowered recursively to SAO-IR and LLVM and execute in
both the reference interpreter and native backend. Enum payloads and accepted
aggregate components are restricted to copyable values in the current language
subset; move-only payloads and owning recursive enum layouts are deferred to
the allocation/drop work in M10.

4. Copyability

"str" and `&mut str` are move-only. All other primitive types, including `&str`,
are copyable. A struct, enum, tuple or array is copyable when every component
is copyable; under the 0.1.0 component restriction, all accepted structs, enums,
tuples and arrays are copyable. Assigning, passing or returning an aggregate
copies its value.

A copyable value may be read and assigned without transferring ownership.
A move-only value has exactly one owner. Transferring a move-only value requires
the explicit "move" operator:

let first: str = "sao";
let second: str = move first;

After the transfer, "first" is no longer available.

The compiler rejects:

- reading a value after it has been moved;
- passing, returning or assigning a move-only value without "move";
- moving a copyable value;
- moving a global variable;
- moving a value inside a contract expression.

String literals and function results are fresh values. They can initialize an
owned variable without "move".

4.1 Type of Move Expressions

A "move" expression has the same type as its operand. The ownership analysis
marks the operand's local binding as moved. The move has no runtime
representation: the reference interpreter, SAO-IR and native backend observe
the value as a normal read.

4.2 Reference Types and Borrowing

`&str` is an immutable reference to a string. The expression `&name` has type
`&str` and borrows the local or immutable global `name`. A borrow remains active
until the end of its lexical scope. During that period, the owner cannot be
moved or assigned. Multiple immutable borrows may coexist.

`&mut str` is an exclusive mutable reference. The expression `&mut name`
requires a mutable local string. While it is active, no other mutable or
immutable borrow may exist and the owner cannot be moved or assigned. Assignment
to a `&mut str` binding writes through the reference to the owner.

Rules enforced by the semantic analyzer:

- only `str` values can be borrowed;
- mutable borrows require a mutable local owner and cannot target globals;
- owned `str` values require an explicit `&` when passed to a `&str` parameter;
- a string literal may initialize a `&str` value or argument because its storage
  has static lifetime;
- `&str` values are copyable and can be passed or compared without `move`;
- `&mut str` values are move-only and require `move` for transfer;
- references cannot be returned, stored in globals or rebound;
- mutable globals cannot be borrowed;
- `str`, `&str` and `&mut str` values may be compared with `==` and `!=`.

Lifetimes are inferred from lexical scopes. References are non-escaping and
there are no explicit lifetime annotations in version 0.1.0.

Immutable borrows have no runtime representation beyond a pointer. Mutable
borrows are represented by an addressable local slot: the interpreter stores a
reference cell, SAO-IR emits `alloca.str`, `load.local`, `store.local` and
`store.indirect`, and the native backend passes and dereferences pointers.

5. Variable Typing

Global variables and function parameters require explicit type annotations. Local variables may either declare a type or infer it from their initializer.

Examples:

let age: i32 = 20;
let inferred_age = 20;
let name = "SAOFARA";
let active = true;

For an annotated local, the initializer is checked against the declared type. For an unannotated local, the initializer is checked without an expected type and its resolved type becomes the binding type. Existing literal defaults apply when no expected type exists: integer literals default to "i32" and floating-point literals to "f64". Composite expressions retain their resolved tuple, array, struct or enum type. If the initializer has no valid inferable type, compilation fails. Inference never inserts an implicit conversion.

6. Mutability

SAOFARA distinguishes immutable and mutable variables.

6.1 Immutable Variables

Variables declared with "let" cannot be reassigned.

let age: i32 = 20;

The following operation must be rejected:

age = 21;

6.2 Mutable Variables

Variables declared with "let mut" may be reassigned.

let mut counter: i32 = 0;

counter = counter + 1;

An assignment must preserve the original variable type.

7. Type Compatibility

Two values are compatible when their types are identical or when a specific language rule explicitly permits the operation.

Version 0.1.0 does not support implicit numeric conversions.

Examples:

let a: i32 = 10;
let b: i32 = 20;
let result: i32 = a + b;

Valid.

let a: i32 = 10;
let b: f64 = 20.0;
let result: i32 = a + b;

Invalid.

The compiler must report the incompatible types.

8. Numeric Literal Typing

Integer and floating-point literals must be checked against their expected types.

Rules:

- Integer literals must fit within the range of their selected integer type.
- Floating-point literals must be compatible with the expected floating-point type.
- A literal passed to a function receives its expected type from the corresponding parameter.
- A literal used in a variable initializer receives its expected type from the variable declaration.
- When no expected type exists, integer literals default to "i32" and floating-point literals default to "f64".
- Values outside the permitted range must produce a compilation error.

9. Expression Typing

9.1 Arithmetic Operators

Supported operators:

"+", "-", "*", "/", "%"

Rules:

- Both operands must have compatible numeric types.
- The result has the same type as the operands.
- The remainder operator "%" is restricted to integer types.
- Mixed numeric types are rejected.

9.2 Comparison Operators

Supported operators:

"==", "!=", "<", ">", "<=", ">="

Rules:

- Equality operators require compatible operand types.
- Relational operators require compatible numeric operand types.
- Every comparison produces a "bool".

9.3 Logical Operators

Supported operators:

"&&", "||", "!"

Rules:

- All operands must have type "bool".
- Logical expressions produce "bool".

9.4 Unary Minus

The unary minus operator is supported for signed integer and floating-point types.

Unsigned integer negation is invalid in version 0.1.0.

10. Function Typing

Functions must declare the types of all parameters.

Example:

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

Rules:

- Every parameter must have an explicit type.
- Function arguments must match parameter types.
- Functions with a declared return type must return a compatible value.
- A function without a return type has the unit return type.
- A unit function may use "return;".
- Returning a value from a unit function is invalid.
- A non-unit function must return a value on every valid control-flow path.

11. Unit Type

The unit type represents the absence of a meaningful return value.

In version 0.1.0, unit is implicit in functions without a return type.

Example:

fn greet() {
    return;
}

The unit type is not yet a general-purpose variable type.

12. Function Calls

A function call must satisfy the following conditions:

1. The called function must be declared and visible.
2. The number of arguments must match the number of parameters.
3. Every argument must match its corresponding parameter type.
4. The expression type of the call must match the function return type.

Example:

fn multiply(a: i32, b: i32) -> i32 {
    return a * b;
}

fn main() -> i32 {
    let result: i32 = multiply(5, 4);
    return result;
}

13. Conditions and Loops

Conditions used by "if" and "while" must evaluate to "bool".

Example:

let active: bool = true;

if active {
    return;
}

Using an integer as a condition is invalid.

14. Type Conversions

Version 0.1.0 does not define explicit conversion syntax.

Implicit conversions are forbidden.

A future specification may introduce explicit conversion expressions, including checked conversions and narrowing operations.

The syntax and runtime behavior of those conversions must be specified before implementation.

15. Type Checking Requirements

The compiler's type checker must:

- Validate variable declarations.
- Validate assignments.
- Check mutability.
- Validate function signatures.
- Check function arguments.
- Validate return expressions.
- Verify operator compatibility.
- Verify boolean conditions.
- Check numeric literal ranges.
- Reject invalid type combinations.
- Check copyability and explicit ownership transfer.
- Produce deterministic diagnostics.

16. Standard Type Diagnostics

The following diagnostic identifiers are reserved for type checking.

Code| Description
"SAO-TYPE-001"| Type mismatch
"SAO-TYPE-002"| Invalid operation for type
"SAO-TYPE-003"| Assignment to immutable variable
"SAO-TYPE-004"| Invalid function argument
"SAO-TYPE-005"| Invalid return type
"SAO-TYPE-006"| Numeric literal out of range
"SAO-TYPE-007"| Invalid condition type
"SAO-TYPE-008"| Invalid operand combination
"SAO-TYPE-009"| Invalid function call
"SAO-TYPE-010"| Missing return value
"SAO-TYPE-011"| Invalid contract expression
"SAO-TYPE-012"| Non-exhaustive match expression
"SAO-TYPE-013"| Unreachable match arm
"SAO-TYPE-014"| Invalid match pattern

Ownership diagnostics use the `SAO-OWN-*` category and are documented in
`DIAGNOSTICS.md`.

Diagnostic identifiers must remain stable across compatible compiler releases.

17. AI Agent Requirements

The type system must expose machine-readable information for coding agents.

Planned information includes:

- Variable names and types.
- Function signatures.
- Parameter types.
- Return types.
- Expression types.
- Mutability information.
- Type compatibility errors.
- Source locations.
- Structured correction suggestions.

The compiler must not generate suggestions that silently change program semantics.

18. Future Extensions

The following features are outside the scope of version 0.1.0:

- Type inference.
- Generic types.
- Structures.
- Enumerations.
- Algebraic data types.
- Function types.
- Explicit lifetime annotations.
- Explicit numeric conversions.
- Trait or interface systems.
- Advanced compile-time evaluation.

Each extension requires a dedicated specification.

19. Implementation Status

This document defines the initial type system design.

A static type checker implementing the 0.1.0 primitive types, explicit
annotations, operator rules, function signatures, literal ranges, conditions
and return checking is implemented in `include/saofara/sema` and `src/sema`.

Function contracts are type-checked: each `requires` and `ensures` condition
must have type `bool`, must be a pure expression, cannot call functions and
cannot move values. In an `ensures` clause, `result` has the function return
type.

`str` is move-only. The semantic analyzer enforces explicit `move`, rejects
use-after-move and merges ownership state across branches and loops. Immutable
string references (`&str`) are type-checked with lexical borrow scopes; they are
copyable and do not transfer ownership. Mutable string references (`&mut str`)
are exclusive, move-only and write through to their owner. Lifetimes are
inferred lexically and references cannot escape.

Enumerations are nominally type-checked. Match expressions are checked for arm
typing, recursive payload-pattern compatibility, exhaustiveness and
unreachable arms, then executed by the reference interpreter and lowered through
SAO-IR to LLVM native code. The supported enum payload and aggregate component
subset remains copyable-only; move-only payload ownership is deferred to M10.

Machine-readable type information is exported by `saofara inspect FILE` for
declarations and by structured SAO-IR export for typed values. Explicit lifetime
annotations and the advanced extensions listed in section 18 are not
implemented. All rules continue to be validated through compiler tests and
regression tests.

---

Project: SAOFARA
Document: Official Type System Specification
Version: 0.1.1
Status: Partially Implemented
Repository: p47665402-creator/SAOFARA