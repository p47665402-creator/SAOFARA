# SAOFARA Roadmap

Status: active
Baseline: SAOFARA 0.1.0
Last updated: 2027-01-02

## Engineering Workstream A — Architecture and Design

This workstream tracks internal architecture and build-system refactoring. Its
completion does not imply that the language milestones M1–M16 are complete.

| ID | Scope | Status | Evidence |
| --- | --- | --- | --- |
| A1 | Decouple SAO-IR from AST and lexer token types | Done | PRs #33–#34 |
| A2 | Modularize semantic analysis by responsibility | Done | PRs #35–#36, #52–#53, #61 |
| A3 | Decouple the LLVM backend interface from sandbox implementation details | Done | PR #37 |
| A4 | Split CLI parsing, dispatch, diagnostics, frontend, machine and native commands | Done | PRs #40, #55–#60 |
| A5 | Separate Windows and Unix sandbox implementations | Done | PRs #42–#43 |
| A6 | Modularize CMake options, targets and test registration; audit target dependencies and configuration gates | Done | PR #51; reviewed against the seven-job CI matrix |

A2 keeps the SemanticAnalyzer class interface centralized while its method
implementations are separated into dedicated translation units. A6 is validated
by the configured Linux, Windows/MSVC, LLVM, warnings-as-errors, sanitizer and
fuzzing CI jobs. Android/Termux is not a dedicated CI runner and is not claimed
as independently validated by this workstream.

## 1. How To Read This Roadmap

This document is the single source of truth for remaining work. It covers the
language, compiler, runtime, standard library, tooling, packaging and release
engineering.

Legend:

- **Done**: implemented, documented and covered by automated tests.
- **Partial**: usable subset implemented; the remaining scope is listed.
- **Planned**: designed or specified, but not implemented.
- **Decision required**: blocked on a language or engineering decision.

Release numbers are planning targets, not delivery commitments. A milestone is
complete only when every item in section 9 is satisfied.

## 2. Current Baseline (0.1.0)

Implemented and covered by CTest:

- lexer, parser and AST for the complete 0.1.0 grammar;
- semantic analyzer and static type checker for primitive types;
- checked integer arithmetic, IEEE 754 floating-point semantics and constant
  folding;
- globals, scopes, shadowing, recursion, runtime traps, call-depth and
  execution-step limits;
- function contracts with `requires`, `ensures`, `result`, proof-status
  reporting, interpreter enforcement and native enforcement;
- move-only `str` ownership with explicit `move`, use-after-move rejection,
  copyability rules and ownership merging across branches and loops;
- immutable `&str` and exclusive mutable `&mut str` references with lexical
  borrow checking, including rejection of conflicting borrows, moves,
  assignments, reference rebinding and escaping references;
- mutable writes through `&mut str` in the interpreter, SAO-IR and native
  backend;
- typed SAO-IR lowering, SSA locals, phi nodes, validation, printing and
  initial optimization;
- textual LLVM backend behind `SAOFARA_ENABLE_LLVM`, native execution,
  object/executable emission and differential tests;
- reference tree-walking interpreter;
- CLI commands `check`, `verify`, `run`, `inspect`, `capabilities`,
  `--dump-tokens`, `--dump-ast`, `--dump-ir`, `--dump-ir-opt`, `--emit-llvm`,
  `--emit-object`, `--emit-exe` and `--run-native`;
- versioned machine-readable protocol with JSON/JSONL diagnostics, program
  inspection, structured SAO-IR export and JSONL request transport;
- stable diagnostics, protocol schema fixtures, CLI fixtures, GitHub Actions
  CI, `-Werror` builds and ASan/UBSan builds.

The reference interpreter remains the semantic oracle. The native backend must
match its observable behavior.

## 3. Remaining Work At A Glance

| Area | Available now | Still missing | Target |
| --- | --- | --- | --- |
| Memory safety | move-only `str`, `&str`, `&mut str`, lexical lifetimes | explicit lifetimes, allocation, drop, unsafe blocks, raw pointers | M4, M10 |
| Data types | primitives, tuples, arrays, structs, enum declarations, enum construction and exhaustive `match` across interpreter, SAO-IR and LLVM/native | function types, move-only aggregate payloads and struct field assignment | M6, M7, M10 |
| Abstraction | functions, contracts, deterministic local type inference, numeric `as` in AST/interpreter; checked numeric casts implemented in PR #114 pending CI | generics, traits, function values, compile-time evaluation; native conversion support not accepted until CI passes | M7 |
| Program structure | single translation unit | modules, imports, visibility, modular compilation, module cache | M8 |
| Errors and effects | traps, contracts | error values, propagation, recovery, panic policy, effects, async | M9 |
| Runtime | reference interpreter | native ABI, allocator, drop, resource cleanup, panic runtime, concurrency | M10 |
| Interoperability | none | C ABI/FFI, system interfaces, dynamic libraries | M10 |
| Standard library | none | core, string, math, collections, io, filesystem, system, time, concurrency | M11 |
| Packaging | none | manifests, resolver, lockfile, registry, signatures, cache, workspaces | M12 |
| AI-native interface | text CLI, JSON/JSONL diagnostics, inspect, structured IR export, JSONL transport | source formatter, patch validation, source maps, richer protocol actions | M5, M13 |
| Tooling | CMake/CTest/CI | formatter, linter, LSP, editor integration, docs generation, benchmarks | M13 |
| Verification | constant contract proofs | invariants, interprocedural proofs, ownership/effect verification, proof certificates | M14 |
| Security | memory-safety subset | unsafe audit, capabilities, permissions, dependency integrity, fuzzing, security suite | M14 |
| Optimizer | folding, DCE, copy propagation, CSE, CFG cleanup | alias/escape analysis, loops, inlining, vectorization, interprocedural, LTO, PGO | M15 |
| Backend | Linux host via textual LLVM and `clang` | debug info, target selection, assembly output, linker control, ARM64, Windows, macOS | M15 |
| Release engineering | CMake builds, CI | versioning infrastructure, compatibility gates, deprecation, migration, channels, EOL | M16 |
| Testing | unit, CLI, differential, sanitizers | property tests, fuzzing, lifetime/dangling corpus, performance, AI evaluation, reporting | Cross-cutting |
| Documentation | specifications and status sections | formatter guide, package/registry docs, migration guides, complete status reconciliation | Cross-cutting |

## 4. Milestone Map

| Release | Milestone | Theme | Depends on |
| --- | --- | --- | --- |
| 0.2 | M4 | Complete borrowing and lifetime safety | M1-M3 |
| 0.2 | M5 | Machine-readable compiler protocol | M4 diagnostics surface |
| 0.3 | M6 | Composite data types and pattern matching | M4 |
| 0.4 | M7 | Generics, traits, inference and conversions | M6 |
| 0.4 | M8 | Modules, imports and modular compilation | M6, M7 |
| 0.5 | M9 | Error handling, effects and async model | M6-M8 |
| 0.6 | M10 | Allocation, drop, unsafe code, FFI and native ABI | M4, M6, M9 |
| 0.7 | M11 | Standard library | M8-M10 |
| 0.8 | M12 | Package manager, versioning and reproducible builds | M8, M11 |
| 0.8 | M13 | AI-native tooling and patch validation | M5, M8, M12 |
| 0.9 | M14 | Advanced verification and security hardening | M7, M10, M13 |
| 1.0-rc | M15 | Advanced optimization, backends and platform support | M6-M11 |
| 1.0 | M16 | Release engineering and 1.0 conformance | All milestones |

M5 may run in parallel with M4 because it consumes the existing diagnostic
surface. M12 and M13 may overlap after the module and standard-library
interfaces stabilize.

## 5. Detailed Milestones

### M4. Complete Borrowing and Lifetime Safety

Status: done for the 0.1.0 string memory-safety subset. Immutable `&str` and
exclusive mutable `&mut str` references are implemented with lexical lifetime
inference, diagnostics, interpreter support, SAO-IR lowering and native code.
Explicit lifetime annotations are not adopted; references are lexically scoped
and non-escaping. Allocation, drop, unsafe code and raw pointers remain in M10.

Goal: finish the memory-safety model promised for safe code.

Scope:

- mutable references (`&mut`) with exclusive access and no aliasing;
- rules for borrowing, moving, assigning, returning and passing references;
- lifetime inference for locals, parameters, calls and branch merges;
- explicit lifetime annotation design, if the annotation syntax is adopted;
- rejection of dangling references, escaping references and conflicting
  borrows;
- borrow-aware control-flow merging, including loops and conditional paths;
- borrow rules for globals and function contracts;
- diagnostics `SAO-OWN-013` and later, with stable explanations;
- tests for valid borrows, conflicting borrows, moves while borrowed,
  assignment while borrowed, lifetime violations, use-after-free and
  double-free categories;
- interpreter and native differential coverage for accepted programs.

Prerequisite engineering:

- replace or extend the current name-keyed borrow counters with scoped borrow
  records suitable for alias and exclusivity analysis;
- define how references interact with drop and with non-scalar values before
  M10.

Exit criteria:

- safe programs cannot create aliasing mutable borrows;
- no accepted program can observe a reference after its owner is invalidated;
- every rejected case has a stable diagnostic and a negative test;
- `&mut` and lifetime rules are documented in `GRAMMAR`, `TYPE_SYSTEM`,
  `MEMORY_MODEL`, `MEMORY_SAFETY_SPECIFICATION`, `SAO_IR_SPECIFICATION` and
  `DIAGNOSTICS`;
- normal, `-Werror`, ASan/UBSan, LLVM and LLVM-native suites pass.

### M5. Machine-Readable Compiler Protocol

Status: done for protocol 1.0. JSON and JSONL diagnostics, program inspection,
structured SAO-IR export, capabilities and the local JSONL request transport are
implemented and covered by unit, schema-fixture and CLI compatibility tests.
The `format` operation is recognized but returns `SAO-AGENT-005` until the
source formatter is implemented in M13.

Goal: expose diagnostics, types, IR and compiler capabilities to agents and
tools without scraping human text.

Scope:

- `--diagnostics-format=json` and JSONL streaming;
- stable schema for code, severity, phase, message, explanation, spans,
  related locations and correction suggestions;
- protocol version, language version and request identifier in every message;
- machine-readable `inspect` output for symbols, types, functions, globals and
  capabilities;
- structured IR and type-information export;
- deterministic ordering and stable source spans;
- local JSONL request/response transport for `analyze`, `check`, `compile`,
  `validate`, `diagnostics`, `verify`, `inspect` and `format` requests;
- schema fixtures and compatibility tests.

Exit criteria:

- every existing diagnostic has a JSON representation;
- a consumer can parse diagnostics without parsing prose;
- human output remains unchanged by default;
- protocol schema is versioned and documented;
- no output contains unstable pointers, addresses or timestamps.

Implementation notes:

- protocol version `1.0`, independent of language version `0.1.0`;
- every diagnostic and response carries protocol, language and request
  identifiers;
- `schema/saofara-protocol-1.0.schema.json` is the compatibility contract;
- `tests/protocol/requests.jsonl` and `responses.jsonl` lock down the transport
  format;
- `check` and `verify` expose the CLI analysis and contract surfaces through the
  same transport;
- `format` remains a structured unsupported-operation response.

### M6. Composite Data Types and Pattern Matching

Status: done for the current 0.3 language scope. Tuples, fixed-size arrays and
nominal structs are implemented across the reference interpreter, SAO-IR and
LLVM, with copy-only aggregate components. Enum declarations, variant
construction, nested pattern checking and exhaustive `match` execution are
implemented. SAO-IR carries enum metadata, validates enum instructions and
lowers recursive match patterns into guarded tag tests, payload extraction,
branches and `phi` merges. The test IR evaluator executes enum construction,
tag reads, checked payload extraction and match control flow. The LLVM backend
emits enum values and native match branches. Differential tests compare the
interpreter and native backend for nested patterns and enum variants; IR tests
also compare unoptimized and optimized execution against the interpreter.

The current value model intentionally limits enum payloads and aggregate
components to copyable values. Move-only aggregate payloads, recursive owning
enum layouts, allocation and destructor/drop behavior remain in M10. Struct
field assignment remains deferred; whole-local-struct reassignment is supported.

Goal: provide composite values and exhaustive pattern matching while preserving
ownership and borrow guarantees.

Scope:

- ~~tuples and tuple types~~ (implemented: nested tuples, copy-only elements
  and zero-based field extraction);
- ~~fixed-size arrays, indexing and bounds behavior~~ (implemented: nested
  arrays, copy-only elements, static constant bounds checks and runtime traps;
  iteration uses `while` loops);
- ~~structures, field access and construction~~ (implemented: nominal structs,
  named-field construction, nested field access, copy-only fields and
  whole-local-struct reassignment; field assignment remains deferred);
- ~~enum declarations, variant construction and semantic validation~~
  (implemented for copyable payload types);
- ~~`match` parsing, nested patterns, bindings, exhaustiveness and reachability
  checks~~ (implemented);
- ~~reference-interpreter execution of enum construction and `match`~~
  (implemented);
- ~~SAO-IR enum metadata, construction, tag/payload extraction and recursive
  match CFG lowering~~ (implemented with guarded payload extraction and `phi`
  result merges);
- ~~IR validation and test evaluation for enum instructions and match control
  flow~~ (implemented, including checked tag mismatch traps);
- ~~LLVM enum representation and lowering for construction, payload extraction
  and match branches~~ (implemented);
- ~~native/interpreter and unoptimized/optimized IR differential tests~~
  (implemented for enum payloads, nested patterns and variant paths);
- ~~aggregate values in SAO-IR~~ (implemented as `tuple`, `extract`, `array`,
  `array.get`, `struct` and `field`);
- ~~aggregate lowering to LLVM and the reference interpreter~~ (implemented
  for tuples, arrays and structs);
- ~~layout, copy and move rules for the supported aggregate subset~~
  (implemented: accepted aggregate components are copyable);
- destructor/drop interactions, move-only payloads and recursive owning enum
  layouts deferred to M10;
- struct field assignment deferred beyond the current M6 subset.

Exit criteria:

- aggregates are typed and their supported copy semantics are explicit;
- pattern matching is exhaustive or rejected;
- IR validation covers aggregate and enum operations;
- native and interpreter results match on the enum/match conformance tests;
- grammar, type system, memory model, IR and diagnostics describe the
  implemented behavior and its explicit limitations.
### M7. Generics, Traits, Inference and Conversions

Status: in progress. Deterministic local initializer-based type inference is implemented and covered by semantic conformance tests. Explicit numeric `as` conversions have AST/parser, semantic constant checks and AST-interpreter support. The checked `NumericCast` SAO-IR operation, IR evaluator, JSON protocol export and LLVM lowering are implemented on PR #114; the PR is still draft and its required CI jobs have not completed, so end-to-end native support is not yet marked done. Generic function phase 1 is specified in `GENERIC_FUNCTIONS_SPECIFICATION.md` (inferred/explicit type arguments and deterministic monomorphization); parser and compiler implementation remain pending. Generic types, traits, function values and general compile-time evaluation remain planned.

Goal: support reusable abstractions without weakening static checking.

Scope:

- local type inference, with explicit annotations remaining authoritative;
- generic functions, generic types and monomorphization;
- trait or interface declarations and implementations;
- trait bounds and static dispatch;
- dynamic dispatch design if required by the standard library;
- function types and callable values;
- checked numeric conversions end-to-end through SAO-IR and native lowering;
- compile-time constant evaluation for types and constants;
- IR representation for generic instantiations and trait dispatch;
- diagnostics for inference ambiguity, bound failures and conversion errors.

Exit criteria:

- generic code is monomorphized or otherwise lowered without runtime type
  erasure surprises;
- ambiguous inference is rejected;
- trait resolution is deterministic;
- native and interpreter behavior match;
- abstract syntax, type rules, diagnostics and tests are specified.

### M8. Modules, Imports and Modular Compilation

Status: planned. `MODULE_SYSTEM_SPECIFICATION.md` is a design document.

Goal: compile programs across files without losing determinism or safety.

Scope:

- module declarations, imports, exports and visibility;
- multi-file parsing and name resolution;
- module dependency graph and cycle rejection;
- public/private interface representation;
- compiled module metadata and module cache;
- incremental and parallel compilation safety;
- deterministic symbol names and source maps across modules;
- module-specific diagnostics, including reserved `SAO-MOD-*` categories;
- build integration for source roots and module search paths.

Exit criteria:

- multi-file programs compile deterministically;
- private symbols cannot be accessed across module boundaries;
- cycles are rejected with stable diagnostics;
- module metadata is reproducible;
- single-file 0.1.0 programs remain source-compatible.

### M9. Error Handling, Effects and Async Model

Status: planned. `ERROR_HANDLING_SPECIFICATION.md` is a design document.

Goal: make failure and side effects explicit and representable in the IR.

Scope:

- error values and result-like types;
- propagation syntax and explicit recovery;
- panic policy and runtime failure classification;
- effect declarations and checking;
- purity guarantees for contracts and compile-time evaluation;
- async function and task model, including cancellation and error propagation;
- IR representation for propagation, effects and suspension points;
- interpreter support before native lowering;
- diagnostics for unchecked errors, effect violations and invalid recovery.

Exit criteria:

- errors cannot be ignored silently in safe code;
- contracts remain pure;
- effect information is available to tools and the verifier;
- async lowering preserves observable ordering and failure semantics;
- the grammar, runtime, IR and diagnostics are updated together.

### M10. Allocation, Drop, Unsafe Code, FFI and Native ABI

Status: planned. `RUNTIME_SPECIFICATION.md` defines requirements, but a
production runtime does not exist.

Goal: provide a real memory and execution substrate for non-trivial programs.

Scope:

- stack, static and heap storage rules;
- allocator interface and allocation failure behavior;
- drop/destructor semantics and resource cleanup;
- move and copy behavior for owning aggregates;
- explicit unsafe blocks, unsafe function boundaries and auditable unsafe use;
- raw pointers and low-level memory operations with documented invariants;
- C ABI compatibility and C library integration;
- dynamic library loading design;
- native ABI, calling convention and runtime entry-point contract;
- panic and trap runtime behavior across supported hosts;
- allocator, drop, use-after-free, double-free, stack exhaustion and ABI tests.

Exit criteria:

- every allocation has a defined owner and release path;
- safe code cannot trigger use-after-free or double-free;
- unsafe code is explicit, auditable and covered by targeted tests;
- FFI calls have deterministic ownership and error rules;
- sanitizer suites pass on accepted and rejected cases;
- runtime behavior is documented and reproducible.

### M11. Standard Library

Status: planned. `STANDARD_LIBRARY_SPECIFICATION.md` is a design document.

Goal: make SAOFARA usable for real applications without ad-hoc runtime calls.

Scope:

- `core`: primitives, option/result utilities, conversions and traits;
- `string`: owned strings, views, encoding and formatting;
- `math`: checked arithmetic helpers, floating-point helpers and constants;
- `collections`: arrays, lists, maps, sets and iteration protocols;
- `io`: buffered readers/writers, standard streams and formatting;
- `filesystem`: paths, files, directories and errors;
- `system`: process, environment and platform information;
- `time`: clocks, durations and formatting;
- `concurrency`: controlled tasks, synchronization and data-race rules;
- API metadata export for agents;
- documentation examples, conformance tests and security review of
  system-facing APIs.

Exit criteria:

- each module has a stable API, documented ownership rules and tests;
- collection and string APIs do not expose dangling references;
- system APIs have explicit permission and error behavior;
- native and interpreter results match where both are applicable;
- package and tooling metadata can consume the public API schema.

### M12. Package Manager, Versioning and Reproducible Builds

Status: planned. `PACKAGE_MANAGER_SPECIFICATION.md`,
`VERSIONING_SPECIFICATION.md` and `BUILD_SYSTEM_SPECIFICATION.md` are design
documents.

Goal: provide deterministic dependency management and reproducible artifacts.

Scope:

- manifest parser and project metadata;
- dependency resolver and dependency graph engine;
- lockfile manager and deterministic upgrades;
- registry client, download manager and package cache;
- integrity verification and signature verification;
- installation engine and local package database;
- workspaces and path/git/registry dependencies with explicit permissions;
- package lifecycle hooks with restricted execution;
- package CLI commands defined by the package specification;
- compiler version query and language compatibility validation;
- release channels, deprecation diagnostics, migration tooling and EOL
  tracking;
- reproducible build configuration and artifact metadata.

Exit criteria:

- the same manifest and lockfile produce the same dependency graph;
- tampered packages are rejected;
- installs and builds are reproducible on supported hosts;
- sensitive operations require explicit authorization;
- no package hook can silently modify compiler or system configuration;
- version compatibility and migration tests pass.

### M13. AI-Native Tooling and Patch Validation

Status: planned. `AI_AGENT_INTERFACE.md`, `FORMATTING_SPECIFICATION.md` and the
patch-validation design in `SPECIFICATION.md` are not implemented.

Goal: make the compiler productive for agents and human developers.

Scope:

- canonical formatter with `format`, `check` and optional diff modes;
- linter and machine-readable code actions;
- language server and editor integration;
- stable source maps across modules and generated IR;
- patch validation engine: inspect a change, identify affected components,
  check dependencies, type-check, run static analysis, run relevant tests and
  produce a structured regression report;
- generated-corpus and AI benchmark harness;
- token-efficiency and first-pass compilation metrics;
- documentation generation and API schema export;
- safe tool execution with no implicit remote repository modification.

Exit criteria:

- formatting preserves semantics and is idempotent;
- patch validation produces deterministic structured reports;
- affected-test selection is explainable and reproducible;
- editor and CI integrations consume the same protocol as agents;
- benchmark results are reproducible and include equivalent-task comparisons
  with other languages.

### M14. Advanced Verification and Security Hardening

Status: planned. Constant contract proof and runtime enforcement exist.
`VERIFICATION_SPECIFICATION.md` covers only the 0.1.0 contract slice.

Goal: extend proof coverage and make security claims auditable.

Scope:

- invariants, loop invariants and postcondition reasoning beyond constants;
- interprocedural contract verification;
- ownership, borrowing and effect verification integrated with the verifier;
- proof-status distinction between proved, runtime-checked and unverified;
- optional proof certificates or solver traces if a solver is adopted;
- capability-based permissions for system access;
- unsafe-code audit reports and boundaries;
- dependency and registry supply-chain security;
- property-based tests, fuzzing, borrow/lifetime/dangling corpus, data-race
  tests and a dedicated security suite;
- threat model, vulnerability handling and disclosure process;
- automated test reporting and release security gates.

Exit criteria:

- successful compilation never implies an unproven guarantee that is presented
  as proved;
- safety claims have tests or formal evidence;
- unsafe operations are enumerable and auditable;
- fuzzing and property tests run in CI;
- security review is required before system-facing releases.

### M15. Advanced Optimization, Backends and Platforms

Status: planned. Initial optimization and textual LLVM backend exist.
Interprocedural optimization, debug information and non-host targets are
missing.

Goal: reach production performance and platform coverage without changing
semantics.

Scope:

- alias analysis and escape analysis;
- loop optimizations and induction-variable simplification;
- function inlining and interprocedural optimization;
- vectorization where semantics permit;
- link-time and profile-guided optimization;
- optimizer pass pipeline and regression harness;
- optimization diagnostic and benchmark infrastructure;
- debug information and source-level stepping;
- target selection, assembly output and linker customization;
- native trap reporting on non-POSIX hosts;
- Linux ARM64, Windows x86-64, Windows ARM64, macOS x86-64 and macOS ARM64;
- optional alternate backend design that keeps SAO-IR independent of LLVM;
- reproducible benchmark suite with performance objectives and regression
  thresholds.

Exit criteria:

- every optimization has semantic-preservation coverage against the interpreter;
- debug builds map native locations back to SAOFARA source;
- supported target triples build and execute the conformance suite;
- performance claims are backed by reproducible benchmarks;
- adding a backend does not require changing SAO-IR semantics.

### M16. Release Engineering and SAOFARA 1.0

Status: planned.

Goal: deliver a stable, documented, reproducible 1.0 release.

Scope:

- complete versioning infrastructure and compiler version query;
- language, compiler, runtime and library compatibility gates;
- deprecation, migration and EOL policy;
- release channels, release notes and artifact signing;
- reproducible release artifacts and checksums;
- final conformance suite for all specified features;
- complete user, language, runtime, package and security documentation;
- migration path from 0.1.0 source programs;
- final security and performance review;
- supported-platform matrix and long-term maintenance plan.

Exit criteria:

- all 1.0 conformance tests pass on every supported platform;
- release artifacts are reproducible and verifiable;
- no unimplemented feature is described as supported;
- migration and compatibility guarantees are tested;
- the project publishes a maintenance and security-response policy.

## 6. Cross-Cutting Tracks

These tracks run through every milestone.

### 6.1 Diagnostics

- Every new rejection path gets a stable identifier before implementation.
- Explanations must state the violated rule and a safe correction strategy.
- JSON and text output must remain consistent.
- Removed or renamed diagnostics require a migration note.

### 6.2 Testing

- Unit and negative tests for every feature.
- Differential interpreter/native tests for every backend-visible feature.
- CLI fixtures for every user-visible diagnostic.
- `-Werror`, ASan/UBSan and LLVM-native configurations must pass.
- Property-based tests after composite types land.
- Fuzzing after modules and parser extensions stabilize.
- Performance benchmarks after M10.
- Security and AI-evaluation suites before 1.0.

### 6.3 Documentation

- Specification first, implementation second.
- Implementation status sections must be reconciled at every milestone.
- Grammar, type system, memory model, IR, diagnostics and runtime documents
  must change together with code.
- Release notes must distinguish known limitations from supported features.

### 6.4 Security

- Safe code must not silently create memory corruption.
- Unsafe operations must be explicit and auditable.
- System access must be permission-aware.
- Dependencies must have integrity and signature checks.
- No false security or verification guarantee may be published.

### 6.5 Performance

- The reference interpreter remains the semantic oracle, not the performance
  baseline.
- Optimizations require differential tests.
- Performance claims require reproducible benchmarks and regression thresholds.

## 7. Known Documentation Debt

The M4 status sections were reconciled in `GRAMMAR.md`, `TYPE_SYSTEM.md`,
`MEMORY_MODEL.md`, `MEMORY_SAFETY_SPECIFICATION.md`,
`SAO_IR_SPECIFICATION.md`, `DIAGNOSTICS.md`, `PROJECT_STRUCTURE.md`,
`TESTING_SPECIFICATION.md`, `INSTRUCTION_SET.md` and `AGENTS.md`.

Remaining debt: status sections across subsystem specifications must keep using
the same vocabulary: implemented, partial, planned or decision required.

## 8. Immediate Backlog

Ordered by dependency and risk:

1. Add golden SAO-IR fixtures for aggregate and enum constructs, including
   dominance and phi edge cases; keep optimized and unoptimized IR behavior
   checked against the reference interpreter.
2. Add property-based tests for the type checker and ownership state merging.
3. Complete the M17.1 interpreter integration of the already merged `IoHost`
   boundary, including independent injected hosts and interpreter reuse tests.
4. Define and test the versioned native I/O ABI before exposing native I/O.
5. Establish the 1.0 conformance corpus structure and define public standard-
   library interfaces only after M8-M10 module, error and ownership rules settle.

## 9. Definition Of Done

A milestone is done only when:

1. the feature is documented in the relevant specification;
2. diagnostics have stable identifiers and explanations;
3. unit tests cover valid and invalid cases;
4. CLI and differential tests cover user-visible behavior;
5. the full CTest suite passes in normal, `-Werror` and ASan/UBSan builds;
6. native suites pass when the backend is affected;
7. the reference interpreter remains a working semantic oracle;
8. all status sections are reconciled with the implementation;
9. no unimplemented feature is presented as supported.

## 10. Current Non-Goals

Until their milestones are reached:

- explicit lifetime annotations and allocation before their milestones;
- additional composite-type features outside the implemented M6 subset;
- generics and traits before M7;
- modules before M8;
- async and effects before M9;
- heap allocation, drop and unsafe code before M10;
- standard-library APIs before M11;
- package manager before M12;
- binary IR serialization before a dedicated IR serialization specification;
- cross-platform native support before M15;
- formal proof certificates and solver integration before M14.

## 11. Functional Language Completion — M17

M17 is the integration workstream for making SAOFARA practical as a general
purpose language. It does not replace M1–M16: it sequences the missing user-
facing capabilities and requires end-to-end parity across semantic analysis,
the reference interpreter, SAO-IR, validation, optimization and LLVM/native
execution wherever a backend supports the feature.

### M17.1. Runtime I/O boundary and standard streams

Status: partial. The internal `IoHost` boundary and process-backed adapter
(PR #74), source-level stdout builtins `print(&str)`, `println(&str)` and
`print_i32(i32)` for interpreter/native execution (PR #106), bounded stdout
capture (PR #110), and UTF-8 validation at source/runtime text boundaries
(PR #111) are merged. Remaining gates: independent-host interpreter reuse
tests, complete conformance coverage for partial/failed writes, and a review
of the versioned native ABI and platform sandbox behavior. Source-level input
and stderr APIs are not implemented.

Exit criteria:

- stdout, stderr and stdin are represented by an explicit runtime host
  interface rather than direct process-global stream access in expression
  evaluation;
- reads distinguish data, end-of-file and operational failure;
- writes report partial writes and operational failure without silently
  dropping bytes;
- interpreter tests use an in-memory host and never depend on terminal input;
- native execution uses a versioned adapter with documented sandbox behavior;
- UTF-8 and byte-count semantics are explicit;
- no source-level API is advertised until error values and ownership rules
  permit it to report failures safely.

### M17.2. Minimal source-level I/O and core library

Status: partial. The write-only builtins `print(&str)`, `println(&str)` and
`print_i32(i32)` are implemented for interpreter and native execution (PR
#106). Input, `read_line`, stderr, formatting APIs and the stable `io`
module remain pending M8 module identity and M9 error values.

- define stable `io` module APIs after M8 module identity and M9 error values;
- provide standard input/output/error, line reading and formatting;
- provide deterministic conversion and formatting for primitive values;
- keep host capabilities explicit and test-injectable;
- add examples that read input, calculate and print results.

### M17.3. Error values and propagation

- implement `Option<T>` and `Result<T, E>` only after generic type support is
  available and validated;
- define propagation and recovery semantics in the AST, type checker, SAO-IR,
  interpreter and native backend;
- distinguish recoverable errors from traps and panics.

### M17.4. Complete control flow

- add `for`, `break` and `continue` with ownership-state merging and CFG
  validation;
- require interpreter/IR/LLVM differential coverage.

### M17.5. Mutable and dynamic collections

- define allocation, ownership, capacity, mutation and iterator invalidation;
- add safe indexed mutation and dynamic collections;
- test bounds, allocation failure and aliasing.

### M17.6. Strings and UTF-8

Status: partial. Source string literals reject malformed UTF-8 with
`SAO-LEX-007`, and runtime stdout validates text before host writes (PR
#111). UTF-8 validation for future input paths and all serialization boundaries
must be verified as those APIs are implemented.

- define byte, Unicode scalar and grapheme operations separately;
- add concatenation, slicing, searching, replacement and formatting;
- validate malformed UTF-8 and boundary behavior.

### M17.7. End-to-end conformance

- maintain one conformance corpus across front end, interpreter, SAO-IR,
  optimizer and LLVM/native execution;
- test all supported hosts and explicitly label untested targets;
- reconcile README, AGENTS.md, grammar, specifications and capabilities output.

M17 is complete only when the language can build and run non-trivial interactive
programs with safe errors, standard collections and strings, and the supported
backends agree on observable behavior. A phase may be split into smaller PRs,
but it is not complete merely because a design document or draft PR exists.
