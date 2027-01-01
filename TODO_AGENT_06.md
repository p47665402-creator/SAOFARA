# Agent 06 — SAO-IR core and validation

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/06-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
src/ir/**, IR verifier and IR tests only

## Phase 1 — read-only preparation
- Inventory IR data structures, verifier, serialization and lowering boundaries.
- Compare implementation with SAO_IR_SPECIFICATION.md; flag missing invariants.
- Specify block terminators, SSA identity, type consistency and deterministic output checks.
- After gate: implement verifier/spec alignment with malformed-IR tests.

## Dependencies
- Agent 01
- Agent 02
- Agent 04

## Hard gates
- No implementation, shared interface changes, or cross-agent file edits before `CONTRACT_FROZEN`.
- All implementation PRs target `develop`; never push directly to `main`.
- Keep commits atomic and conventional; run focused tests before opening a PR.
- Do not claim test execution unless CI or a local run provides evidence.
- If a change crosses the ownership perimeter, request Agent 01 coordination first.

## Deliverable after gate
A scoped implementation PR with tests, compatibility notes and evidence from the required CI jobs.
