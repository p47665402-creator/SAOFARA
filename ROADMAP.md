# SAOFARA Roadmap

Status: active
Baseline: SAOFARA 0.1.0 front end and reference interpreter
Last updated: 2026-12-27

## 1. Current baseline

The following components are implemented and covered by CTest:

- lexer, parser and AST for the complete 0.1.0 grammar;
- semantic analyzer and static type checker;
- checked integer arithmetic and constant folding;
- IEEE 754 floating-point semantics in the reference interpreter;
- globals, scopes, shadowing, recursion and runtime traps;
- typed SAO-IR lowering, validation, printing and initial optimization;
- `check`, `run`, `--dump-tokens`, `--dump-ast`, `--dump-ir` and
  `--dump-ir-opt` CLI commands;
- move-only `str` ownership with explicit `move`, use-after-move rejection and
  control-flow ownership merging;
- normal, `-Werror` and ASan/UBSan builds.

The reference interpreter is the executable specification of the front end. It
is not a native code generator.

## 2. Guiding principles

1. Keep every milestone independently testable.
2. Preserve the 0.1.0 source semantics exactly.
3. Reject invalid intermediate states instead of relying on the backend.
4. Keep SAO-IR independent of LLVM.
5. Add a feature only when its diagnostics and tests are defined.
6. Keep the reference interpreter working while the native pipeline grows.

## 3. Milestones

### M1. SAO-IR core, lowering and validation

Goal: turn every semantically valid 0.1.0 program into a typed, validated
control-flow IR.

Scope:

- module, function, basic block, value, instruction and terminator model;
- typed constants, unary/binary operations, comparisons, logical operations;
- direct calls, global loads and global stores;
- branch, conditional branch, return and unreachable terminators;
- SSA values for locals, with phi nodes for `if` and `while` merges;
- source-order global initialization in a synthetic initialization function;
- CFG validation, type validation and dominance checks;
- textual IR printer and `saofara --dump-ir FILE`;
- IR lowering, validator, malformed-module and CLI tests;
- standalone `SAO_IR_SPECIFICATION.md`.

Status: implemented. Remaining polish: golden fixtures for every grammar
construct and additional dominance/phi edge cases.

Exit criteria:

- every valid program in the front-end test suite lowers without an internal
  error;
- every malformed IR fixture is rejected with a stable `SAO-IR-*` diagnostic;
- `--dump-ir` output is deterministic;
- the interpreter remains the reference for observable behavior.

### M2. IR verification and optimization

Goal: make the IR safe to transform.

Scope:

- complete predecessor/successor validation and phi consistency;
- dominance and definition-before-use verification for all uses;
- constant folding on IR values;
- dead instruction and dead block elimination;
- control-flow simplification;
- copy propagation and simple common-subexpression elimination;
- optimizer pass manager with deterministic pass ordering;
- optimizer regression tests for every pass.

Status: implemented. Constant folding handles safe integer and floating-point
operations. Dead-instruction elimination preserves calls, stores, loads and
checked integer traps. Copy propagation simplifies uniform and single-incoming
phi nodes. CSE removes duplicate unary and binary expressions within a block.
CFG simplification folds constant conditions, removes duplicate branch targets
and bypasses empty branch blocks. Dead-block elimination removes unreachable
blocks and repairs phi edges. A fixed-point pass manager exposes the result
through `--dump-ir-opt`. Differential tests evaluate unoptimized and optimized
IR and compare both with the reference interpreter.

Exit criteria:

- every optimization has semantic preservation coverage against the interpreter;
- invalid IR is rejected before and after optimization.

### M3. Native backend

Status: implemented for the current 0.1.0 core. SAO-IR is lowered to textual
LLVM IR. Checked integer helpers, runtime traps, global initialization, string
constants, object/executable emission and native execution are implemented.
`SAOFARA_ENABLE_LLVM=ON` enables the backend and the native test target.
Differential tests compare native execution with the reference interpreter.

Goal: compile validated IR to native code.

Scope:

- SAO-IR to LLVM lowering behind `SAOFARA_ENABLE_LLVM`;
- runtime initialization call before `main`;
- checked integer arithmetic and trap lowering;
- IEEE 754 operations;
- globals and string constants;
- exit-status handling;
- object/executable output and link step;
- native execution tests compared with the interpreter.

Exit criteria:

- the native differential corpus produces the same observable results natively
  and in the interpreter;
- runtime traps report the same diagnostic categories.

### M4. Verification and memory safety

Status: in progress. Function contracts, proof-status reporting and runtime
enforcement are implemented. Initial ownership checking is implemented for the
move-only `str` type: explicit `move`, use-after-move rejection, copyability
rules and ownership-state merging across branches and loops. Immutable string
references (`&str`) and lexical borrow checking are implemented. Mutable
references and explicit lifetime analysis remain.

Goal: implement the safety properties promised by the specification.

Scope:

- ownership rules (initial `str` subset implemented);
- immutable borrowing and reference rules (implemented);
- mutable references and lifetime analysis (remaining);
- memory safety analysis;
- contract declarations and verification conditions;
- verification diagnostics and proof-status reporting;
- explicit distinction between verified and unverified properties.

Exit criteria:

- the verification engine accepts all valid core programs;
- unsafe programs are rejected with stable diagnostics;
- no successful compilation implies an unproven guarantee.

### M5. Language extensions and modules

Goal: grow beyond the 0.1.0 core without weakening existing guarantees.

Scope, each behind its own specification update:

- modules and imports;
- structures, enumerations and pattern matching;
- generics and traits;
- error-handling expressions;
- effects, contracts and async programming.

Exit criteria:

- each feature has a grammar change, type rules, semantics, diagnostics and
  conformance tests;
- backward compatibility of 0.1.0 programs is preserved.

### M6. Standard library and packaging

Goal: make SAOFARA usable for real programs.

Scope:

- core, string, math, collections, io, filesystem, system and time modules;
- package manager and dependency integrity;
- reproducible builds and release packaging;
- security review of system-facing APIs.

### M7. AI-native tooling

Goal: expose compiler knowledge to agents and humans.

Scope:

- JSON/JSONL diagnostics;
- machine-readable type and IR inspection;
- stable source maps;
- patch validation and correction suggestions;
- benchmarks and regression corpora.

## 4. Immediate work

M1 is complete enough to serve as the optimization boundary:

- typed SAO-IR model, lowering, SSA locals, phi nodes and global initialization;
- CFG, type, phi-consistency and dominance validation;
- deterministic printer, `--dump-ir` and standalone IR specification;
- malformed-module, lowering and CLI tests.

M2 is implemented for the current 0.1.0 IR: constant folding, copy propagation,
CSE, CFG simplification, dead blocks, dead instructions, fixed-point pass
manager, `--dump-ir-opt` and differential interpreter checks. M3 is implemented
through textual LLVM IR, `--emit-llvm`, `--emit-object`, `--emit-exe` and
`--run-native`. M4 is in progress: `requires`/`ensures` contracts, `verify`,
proof-status reporting and interpreter/native runtime enforcement are
implemented. Initial ownership checking for move-only `str` and immutable
`&str` borrow checking are implemented; mutable references and explicit
lifetime analysis are next.

## 5. Non-goals for the current milestone

- mutable references and explicit lifetime analysis;
- standard library APIs;
- module imports;
- binary IR serialization.

## 6. Definition of done

A milestone is done only when:

1. the feature is documented in the relevant specification;
2. diagnostics have stable identifiers and explanations;
3. unit tests cover valid and invalid cases;
4. the full CTest suite passes in normal, `-Werror` and ASan/UBSan builds;
5. the reference interpreter remains a working semantic oracle.
