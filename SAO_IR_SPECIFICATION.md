SAOFARA

Official SAO-IR Specification

Version: 0.1.0
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

SAO-IR is the intermediate representation of the SAOFARA programming language.

It provides a structured and typed representation between source-level semantic analysis and machine-specific code generation.

SAO-IR is designed to support:

- Deterministic compilation.
- Explicit program semantics.
- Static verification.
- Safe optimization.
- AI-assisted code analysis.
- Multiple backend targets.

SAO-IR must remain independent of LLVM-specific implementation details.

---

2. Design Principles

SAO-IR follows these principles:

1. Explicit operations.
2. Strongly typed values.
3. Deterministic control flow.
4. Verifiable instructions.
5. Explicit data dependencies.
6. Well-defined arithmetic behavior.
7. Separation of semantics and code generation.
8. Stable internal representation.
9. Safe optimization.
10. Machine-readable structure.

---

3. IR Architecture

The initial SAO-IR architecture consists of:

1. Module.
2. Function.
3. Basic Block.
4. Instruction.
5. Value.
6. Type.
7. Terminator.

Each component must have a clearly defined role.

The representation must be sufficiently structured for independent validation.

---

4. Module

A module is the top-level container of SAO-IR.

It contains:

- Module metadata.
- Language version.
- IR version.
- Function definitions.
- Global constants when supported.
- Target-independent configuration.

Every module must identify its SAO-IR version.

A module must not depend on a specific machine architecture.

---

5. Function

A function represents a callable unit of execution.

It contains:

- Function identifier.
- Function name.
- Parameter definitions.
- Parameter types.
- Return type.
- Basic blocks.
- Entry block.

Function signatures must remain consistent with the SAOFARA type system.

Each function must have a valid entry block.

---

6. Basic Blocks

A basic block is a sequence of instructions with one entry point and one terminator.

A basic block must:

- Belong to exactly one function.
- Contain valid instructions.
- End with exactly one terminator.
- Have valid control-flow successors.

A block cannot contain instructions after its terminator.

---

7. Values

Values represent data consumed or produced by instructions.

The initial value categories include:

- Integer constants.
- Floating-point constants.
- Boolean constants.
- Function parameters.
- Instruction results.

Every value must have a defined type.

Instruction results must have unique identifiers within their function.

Use of undefined values is invalid.

---

8. Type System

SAO-IR must represent the primitive types defined by SAOFARA 0.1.0:

- "bool"
- "i8"
- "i16"
- "i32"
- "i64"
- "u8"
- "u16"
- "u32"
- "u64"
- "f32"
- "f64"
- "str"

The IR must preserve signedness and numeric width.

The unit return type must also be represented.

No implicit type conversion may be introduced during lowering.

---

9. Instruction Categories

The initial instruction categories are:

9.1 Arithmetic

- Integer addition.
- Integer subtraction.
- Integer multiplication.
- Integer division.
- Integer remainder.
- Floating-point arithmetic.

9.2 Comparison

- Equal.
- Not equal.
- Less than.
- Less than or equal.
- Greater than.
- Greater than or equal.

9.3 Logical

- Logical AND.
- Logical OR.
- Logical NOT.

9.4 Memory

Memory-related instructions are reserved for future specification.

9.5 Function

- Function call.
- Parameter access.
- Return.

Every instruction must have a defined type contract and validation rule.

---

10. Arithmetic Semantics

SAO-IR arithmetic must preserve the numeric semantics defined in "NUMERIC_SEMANTICS.md".

Integer operations must preserve the specified checked-overflow behavior.

Integer division by zero and invalid signed division must be handled according to the numeric specification.

Floating-point operations must preserve the specified IEEE 754 behavior.

The optimizer must not introduce arithmetic behavior that differs from the source program.

---

11. Control Flow

SAO-IR must explicitly represent program control flow.

The initial terminator categories include:

- Unconditional branch.
- Conditional branch.
- Function return.

Conditional branches must consume a boolean value.

All branch targets must refer to valid basic blocks in the same function.

Control-flow structure must be verifiable before code generation.

---

12. Function Calls

Function calls must identify a valid function declaration.

The number and types of arguments must match the function signature.

The result type must match the declared return type.

Invalid function calls must be rejected during validation.

---

13. Return Instructions

Return instructions must respect the function return type.

A unit function must return without a value.

A non-unit function must return a value of the declared type.

Every valid execution path must terminate according to the function's control-flow requirements.

---

14. Source Mapping

SAO-IR should preserve source locations for instructions originating from SAOFARA source code.

Source mapping must support:

- Diagnostic reporting.
- Debugging.
- AI agent explanations.
- Error localization.
- Optimization traceability.

Generated instructions may reference an originating source range when available.

---

15. Validation Rules

An SAO-IR module is valid only when:

1. All referenced functions exist.
2. All referenced basic blocks exist.
3. Every block has exactly one terminator.
4. Every value is defined before use or is a valid parameter or constant.
5. Instruction operands have compatible types.
6. Function signatures are valid.
7. Branch targets are valid.
8. Return instructions match function signatures.
9. Arithmetic instructions respect numeric constraints.
10. No instruction violates the IR specification.

Invalid modules must not reach backend code generation.

---

16. Optimization Compatibility

SAO-IR is designed to support safe optimization.

Planned transformations include:

- Constant folding.
- Dead code elimination.
- Common subexpression elimination.
- Control-flow simplification.
- Redundant instruction elimination.

Every transformation must preserve observable behavior.

Optimization passes must preserve source mappings where practical.

The optimizer must respect checked integer arithmetic and IEEE 754 semantics.

---

17. LLVM Compatibility

The initial backend will translate SAO-IR into LLVM IR.

The translation must preserve:

- Type information.
- Function signatures.
- Control flow.
- Arithmetic behavior.
- Memory safety guarantees.
- Observable program behavior.

LLVM-specific constructs must remain outside the core SAO-IR definition.

---

18. Serialization

A future serialization format may allow SAO-IR to be stored, inspected and exchanged between compiler tools.

Any serialization format must define:

- Version identification.
- Module structure.
- Type representation.
- Function representation.
- Instruction representation.
- Value references.
- Validation requirements.

No official binary or textual serialization format is defined in version 0.1.0.

---

19. AI Agent Integration

SAO-IR should be understandable by automated analysis tools and AI agents.

Future tooling may expose:

- IR inspection.
- Instruction explanations.
- Data dependency analysis.
- Control-flow analysis.
- Validation results.
- Optimization explanations.

AI agents must not modify verified IR without revalidation.

Machine-readable output should remain deterministic.

---

20. Implementation Status

This document defines the initial SAO-IR design.

It does not claim that SAO-IR, its validator, optimizer or LLVM translation layer has been implemented.

All components require separate technical specifications, implementation and testing.

---

21. Future Design Work

Future specifications must define:

1. Formal instruction schemas.
2. Instruction identifiers.
3. Value numbering.
4. Dominance rules.
5. SSA representation.
6. Memory instruction semantics.
7. Formal control-flow validation.
8. Textual serialization.
9. Binary serialization.
10. LLVM lowering contracts.
11. Optimization pass contracts.
12. IR compatibility rules.

---

Project: SAOFARA
Document: Official SAO-IR Specification
Version: 0.1.0
Status: Initial Design
Repository: p47665402-creator/SAOFARA