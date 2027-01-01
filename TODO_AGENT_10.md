# Agent 10 — DevOps & CI/CD

Status: in_progress
Base: develop
Branch: agent/10-devops

## Current stack
C++20 + CMake + CTest; GitHub Actions already runs Linux, MSVC, macOS, warnings-as-errors, ASan/UBSan, fuzz smoke tests and LLVM jobs.

## Phase 1 tasks
- Ensure pull requests targeting develop run the existing CI matrix.
- Ensure pushes to develop and agent/* branches trigger CI.
- Preserve least-privilege workflow permissions and existing build/test coverage.
- Do not change compiler source or language contracts.

## Acceptance
Workflow syntax is valid, PRs to develop trigger checks, no secrets are introduced, and existing jobs remain intact.
