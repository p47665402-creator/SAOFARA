# Agent 01 — Architecture & Orchestration

Status: architecture_approved_pending_agent_02_ci
Base: develop
Branch: agent/01-architecture

## Repository-specific scope
SAOFARA is a C++20 compiler/runtime, not a web application. Preserve the existing compiler pipeline and the versioned JSON/JSONL agent protocol. Do not introduce FastAPI, React, PostgreSQL, OpenAPI or a separate web backend without an approved product decision.

## Phase 1 deliverables
- Record the current architecture and ownership boundaries.
- Treat `schema/saofara-protocol-1.0.schema.json` and `docs/agent/protocol.md` as the existing machine-protocol contract.
- Define the compatibility rules for compiler front end, semantic model, SAO-IR, interpreter and LLVM backend.
- Coordinate Agent 02's data-contract review and Agent 10's CI integration.
- Agent 10 CI is green and Agent 01 architecture has been merged. Emit CONTRACT_FROZEN only after Agent 02 review PR #97 is merged with green CI.

## Dependencies
- Agent 02: completed contract review in `docs/architecture/agent-02-contract-review.md`; no database layer is applicable.
- Agent 10: make CI validate pull requests targeting develop and agent branches.
- Existing contract baseline: protocol 1.0 schema + protocol reference + SAO-IR specifications.

## Acceptance criteria
- No duplicate or contradictory API schema.
- No claims that unimplemented capabilities exist.
- Each agent owns disjoint files.
- Every change is tested and proposed through a PR to develop.
- main remains untouched.
