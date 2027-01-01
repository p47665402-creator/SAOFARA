# SAOFARA Parallel Engineering Architecture

## System identity
SAOFARA is an AI-native systems programming language and C++20 compiler. The repository's real stack is C++20, CMake/CTest, a reference interpreter, typed SAO-IR, an optional textual LLVM backend, a native execution sandbox, and a versioned JSON/JSONL agent protocol.

## Current pipeline
Source -> lexer -> parser/AST -> semantic analysis/type checking -> verification -> SAO-IR lowering/validation -> optimization -> interpreter or LLVM/native backend.

The reference interpreter is the semantic oracle. Native execution must preserve observable behavior.

## Existing machine contract
- Protocol: `schema/saofara-protocol-1.0.schema.json`
- Implementation reference: `docs/agent/protocol.md`
- Transport: line-delimited JSON request/response; protocol version independent of language version.
- Structured IR export: `--dump-ir --ir-format=json` and optimized equivalent.
- Compatibility: additive changes only within protocol 1.x; breaking changes require a new protocol version.

There is no REST/GraphQL service or OpenAPI contract in the current product. Do not add one as a substitute for the compiler protocol.

## Data contract boundaries
- Lexer tokens/source spans: lexer and parser interfaces.
- AST and semantic types: compiler front-end interfaces.
- SAO-IR: typed, backend-independent intermediate representation.
- Protocol JSON: versioned schema and fixtures.
- Runtime values: interpreter/backend parity contract.

A database schema is not applicable to the current compiler architecture. Agent 02 must review these existing contracts and propose only concrete compiler data-model improvements.

## Integration model
- `main`: protected release line; no direct pushes.
- `develop`: integration branch.
- `agent/<id>-<task>`: isolated contributor branches created from develop after phase-1 contract approval.
- All changes enter develop via reviewed pull requests.
- Agent file ownership is exclusive; cross-boundary changes require explicit architecture approval.

## Contract freeze gate
CONTRACT_FROZEN requires:
1. Agent 01 architecture boundary review complete.
2. Agent 02 confirms protocol, AST/type and SAO-IR contracts; unresolved ambiguities listed.
3. Agent 10 CI checks PRs to develop and all agent branches.
4. Existing tests/fixtures are identified as compatibility gates.
5. No agent begins implementation outside phase-1 scope before this gate.

## Agent 02 contract review

Review artifact: [agent-02-contract-review.md](agent-02-contract-review.md).

The existing contracts to freeze as the baseline are:
- Protocol 1.0 JSON schema, protocol reference and JSONL request/response fixtures.
- Grammar, type-system, memory/ownership and SAO-IR specifications.
- Interpreter/native differential behavior, with the interpreter as semantic oracle.

Explicit non-goals for the current repository: SQL/ORM/database migrations, REST/GraphQL endpoints and OpenAPI. The current format operation remains reserved and returns SAO-AGENT-005. M7 numeric conversions remain incomplete in SAO-IR/LLVM. Version-label and enum-documentation discrepancies are tracked as documentation follow-ups, not silently redefined here.

## Phase 1 gate status

- [x] Agent 01 architecture boundaries documented.
- [x] Agent 02 compiler data-contract review published.
- [x] Existing compatibility fixtures identified.
- [ ] Agent 10 full CI run completed successfully.
- [ ] Agent 01 accepts Agent 02 findings and emits CONTRACT_FROZEN.

Do not create implementation branches for Agents 03–09 and 11–12 until the remaining gates pass.
