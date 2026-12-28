# SAOFARA Security Audit Report

Version: 0.1.0

Date: 2026-12-28

Scope: compiler front end, SAO-IR optimizer and validator, textual LLVM backend,
native process execution, and the JSONL agent protocol.

## 1. Executive summary

This audit confirmed and corrected availability, process-launch and
defense-in-depth defects in the SAOFARA compiler. The corrected areas are:

- native execution had no timeout and no CPU or memory limit;
- `clang` and native programs were launched through `std::system()`;
- the recursive-descent parser had no nesting, token or AST-node limit;
- the optimizer and LLVM emitter trusted their input IR;
- JSONL input-stream failures ended the session without a structured error.

The resulting protections are resource guards and integrity checks. They are not
a sandbox. A successfully compiled native program still runs with the privileges
of the invoking user, can access the filesystem according to those privileges,
and may use operating-system services unless the host applies an external
sandbox.

## 2. Threat model

The audit considered these untrusted inputs:

- SAOFARA source text read from a file or supplied through the JSONL protocol;
- JSONL request framing and JSON values;
- SAO-IR supplied to the backend API by an embedding application;
- environment-selected toolchain paths (`SAOFARA_CLANG`) and output paths;
- programs selected by a user for native execution.

The audit did not assume that the compiler is a security boundary against a
malicious local user who can already execute arbitrary processes with the same
operating-system privileges. It did require that malformed compiler input must
not cause unbounded resource use, shell interpretation or invalid code
generation.

## 3. Confirmed findings

| ID | Finding | Severity | Effect | Status |
| --- | --- | --- | --- | --- |
| SAO-SEC-001 | Native execution waited indefinitely and applied no CPU or memory limit. | High (availability) | An infinite loop or child process could block the compiler and consume host resources. | Fixed |
| SAO-SEC-002 | `clang` and native programs were started through `std::system()` with shell quoting. | High (command execution integrity) | Shell metacharacters in a configured executable or output path were interpreted by the shell instead of passed as data. | Fixed |
| SAO-SEC-003 | The parser had no recursion-depth limit. | High (availability) | Deeply nested parentheses, composite types or blocks could exhaust the native stack and crash the compiler. | Fixed |
| SAO-SEC-004 | Source, token, AST-node and IR-size limits were absent. | High (availability) | Hostile input could force excessive memory use before diagnostics were produced. | Fixed |
| SAO-SEC-005 | The optimizer and LLVM emitter did not independently validate their input IR. | Medium (integrity) | A backend API caller could pass malformed SAO-IR and reach code generation without an invariant check. | Fixed |
| SAO-SEC-006 | A JSONL stream I/O failure ended processing silently with status 0. | Low (protocol integrity) | A truncated transport could be mistaken for a completed session. | Fixed |

Previously corrected temporary-file handling remains in place: each native
compilation uses a unique `mkdtemp` directory with owner-only permissions and
RAII cleanup. The audit verified that this behavior is preserved.

## 4. Applied corrections

### 4.1 Native process execution

- Added `NativeExecutionOptions` with a default 10-second wall-clock timeout,
  250 ms termination grace, 5-second CPU limit and 256 MiB memory limit.
- POSIX runs use `fork`/`execvp`, process groups, `RLIMIT_CPU`, `RLIMIT_AS`,
  `SIGTERM`, a grace period and `SIGKILL`.
- Windows runs use `CreateProcessW` without a shell, a suspended start, a job
  object when available, process-memory and process-time job limits, and forced
  job/process termination on timeout.
- `waitpid` handles `EINTR`, startup failures are reported through a
  close-on-exec error pipe, and children are reaped after termination.
- Exit statuses `127` and `128` remain legitimate program exit statuses.
- Timeouts and terminating signals are explicit backend errors.

### 4.2 Clang launch

- Removed `std::system()` and shell quoting.
- Arguments are passed separately to `execvp` on POSIX and through a quoted
  Windows command line with `CreateProcessW`.
- Clang runs with a 60-second timeout, 60-second CPU limit and 1 GiB memory
  limit.
- The temporary LLVM source and output directory behavior is unchanged.

### 4.3 Parser and compiler limits

- `ResourceLimits` defines source bytes, token count, AST-node count, parser
  depth, semantic depth, IR function/block/value/instruction counts and
  optimizer iterations.
- Lexer: `SAO-LEX-004` for oversized source and `SAO-LEX-005` for token
  exhaustion.
- Parser: `SAO-PARSE-006` for excessive nesting and `SAO-PARSE-007` for
  AST-node exhaustion.
- Semantic analyzer: `SAO-SEM-004` for excessive semantic recursion.
- CLI source loading streams through a fixed-size buffer and rejects a file as
  soon as it crosses the 8 MiB limit.
- The CLI entry point catches `std::bad_alloc` and returns a controlled error
  instead of terminating unexpectedly.

### 4.4 IR validation and optimization

- The optimizer validates its input before any transformation.
- It validates the module after every optimizer pass that changes the module.
- CFG simplification removes newly unreachable blocks before validation.
- The optimizer exposes `ok` and structured diagnostics.
- The LLVM emitter validates SAO-IR and refuses to emit invalid modules.
- The validator enforces configured IR size limits with `SAO-IR-004` and bounds
  recursive type validation.

### 4.5 JSONL protocol

- The existing 1 MiB request-line limit is preserved.
- Oversized lines are consumed without unbounded buffering and produce
  `SAO-AGENT-008`; the session continues.
- Malformed JSON produces `SAO-AGENT-003`; the next request is still processed.
- An input-stream failure produces one structured `SAO-AGENT-007` response and
  returns status 1.
- An out-of-memory failure during request processing attempts one structured
  `SAO-AGENT-007` response and returns status 1.
- JSON nesting remains limited to 128 levels.

## 5. Files modified

- `include/saofara/support/limits.hpp`
- `include/saofara/diagnostics/diagnostic.hpp`
- `include/saofara/lexer/lexer.hpp`, `src/lexer/lexer.cpp`
- `include/saofara/parser/parser.hpp`, `src/parser/parser.cpp`
- `include/saofara/sema/semantic_analyzer.hpp`,
  `src/sema/semantic_analyzer.cpp`
- `include/saofara/ir/validator.hpp`, `src/ir/validator.cpp`
- `include/saofara/ir/optimizer.hpp`, `src/ir/optimizer.cpp`
- `src/backend/llvm_emitter.cpp`
- `include/saofara/backend/llvm_backend.hpp`, `src/backend/toolchain.cpp`
- `src/protocol/compiler.cpp`, `src/protocol/transport.cpp`
- `src/main.cpp`
- `tests/support/test_support.hpp`
- `tests/lexer/lexer_tests.cpp`
- `tests/parser/parser_tests.cpp`
- `tests/ir/ir_tests.cpp`
- `tests/backend/llvm_backend_tests.cpp`
- `tests/protocol/protocol_tests.cpp`
- `README.md`, `AGENTS.md`, `DIAGNOSTICS.md`,
  `NATIVE_BACKEND_SPECIFICATION.md`, `docs/agent/protocol.md`
- `SECURITY_AUDIT_REPORT.md`, `SECURITY_SPECIFICATION.md`

## 6. Regression tests added

- Lexer source-size and token-count limits.
- Parser hostile parenthesis nesting, nested composite types, AST-node limit and
  semantic depth limit.
- Optimizer rejection of invalid IR, zero-iteration budget, per-pass validation
  and IR instruction limit.
- Validator rejection of excessive IR type nesting.
- Native timeout enforcement with process cleanup and rejection of a zero
  timeout.
- Object emission to a path containing shell metacharacters without creating an injected marker file.
- CLI rejection of a source file larger than 8 MiB.
- LLVM emission rejection of invalid SAO-IR.
- JSONL malformed-request recovery and structured stream-failure reporting.

## 7. Test results

Local Linux builds use C++20. The LLVM configuration uses Clang 19.1.7.

| Validation | Result |
| --- | --- |
| Non-LLVM warnings-as-errors suite | 42/42 passed |
| LLVM warnings-as-errors suite | 52/52 passed |
| Non-LLVM ASan + UBSan with leak detection | 42/42 passed |
| LLVM ASan + UBSan with leak detection | 52/52 passed |
| Targeted lexer/parser/sema/IR/protocol/backend suites | 6/6 passed |
| Native timeout regression | passed |
| Shell-metacharacter output path regression | passed |
| CLI 8 MiB source limit | passed |
| Invalid SAO-IR rejected before LLVM | passed |

GitHub Actions run `52265120038` for implementation commit `3298396` passed all
six jobs: Build and Test, Warnings as Errors, ASan and UBSan, LLVM Backend with
ASan and UBSan, LLVM Backend with Warnings as Errors, and MSVC Build and Test.
No test is declared successful without a completed local or CI result.

## 8. Residual risks and limitations

- Native execution is not a sandbox. Filesystem, network and OS access remain
  governed by the invoking account.
- POSIX memory enforcement uses `RLIMIT_AS`, which limits virtual address space;
  it is not a per-allocation quota and some platforms may enforce it
  differently.
- Windows limits depend on job-object assignment. If the host denies assignment,
  timeout still terminates the primary process, but descendant termination may
  be less complete.
- A process that deliberately escapes its process group or job can outlive the
  primary timeout path, subject to host policy.
- The clang process is trusted to parse emitted textual LLVM IR; output is only
  produced from validated SAO-IR, but clang itself is external trusted code.
- The 8 MiB source, 1 MiB JSONL, token, AST and IR limits are configurable
  through the C++ API defaults. The CLI intentionally uses the safe defaults.
- Deeply nested in-memory `ir::Module` objects supplied by an embedding
  application can still consume memory before the validator rejects them. The
  source compilation path is bounded earlier by parser and semantic limits.
