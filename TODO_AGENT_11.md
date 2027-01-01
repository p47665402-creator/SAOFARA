# Agent 11 — Performance and observability

Status: blocked_pending_CONTRACT_FROZEN
Branch: `agent/11-phase1-plan` (base: `develop`)

## Exclusive ownership
benchmarks/**, docs/performance/** and profiling harness only

## Phase 1 preparation
- Inventory existing performance instrumentation and benchmark targets.
- Define reproducible workloads for lex/parse, semantic analysis, IR and runtime.
- Specify metrics and regression thresholds; do not add production instrumentation before approval.
- After gate: add benchmark harness and publish measured baselines.

## Dependencies
- Agent 01
- Agent 02
- Agent 05
- Agent 06
- Agent 07
- Agent 08
- Agent 10

## Hard gates
- No implementation before `CONTRACT_FROZEN`.
- All PRs target `develop`; never push directly to `main`.
- Keep changes within ownership; coordinate cross-boundary work with Agent 01.
- No release tags or publication without explicit approval.
