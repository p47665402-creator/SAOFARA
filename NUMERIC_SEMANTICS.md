SAOFARA

Official Numeric Semantics Specification

Version: 0.1.1
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the numerical behavior of SAOFARA 0.1.0.

It establishes deterministic rules for integer and floating-point operations.

The purpose is to ensure that numerical expressions behave predictably across supported platforms and compiler implementations.

2. Supported Numeric Types

SAOFARA 0.1.0 supports the following numeric types.

2.1 Signed Integers

Type| Width
i8| 8 bits
i16| 16 bits
i32| 32 bits
i64| 64 bits

2.2 Unsigned Integers

Type| Width
u8| 8 bits
u16| 16 bits
u32| 32 bits
u64| 64 bits

2.3 Floating-Point Types

Type| Width
f32| 32 bits
f64| 64 bits

3. Integer Representation and Ranges

SAOFARA uses two's complement representation for signed integers.

Unsigned integers represent values starting at zero.

The valid ranges are:

Type| Minimum| Maximum
i8| -128| 127
i16| -32,768| 32,767
i32| -2,147,483,648| 2,147,483,647
i64| -2^63| 2^63 - 1
u8| 0| 255
u16| 0| 65,535
u32| 0| 4,294,967,295
u64| 0| 2^64 - 1

Every integer value must remain within the range of its declared type.

4. Integer Overflow and Underflow

SAOFARA 0.1.0 uses checked integer arithmetic by default.

The following operations must be checked:

- Addition.
- Subtraction.
- Multiplication.
- Division.
- Remainder.
- Unary negation.

An operation that produces a value outside the permitted type range must not silently wrap around.

4.1 Compile-Time Detection

If an invalid arithmetic operation can be evaluated at compile time, the compiler must reject the expression.

4.2 Runtime Detection

If an invalid operation occurs at runtime, execution must terminate through a defined arithmetic-failure trap.

The implementation must not silently produce a wrapped integer value.

4.3 Unsigned Underflow

Unsigned subtraction must be checked.

Example:

let a: u8 = 5;
let b: u8 = 10;
let result: u8 = a - b;

This operation must fail because the mathematical result is outside the range of "u8".

5. Integer Division

Integer division uses truncation toward zero.

Examples:

let a: i32 = 7 / 2;
let b: i32 = -7 / 2;

Expected results:

- "a" equals 3.
- "b" equals -3.

Division by zero is invalid.

A division by zero detected at compile time must produce a compilation error.

A division by zero occurring at runtime must trigger an arithmetic-failure trap.

The signed integer overflow case involving the minimum representable value divided by negative one must also trigger an arithmetic-failure trap.

6. Remainder Operator

The "%" operator is restricted to integer types.

The remainder operation follows the same truncation-toward-zero division rule.

The remainder has the sign of the dividend or is zero.

Examples:

let a: i32 = 7 % 3;
let b: i32 = -7 % 3;
let c: i32 = 7 % -3;

Expected results:

- "a" equals 1.
- "b" equals -1.
- "c" equals 1.

Remainder by zero is invalid and must trigger the same failure behavior as division by zero.

7. Floating-Point Representation

SAOFARA uses IEEE 754 binary floating-point representation.

- "f32" uses 32-bit binary floating-point.
- "f64" uses 64-bit binary floating-point.

Floating-point operations must follow IEEE 754 semantics.

The default rounding mode is round to nearest, ties to even.

The implementation must preserve the declared floating-point type.

8. Floating-Point Special Values

Floating-point operations may produce:

- Positive infinity.
- Negative infinity.
- NaN (Not a Number).
- Positive zero.
- Negative zero.

These values follow IEEE 754 behavior.

The language does not require dedicated source literals for infinity or NaN in version 0.1.0.

8.1 Floating-Point Division by Zero

Floating-point division follows IEEE 754 semantics.

Examples of behavior:

- A nonzero finite value divided by positive zero produces positive infinity or negative infinity according to the operand signs.
- Zero divided by zero produces NaN.

Unlike integer division, floating-point division by zero does not trigger an arithmetic-failure trap by default.

9. Floating-Point Comparisons

Floating-point comparisons follow IEEE 754 comparison behavior.

Rules:

- Comparisons between compatible floating-point types are permitted.
- Mixed floating-point types are rejected.
- NaN is unequal to every value, including itself.
- Ordered comparisons involving NaN return false.
- Positive zero and negative zero compare equal.

Floating-point equality must not be treated as an approximate comparison.

Applications requiring approximate equality must implement an explicit tolerance-based comparison.

10. Numeric Type Compatibility

Version 0.1.0 does not permit implicit numeric conversions.

Examples:

let a: i32 = 10;
let b: f64 = 20.0;

The following operation is invalid:

let result: f64 = a + b;

Operands must have compatible numeric types.

Explicit numeric casts use the checked rules in `NUMERIC_CAST_SPECIFICATION.md`; they do not permit implicit conversions or mixed-type arithmetic.

11. Numeric Literal Rules

Numeric literals must follow the rules defined in "TYPE_SYSTEM.md".

- Integer literals must fit their expected integer type.
- Floating-point literals must be compatible with their expected floating-point type.
- Integer literals without an expected type default to "i32".
- Floating-point literals without an expected type default to "f64".
- Invalid literal ranges must be rejected at compile time.

The compiler must not silently truncate numeric literals.

12. Arithmetic Operators

The following arithmetic operators are supported:

Operator| Operation| Supported Types
+| Addition| Integer and floating-point
-| Subtraction| Integer and floating-point
*| Multiplication| Integer and floating-point
/| Division| Integer and floating-point
%| Remainder| Integer only

Both operands must have compatible numeric types.

The result must retain the operand type.

13. Numeric Comparison Operators

The following operators are supported for compatible numeric operands:

Operator| Meaning
==| Equal
!=| Not equal
<| Less than
>| Greater than
<=| Less than or equal
>=| Greater than or equal

All comparison expressions produce "bool".

14. Deterministic Failure Behavior

The implementation must distinguish between:

1. Compile-time arithmetic errors.
2. Runtime arithmetic failures.
3. Valid floating-point special values.

Runtime integer arithmetic failures must produce a deterministic trap.

The trap must identify the failure category and source location whenever available.

The exact runtime reporting mechanism will be defined in a future runtime specification.

15. Standard Numeric Diagnostics

The following diagnostic identifiers are reserved.

Code| Description
SAO-NUM-001| Integer overflow
SAO-NUM-002| Integer underflow
SAO-NUM-003| Division by zero
SAO-NUM-004| Remainder by zero
SAO-NUM-005| Invalid numeric literal range
SAO-NUM-006| Invalid numeric type combination
SAO-NUM-007| Invalid floating-point operation

Diagnostics must include source locations whenever available.

Diagnostic identifiers must remain stable across compatible compiler releases.

16. Required Compiler Tests

The compiler implementation must include tests for:

- Signed integer boundaries.
- Unsigned integer boundaries.
- Integer addition overflow.
- Integer subtraction underflow.
- Integer multiplication overflow.
- Integer division by zero.
- Integer remainder by zero.
- Signed minimum integer divided by negative one.
- Positive and negative integer division.
- Positive and negative remainder.
- Floating-point precision.
- Floating-point division by zero.
- NaN comparisons.
- Positive and negative zero.
- Mixed numeric type rejection.
- Numeric literal range validation.

Both compile-time and runtime cases must be tested where applicable.

17. Future Extensions

The following features are outside the scope of version 0.1.0:

- Saturating arithmetic.
- Wrapping arithmetic.
- Checked arithmetic APIs returning explicit result values.
- Arbitrary-precision integers.
- Decimal floating-point types.
- Vectorized numerical operations.
- Configurable floating-point rounding modes.

Each feature requires a dedicated specification before implementation.

18. Implementation Status

This document defines the initial numerical semantics of SAOFARA.

Checked integer arithmetic is implemented in
`include/saofara/types/numeric.hpp`, used by the type checker for constant
folding and by the reference interpreter for runtime execution. Floating-point
operations use IEC 60559 / IEEE 754 double and float semantics on the host.

All rules continue to be validated through compiler, runtime and regression
tests.

---

Project: SAOFARA
Document: Official Numeric Semantics Specification
Version: 0.1.1
Status: Initial Design
Repository: p47665402-creator/SAOFARA