SAOFARA

Official SAO-IR Instruction Set

Version: 0.1.0
Status: Initial Design
Parent Specification: SAO_IR_SPECIFICATION.md

---

1. Purpose

This document defines the initial instruction set for SAO-IR.

It specifies the operation categories, operand requirements, result types, validation rules and semantic constraints.

The instruction set must provide a deterministic foundation for SAOFARA compiler implementation.

This document defines a design. It does not claim that any instruction has already been implemented.

---

2. Instruction Format

Each SAO-IR instruction must define:

- Instruction identifier.
- Operation name.
- Operand count.
- Operand types.
- Result type.
- Validation requirements.
- Semantic behavior.

Conceptual notation:

"%result = operation operand_1, operand_2"

Instructions without a result must explicitly declare that they produce no value.

Every result identifier must be unique within its function.

---

3. Naming Conventions

Instruction names must:

- Use lowercase ASCII characters.
- Use descriptive operation names.
- Avoid ambiguous abbreviations.
- Remain stable across compatible releases.

Type-specific operations must identify their numeric category when necessary.

---

4. Constant Instructions

The initial constant categories are:

- "const.bool"
- "const.int"
- "const.float"
- "const.str"

Requirements:

1. Boolean constants must contain "true" or "false".
2. Integer constants must fit their declared type.
3. Floating-point constants must preserve their declared precision.
4. String constants must use a defined encoding.
5. Every constant must have an explicit type.

The initial string encoding target is UTF-8. Its complete runtime representation requires a separate specification.

---

5. Integer Arithmetic

The initial integer arithmetic instructions are:

- "iadd"
- "isub"
- "imul"
- "idiv"
- "irem"

Each integer operation requires two operands of compatible integer types.

The result type must match the operand type.

5.1 Checked Arithmetic

Integer arithmetic must preserve checked-overflow semantics.

Overflow and underflow must not silently wrap.

The initial design requires:

- Compile-time detection when possible.
- Runtime trap when overflow occurs.
- Deterministic diagnostics where applicable.

5.2 Division

"idiv" must:

- Reject division by zero at runtime.
- Use truncation toward zero.
- Detect signed minimum divided by negative one.
- Preserve the defined integer result type.

5.3 Remainder

"irem" must:

- Reject a zero divisor.
- Follow the specified remainder sign rules.
- Preserve the operand type.

---

6. Floating-Point Arithmetic

The initial floating-point instructions are:

- "fadd"
- "fsub"
- "fmul"
- "fdiv"

Each operation requires two operands of the same floating-point type.

The result must have the same type.

Operations must preserve the IEEE 754 behavior defined by "NUMERIC_SEMANTICS.md".

Floating-point division by zero must not be converted into an integer-style division trap.

---

7. Comparison Instructions

The initial comparison instructions are:

- "icmp.eq"
- "icmp.ne"
- "icmp.lt"
- "icmp.le"
- "icmp.gt"
- "icmp.ge"
- "fcmp.eq"
- "fcmp.ne"
- "fcmp.lt"
- "fcmp.le"
- "fcmp.gt"
- "fcmp.ge"

Integer comparisons require compatible integer operands.

Floating-point comparisons require compatible floating-point operands.

All comparison instructions produce a "bool" result.

Floating-point comparisons must preserve the specified NaN and signed-zero semantics.

---

8. Logical Instructions

The initial logical instructions are:

- "bool.and"
- "bool.or"
- "bool.not"

Requirements:

1. All operands must have type "bool".
2. Binary operations must receive exactly two operands.
3. Unary NOT must receive exactly one operand.
4. Every logical instruction produces a "bool" result.

The initial IR instructions represent logical operations, not an independent guarantee of source-level short-circuit evaluation.

Short-circuit behavior must be represented explicitly through control flow when required by source semantics.

---

9. Control-Flow Instructions

Control-flow instructions are terminators.

The initial terminators are:

- "br"
- "condbr"
- "contracttrap"
- "ret"
- "unreachable"

9.1 Unconditional Branch

"br" transfers execution to one valid basic block.

It has exactly one destination.

9.2 Conditional Branch

"condbr" transfers execution based on a boolean condition.

It requires:

- One "bool" condition.
- One true destination.
- One false destination.

Both destinations must belong to the same function.

9.3 Contract Trap

"contracttrap" checks a contract condition.

It requires:

- One "bool" condition.
- One success destination.
- A non-empty diagnostic message.

If the condition is true, control transfers to the success destination.
Otherwise, execution traps with a contract violation.

9.4 Return

"ret" terminates the current function execution.

A unit function returns without a value.

A non-unit function returns one value matching its declared return type.

9.5 Unreachable

"unreachable" marks a block that must not execute. It has no successors.

---

10. Function Instructions

The initial function-related instruction is:

- "call"

A function call must identify a declared function.

It must satisfy:

- Correct argument count.
- Correct argument types.
- Valid function signature.
- Correct result type.

A unit-returning call produces no value.

A non-unit call produces a value matching the function return type.

---

11. Parameter Access

Function parameters are represented as values defined by the function signature.

They must:

- Have unique parameter identifiers.
- Have explicitly declared types.
- Be available throughout the function.
- Remain immutable as parameter bindings in the initial design.

Mutable local variables that are mutably borrowed are lowered to addressable
slots as defined in `SAO_IR_SPECIFICATION.md`. Other memory and variable-lowering
rules remain future work.

---

12. Instruction Validation

Every instruction must pass validation before backend lowering.

Validation must check:

1. Instruction name validity.
2. Operand count.
3. Operand definition.
4. Operand type compatibility.
5. Result type correctness.
6. Result identifier uniqueness.
7. Function ownership.
8. Control-flow validity.
9. Arithmetic constraints.
10. Terminator placement.

Invalid instructions must produce structured diagnostics.

---

13. Instruction Ordering

Instructions within a basic block execute in their defined order.

An instruction cannot consume an undefined result.

A terminator must be the final instruction in its block.

Control-flow successors must be validated independently of textual block order.

---

14. Optimization Constraints

Optimization passes must preserve the observable behavior of every valid program.

The optimizer must not:

- Remove observable side effects.
- Change checked integer arithmetic into wrapping arithmetic.
- Replace IEEE 754 operations with semantically different operations.
- Introduce undefined values.
- Create invalid control-flow edges.
- Violate function signatures.

Each optimization pass must produce valid SAO-IR.

---

15. LLVM Lowering

The initial LLVM backend must translate each supported SAO-IR instruction into semantically equivalent LLVM IR.

The lowering layer must preserve:

- Operand types.
- Result types.
- Integer overflow checks.
- Division behavior.
- Floating-point semantics.
- Control flow.
- Function signatures.

LLVM-specific implementation details must not become part of the SAO-IR instruction contract.

---

16. Unsupported Instructions

Instructions not defined by this specification must be rejected unless explicitly introduced by a future compatible specification.

General pointer and concurrency instructions are not defined in this initial
instruction set. Immutable string borrows are represented by the `unary.borrow`
operation defined in `SAO_IR_SPECIFICATION.md`. The memory instructions needed
for mutable string references (`alloca.str`, `load.local`, `store.local` and
`store.indirect`) are defined in that specification as well.

Their introduction requires separate semantic and validation rules.

---

17. Diagnostic Requirements

Instruction validation must integrate with "DIAGNOSTICS.md".

The compiler should distinguish:

- Unknown instruction.
- Invalid operand count.
- Invalid operand type.
- Invalid result type.
- Undefined value.
- Duplicate result identifier.
- Invalid branch target.
- Invalid terminator placement.
- Invalid function call.
- Invalid return instruction.

Diagnostic identifiers must be assigned through the official diagnostic registry.

---

18. Versioning

This instruction set belongs to SAO-IR version 0.1.0.

Any incompatible change to instruction semantics, operands or result types requires an explicit versioning decision.

Compatible additions must not silently change the meaning of existing instructions.

---

19. Implementation Status

This document defines the initial instruction set design.

It does not claim that the instruction parser, validator, optimizer or LLVM lowering implementation exists.

Every instruction requires implementation, unit tests and validation tests before being considered supported by the compiler.

---

20. Future Work

Future specifications must define:

1. Formal instruction schemas.
2. Exact textual serialization.
3. SSA value rules.
4. Memory instructions beyond the string-reference subset.
5. Ownership-related operations beyond lexical borrows.
6. General pointer semantics.
7. Exception and trap representation.
8. Debug metadata.
9. Intrinsic functions.
10. Instruction compatibility tests.

---

Project: SAOFARA
Document: Official SAO-IR Instruction Set
Version: 0.1.0
Status: Initial Design