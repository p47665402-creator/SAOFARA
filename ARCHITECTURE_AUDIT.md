# SAOFARA Architecture Audit — 2026-12-29

- Repository: `p47665402-creator/SAOFARA`
- Audited baseline: `main` at `2e3d190d9f980cf1a8b056f0838ed1fb04c335b9`
- Scope: chantier A — architecture and design
- This report records source-level evidence. It does not claim that CI jobs
  added in the follow-up branch have already passed.

## Executive result

The repository already has a substantial single-file compiler pipeline:
lexer, parser, AST, semantic analysis, reference interpreter, typed SAO-IR,
validator, optimizer, textual LLVM backend and JSON/JSONL protocol. Existing
unit, CLI, differential, sanitizer and fuzz tests provide meaningful coverage.

The architecture is not yet a complete multi-platform, multi-module,
production compiler. Several specifications describe future designs and must
not be interpreted as implemented features.

## Findings

### A-01 — Compiler pipeline exists, but the architecture specification is stale

**Evidence:** `src/protocol/compiler.cpp` constructs the IR lowerer, validator
and optimizer in the compiler pipeline. `include/saofara/ir/ir.hpp` defines
typed values, blocks, instructions and terminators. The AST and semantic
analyzer already contain aggregate, enum, pattern-match and ownership models.

**Risk:** root-level architecture and project-structure documents still use
initial-design language and contain proposed directory layouts that differ
from the actual source tree. This can mislead contributors and automated
agents.

**Action:** reconcile specification claims with code and tests before marking
the architecture baseline complete.

### A-02 — Module architecture is designed, not implemented

**Evidence:** `MODULE_SYSTEM_SPECIFICATION.md` explicitly says module syntax,
imports, exports and modular compilation are not implemented. The current
AST `Program` represents one source unit and the IR `Module` is a
single-compilation IR container, not proof of a source-level module system.

**Risk:** future modular compilation could introduce nondeterministic symbol
resolution, dependency cycles, visibility leaks and cache invalidation bugs.

**Action:** keep M8 planned. Before implementation, define canonical module
identity, package boundaries, dependency graph semantics, cycle policy,
visibility and deterministic cache keys.

### A-03 — Portability evidence is incomplete

**Evidence:** `.github/workflows/ci.yml` had Linux and Windows/MSVC jobs but no
macOS job. Runtime and sandbox code contain Linux, POSIX and Windows paths.
Linux isolation uses Linux-specific facilities; Windows has a separate
implementation. POSIX process support alone does not establish equivalent
sandbox guarantees.

**Risk:** platform support may be overstated, especially for macOS, ARM64 and
Android/Termux. Native backend behavior and sandbox strength are not
interchangeable across operating systems.

**Action:** add an explicit platform evidence ledger and macOS build/test job.
Do not advertise a platform as supported until its CI results and capability
behavior are verified.

### A-04 — Native target selection is not cross-compilation

**Evidence:** the LLVM toolchain locates and invokes a host `clang` executable.
The current workflow tests native execution on Linux; no explicit target triple
or target ABI selection is exposed by the inspected toolchain path.

**Risk:** host-dependent data layout, ABI and linker assumptions would make
cross-target output unreliable.

**Action:** treat target triples, data layout, ABI, linker selection and
runtime compatibility as a separate backend milestone.

### A-05 — Runtime is not yet a production runtime

**Evidence:** `RUNTIME_SPECIFICATION.md` describes allocator, heap, cleanup,
drop, panic and ABI requirements as future work. The current runtime target
contains the reference interpreter implementation.

**Risk:** a native executable can run for the supported subset without
providing the general allocation and resource-lifecycle guarantees expected
from a production systems-language runtime.

**Action:** preserve the distinction between the reference interpreter and
the future native runtime. Complete M10 before claiming full runtime maturity.

### A-06 — Test coverage is strong but not a complete portability matrix

**Evidence:** CMake configures dedicated lexer, parser, semantic, runtime, IR,
ownership, protocol, sandbox and optional backend tests. CI includes Linux
sanitizers, fuzz smoke tests, LLVM and Windows/MSVC. It did not include macOS
or ARM64 in the audited workflow.

**Risk:** platform-specific regressions and ABI assumptions can remain
undetected even when the Linux suite is green.

**Action:** add macOS CI now; add ARM64 CI when a suitable runner/toolchain is
available. Keep platform-sensitive sandbox assertions capability-based.

## Priority and ownership within chantier A

| Sub-chantiers | Audit status | Next work |
| --- | --- | --- |
| A1 Architecture générale | Existing baseline, needs reconciliation | Align architecture docs with actual dependency graph |
| A2 Pipeline compilateur | Implemented for current single-file scope | Freeze stage contracts and error boundaries |
| A3 SAO-IR | Substantial implementation | Formalize verifier invariants and optimizer preservation |
| A4 Ownership/memory | Implemented subset | Keep allocation, drop and explicit unsafe for M10 |
| A5 Runtime | Partial/reference interpreter | Native runtime and ABI remain M10 |
| A6 Modularité | Not implemented | M8 design and dependency graph |
| A7 Portabilité | Partial | Platform matrix, macOS CI, ARM64 evidence |
| A8 Validation architecturale | Partial | Cross-platform CI and architecture-level invariants |

## Work performed in the follow-up branch

- Added `PORTABILITY_SPECIFICATION.md` to distinguish compiler-host support,
  reference execution, native backend support and isolation guarantees.
- Added a macOS build-and-test job to `.github/workflows/ci.yml`.
- The macOS job is pending execution; no passing result is claimed here.

## Remaining blockers for chantier A completion

1. Run and fix the new macOS CI job.
2. Reconcile `COMPILER_ARCHITECTURE.md` and `PROJECT_STRUCTURE.md` against
   actual source targets and dependencies.
3. Define and test architecture-level SAO-IR invariants across all consumers.
4. Add ARM64 CI or explicitly retain ARM64 as an unverified target.
5. Keep M8 and M10 explicitly partial until their runtime and module
   implementations exist.
