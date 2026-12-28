# SAOFARA Security Audit Report

Version: 0.1.1

Date: 2026-12-27

Scope: compiler front end, SAO-IR optimizer and validator, textual LLVM backend,
native process execution and sandbox, JSONL agent protocol, fuzzing harness and
CI validation.

## 1. Executive summary

This audit confirmed and corrected availability, process-launch and
defense-in-depth defects in the SAOFARA compiler. The corrected areas are:

- native execution had no timeout and no CPU or memory limit;
- `clang` and native programs were launched through `std::system()`;
- the recursive-descent parser had no nesting, token or AST-node limit;
- the optimizer and LLVM emitter trusted their input IR;
- JSONL input-stream failures ended the session without a structured error.

Version 0.1.1 adds an operating-system sandbox for Linux native execution,
libFuzzer coverage for all compiler input boundaries, and tighter default nesting
limits. Linux native programs now run under Landlock filesystem confinement, a
seccomp syscall denylist, process-group containment and resource limits.
Required mode is fail-closed. Windows uses a job object but does not provide
filesystem or syscall isolation. A sandboxed program still runs with the
remainder of the invoking user's privileges, so the sandbox is defense in depth,
not a replacement for host-level isolation or a container.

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
| SAO-SEC-007 | Native programs had resource limits but no filesystem, network or process-creation isolation. | High (containment) | A compiled program could read sensitive files, open sockets or create processes with the invoking user's privileges. | Fixed on Linux; partial on Windows |
| SAO-SEC-008 | The default parser and semantic nesting limit of 512 was too high for the available stack under sanitizer frames. | High (availability) | Fuzzed deeply nested parentheses produced an ASan stack-overflow crash. | Fixed |
| SAO-SEC-009 | Compiler input boundaries had no continuous fuzzing. | Medium (assurance) | Regressions in lexer, parser, validator or emitter robustness could go undetected. | Fixed |
| SAO-SEC-010 | Capability reporting did not expose native sandbox status. | Low (observability) | Agents could not decide whether native execution was isolated. | Fixed |
| SAO-SEC-011 | The sandbox child allocated memory after applying `RLIMIT_AS`, which failed under ASan with the LLVM backend. | High (availability) | Native execution failed nondeterministically when the compiler was built with sanitizers. | Fixed |
| SAO-SEC-012 | The interpreter default of 1024 call frames exceeded the main-thread stack under Clang ASan. | High (availability) | A valid recursion-heavy program crashed the interpreter instead of reporting `SAO-RUN-001`. | Fixed |

Previously corrected temporary-file handling remains in place: each native
compilation uses a unique `mkdtemp` directory with owner-only permissions and
RAII cleanup. The audit verified that this behavior is preserved.

## 4. Applied corrections

### 4.1 Native process execution

- Added `NativeExecutionOptions` with a default 10-second wall-clock timeout,
  250 ms termination grace, 5-second CPU limit, 256 MiB memory limit, 16 MiB
  output-file limit and a process limit. Non-positive timeouts and CPU limits
  are rejected, and memory limits below 16 MiB are rejected.
- POSIX runs use `fork`/`execvp`, process groups, `RLIMIT_CPU`, `RLIMIT_AS`,
  `RLIMIT_FSIZE`, `RLIMIT_NPROC`, `SIGTERM`, a grace period and `SIGKILL`.
- Resource limits are applied after Landlock, seccomp and argv allocation, so
  sanitizer-backed child setup cannot fail while allocating under
  `RLIMIT_AS`.
- Windows runs use `CreateProcessW` without a shell, a suspended start, a job
  object with process-memory, process-time, active-process, UI-handle and
  kill-on-close limits, and forced job/process termination on timeout.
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

### 4.5 Parser and semantic depth defaults

- `max_parse_depth` and `max_semantic_depth` now default to 64.
- The parser fuzzer found a sanitizer stack overflow at the previous 512
  default. The lower bound keeps recursive-descent frames within the stack while
  accepting practical programs.
- The interpreter call-depth limit is now 512 frames. The previous 1024-frame
  limit overflowed the main-thread stack under Clang ASan before the controlled
  `SAO-RUN-001` error could be produced.
- Regression tests cover deeply nested parentheses, IR resource limits, deep
  recursion within the limit and the call-depth error.

### 4.6 Linux native sandbox

- Added `include/saofara/backend/sandbox.hpp` and
  `src/backend/sandbox.cpp`.
- `probe_sandbox()` reports the backend, Landlock ABI, filesystem restriction,
  syscall filter, process containment and resource-limit status.
- Linux required mode installs `PR_SET_NO_NEW_PRIVS`, a Landlock ruleset and a
  seccomp denylist before execution.
- Landlock allows reads on `/usr`, `/lib`, `/lib64`, `/dev/urandom`, the working
  directory and the executable directory. It allows execute access on `/` and
  the executable file. All writes are denied except `/dev/null` and inherited
  standard streams.
- The seccomp filter returns `KILL_PROCESS` for network, process-creation,
  namespace, mount, privilege, tracing and related syscalls. `fork`, `vfork` and
  `clone` are denied, so a sandboxed program cannot create child processes.
- Required mode fails closed if Landlock ABI 4 or seccomp is unavailable.
  Best-effort mode reports degraded isolation, and disabled mode keeps resource
  limits and timeout cleanup only.
- The protocol `capabilities` response exposes `native_sandbox` and advertises
  `native_sandbox` when mandatory controls are available.
- The CLI accepts `--native-sandbox=required|best-effort|disabled`.
- Windows uses a job object and reports no filesystem or syscall isolation.
  Other POSIX hosts use process groups and rlimits only.

### 4.7 Fuzzing harness

- Added seven libFuzzer targets: lexer, parser, semantic analyzer, JSON reader,
  IR validator, IR optimizer and LLVM emitter.
- Added `tests/fuzz/ir_fuzz_support.hpp`, per-target seed corpora and
  `tests/fuzz/run_fuzz_smoke.sh`.
- The CMake option `SAOFARA_BUILD_FUZZERS=ON` is opt-in and uses Clang
  `-fsanitize=fuzzer-no-link,address,undefined` for all targets.
- GitHub Actions runs each target for ten seconds, uploads crash artifacts and
  fails on a crash or timeout.
- The parser fuzzer discovered the stack overflow recorded in SAO-SEC-008. The
  crashing input is reduced and represented by regression tests rather than
  committed raw fuzz output.
- The lexer, sema, JSON, IR validator, IR optimizer and LLVM emitter targets
  completed local smoke runs without a crash.

### 4.8 JSONL protocol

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
- `include/saofara/backend/sandbox.hpp`, `src/backend/sandbox.cpp`
- `src/protocol/compiler.cpp`, `src/protocol/transport.cpp`
- `src/protocol/export.cpp`
- `src/main.cpp`
- `tests/support/test_support.hpp`
- `tests/lexer/lexer_tests.cpp`
- `tests/parser/parser_tests.cpp`
- `tests/ir/ir_tests.cpp`
- `tests/backend/llvm_backend_tests.cpp`
- `tests/sandbox/sandbox_tests.cpp`, `tests/sandbox/sandbox_child.cpp`
- `tests/fuzz/*_fuzzer.cpp`, `tests/fuzz/ir_fuzz_support.hpp`,
  `tests/fuzz/run_fuzz_smoke.sh`, `tests/fuzz/corpus/`
- `tests/protocol/protocol_tests.cpp`
- `tests/cli/run_native_sandbox.cmake`
- `CMakeLists.txt`, `.github/workflows/ci.yml`
- `README.md`, `AGENTS.md`, `DIAGNOSTICS.md`, `FUZZING.md`,
  `NATIVE_BACKEND_SPECIFICATION.md`, `docs/agent/protocol.md`
- `SECURITY_AUDIT_REPORT.md`, `SECURITY_SPECIFICATION.md`

## 6. Regression tests added

- Lexer source-size and token-count limits.
- Parser hostile parenthesis nesting, nested composite types, AST-node limit,
  semantic depth limit and the default 64-level nesting regression.
- Optimizer rejection of invalid IR, zero-iteration budget, per-pass validation
  and IR instruction limit.
- Validator rejection of excessive IR type nesting.
- Native timeout enforcement with process cleanup and rejection of a zero
  timeout.
- Object emission to a path containing shell metacharacters without creating an injected marker file.
- CLI rejection of a source file larger than 8 MiB.
- LLVM emission rejection of invalid SAO-IR.
- JSONL malformed-request recovery and structured stream-failure reporting.
- Sandbox capability probing and required-mode startup.
- Sandbox filesystem read and write denial outside the allowed set.
- Sandbox network syscall denial.
- Sandbox child-process creation denial.
- Sandbox memory and timeout enforcement.
- CLI required, best-effort and invalid sandbox-mode handling.
- Protocol `native_sandbox` capability export.
- Seven libFuzzer targets with per-target seed corpora and a CI smoke runner.

## 7. Test results

Local Linux builds use C++20. The LLVM configuration uses Clang 19.1.7.

| Validation | Result |
| --- | --- |
| Non-LLVM warnings-as-errors suite | 43/43 passed |
| LLVM warnings-as-errors suite | 55/55 passed |
| Non-LLVM ASan + UBSan with leak detection | 43/43 passed |
| LLVM ASan + UBSan with leak detection | 55/55 passed |
| Clang ASan + UBSan non-LLVM suite | 43/43 passed |
| Targeted lexer/parser/sema/IR/protocol/backend suites | 6/6 passed |
| Native sandbox suite | passed on Landlock ABI 4 |
| Fuzzing smoke run, all seven targets | passed |
| Native timeout and memory limit regression | passed |
| Shell-metacharacter output path regression | passed |
| CLI 8 MiB source limit | passed |
| Invalid SAO-IR rejected before LLVM | passed |

The 0.1.0 audit recorded GitHub Actions run `52265120038` for commit `3298396`
passing all six jobs. The 0.1.1 release adds a seventh job, `Fuzzing smoke
tests`, to the same six-job matrix. Its first CI result is recorded in the
repository history; no result is declared successful before the run completes.

## 8. Residual risks and limitations

- The Linux sandbox is defense in depth, not a virtual machine. The program
  retains the invoking user's UID and any capabilities that survive
  `PR_SET_NO_NEW_PRIVS`. Landlock grants execute access on `/`, so the program
  can replace itself with an existing executable; it cannot create a new
  executable because writes are denied, and seccomp blocks process creation.
- The seccomp filter is a denylist. It blocks the syscalls exercised by the test
  suite and the documented attack classes, but it is not a syscall allowlist.
- Windows provides job-object resource and lifetime limits but no filesystem or
  syscall isolation. Required mode there reports isolation as degraded.
- Other POSIX hosts have process groups and rlimits only. Required mode fails
  when filesystem or syscall isolation is requested.
- Landlock requires ABI 4 or newer. Older kernels fail required mode instead of
  silently weakening isolation.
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
- The fuzzing CI job runs each target for ten seconds. It is a regression smoke
  test, not a coverage guarantee. Longer campaigns remain a developer activity.
- The fuzz targets stop at compiler APIs. They do not compile or execute native
  programs and do not fuzz the sandbox itself.
- The 8 MiB source, 1 MiB JSONL, token, AST and IR limits are configurable
  through the C++ API defaults. The CLI intentionally uses the safe defaults.
- Deeply nested in-memory `ir::Module` objects supplied by an embedding
  application can still consume memory before the validator rejects them. The
  source compilation path is bounded earlier by parser and semantic limits.
