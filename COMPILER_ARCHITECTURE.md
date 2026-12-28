SAOFARA

Official Compiler Architecture Specification

Version: 0.1.1
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the initial architecture of the SAOFARA compiler.

The compiler is designed to transform SAOFARA source code into native executable output through a sequence of explicit and verifiable compilation stages.

The architecture prioritizes correctness, deterministic behavior, modularity, security and compatibility with AI-assisted development.

---

2. Architectural Principles

The compiler must follow these principles:

1. Modular architecture.
2. Explicit compilation stages.
3. Strict separation of responsibilities.
4. Deterministic compilation behavior.
5. Structured diagnostics.
6. Verifiable intermediate representations.
7. Memory-safe compiler implementation.
8. Native code generation.
9. Reproducible builds.
10. Extensibility without unnecessary architectural complexity.

Each stage must have clearly defined inputs, outputs and failure conditions.

---

3. Compilation Pipeline

The initial compilation pipeline is:

SAOFARA SOURCE
      |
      v
   LEXER
      |
      v
   TOKENS
      |
      v
   PARSER
      |
      v
     AST
      |
      v
SEMANTIC ANALYZER
      |
      v
  TYPE CHECKER
      |
      v
VERIFICATION ENGINE
      |
      v
     SAO-IR
      |
      v
   OPTIMIZER
      |
      v
 LLVM BACKEND
      |
      v
 NATIVE OUTPUT

Each stage must validate its input before passing data to the next stage.

The compiler driver also exposes a machine protocol side channel. It serializes
diagnostics, inspection data and typed SAO-IR as JSON, and can serve JSONL
requests without changing the semantic pipeline. Human-readable output remains
the default. The protocol layer never replaces semantic analysis or IR
validation; it reports their results.

A failed mandatory stage must prevent invalid output from being generated.

3.1 Implemented reference pipeline

Version 0.1.0 currently implements this subset:

SAOFARA SOURCE -> LEXER -> TOKENS -> PARSER -> AST
-> SEMANTIC ANALYZER -> TYPE CHECKER -> OWNERSHIP CHECKER
-> CONTRACT VERIFIER
-> SAO-IR LOWERING -> SAO-IR VALIDATOR -> SAO-IR OPTIMIZER -> VALIDATOR
-> TEXTUAL IR / LLVM IR / NATIVE OBJECT OR EXECUTABLE

The reference interpreter remains the executable specification used to
validate the front end and the numeric, scope and control-flow rules. The
textual LLVM backend and its native differential tests are implemented. The
contract verifier classifies each `requires`/`ensures` clause as proved,
runtime-checked or violated. Ownership analysis for the move-only `str` type and
`&str`/`&mut str` borrow checking are implemented in the semantic analyzer.
Explicit lifetime annotations are not implemented; lifetimes are lexically
inferred.

---

4. Lexer

The lexer converts source text into a sequence of tokens.

Responsibilities:

- Recognize keywords.
- Recognize identifiers.
- Recognize numeric literals.
- Recognize string literals.
- Recognize operators.
- Recognize punctuation.
- Track source locations.
- Detect invalid lexical sequences.

Output:

A token stream containing token kinds, values and source locations.

The lexer must follow "GRAMMAR.md".

---

5. Parser

The parser converts the token stream into an Abstract Syntax Tree.

Responsibilities:

- Parse declarations.
- Parse function definitions.
- Parse expressions.
- Parse statements.
- Parse conditional structures.
- Parse loops.
- Parse return statements.
- Detect syntax errors.

Output:

An AST representing the program structure.

The parser must reject invalid syntax and produce structured diagnostics.

---

6. Abstract Syntax Tree

The AST represents the structure of a SAOFARA program.

It must represent:

- Functions.
- Parameters.
- Variable declarations.
- Assignments.
- Expressions.
- Conditional statements.
- Loops.
- Function calls.
- Return statements.
- Type annotations.

AST nodes should preserve relevant source locations.

The AST must remain independent of LLVM-specific structures.

---

7. Semantic Analyzer

The semantic analyzer validates program meaning.

Responsibilities:

- Identifier resolution.
- Scope validation.
- Declaration checking.
- Duplicate declaration detection.
- Function validation.
- Return-path validation.
- Control-flow validation.
- Semantic rule enforcement.

It must follow "SEMANTIC_RULES.md".

Output:

A semantically validated AST or structured diagnostics.

---

8. Type Checker

The type checker verifies that expressions and operations respect the official type system.

Responsibilities:

- Validate variable types.
- Validate function parameter types.
- Validate return types.
- Validate expression types.
- Validate operator compatibility.
- Validate boolean conditions.
- Reject unsupported implicit conversions.

It must follow "TYPE_SYSTEM.md".

Numeric operations must follow "NUMERIC_SEMANTICS.md".

---

9. Verification Engine

The verification engine evaluates additional correctness and safety properties.

Its implemented responsibilities include:

- Type-checking of `requires` and `ensures` clauses.
- Rejection of calls, moves and non-boolean expressions in contracts.
- Classification of each clause as proved, runtime-checked or violated.
- Reporting proof status through `saofara verify FILE`.

Implemented ownership responsibilities:

- Copyability checks for primitive types.
- Explicit `move` validation.
- Use-after-move detection.
- Ownership-state merging across branches and loops.
- Rejection of moves from globals and inside contracts.
- Immutable `&str` and exclusive `&mut str` borrow scopes, including rejection
  of conflicting borrows, moves and assignments while borrowed, and escaping
  references.
- Writes through `&mut str` in the interpreter, SAO-IR and native backend.

Its planned responsibilities include:

- Memory safety checks.
- Explicit lifetime annotations.
- Resource safety checks beyond lexical borrows.
- Control-flow verification.
- Detection of invalid operations.

It must follow the applicable rules in "MEMORY_MODEL.md" and
"VERIFICATION_SPECIFICATION.md".

The verification engine must distinguish between properties that are fully verified and properties that remain unsupported.

A successful compilation must not imply guarantees that the implemented verification system cannot establish.

---

10. SAO-IR

SAO-IR is the proprietary intermediate representation of SAOFARA.

It separates language semantics from machine-specific code generation.

Its objectives include:

- Explicit operations.
- Well-defined control flow.
- Typed values.
- Predictable data representation.
- Verifiable transformations.
- Efficient optimization.
- Compatibility with multiple backend targets.

SAO-IR must not depend directly on LLVM internal structures.

Its instruction set, type system and serialization format require a separate specification.

### 10.1 Implemented SAO-IR core

The repository now implements a typed SAO-IR core:

- modules, functions, basic blocks, values, instructions and terminators;
- typed constants, unary and binary operations, comparisons and logical
  operations;
- direct calls, global loads and global stores;
- branch, conditional branch, contract trap, return and unreachable
  terminators;
- SSA values for locals and parameters, with phi nodes for `if` and `while`
  merges;
- source-order global initialization in a synthetic initialization function;
- CFG, type, phi-consistency and dominance validation;
- deterministic textual IR output through `saofara --dump-ir FILE`;
- an optimizer with constant folding, copy propagation, common-subexpression
  elimination, CFG simplification, dead-block elimination and dead-instruction
  elimination, exposed through `saofara --dump-ir-opt FILE`;
- a textual LLVM backend with checked integer helpers, runtime traps, global
  initialization and native object/executable emission.

The IR is independent of LLVM. Binary serialization remains future work.

---

11. Optimizer

The optimizer improves generated intermediate representation.

Planned optimizations include:

- Constant folding.
- Dead code elimination.
- Common subexpression elimination.
- Control-flow simplification.
- Redundant operation elimination.
- Safe arithmetic simplification.

Every optimization must preserve observable program semantics.

Optimizations must respect numeric behavior defined in "NUMERIC_SEMANTICS.md".

---

12. LLVM Backend

The LLVM backend translates optimized SAO-IR into textual LLVM intermediate
representation. A host `clang` then produces an object file or executable.

Responsibilities:

- Map SAO-IR types to LLVM types.
- Translate operations to direct LLVM instructions or checked runtime helpers.
- Generate control flow, function definitions, calls and phi nodes.
- Initialize globals before the exported `@main` wrapper.
- Report overflow, underflow, division, remainder and uninitialized-global
  traps.
- Preserve the reference interpreter's observable behavior.
- Produce object and executable output through the host toolchain.

LLVM is the initial backend technology. The backend is enabled with
`SAOFARA_ENABLE_LLVM=ON`. The full contract is in
`NATIVE_BACKEND_SPECIFICATION.md`.

The architecture must keep SAO-IR independent from LLVM to allow future backend alternatives.

---

13. Diagnostics Integration

All compiler stages must use the centralized diagnostic model.

Diagnostics must include:

- Stable diagnostic identifier.
- Severity.
- Message.
- Compilation phase.
- Source location.
- Explanation when available.

The implementation must follow "DIAGNOSTICS.md".

The diagnostic system must support machine-readable output for AI agents.

---

14. AI Agent Integration

The compiler must eventually expose operations compatible with "AI_AGENT_INTERFACE.md".

The planned operations include:

- Analyze source code.
- Validate programs.
- Compile programs.
- Retrieve diagnostics.
- Inspect language capabilities.
- Format source code.

The interface must clearly distinguish implemented features from planned features.

AI agents must not be allowed unrestricted execution access through the compiler interface.

---

15. Compiler Error Handling

Compilation failures must be represented through structured results.

A failed stage must not silently continue with invalid intermediate data.

Internal compiler errors must be distinguishable from source-code errors.

Compiler crashes must not be treated as successful compilation.

The compiler must provide reproducible failure information wherever possible.

---

16. Build and Output Management

The compiler must eventually support:

- Source compilation.
- Object file generation.
- Native executable generation.
- Target architecture selection.
- Build configuration.
- Diagnostic output.
- Reproducible build metadata.

The exact command-line interface and build configuration format require separate specifications.

---

17. Testing Strategy

Each compiler stage must have independent tests.

Required test categories include:

1. Lexer unit tests.
2. Parser unit tests.
3. AST construction tests.
4. Semantic analysis tests.
5. Type checker tests.
6. Verification tests.
7. SAO-IR validation tests.
8. Optimizer correctness tests.
9. LLVM backend tests.
10. End-to-end compilation tests.
11. Diagnostic regression tests.
12. AI interface integration tests.

The compiler must also include invalid-program tests.

---

18. Implementation Language

The initial compiler implementation is planned in C++20.

The implementation should use:

- Modular components.
- Explicit ownership of compiler data.
- RAII for resource management.
- Strict warning configurations.
- Automated tests.
- Continuous integration.

C++20 is an implementation choice and does not define SAOFARA language semantics.

---

19. Implementation Status

This document defines the initial compiler architecture.

The lexer, recursive-descent parser, AST, semantic analyzer, type checker,
move-ownership checker, constant folder, typed SAO-IR, SSA lowering for locals,
IR validator, textual IR printer, optimizer, textual LLVM backend, reference
tree-walking interpreter and machine-readable protocol layer are implemented in
C++20. They have unit tests, CLI integration tests, differential interpreter
tests, native differential tests, protocol schema fixtures and stable
diagnostics.

Explicit lifetime annotations, modules, the standard library, the package
manager and source formatting are not implemented. Immutable `&str` and mutable
`&mut str` borrowing are implemented and checked in the semantic analyzer.

All remaining components require independent technical specifications,
implementation and validation.

---

20. Future Design Work

Future specifications must define:

1. Lexer token model.
2. Parser architecture.
3. AST schema.
4. Semantic analysis contracts.
5. Type checker architecture.
6. Verification engine design.
7. SAO-IR specification.
8. Optimization rules.
9. LLVM lowering rules.
10. Source formatter and patch protocol.
11. Compiler service architecture and cancellation.
12. Compiler testing framework expansion.

---

Project: SAOFARA
Document: Official Compiler Architecture Specification
Version: 0.1.1
Status: Partially Implemented
Repository: p47665402-creator/SAOFARA