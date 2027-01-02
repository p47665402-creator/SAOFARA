SAOFARA

Numeric Conversion Specification

Version: 0.4.0-draft
Status: Contract defined; SAO-IR and LLVM implementation submitted for CI validation
Milestone: M7
Related specifications: NUMERIC_SEMANTICS.md, TYPE_SYSTEM.md

---

## 1. Purpose

This document proposes explicit, checked conversions between SAOFARA's
built-in numeric types. It does not introduce implicit conversions and does
not change the arithmetic rules for operators.

The proposal covers the existing integer types `i8`, `i16`, `i32`,
`i64`, `u8`, `u16`, `u32`, `u64`, and floating-point types `f32`
and `f64`.

Implementation status: the `as` syntax, AST representation, semantic
checks, constant-conversion diagnostics and AST interpreter conversions are
implemented. PR #114 adds the checked `NumericCast` SAO-IR instruction, IR
evaluation, JSON protocol export and LLVM lowering, together with differential
tests. The implementation is under CI validation in PR #114; native support is not
considered complete until all required checks pass on the exact PR head.

## 2. Design requirements

A conforming implementation must:

- require an explicit conversion at every numeric type boundary;
- reject conversions whose source or target is not numeric;
- define behavior for signedness changes, narrowing, widening and floating
  point conversions;
- detect range failures instead of silently wrapping or saturating;
- produce equivalent results and failures in the interpreter and native
  backend;
- preserve compile-time detection when the source expression is constant;
- never rely on undefined behavior or implementation-defined C++ casts.

## 3. Proposed syntax

The implemented syntax is a postfix `as` conversion expression:

```sao
let small: i16 = 120i16 as i16;
let wide: i64 = small as i64;
let ratio: f64 = wide as f64;
```

The examples illustrate the proposed form only. Integer suffixes are
illustrative; the existing literal grammar remains authoritative until its
suffix rules are specified separately.

The target must be a primitive numeric type name. Parentheses may be used to
make precedence explicit:

```sao
let result: i32 = (left + right) as i32;
```

The conversion binds more tightly than multiplicative, additive, comparison,
equality and logical operators. Chained conversions are evaluated from left
to right.

## 4. Conversion semantics

All conversions are checked. A conversion either produces a value of the
target type or fails; it never wraps, saturates, or silently substitutes a
sentinel value.

### 4.1 Integer to integer

The source mathematical integer value is preserved exactly when it lies
inside the target type's inclusive range.

- Widening conversions succeed when the source value is representable.
- Narrowing conversions succeed only when the value is representable.
- Signed-to-unsigned conversion fails for negative values.
- Unsigned-to-signed conversion fails when the value exceeds the target's
  maximum signed value.

A failure is reported when the value is outside the target range.

### 4.2 Integer to floating point

Convert using IEEE 754 round-to-nearest, ties-to-even semantics for the
target precision. Precision loss is permitted because the conversion is
explicit. The result must be finite.

The conversion must not first pass through a narrower host type than the
source or target requires.

### 4.3 Floating point to integer

The source must be finite. The value is truncated toward zero, then checked
against the target integer range. If the truncated mathematical integer is
outside that range, conversion fails.

This rule makes fractional conversion explicit and deterministic. For
example, a finite value of `3.9` converts to integer `3`; `-3.9`
converts to `-3` for a signed target. A negative value cannot convert to an
unsigned target.

NaN and positive or negative infinity always fail.

### 4.4 Floating point to floating point

- `f32 as f64` preserves the represented value exactly.
- `f64 as f32` uses IEEE 754 round-to-nearest, ties-to-even.
- A finite source that overflows to infinity during narrowing fails.
- NaN and infinities remain valid floating-point values when the target is
  floating point; their IEEE 754 class and sign behavior must be preserved.

The implementation must document and test any platform limitation that
prevents the required IEEE 754 behavior.

## 5. Constant expressions and runtime expressions

When the source expression is compile-time constant, the compiler must
evaluate the conversion during semantic analysis or constant evaluation.

- A constant conversion that is guaranteed to fail is a compile-time error.
- A constant conversion that succeeds records a target-typed constant.
- A non-constant conversion emits a checked operation whose failure is
  observable at runtime.

The compiler must not defer a statically provable failure to runtime.

## 6. Failure behavior

A failed runtime conversion must terminate the current evaluation through
SAOFARA's defined runtime-trap mechanism. It must not return a fabricated
numeric value or continue with a partially converted result.

The final diagnostic code, message format and source-span policy must be
registered in `DIAGNOSTICS.md` before implementation. The same failure
category and source location must be observable in interpreter and native
execution.

## 7. Type checking

For `expression as Target`:

1. Type-check `expression`.
2. Resolve `Target` as a primitive numeric type.
3. Reject non-numeric source or target types.
4. Assign the expression the target type.
5. Preserve the source expression's ownership and evaluation behavior.
6. Apply constant conversion rules when a constant value is available.

No implicit conversion is introduced for assignments, arguments, return
values, operators, comparisons, array elements, tuple elements, struct
fields, or enum payloads.

A conversion does not make unlike operand types compatible: both operands
of a binary numeric operation must still have the same resolved numeric type.

## 8. Intermediate representation and backends

The compiler IR represents checked conversion as an explicit `numeric_cast`
operation. Its single operand's value-table type is the source type, and the
instruction result type is the target type. The instruction has equivalent
checked trap semantics; it does not duplicate the source type in a separate
field.

The AST interpreter remains the semantic oracle. The LLVM backend
implementation is present in the M7 work-in-progress branch and must pass the
full CI/conformance matrix before it is considered supported. In particular:

- integer range checks must use the mathematical source value;
- float-to-integer conversion must check finiteness and range before
  executing a host or LLVM conversion that could be undefined;
- integer-to-float conversion must use the target precision;
- float narrowing must detect finite-to-infinite overflow;
- optimization must not remove a check unless it proves the check cannot
  fail.

The IR verifier must reject malformed conversion instructions, including
non-numeric source or target types and inconsistent result types.

## 9. Required conformance tests

The implementation must include positive and negative tests for:

- every integer width and signedness boundary;
- negative signed-to-unsigned conversion;
- unsigned-to-signed maximum and overflow;
- integer-to-f32 and integer-to-f64 precision behavior;
- finite float-to-integer truncation toward zero;
- float-to-integer lower and upper boundaries;
- NaN and infinities converted to integers;
- f64-to-f32 finite overflow and rounding;
- f32-to-f64 exact widening;
- constant-folded success and compile-time failure;
- runtime success and runtime failure;
- interpreter/native differential behavior;
- optimization preserving required checks;
- invalid conversions involving bool, str, references and aggregates.

Tests must include values immediately below, at and immediately above each
relevant representable boundary where the source type can express them.

## 10. Non-goals

This proposal does not define:

- implicit numeric promotion or common-type inference;
- user-defined conversion operators;
- conversion traits or generic conversion bounds;
- saturating, wrapping or lossy unchecked casts;
- string parsing or formatting conversions;
- boolean/numeric conversions;
- pointer, reference, enum or aggregate conversions;
- configurable rounding modes.

## 11. Implementation status and remaining validation

The implementation sequence has been carried out on PR #114:

1. The checked conversion contract is specified above.
2. The `NumericCast` SAO-IR instruction records its source type through its
   operand value and its target type through the instruction result.
3. IR validation, textual printing and JSON protocol export are implemented.
4. LLVM lowering includes range and finiteness guards before conversions that
   could otherwise produce invalid or poison results.
5. IR evaluator and interpreter/native differential tests cover the conversion
   categories and selected signed, unsigned and IEEE-754 boundaries.
6. Native LLVM conversion guards use a dedicated runtime trap that reports
   `SAO-NUM-008`, matching the checked-conversion diagnostic identifier used
   by the interpreter.
7. Optimizer preservation tests are included; sanitizer and fuzzing jobs are
   part of the required CI matrix.
8. The roadmap and related numeric/IR specifications have been updated.

Remaining gate: PR #114 is still a draft. End-to-end support is not declared
complete until all required build, test, warnings-as-errors, sanitizer and
platform jobs pass on the exact latest head SHA. Any uncovered boundary or
platform-specific discrepancy found by CI must be fixed before merge.
