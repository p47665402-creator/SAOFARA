# SAOFARA Checked Numeric Conversion Specification

**Status:** Proposed contract for M7 implementation  
**Applies to:** SAOFARA 0.1.x numeric `as` expressions  
**Normative implementation reference:** the checked conversion behavior currently used by the AST interpreter

## 1. Scope

This document defines explicit conversions between the built-in integer and floating-point types:

- signed integers: `i8`, `i16`, `i32`, `i64`;
- unsigned integers: `u8`, `u16`, `u32`, `u64`;
- floating-point: `f32`, `f64`.

The syntax is `expression as TargetType`. Implicit numeric conversions remain prohibited. A cast does not make an otherwise invalid mixed-type arithmetic expression valid.

## 2. General rule: checked conversion

A conversion succeeds only when its result is representable by the target type under the rules below. A failed conversion raises the numeric conversion failure diagnostic at the cast expression's source span. Implementations must not wrap, saturate, clamp, or manufacture a substitute value.

The source expression is evaluated exactly once.

## 3. Integer to integer

The mathematical integer value is preserved exactly. The conversion succeeds if and only if that value is within the inclusive range of the target integer type.

This applies to signed-to-signed, unsigned-to-unsigned, signed-to-unsigned, and unsigned-to-signed conversions. A negative value cannot be converted to an unsigned target. A value larger than the target maximum or smaller than the target minimum fails.

No modulo or two's-complement reinterpretation is performed.

## 4. Integer to floating-point

The mathematical integer value is converted to the target IEEE 754 binary format using the implementation's required round-to-nearest, ties-to-even behavior.

- Conversion to `f64` produces an IEEE 754 binary64 value.
- Conversion to `f32` produces an IEEE 754 binary32 value; the stored/runtime representation must reflect that binary32 rounding.
- Precision loss is permitted and is not a conversion failure.
- The result must not depend on the host's default integer-to-float conversion mode being changed by the embedding application.

## 5. Floating-point to integer

The source must be finite. NaN and either infinity fail.

The value is truncated toward zero before the range check. The truncated mathematical integer must fit the target type's inclusive range. Otherwise the conversion fails.

Examples:
- `3.9 as i32` produces `3`.
- `-3.9 as i32` produces `-3`.
- `-0.9 as u32` produces `0` because truncation toward zero occurs before the unsigned range check.
- A negative value whose truncated result is negative fails for an unsigned target.
- A value whose truncated result is outside the target range fails.

The implementation must perform the range check before any potentially undefined or out-of-range host-language float-to-integer cast. It must not rely on host behavior for NaN, infinity, or out-of-range values.

## 6. Floating-point to floating-point

The source and target follow IEEE 754 binary32/binary64 conversion behavior.

- `f32 as f64` preserves the represented binary32 value exactly.
- `f64 as f32` rounds to binary32 using round-to-nearest, ties-to-even.
- Finite values outside the finite binary32 range fail when converting to `f32`; they do not silently become infinity.
- NaN and infinity are preserved as the corresponding IEEE 754 special values.
- Positive and negative zero retain their sign.

## 7. Runtime and compile-time behavior

The compiler may evaluate a cast at compile time when its operand is a compile-time constant. Compile-time and runtime evaluation must have identical success/failure and result semantics.

A runtime conversion failure must be deterministic, identify the source and target types, and retain the cast source location. The concrete runtime trap transport is defined by the runtime/diagnostics contract, but it must not be silently converted into a normal value.

## 8. SAO-IR and native backend requirements

SAO-IR must represent a conversion explicitly. The operation must retain enough type information to distinguish:

- source type;
- target/result type;
- signed versus unsigned integer interpretation;
- integer versus floating-point conversion;
- checked failure behavior.

The IR validator must reject malformed conversion instructions, including missing operands, non-numeric source/result types, and disagreement between operand type and declared source type.

The interpreter and LLVM backend must implement the same contract. LLVM lowering must select signed or unsigned conversion operations from the declared source and target types, and must explicitly implement checked floating-point-to-integer range checks before conversion.

The optimizer must preserve conversion failure behavior. It may fold a conversion only when it can prove the exact same result or failure.

## 9. Conformance tests

Every supported source/target family must have compile-time and runtime tests where applicable. The minimum matrix includes:

- all signed and unsigned integer widths;
- widening and narrowing at both representable boundaries;
- negative-to-unsigned and unsigned-to-signed boundary cases;
- integer-to-`f32` and integer-to-`f64` precision boundaries;
- finite, fractional, negative, zero, NaN and infinity float-to-integer inputs;
- float-to-float widening, narrowing, signed zero, NaN, infinity and finite overflow;
- interpreter/LLVM differential results and matching failure behavior;
- malformed IR conversion instructions.

Tests must run under warnings-as-errors and sanitizers, and on every supported LLVM configuration.

## 10. Compatibility note

This specification makes the already present AST cast syntax and interpreter behavior an explicit language contract. It does not claim that SAO-IR or native LLVM lowering is implemented. Until those paths pass conformance tests, numeric casts must not be advertised as fully supported by all execution backends.
