SAOFARA Control Flow Specification

Document: Control Flow Specification
Language: SAOFARA
Version: 0.1.1
Status: Initial Design
Category: Compiler Architecture
Related Documents: "GRAMMAR.md", "SEMANTIC_RULES.md", "INSTRUCTION_SET.md", "SSA_SPECIFICATION.md", "SAO_IR_SPECIFICATION.md"

---

1. Purpose

This document defines the initial control flow model for the SAOFARA programming language.

It specifies:

- Control Flow Graphs (CFG).
- Basic blocks.
- Conditional branching.
- Loop representation.
- Execution paths.
- Control flow validation.
- Integration with SSA and Phi nodes.

This document describes the intended design. It does not claim that these mechanisms are already implemented.

2. Design Principles

The control flow model MUST provide:

1. Deterministic control flow representation.
2. Explicit branch targets.
3. Valid basic block structure.
4. Compatibility with SSA.
5. Reliable control flow validation.
6. Predictable compiler transformations.
7. Structured diagnostics for invalid control flow.

3. Control Flow Graph

A Control Flow Graph (CFG) represents the possible execution paths of a function.

A CFG consists of:

- Nodes representing basic blocks.
- Directed edges representing possible control transfers.
- One entry block.
- Explicit termination of every completed basic block.

Each function MUST have its own CFG.

A CFG MUST NOT contain edges to blocks belonging to another function.

4. Basic Blocks

A basic block is a sequence of instructions with:

- One entry point.
- No internal branching.
- One terminating control flow instruction.

A basic block MUST end with exactly one terminator.

Supported initial terminators:

- "br"
- "condbr"
- "ret"

A basic block MUST NOT contain instructions after its terminator.

5. Entry and Exit Blocks

Every function MUST have one entry block.

The entry block represents the beginning of the function's execution.

A function MAY have multiple return blocks.

Each return block MUST terminate with "ret".

The compiler MAY introduce a unified exit block during later transformations, provided that function semantics remain unchanged.

6. Unconditional Branching

The "br" terminator transfers execution to one target basic block.

Conceptual representation:

"br %target"

Requirements:

- The target MUST exist.
- The target MUST belong to the same function.
- The branch MUST preserve valid CFG structure.

7. Conditional Branching

The "condbr" terminator transfers execution according to a Boolean condition.

Conceptual representation:

"condbr %condition, %true_block, %false_block"

Requirements:

- The condition MUST have type "bool".
- Both targets MUST exist.
- Both targets MUST belong to the same function.
- Both execution paths MUST be represented in the CFG.

8. Source-Level Conditional Statements

SAOFARA defines `if`, `else` and `else if` as source-level conditional constructs.

Example:

"if age >= 18 { return 1; } else { return 0; }"

An `else if` chain is syntactic sugar for a nested `if` in the preceding `else` block. Conditions are evaluated in source order, exactly once, and evaluation stops after the first true condition. At most one branch body executes. The compiler MUST preserve these semantics when lowering to SAO-IR.

Conditional source constructs MAY generate multiple basic blocks.

The exact lowering strategy is an implementation decision, provided that the resulting CFG is valid.

9. Loop Representation

SAOFARA defines `while` and C-style `for` loops.

Example:

"while counter < 10 { counter = counter + 1; }"

A loop MAY be represented by:

- A loop entry or preheader block.
- A loop condition block.
- A loop body block.
- A loop exit block.

The condition block determines whether execution enters the body or exits the loop.

The body MAY branch back to the condition block.

The compiler MUST preserve the source-level loop condition and execution semantics.

A C-style `for` loop has the form `for (initializer; condition; update) { body }`. The initializer may be omitted, declare a mutable local, or be an assignment/expression statement. The condition may be omitted (equivalent to `true`). The update may be omitted. Execution order is initializer once, then condition, body, update, and repeat. The initializer binding is scoped to the loop. A `for` loop lowers to explicit CFG blocks and SSA phi nodes as required. Ownership state at the back-edge MUST be checked conservatively using the same invariants as `while` loops.

10. Loop Control Restrictions

This extension defines `for` but does not define `break`, `continue` or `goto`. Those constructs remain unsupported and MUST NOT be inferred from the presence of `for`.

11. Execution Paths

An execution path is a sequence of basic blocks connected by valid CFG edges.

The compiler MUST preserve:

- Branch conditions.
- Execution order.
- Function return behavior.
- Loop conditions.
- Reachable control flow semantics.

A compiler optimization MUST NOT introduce behavior that changes the observable semantics of the original program.

12. Reachability

A basic block is reachable if there is a valid path from the function entry block to that block.

The compiler SHOULD identify unreachable blocks.

Unreachable blocks MAY generate diagnostics or be removed during optimization.

Unreachable code detection MUST NOT change the behavior of reachable code.

13. Dominance

A block A dominates block B if every valid path from the function entry to B passes through A.

The compiler's SSA construction and validation stages MUST use a consistent dominance definition.

Dominance information MAY be computed during analysis or maintained through compiler transformations.

14. SSA Integration

The CFG MUST be compatible with the SAOFARA SSA specification.

Every SSA value MUST have one definition.

SSA definitions and uses MUST satisfy the dominance requirements.

When multiple predecessor blocks provide different values for the same logical variable, the compiler MUST use an appropriate Phi node at the merge block.

15. Phi Nodes at Merge Points

A merge point is a basic block with multiple incoming control flow edges.

A Phi node selects a value according to the predecessor block from which execution arrived.

Conceptual representation:

"%result = phi i32 [ %value_a, %block_a ], [ %value_b, %block_b ]"

Requirements:

- Every incoming value MUST have a compatible type.
- Every incoming predecessor MUST correspond to a valid CFG edge.
- Every required predecessor MUST be represented.
- Phi operands MUST follow the SSA specification.

Phi nodes MUST appear according to the ordering rules defined in "SSA_SPECIFICATION.md".

16. Return Flow

The "ret" terminator ends the current function execution.

Return values MUST match the declared function return type.

Functions returning "unit" MUST use a return without a value.

Every reachable completed execution path of a non-unit function MUST return a valid value.

The compiler MUST diagnose invalid return paths.

17. CFG Validation

The compiler's future CFG validator SHOULD verify:

1. Exactly one entry block per function.
2. Unique basic block identifiers.
3. Valid branch targets.
4. No cross-function branches.
5. Exactly one terminator per completed basic block.
6. No instructions after terminators.
7. Valid predecessor and successor relationships.
8. Valid conditional branch types.
9. Valid return types.
10. Consistency between CFG edges and Phi operands.

18. Compiler Pipeline Integration

Control flow analysis is expected to integrate with the following pipeline:

1. Parser.
2. AST construction.
3. Semantic analysis.
4. Type checking.
5. Control flow construction.
6. CFG validation.
7. SSA construction.
8. SSA validation.
9. Optimization.
10. LLVM lowering.

The final implementation MAY adjust internal pipeline ordering when technically necessary, provided that all required invariants are maintained.

19. Diagnostics

The following diagnostic identifiers are reserved for future control flow validation:

Code| Meaning
SAO-CFG-001| Missing function entry block
SAO-CFG-002| Duplicate basic block identifier
SAO-CFG-003| Invalid branch target
SAO-CFG-004| Cross-function branch
SAO-CFG-005| Missing block terminator
SAO-CFG-006| Instruction after terminator
SAO-CFG-007| Invalid conditional branch type
SAO-CFG-008| Invalid return path
SAO-CFG-009| Inconsistent CFG predecessor information
SAO-CFG-010| Invalid Phi predecessor relationship

These identifiers are reserved design entries. They do not imply that diagnostic implementations already exist.

20. Optimization Constraints

Future CFG optimizations MAY include:

- Unreachable block elimination.
- Basic block simplification.
- Branch simplification.
- Jump threading.
- Loop analysis.
- Control flow graph restructuring.

Every transformation MUST preserve program semantics.

Transformations affecting SSA MUST maintain valid definitions, uses, dominance and Phi operands.

21. LLVM Backend Compatibility

The CFG representation MUST support lowering into LLVM-compatible control flow.

The backend MUST preserve:

- Basic block structure.
- Branch conditions.
- Return behavior.
- SSA value relationships.
- Valid control flow termination.

SAO-IR remains independent of LLVM.

LLVM-specific implementation details MUST NOT become mandatory source language semantics.

22. Versioning

This document defines the initial control flow design for SAOFARA 0.1.0.

Future changes MUST preserve compatibility where possible.

Changes affecting CFG invariants, terminators, SSA integration or source-level control flow MUST be documented.

23. Implementation Status

Status: Initial Design

This document specifies intended compiler behavior and architecture.

Source-level `if`, `else`, `while`, blocks and returns are implemented in the
parser, type checker, CFG builder, validator, SSA construction and reference
interpreter. Contract checks are represented by `contracttrap` terminators and
preserved by the optimizer. The textual LLVM backend is implemented. Loop
analysis and advanced CFG optimization are not implemented.

Implementation MUST continue to be accompanied by tests and conformance checks.

---

End of Document