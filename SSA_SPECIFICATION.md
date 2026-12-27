SAOFARA

Official Static Single Assignment (SSA) Specification

Version: 0.1.0
Status: Initial Design
Parent Specification: SAO_IR_SPECIFICATION.md

---

1. Purpose

This document defines the Static Single Assignment (SSA) model for SAO-IR.

SSA is an intermediate representation discipline in which every value definition has exactly one assignment.

The SSA model is designed to improve:

- Data-flow analysis.
- Dependency tracking.
- Compiler optimization.
- Control-flow verification.
- AI-assisted program analysis.
- Deterministic code generation.

This document defines an initial design. It does not claim that an SSA implementation currently exists.

---

2. Core Principle

Every SSA value must be defined exactly once.

After definition, an SSA value is immutable.

A new value must be created whenever an operation produces a new result.

Conceptual example:

%value1 = const.int 10
%value2 = iadd %value1, %value1
%value3 = imul %value2, %value1

The identifiers "%value1", "%value2" and "%value3" each have exactly one definition.

---

3. Value Identification

Every SSA value must have a unique identifier within its function.

The initial textual naming convention is:

"%<identifier>"

Identifiers must:

- Be unique within their function.
- Refer to exactly one definition.
- Have a known type.
- Never be redefined.
- Be referenced only within their valid scope.

Function parameters are also SSA values and must obey the same uniqueness rules.

---

4. Definition and Use Rules

An SSA value must have one valid definition.

Every use must refer to an existing definition.

A value cannot be used before its definition in the applicable data-flow order.

The validator must reject:

- Undefined values.
- Duplicate definitions.
- Invalid references.
- Type-incompatible uses.
- Values that do not dominate their use.

---

5. Basic Block Integration

SSA values may be defined inside basic blocks.

A definition in one block can be used in another block only when its definition dominates the use.

The entry block defines the initial control-flow context of a function.

All blocks must belong to a valid function control-flow graph.

---

6. Dominance

A basic block A dominates block B when every valid path from the function entry to B passes through A.

Every ordinary SSA definition must dominate all its uses.

The validator must calculate or otherwise verify dominance information before accepting cross-block SSA references.

Dominance rules must apply consistently to instruction results and parameters.

---

7. Phi Instructions

Phi instructions merge values arriving from different predecessor blocks.

The initial conceptual instruction is:

"%result = phi [ %value_a, %block_a ], [ %value_b, %block_b ]"

A phi instruction must:

- Appear at the beginning of its basic block.
- Have one incoming value for each predecessor block.
- Reference valid predecessor blocks.
- Use values of compatible types.
- Produce a value with the same type as its incoming values.
- Define its result exactly once.

The incoming value associated with a predecessor must be available on the corresponding incoming control-flow edge.

---

8. Control-Flow Merging

When multiple control-flow paths converge, values originating from different paths may require a phi instruction.

Conceptual example:

entry:
    condbr %condition, then_block, else_block

then_block:
    %value_then = const.int 10
    br merge_block

else_block:
    %value_else = const.int 20
    br merge_block

merge_block:
    %result = phi [ %value_then, then_block ], [ %value_else, else_block ]
    ret %result

This example illustrates the intended SSA structure.

It is conceptual notation, not an implemented SAOFARA program.

---

9. Loop Handling

Loops introduce control-flow cycles.

SSA values used across loop iterations must be represented through valid phi instructions.

A loop header may contain phi instructions that merge:

- Initial values from the entry path.
- Updated values from loop backedges.

Every incoming edge must be represented correctly.

The validator must reject incomplete or inconsistent loop phi definitions.

---

10. Variable Lowering

SAOFARA source variables may be mutable through "let mut".

Mutable source variables must be transformed into SSA values during IR lowering.

Each assignment to a mutable source variable must produce a new SSA definition.

Control-flow merges must use phi instructions when required.

The original source variable name may be retained as debug metadata, but it must not permit multiple SSA definitions.

---

11. Type Safety

Every SSA value must have one explicit type.

Phi operands must have compatible types.

An SSA instruction must respect the operand and result type requirements defined in:

- "TYPE_SYSTEM.md"
- "INSTRUCTION_SET.md"
- "NUMERIC_SEMANTICS.md"

No implicit conversion may be introduced by SSA construction.

---

12. Function Parameters

Function parameters are SSA definitions created at function entry.

They must:

- Have unique identifiers.
- Match the declared function signature.
- Have explicit types.
- Dominate all valid uses in the function.

Parameters cannot be redefined.

---

13. Validation Requirements

An SSA function is valid only when:

1. Every value has exactly one definition.
2. Every use references a valid definition.
3. Every value has a known type.
4. Every ordinary definition dominates its uses.
5. Every phi instruction appears at the beginning of its block.
6. Every phi instruction has the correct predecessor inputs.
7. Every phi input has a compatible type.
8. Every control-flow edge is valid.
9. No duplicate SSA identifiers exist within a function.
10. Every function satisfies the general SAO-IR validation rules.

Invalid SSA structures must be rejected before backend lowering.

---

14. Optimization Compatibility

SSA is intended to support:

- Constant propagation.
- Dead code elimination.
- Common subexpression elimination.
- Sparse conditional constant propagation.
- Redundant phi elimination.
- Copy propagation.
- Value numbering.

Every optimization must preserve program semantics.

After each transformation, SSA validity must be checked or guaranteed by the transformation's correctness rules.

---

15. LLVM Compatibility

The initial LLVM backend must translate valid SAO-IR SSA structures into semantically equivalent LLVM IR.

The translation must preserve:

- SSA definitions.
- Value dependencies.
- Phi semantics.
- Control-flow edges.
- Type information.
- Function signatures.

LLVM-specific representation details must remain outside the core SAO-IR SSA specification.

---

16. Diagnostic Requirements

SSA validation must integrate with "DIAGNOSTICS.md".

The diagnostic system should distinguish:

- Undefined SSA value.
- Duplicate SSA definition.
- Invalid value reference.
- Dominance violation.
- Invalid phi instruction.
- Missing phi predecessor.
- Duplicate phi predecessor.
- Phi type mismatch.
- Invalid control-flow edge.

Diagnostic identifiers must be assigned through the official diagnostic registry.

---

17. Implementation Status

This document defines the initial SSA design for SAO-IR.

It does not claim that:

- SSA construction exists.
- Dominance analysis exists.
- Phi insertion exists.
- SSA validation exists.
- SSA optimization exists.
- LLVM SSA lowering exists.

Each component requires a separate implementation and test suite.

---

18. Future Work

Future specifications must define:

1. Formal phi instruction schema.
2. Dominance algorithm.
3. Immediate dominators.
4. Dominance frontiers.
5. SSA construction algorithm.
6. Phi insertion strategy.
7. SSA destruction, if required by a backend.
8. Loop transformation rules.
9. Memory SSA, if introduced.
10. Formal SSA verification tests.

---

Project: SAOFARA
Document: Official Static Single Assignment Specification
Version: 0.1.0
Status: Initial Design