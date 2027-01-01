# Agent 03 — Frontend language — lexer, parser and AST

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/03-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
src/lexer/**, src/parser/**, src/ast/** and their focused tests only

## Phase 1 — read-only preparation
- Map the current lexer/parser/AST implementation and grammar coverage.
- List syntax gaps against GRAMMAR.md with minimal reproducible examples.
- Propose parser/AST interfaces without changing shared headers until CONTRACT_FROZEN.
- After gate: implement only approved grammar increments with lexer/parser unit tests.

## Dependencies
- Agent 01
- Agent 02

## Hard gates
- No implementation, shared interface changes, or cross-agent file edits before `CONTRACT_FROZEN`.
- All implementation PRs target `develop`; never push directly to `main`.
- Keep commits atomic and conventional; run focused tests before opening a PR.
- Do not claim test execution unless CI or a local run provides evidence.
- If a change crosses the ownership perimeter, request Agent 01 coordination first.

## Deliverable after gate
A scoped implementation PR with tests, compatibility notes and evidence from the required CI jobs.
