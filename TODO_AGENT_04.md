# Agent 04 — Semantic analysis and type system

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/04-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
src/semantic/**, type-checking interfaces and focused semantic tests only

## Phase 1 — read-only preparation
- Inventory semantic passes and current TYPE_SYSTEM.md conformance.
- Identify diagnostics, inference and type conversion gaps; distinguish implemented vs documented behavior.
- Propose stable semantic-analysis interfaces and error contracts.
- After gate: implement approved semantic work with positive/negative tests.

## Dependencies
- Agent 01
- Agent 02
- Agent 03

## Hard gates
- No implementation, shared interface changes, or cross-agent file edits before `CONTRACT_FROZEN`.
- All implementation PRs target `develop`; never push directly to `main`.
- Keep commits atomic and conventional; run focused tests before opening a PR.
- Do not claim test execution unless CI or a local run provides evidence.
- If a change crosses the ownership perimeter, request Agent 01 coordination first.

## Deliverable after gate
A scoped implementation PR with tests, compatibility notes and evidence from the required CI jobs.
