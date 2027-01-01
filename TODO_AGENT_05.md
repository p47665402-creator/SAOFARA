# Agent 05 — Runtime and interpreter

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/05-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
src/runtime/**, interpreter implementation and runtime tests only

## Phase 1 — read-only preparation
- Map interpreter execution model and runtime value representation.
- Record observable semantics and edge cases to preserve across backends.
- Identify runtime gaps in control flow, calls, values and errors.
- After gate: implement approved runtime tasks and differential fixtures.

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
