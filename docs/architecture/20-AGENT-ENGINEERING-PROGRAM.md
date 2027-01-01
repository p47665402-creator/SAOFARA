# SAOFARA — 20-Agent Engineering Program

Status: proposed execution plan; agents are workstreams, not claims of autonomous background processes.
Target release: SAOFARA 1.0.
Repository: p47665402-creator/SAOFARA

## Operating contract

1. Each agent owns a disjoint file/path perimeter and one explicit deliverable.
2. Every implementation starts from the current `main` head (or a documented dependency branch) and opens a PR targeting `main`.
3. No direct pushes to `main`. Merge only after required CI is green, mergeability is confirmed, review finds no unresolved blocker, and the PR's dependency gates are satisfied.
4. A green CI run is necessary, not sufficient. Review semantic correctness, test coverage, API/ABI compatibility, security and documentation.
5. No agent may silently change another agent's contract. Cross-boundary changes require an ADR/spec update and approval from the owning agents.
6. Every feature must have positive, negative, regression and differential tests where applicable. Interpreter behavior is the semantic reference; native backends must match it.
7. Keep changes small and atomic. Do not merge placeholder, planning-only, generated-noise or untested implementation PRs.
8. Agent assignments describe coordinated workstreams. The available GitHub integration can create branches, PRs and inspect CI; it does not run twenty persistent independent workers in the background.

## Twenty workstreams

| Agent | Responsibility | Exclusive primary ownership | Main deliverable |
|---|---|---|---|
| 01 | Chief architect and integration | `docs/architecture/`, ADRs, integration gates | Stable architecture, dependency map, compatibility decisions |
| 02 | Language contracts and protocol | `GRAMMAR.md`, `TYPE_SYSTEM.md`, protocol schemas/specs | Frozen language, IR and machine-protocol contracts |
| 03 | Lexer, parser and AST | lexer/parser/AST source and tests | Complete, recoverable front end and syntax diagnostics |
| 04 | Type system and semantic analysis | semantic analysis/type-checking source and tests | Sound typing, inference, diagnostics and semantic rules |
| 05 | Ownership, borrowing and lifetimes | ownership/borrow checker source and tests | Safe reference and lifetime model; no dangling safe references |
| 06 | Composite types and pattern matching | tuple/array/struct/enum/pattern source and tests | Complete aggregate semantics, construction, destructuring and matching |
| 07 | Generics, traits and compile-time evaluation | generic/trait/type-specialization source and tests | Deterministic monomorphization, trait resolution and compile-time rules |
| 08 | Modules and compilation model | module/import/visibility/build-graph source and tests | Separate compilation, module cache and deterministic dependency graph |
| 09 | Errors, effects and async design | error/effect/async specifications and implementation perimeter | Typed error propagation, panic policy, effect model and async semantics |
| 10 | Runtime, memory and ABI | runtime/allocator/drop/FFI/ABI source and tests | Production runtime, resource cleanup, C ABI and interop |
| 11 | Standard library | `stdlib/` and library conformance tests | Core, strings, math, collections, I/O, filesystem, time and concurrency APIs |
| 12 | Package manager and build reproducibility | package manager, manifests, lockfiles, registry client | Reproducible dependency resolution, workspaces, cache and integrity |
| 13 | AI-native compiler protocol | JSON/JSONL protocol, inspection, structured actions | Versioned machine interface, structured diagnostics and safe patch validation |
| 14 | Developer tooling and LSP | formatter, linter, LSP, editor integration | Usable formatter, diagnostics, navigation and editor support |
| 15 | SAO-IR and optimizer | IR, verifier, passes and optimization tests | Verified IR, optimization pipeline and semantic-preservation tests |
| 16 | Native and cross-platform backends | LLVM/native codegen, target selection, linker and debug info | Linux/macOS/Windows and ARM64 target support with backend parity |
| 17 | QA, conformance and fuzzing | test harnesses, conformance corpus, fuzz/property tests | Repeatable release-quality validation and regression prevention |
| 18 | Security and supply-chain | security policy, threat model, hardening and security tests | Capability boundaries, unsafe audit, dependency integrity and security gates |
| 19 | Performance and observability | benchmarks, profiling, compiler/runtime telemetry | Reproducible benchmarks, performance budgets and regression reports |
| 20 | Documentation and release engineering | user/developer docs, changelog, versioning and release checks | Complete docs, migration guidance, release automation and 1.0 checklist |

## Dependency and execution waves

- Wave 0 — contracts: Agents 01 and 02 establish ownership, contracts, ADR process and baseline evidence. No broad implementation before this gate.
- Wave 1 — language foundation: Agents 03, 04, 05 and 06. Their interfaces are reviewed together; parser/AST changes precede semantic and runtime consumers.
- Wave 2 — language expansion: Agents 07, 08 and 09 after the relevant type, ownership and aggregate contracts stabilize.
- Wave 3 — execution platform: Agents 10, 11, 15 and 16. Runtime, standard library, IR and native backend work is coordinated by explicit interface tests.
- Wave 4 — ecosystem and assurance: Agents 12, 13, 14, 17, 18 and 19. These may work in parallel only against frozen interfaces and isolated paths.
- Wave 5 — release: Agent 20 integrates docs and release engineering after all feature gates pass; Agent 01 owns final integration review.

## PR acceptance checklist

- [ ] PR targets `main` and is based on the latest compatible `main` head.
- [ ] Scope matches the agent's ownership; no unrelated edits.
- [ ] CI required checks completed successfully on the exact PR head SHA.
- [ ] No merge conflict; GitHub reports mergeable.
- [ ] Positive, negative, regression and boundary tests added as relevant.
- [ ] Interpreter/native differential tests pass for language-visible behavior.
- [ ] Security, resource limits and failure paths reviewed where relevant.
- [ ] Public syntax, semantics, protocol and ABI changes are documented.
- [ ] No unresolved blocking review comments or dependency gates.
- [ ] After merge, verify the merge commit and resulting `main` CI.

## SAOFARA 1.0 exit criteria

1. M1–M16 roadmap items are individually marked Done only with implementation and test evidence.
2. The grammar, type system, ownership model, runtime, standard library, package format, protocol and ABI are versioned and mutually consistent.
3. Interpreter and native backends pass the same conformance corpus.
4. Linux, macOS, Windows and ARM64 support is either validated or explicitly excluded from the 1.0 support matrix.
5. Release builds, reproducible package resolution, diagnostics, formatter, linter and LSP have documented support levels.
6. Security review, fuzzing, sanitizer runs, performance baselines and supply-chain checks pass.
7. User, language reference, standard-library, tooling, embedding and migration documentation is complete.
8. The release candidate has no open P0/P1 defects; compatibility and deprecation policies are published.

## Current repository baseline

The current roadmap describes SAOFARA 0.1.0 and milestones M4–M16 as a mixture of implemented subsets and remaining work. This plan does not mark those milestones complete. Each agent must first reconcile its assigned scope against the actual source and existing roadmap before proposing implementation.
