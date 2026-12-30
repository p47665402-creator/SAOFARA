# SAOFARA Runtime Architecture Proposal

Status: Proposal for engineering review
Baseline: `main` at `a1ac3a95684882c186f0f3e34ace82626cecf937`
Scope: Runtime subsystem boundaries and implementation sequence

This document is an architectural proposal. It does not change SAOFARA language
semantics, define new syntax, select an allocator, standardize a native ABI, or
claim that the proposed runtime services are implemented. Those decisions must
be made in their relevant specifications before implementation.

## 1. Current implementation

The current runtime is a reference tree-walking interpreter:

- `Interpreter` consumes mutable AST expressions and statements directly.
- `Value` is a tagged aggregate containing scalar, string, reference, tuple,
  array, struct and enum storage fields.
- Lexical environments, global initialization, function dispatch, checked
  arithmetic, contracts and execution limits are implemented in
  `src/runtime/interpreter.cpp`.
- The LLVM backend emits native code from SAO-IR and uses generated checked
  helpers. It is not linked to a standalone SAOFARA runtime library.

The interpreter is valuable as a semantic oracle. It should remain available
for differential testing, rather than being treated as the final native runtime.

## 2. Architectural objectives

The runtime architecture should:

1. Keep source AST and semantic-analyzer types out of the runtime core.
2. Keep SAO-IR independent of allocator, operating-system and ABI details.
3. Separate language execution semantics from host-platform services.
4. Make resource lifetime and cleanup explicit before adding owning aggregates.
5. Give interpreter and native execution consistent observable failure
   behavior.
6. Permit additional backends and host platforms without duplicating language
   semantics.
7. Keep the minimum runtime path small; optional services must not become
   mandatory dependencies of every program.

## 3. Proposed layers

### 3.1 Reference interpreter adapter

Responsibilities:

- Preserve the existing AST interpreter as a reference implementation.
- Translate its execution events and failures into the shared runtime result
  model where practical.
- Keep AST traversal and source-language compatibility logic in this adapter.

It must not become a dependency of the native runtime core.

### 3.2 Runtime core

Responsibilities:

- Runtime value and type-independent storage primitives.
- Execution context and per-invocation state.
- Call-frame and local-slot lifecycle.
- Runtime failure representation and propagation boundary.
- Deterministic cleanup coordination.

The core must not include AST nodes, lexer tokens, semantic-analyzer classes,
LLVM headers or platform-specific system headers in its public interfaces.

The existing `Value` representation should not be moved wholesale into a
public ABI. First define invariants for value ownership, references, aggregate
layout and destruction; then split representations only where those
invariants require it.

### 3.3 Memory and resource services

Responsibilities:

- Storage-provider interface for stack-like, static and dynamic storage.
- Allocation failure reporting.
- Ownership transfer and deterministic destruction integration.
- Resource registration and cleanup on normal return and failure paths.

The interface must not prescribe a particular allocator. Allocation strategy,
string representation, object layout and drop ordering require decisions in
the memory model and dedicated specifications before implementation.

### 3.4 Execution services

Optional services may include:

- Checked arithmetic and runtime traps.
- Contract enforcement.
- Process/environment access.
- Input/output and filesystem access.
- Time and other host capabilities.
- Future task and synchronization services.

Each service should have a narrow interface and explicit capability boundary.
The core must not gain ambient unrestricted access to the host operating
system merely because one service needs it.

### 3.5 Platform layer

Platform-specific code should implement small host interfaces behind
compile-time platform selection. Platform details must not leak into language
value semantics or SAO-IR.

Initial host support must be described separately from future target support.
Android/Termux and 32-bit ARM remain unvalidated by a dedicated CI runner.

## 4. Compiler and backend boundary

The intended dependency direction is:

```text
Source -> Front end -> Typed SAO-IR -> Optimizer -> Backend
                                  |
                                  +-> Interpreter adapter (reference oracle)

Native executable -> generated entry point -> Runtime core
                                         |-> memory/resource services
                                         |-> optional execution services
                                         |-> platform layer
```

SAO-IR describes language operations and control flow. It must not name
allocator implementations, operating-system handles, platform threads or
runtime-private object layouts.

The backend owns lowering from validated SAO-IR to the selected runtime
calling convention. The runtime ABI, if introduced, must be versioned and
specified independently of the source grammar.

## 5. Failure and cleanup model

Before adding destructors, heap allocation or recoverable errors, specify:

- Which failures are recoverable and which terminate the current execution.
- The exact cleanup guarantees for normal return, early return and failure.
- Whether cleanup itself may fail and how multiple failures are reported.
- How runtime failures preserve stable diagnostic identifiers and source
  locations.
- Which runtime checks are compiler-generated and which are runtime services.

No exception, panic, `Result` or error-propagation syntax is introduced by
this proposal.

## 6. Audit findings requiring follow-up

The following are concrete observations from the current implementation, not
claims that the language already exposes a user-visible defect:

1. `Interpreter::call_function` increments `call_depth_` and pushes a scope,
   but restores both only on its normal/return-signal path. A
   `RuntimeFailure` raised while checking a precondition, executing the body
   or checking a postcondition bypasses that local restoration. The current
   `run()` catches the failure and terminates that invocation; nevertheless,
   the lifecycle is not exception-safe if interpreter reuse or nested
   recovery is later introduced.
2. `execute_block` pushes a lexical scope and pops it only after normal block
   completion. A return signal or runtime failure bypasses the pop. This is
   another reason to introduce a scope guard or explicit frame lifecycle before
   adding cleanup semantics.
3. `Interpreter::run` does not visibly establish a fresh-run invariant for
   all mutable execution state (step count, call depth, scopes and global
   initialization). The API should either document one-shot use or reset state
   and test repeated invocation before reuse is supported.
4. `Value` combines all payload representations in one struct. This is
   straightforward for the current reference interpreter but makes ownership,
   object layout and destruction invariants harder to express as the runtime
   grows. Do not replace it until those invariants and migration tests exist.
5. The native backend currently generates checked helpers in emitted LLVM
   text. A shared runtime library is not yet an implemented dependency.
   Consolidation should wait until the runtime ABI and linkage model are
   specified; duplicating helpers and introducing a runtime dependency are
   both architectural trade-offs to measure.

These findings should be addressed in isolated implementation changes with
regression tests. This proposal does not silently change their behavior.

## 7. Recommended implementation sequence

1. **R0 — Define contracts:** document execution context, frame lifecycle,
   failure categories, cleanup guarantees and ownership boundaries. No
   allocator or ABI selection yet.
2. **R1 — Make the reference interpreter lifecycle-safe:** use scope/frame
   guards or an equivalent explicit lifecycle; define and test one-shot versus
   reusable interpreter behavior. Preserve all existing language behavior.
3. **R2 — Separate runtime-neutral value semantics:** introduce tests and
   internal abstractions for value ownership, references and aggregate
   invariants. Keep AST-specific evaluation in the interpreter adapter.
4. **R3 — Define the native runtime ABI:** only after entry-point, calling
   convention, trap, string and ownership semantics are agreed and specified.
5. **R4 — Implement memory/resource services:** allocator and deterministic
   cleanup after the memory model and drop rules are approved.
6. **R5 — Add optional host services:** capabilities, I/O, filesystem and
   process services behind narrow interfaces.
7. **R6 — Add concurrency only after its memory model:** thread/task APIs,
   synchronization and memory ordering require a separate design and tests.

Each stage should be independently reviewable and must preserve differential
agreement between the reference interpreter and native execution wherever both
support the feature.

## 8. Validation gates

Every implementation stage must include:

- Unit tests for success, failure and boundary conditions.
- Cleanup tests for normal return, nested return and runtime failure.
- Differential interpreter/native tests when native behavior is affected.
- CTest, warnings-as-errors and ASan/UBSan configurations.
- LLVM-enabled tests when backend or ABI integration is affected.
- Fuzzing for parsers, value decoding and externally supplied runtime inputs
  where applicable.
- Explicitly reported platform coverage; do not infer Android/Termux support
  from Linux CI.

## 9. Decisions intentionally left open

The following are not selected by this proposal:

- Allocator strategy (system allocator, arenas, pools or alternatives).
- String representation and ownership layout.
- Drop order and destructor restrictions.
- Runtime ABI version, symbol naming and static/dynamic linkage.
- Error values, panic/recovery syntax and propagation semantics.
- Threading, async execution, scheduler and memory ordering.
- Capability and permission model for host services.

These require explicit decisions in the relevant language and runtime
specifications. Implementation must not choose them implicitly.
