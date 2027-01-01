# Agent 02 — Data & Compiler Model Engineer

Status: review_complete_pending_ci
Base: develop
Branch: agent/02-data-engineering

## Repository-specific correction
The repository is a C++20 compiler. No relational database, ORM, SQL migrations or persistent application data layer is present in the inspected baseline. Creating `db/`, SQL migrations or PostgreSQL models would be architectural invention and is out of scope.

## Phase 1 work
- Review `schema/saofara-protocol-1.0.schema.json` and `docs/agent/protocol.md`.
- Review AST/type and SAO-IR specifications for consistency with implementation.
- Identify missing/ambiguous data contracts and compatibility risks.
- Recommend changes only within approved compiler-model ownership boundaries.

## Review result
The role is mapped to protocol, AST/type, memory/ownership and SAO-IR contracts. Detailed findings: `docs/architecture/agent-02-contract-review.md`.

## Remaining gate
Await Agent 10 CI completion and Agent 01 acceptance before CONTRACT_FROZEN. Do not create database artifacts.

## Acceptance
A concise contract review with evidence from existing schemas/specifications, no speculative models, and compatibility tests identified.
