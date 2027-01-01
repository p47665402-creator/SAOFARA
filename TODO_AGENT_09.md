# Agent 09 — Security and AppSec

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/09-phase1-plan`
Base: `develop`

## Exclusive ownership perimeter
security/**, tests/security/** and security review documents; no production code edits without finding approval

## Phase 1 — read-only preparation
- Threat-model parser, protocol, interpreter, native sandbox and file/network boundaries.
- Review sandbox enforcement and untrusted source handling; document assumptions and bypass classes.
- Review fuzz targets and propose security regression tests.
- After gate: publish evidence-backed findings; fixes require explicit finding approval and isolated PRs.

## Dependencies
- Agent 01
- Agent 02
- Agent 05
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
