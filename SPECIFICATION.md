SAOFARA

Official Language Specification

Version: 0.1.1
Status: Initial Design
Category: AI-Native Systems Programming Language
Compiler Implementation Language: C++20

---

1. Vision and Purpose

SAOFARA is an AI-native systems programming language designed primarily for intelligent coding agents.

Its purpose is to enable AI agents and human developers to build reliable, secure, verifiable and high-performance software.

SAOFARA prioritizes:

- AI-first programming.
- Native execution performance.
- Memory safety.
- Static verification.
- Predictable language semantics.
- Human-readable code.
- Machine-readable project information.

2. Design Principles

SAOFARA follows these principles:

1. Agent-First Design: Language features must be easy for AI agents to understand and use correctly.
2. Explicit Semantics: Important operations and behaviors must be explicit.
3. Memory Safety: Safe memory management is the default.
4. Verifiable Contracts: Programs can define preconditions, postconditions and invariants.
5. Deterministic Diagnostics: Compiler errors must have stable machine-readable identifiers.
6. Controlled Unsafe Operations: Unsafe operations require explicit declarations.
7. Performance Preservation: Safety mechanisms must minimize unnecessary runtime overhead.
8. Human Auditability: Developers must be able to inspect and understand generated code.
9. Reproducible Engineering: Builds and verification processes should be reproducible.
10. No False Guarantees: Tested, analyzed and formally proven properties must be clearly distinguished.

3. Language Architecture

The planned SAOFARA compiler pipeline is:

1. Lexer
2. Parser
3. Abstract Syntax Tree (AST)
4. Semantic Analysis
5. Type Checker
6. Verification Engine
7. SAOFARA Intermediate Representation (SAO-IR)
8. Optimization Engine
9. LLVM Backend
10. Native Executable Generation

The compiler will initially be implemented in C++20.

4. Type System

The planned type system will support:

- Static typing.
- Strong type checking.
- Explicit type conversions.
- Primitive types.
- Composite types.
- Generic types.
- Algebraic data types.
- Ownership-aware types.
- Function types.
- Explicit error handling.

The type system must prioritize predictable behavior and reliable diagnostics.

5. Memory Management

SAOFARA will use a hybrid memory model.

Its planned features include:

- Safe memory management by default.
- Ownership.
- Immutable and mutable borrowing (`&str` and `&mut str` implemented).
- Lexical lifetime inference; explicit lifetime annotations are planned.
- Explicit unsafe blocks.
- Controlled low-level memory access.
- No mandatory garbage collector.

Memory safety violations must be detected whenever possible during compilation.

6. AI-Native Agent Interface

SAOFARA provides a versioned JSON/JSONL interface for coding agents.

Implemented capabilities include:

- project inspection with capabilities, types, globals, functions and symbols;
- type information for declarations and typed SAO-IR values;
- structured diagnostics with stable codes, phases, spans and suggestions;
- source analysis, validation and compilation requests;
- structured SAO-IR export;
- JSONL request-response correlation and capability discovery.

API schema export, test execution, change analysis and patch validation remain
planned. The protocol schema is
`schema/saofara-protocol-1.0.schema.json`.

7. Verification Engine

The verification engine analyzes function contracts in the 0.1.0 slice:

- `requires` preconditions and `ensures` postconditions;
- contract purity and boolean conditions;
- constant proof status: proved, runtime-checked or violated;
- runtime enforcement in the interpreter and native backend.

The verifier is planned to analyze ownership, memory safety, invariants, effect
constraints and broader static analysis results. The system must distinguish
between proven properties, runtime checks and unverified assumptions. See
`VERIFICATION_SPECIFICATION.md`.

8. Patch Validation Engine

SAOFARA will provide an agent-oriented patch validation system.

Planned operations:

1. Inspect a proposed change.
2. Analyze affected components.
3. Check dependencies.
4. Run type verification.
5. Perform static analysis.
6. Execute relevant tests.
7. Detect potential regressions.
8. Generate a structured validation report.

Validation must not automatically modify remote Git repositories.

9. Intermediate Representation

SAOFARA will define its own typed intermediate representation called SAO-IR.

SAO-IR must remain independent of LLVM.

It will support:

- Explicit types.
- Control flow.
- Memory operations.
- Function calls.
- Effect information.
- Verification metadata.
- Optimization passes.

LLVM will initially serve as the planned native code generation backend.

10. Target Platforms

The long-term platform targets are:

- Linux x86-64.
- Linux ARM64.
- Windows x86-64.
- Windows ARM64.
- macOS x86-64.
- macOS ARM64.

Actual platform support will depend on implementation and testing.

11. Interoperability

SAOFARA plans to support:

- C ABI interoperability.
- C library integration.
- Native system interfaces.
- C++ interoperability through wrappers and C interfaces initially.

12. Performance Objectives

SAOFARA aims to provide:

- Ahead-of-time compilation.
- Native machine code.
- Efficient memory management.
- Compiler optimizations.
- Low runtime overhead.
- Predictable execution behavior.

Performance claims must be supported by reproducible benchmarks.

13. AI Benchmarking

A dedicated benchmark suite will evaluate AI-generated SAOFARA programs.

Planned metrics:

- First-pass compilation success.
- Test pass rate.
- Correction accuracy.
- Regression rate.
- Unsafe operation frequency.
- Verification success.
- Token efficiency.

Comparisons with other languages must use equivalent tasks and evaluation conditions.

14. Security Model

SAOFARA will prioritize:

- Memory safety.
- Explicit unsafe operations.
- Controlled system access.
- Permission-aware agent operations.
- Dependency integrity.
- Reproducible builds.
- Auditable validation results.

15. Development Roadmap

| Phase | Objective |
| --- | --- |
| 0 | Formal language specification |
| 1 | Lexer, parser and diagnostics |
| 2 | Type system and memory model |
| 3 | AI Agent Interface |
| 4 | Contracts and verification |
| 5 | SAO-IR and LLVM backend |
| 6 | Patch Validation Engine |
| 7 | Runtime and standard library |
| 8 | Multiplatform release 1.0 |

16. Current Development Status

SAOFARA is currently in the early implementation phase.

The 0.1.0 lexer, parser, AST, semantic analyzer, type checker, contract
verifier, typed SAO-IR lowering, IR validator, IR printer, optimizer, textual
LLVM backend and reference tree-walking interpreter are implemented and tested.
The architecture and remaining features described in this document are design
objectives.

The native backend is implemented through textual LLVM IR and a host `clang`.
Function contracts are proved when constant and enforced at runtime otherwise.
Initial ownership analysis is implemented for the move-only `str` type:
explicit `move`, use-after-move rejection and ownership-state merging across
control flow. Immutable `&str` and exclusive mutable `&mut str` references are
implemented with lexical borrow checking: owners cannot be moved or assigned
while borrowed, conflicting borrows are rejected, and references cannot escape
through returns or globals. The versioned compiler protocol exports JSON/JSONL
diagnostics, inspection data, structured SAO-IR and JSONL request responses.
Explicit lifetime annotations, allocation, drop, source formatting, a production
runtime, the standard library and a complete formal verification system are not
currently claimed to exist.

17. Core Mission

SAOFARA aims to make software easier for AI agents to generate, understand, verify, optimize and maintain without sacrificing native performance or engineering discipline.

---

Project: SAOFARA
Specification: 0.1.0
License: To be determined
Repository: p47665402-creator/SAOFARA