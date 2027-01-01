# Agent 07 — Native and LLVM backend

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/07-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
src/backend/**, LLVM lowering and backend-specific tests only

## Phase 1 — read-only preparation
- Map native/LLVM backend architecture and current supported operations.
- Identify parity gaps against interpreter semantics, especially M7 numeric conversions and enums.
- Propose feature capability matrix and fallback/error behavior.
- After gate: implement approved lowering and interpreter-vs-native differential tests.

## Dependencies
- Agent 01
- Agent 02
- Agent 05
- Agent 06

## Hard gates
- No implementation, shared interface changes, or cross-agent file edits before `CONTRACT_FROZEN`.
- All implementation PRs target `develop`; never push directly to `main`.
- Keep commits atomic and conventional; run focused tests before opening a PR.
- Do not claim test execution unless CI or a local run provides evidence.
- If a change crosses the ownership perimeter, request Agent 01 coordination first.

## Deliverable after gate
A scoped implementation PR with tests, compatibility notes and evidence from the required CI jobs.
