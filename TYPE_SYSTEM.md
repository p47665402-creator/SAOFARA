SAOFARA

Official Type System Specification

Version: 0.1.0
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
3. Explicit Declarations: Variables require explicit type annotations.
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
"str"| String value

4. Variable Typing

All variables must declare their types explicitly.

Example:

let age: i32 = 20;
let name: str = "Moussa";
let active: bool = true;

The compiler must verify that the initializer matches the declared type.

Type inference for variable declarations is not supported in version 0.1.0.

5. Mutability

SAOFARA distinguishes immutable and mutable variables.

5.1 Immutable Variables

Variables declared with "let" cannot be reassigned.

let age: i32 = 20;

The following operation must be rejected:

age = 21;

5.2 Mutable Variables

Variables declared with "let mut" may be reassigned.

let mut counter: i32 = 0;

counter = counter + 1;

An assignment must preserve the original variable type.

6. Type Compatibility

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

7. Numeric Literal Typing

Integer and floating-point literals must be checked against their expected types.

Rules:

- Integer literals must fit within the range of their selected integer type.
- Floating-point literals must be compatible with the expected floating-point type.
- A literal passed to a function receives its expected type from the corresponding parameter.
- A literal used in a variable initializer receives its expected type from the variable declaration.
- When no expected type exists, integer literals default to "i32" and floating-point literals default to "f64".
- Values outside the permitted range must produce a compilation error.

8. Expression Typing

8.1 Arithmetic Operators

Supported operators:

"+", "-", "*", "/", "%"

Rules:

- Both operands must have compatible numeric types.
- The result has the same type as the operands.
- The remainder operator "%" is restricted to integer types.
- Mixed numeric types are rejected.

8.2 Comparison Operators

Supported operators:

"==", "!=", "<", ">", "<=", ">="

Rules:

- Equality operators require compatible operand types.
- Relational operators require compatible numeric operand types.
- Every comparison produces a "bool".

8.3 Logical Operators

Supported operators:

"&&", "||", "!"

Rules:

- All operands must have type "bool".
- Logical expressions produce "bool".

8.4 Unary Minus

The unary minus operator is supported for signed integer and floating-point types.

Unsigned integer negation is invalid in version 0.1.0.

9. Function Typing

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

10. Unit Type

The unit type represents the absence of a meaningful return value.

In version 0.1.0, unit is implicit in functions without a return type.

Example:

fn greet() {
    return;
}

The unit type is not yet a general-purpose variable type.

11. Function Calls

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

12. Conditions and Loops

Conditions used by "if" and "while" must evaluate to "bool".

Example:

let active: bool = true;

if active {
    return;
}

Using an integer as a condition is invalid.

13. Type Conversions

Version 0.1.0 does not define explicit conversion syntax.

Implicit conversions are forbidden.

A future specification may introduce explicit conversion expressions, including checked conversions and narrowing operations.

The syntax and runtime behavior of those conversions must be specified before implementation.

14. Type Checking Requirements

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
- Produce deterministic diagnostics.

15. Standard Type Diagnostics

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

Diagnostic identifiers must remain stable across compatible compiler releases.

16. AI Agent Requirements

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

17. Future Extensions

The following features are outside the scope of version 0.1.0:

- Type inference.
- Generic types.
- Structures.
- Enumerations.
- Algebraic data types.
- Function types.
- Ownership-aware types.
- Borrow checking.
- Lifetime analysis.
- Explicit numeric conversions.
- Trait or interface systems.
- Advanced compile-time evaluation.

Each extension requires a dedicated specification.

18. Implementation Status

This document defines the initial type system design.

A static type checker implementing the 0.1.0 primitive types, explicit
annotations, operator rules, function signatures, literal ranges, conditions
and return checking is implemented in `include/saofara/sema` and `src/sema`.

Function contracts are type-checked: each `requires` and `ensures` condition
must have type `bool`, must be a pure expression and cannot call functions. In
an `ensures` clause, `result` has the function return type.

The JSON type-information interface and the advanced extensions listed in
section 17 are not implemented. All rules continue to be validated through
compiler tests and regression tests.

---

Project: SAOFARA
Document: Official Type System Specification
Version: 0.1.0
Status: Initial Design
Repository: p47665402-creator/SAOFARA