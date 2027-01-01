# Agent 02 — Compiler Data Contract Review

Status: review_complete_pending_ci
Branch: agent/02-data-engineering
Base: develop

## Scope correction
The repository is a compiler/runtime, not a database-backed service. No SQL schema, ORM, migration chain or database seed layer is warranted by the current architecture. This review covers the compiler's persistent and in-memory data contracts instead.

## Reviewed contracts

### 1. Agent protocol 1.0
- Canonical JSON Schema: `schema/saofara-protocol-1.0.schema.json`.
- Implementation contract: `docs/agent/protocol.md`.
- Request/response compatibility fixtures: `tests/protocol/requests.jsonl` and `tests/protocol/responses.jsonl`.
- Protocol version is independent of language version.
- The transport uses inline source and does not access arbitrary files, execute programs or access the network.
- Breaking field/meaning changes require a new protocol major version; additive compatible fields may be introduced in 1.x.

### 2. AST and type system
- Grammar baseline: `GRAMMAR.md`.
- Type rules: `TYPE_SYSTEM.md`.
- Memory/ownership constraints: `MEMORY_MODEL.md`.
- The language uses static, strong typing. Function parameters and globals require explicit types; local initializer inference is deterministic.
- Composite values currently have copy-only components. Move-only aggregate payloads and destructor/drop behavior are explicitly deferred.
- References are lexically scoped and non-escaping in the current language subset.

### 3. SAO-IR
- Canonical design: `SAO_IR_SPECIFICATION.md`.
- SAO-IR is typed, control-flow-oriented and backend-independent.
- SSA value identifiers are function-local; each basic block has one terminator.
- The reference interpreter is the semantic oracle; LLVM/native output must preserve observable behavior.
- Structured IR output is part of the agent-facing protocol and must remain deterministic.

## Findings / risks
1. **Specification version labels need reconciliation.** Several documents identify themselves as 0.1.1 while the roadmap baseline and protocol reference discuss language 0.1.0/0.1.1. This is a documentation/versioning consistency risk; do not change protocol compatibility as part of this review.
2. **Enum type coverage in SAO-IR documentation may lag implementation.** The roadmap describes enum metadata/instructions and native differential support; ensure the IR specification explicitly documents the implemented enum representation and validation rules.
3. **Numeric conversion work is intentionally incomplete.** M7 conversion support exists in AST/interpreter but checked SAO-IR and LLVM lowering remain pending. Treat this as an implementation dependency, not a frozen fully supported contract.
4. **Protocol fixtures encode language_version 0.1.1.** Keep schema version 1.0 independent; update fixtures only with deliberate compatibility review.
5. **Formatting operation remains reserved/unsupported.** Protocol consumers must honor the structured SAO-AGENT-005 response.

## Compatibility gates
- Validate JSON schema against protocol fixtures.
- Run CTest protocol, CLI, semantic, IR and differential suites.
- Run normal, warnings-as-errors, ASan/UBSan and LLVM-enabled configurations.
- Compare interpreter and native observable results wherever native backend support applies.

## Recommendation
No new database artifacts. Freeze the existing protocol 1.0 envelope and current AST/type/SAO-IR contracts as the baseline, while explicitly recording the listed limitations and open documentation reconciliation items. Agent 01 may emit CONTRACT_FROZEN after Agent 10's CI run completes successfully and the enum/version notes are recorded as non-blocking follow-ups.
