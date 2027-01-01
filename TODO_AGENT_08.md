# Agent 08 — QA automation and test engineering

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/08-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
tests/** except fuzz ownership delegated to Agent 09; test harness docs

## Phase 1 — read-only preparation
- Inventory unit, integration, protocol, CLI, fuzz and differential suites.
- Map every roadmap milestone to existing tests and uncovered behavior.
- Propose a test pyramid and deterministic regression fixture strategy.
- After gate: add non-overlapping tests and verify all supported build configurations.

## Dependencies
- Agent 01
- Agent 02
- Agent 03
- Agent 04
- Agent 05
- Agent 06
- Agent 07
- Agent 10

## Hard gates
- No implementation, shared interface changes, or cross-agent file edits before `CONTRACT_FROZEN`.
- All implementation PRs target `develop`; never push directly to `main`.
- Keep commits atomic and conventional; run focused tests before opening a PR.
- Do not claim test execution unless CI or a local run provides evidence.
- If a change crosses the ownership perimeter, request Agent 01 coordination first.

## Deliverable after gate
A scoped implementation PR with tests, compatibility notes and evidence from the required CI jobs.
