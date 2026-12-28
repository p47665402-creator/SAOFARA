SAOFARA Runtime Specification

Document: Runtime Specification
Language: SAOFARA
Version: 0.1.0
Status: Initial Design
Target: AI-native systems programming language

---

1. Purpose

This document defines the initial runtime architecture of SAOFARA.

The runtime is responsible for supporting the execution of compiled SAOFARA programs and providing the required execution services.

This specification describes a proposed design. It does not claim that a runtime implementation currently exists.

2. Design Principles

The SAOFARA runtime MUST follow these principles:

- Minimal runtime overhead.
- Predictable execution behavior.
- Memory safety.
- Deterministic runtime checks.
- Native system integration.
- Explicit resource management.
- Clear runtime diagnostics.
- Compatibility with AI-generated programs.

3. Runtime Architecture

The proposed runtime consists of the following components:

1. Runtime Initialization.
2. Execution Environment.
3. Memory Management Interface.
4. Runtime Safety Checks.
5. Panic and Failure Handling.
6. Operating System Interface.
7. Program Termination.

The runtime MUST remain independent of the source-level parser and semantic analyzer.

4. Runtime Initialization

A SAOFARA program MUST initialize its required runtime services before executing its entry point.

Initialization MAY include:

- Runtime state initialization.
- Required memory structures.
- Platform-specific initialization.
- Runtime configuration validation.

Initialization failures MUST prevent normal program execution.

5. Program Entry Point

A compiled SAOFARA executable MUST define a valid entry point.

The compiler and runtime MUST agree on the entry-point calling convention.

The exact source-level entry-point syntax is reserved for a future language specification.

6. Execution Environment

The execution environment represents the runtime state required by a running program.

It MAY contain:

- Runtime configuration.
- Execution metadata.
- Resource tracking information.
- Runtime diagnostic state.

The runtime MUST avoid unnecessary global mutable state.

7. Memory Management Interface

The runtime MUST support the memory model defined in "MEMORY_MODEL.md".

The runtime architecture MUST provide a clear interface for:

- Stack allocation.
- Heap allocation.
- Static storage.
- Resource cleanup.
- Allocation failure handling.

Ownership rules are enforced before runtime. The initial implementation checks
move-only `str` transfers and `&str`/`&mut str` borrow scopes during semantic
analysis. A `&str` value is observed as the referenced string; a `&mut str`
value is observed as a shared reference cell so writes update the owner. The
runtime does not create or free storage for a borrow. The runtime MUST remain
consistent with the memory-safety specification as allocation, drop and
explicit lifetimes are added.

8. Stack Management

The runtime MUST respect the platform's stack limitations.

Stack exhaustion MUST NOT result in silent memory corruption.

Where detection is supported, stack exhaustion MUST produce a controlled runtime failure.

9. Heap Management

Heap allocation MUST follow the language memory model.

The runtime MUST define behavior for:

- Allocation requests.
- Allocation failures.
- Resource release.
- Invalid allocation states.

The allocation strategy is implementation-defined until a dedicated allocator specification is approved.

10. Runtime Safety Checks

The runtime MAY provide checks for conditions that cannot be completely established at compile time.

Examples include:

- Integer overflow.
- Invalid runtime states.
- Resource exhaustion.
- Invalid memory operations.

Runtime checks MUST follow the rules defined in "NUMERIC_SEMANTICS.md" and "MEMORY_MODEL.md".

11. Arithmetic Runtime Behavior

Checked integer arithmetic MUST follow "NUMERIC_SEMANTICS.md".

If an arithmetic error cannot be established at compile time, the generated program MUST perform the required runtime check.

Floating-point behavior MUST remain consistent with the specified IEEE 754 semantics.

12. Error Handling

Runtime failures MUST follow "ERROR_HANDLING_SPECIFICATION.md".

The runtime MUST distinguish between:

- Recoverable operational errors.
- Unrecoverable execution failures.
- Internal runtime errors.

Runtime failures MUST NOT be silently ignored.

13. Panic Handling

A panic represents an unrecoverable execution failure.

The runtime MUST provide a controlled panic mechanism.

A panic MAY include:

- Error category.
- Diagnostic code.
- Source location.
- Human-readable message.

The exact panic syntax and recovery model are reserved for future language design.

14. Operating System Interface

The runtime MAY interact with operating system services.

Such interactions MUST use controlled platform interfaces.

The runtime architecture MUST account for:

- Process initialization.
- Operating system resources.
- Environment information.
- Process termination.

Direct system-call interfaces are implementation-defined.

15. Resource Management

Resources acquired during program execution SHOULD have clearly defined ownership and release behavior.

The runtime MUST support the resource management rules established by the language memory model.

Resource cleanup MUST be predictable.

16. Concurrency

The initial runtime design does not define a complete concurrency model.

Thread creation, synchronization, asynchronous execution, and task scheduling require separate specifications.

Future concurrency features MUST preserve memory safety guarantees.

17. Runtime and Compiler Integration

The compiler MUST generate executable output compatible with the selected runtime ABI.

The runtime ABI MUST define:

- Entry-point conventions.
- Calling conventions.
- Required runtime symbols.
- Error propagation conventions.
- Platform compatibility requirements.

The ABI MUST be versioned.

18. Runtime and SAO-IR

SAO-IR MUST remain independent of runtime implementation details.

Runtime-specific operations MAY be introduced through explicitly defined compiler lowering rules.

Such operations MUST preserve SAO-IR semantic guarantees.

19. Platform Support

The runtime architecture SHOULD support multiple target platforms.

Initial implementation priorities are:

- Linux x86-64.
- Linux AArch64.

Additional targets MAY be introduced later.

Platform-specific behavior MUST be documented.

20. Performance Requirements

The runtime SHOULD minimize:

- Startup overhead.
- Memory overhead.
- Unnecessary allocations.
- Runtime indirection.
- Unnecessary safety-check duplication.

Performance optimizations MUST NOT violate language semantics or memory safety.

21. Runtime Diagnostics

Runtime diagnostics MUST follow "DIAGNOSTICS.md".

Diagnostics SHOULD include:

- Stable diagnostic identifiers.
- Error severity.
- Source location when available.
- Clear explanations.
- Relevant execution context.

22. Testing Requirements

A future runtime implementation MUST include:

- Initialization tests.
- Memory management tests.
- Stack exhaustion tests.
- Heap allocation tests.
- Arithmetic safety tests.
- Runtime failure tests.
- Platform compatibility tests.
- ABI compatibility tests.

All runtime tests MUST be reproducible.

23. Security Requirements

The runtime MUST NOT intentionally introduce unsafe memory behavior.

It SHOULD minimize attack surfaces and validate externally supplied runtime configuration.

Runtime failures MUST NOT expose sensitive memory contents through diagnostics.

24. AI Agent Compatibility

Runtime diagnostics SHOULD be structured for machine consumption.

AI agents MUST be able to distinguish runtime failures from compilation failures.

Runtime execution MUST NOT be assumed safe merely because a program was generated by an AI agent.

25. Future Extensions

Future runtime specifications MAY define:

- Advanced memory allocators.
- Garbage collection, if adopted.
- Concurrency and task scheduling.
- Async execution.
- Foreign function interfaces.
- Dynamic libraries.
- Runtime profiling.
- Sandboxed execution.

These features are not part of the initial runtime implementation.

26. Compatibility Rules

The runtime MUST remain consistent with:

- "SPECIFICATION.md"
- "MEMORY_MODEL.md"
- "NUMERIC_SEMANTICS.md"
- "ERROR_HANDLING_SPECIFICATION.md"
- "COMPILER_ARCHITECTURE.md"
- "SAO_IR_SPECIFICATION.md"
- "INSTRUCTION_SET.md"

Conflicting definitions MUST be resolved through explicit specification updates.

27. Implementation Status

This document defines the initial runtime architecture.

A portable reference interpreter is implemented in `include/saofara/runtime`
and `src/runtime`. It provides values, lexical environments, global
initialization, function calls, checked integer traps, contract preconditions
and postconditions, a call-depth limit and an execution-step limit. It does not define a native ABI, allocator, garbage
collector or production execution service.

Implementation of the remaining runtime components requires separate source
code, tests and verification.

---

End of Runtime Specification