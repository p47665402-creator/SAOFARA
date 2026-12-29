# SAOFARA Portability Specification

- Version: 0.1.1
- Status: Initial engineering contract
- Implementation language: C++20
- Build system: CMake 3.20+
- Related documents: `COMPILER_ARCHITECTURE.md`, `BUILD_SYSTEM_SPECIFICATION.md`, `RUNTIME_SPECIFICATION.md`, `PROJECT_STRUCTURE.md`

## 1. Purpose

This document separates platform support that is implemented and continuously
tested from platforms that are only architectural targets. A platform is not
considered supported merely because the C++ source contains a conditional
compilation branch.

## 2. Portability layers

SAOFARA has four independently assessed portability layers:

1. **Compiler host** — building and running the C++ compiler.
2. **Reference execution** — interpreting SAOFARA programs on the host.
3. **Native toolchain** — emitting and linking native programs through Clang
   and LLVM-compatible textual IR.
4. **Native process isolation** — applying timeout, resource, filesystem and
   process restrictions to native executions.

A platform may support the first two layers without supporting the last two.

## 3. Current support evidence

| Host/platform | Compiler build | Reference interpreter | Native backend | Isolation |
| --- | --- | --- | --- | --- |
| Linux x86-64 | CI-tested with GCC/Clang | CI-tested | CI-tested when LLVM job runs | Linux-specific seccomp/Landlock path |
| Windows x86-64 | CI-tested with MSVC | CI-tested | Not covered by current CI | Windows job-object implementation |
| macOS x86-64 | CI job added; pending result | Pending CI result | Not covered by current CI | POSIX process path; no Linux seccomp/Landlock |
| Linux AArch64 | Architectural target; not yet CI-proven | Not yet CI-proven | Not yet CI-proven | Kernel and distribution dependent |
| Android/Termux | Not a declared release target | Not yet CI-proven | Not yet CI-proven | Kernel restrictions may prevent mandatory isolation |

The table is an evidence ledger, not a promise that every feature is available
on every machine. The CI workflow is authoritative for automated coverage.

## 4. Platform abstraction rules

- Platform-specific process creation, resource limits and isolation belong
  behind the backend sandbox interface.
- Portable compiler stages must not include operating-system headers or call
  platform APIs directly.
- Linux-only headers and syscalls must remain inside Linux preprocessor guards.
- Windows APIs must remain inside Windows-specific translation units.
- POSIX availability must not be interpreted as equivalent sandbox strength.
- A sandbox capability probe must report each capability independently.
- Required isolation must fail closed when a mandatory capability is absent.
  Best-effort mode must expose degraded isolation to the caller.
- Temporary files and paths must be handled through
  `std::filesystem` except where a platform primitive is required for secure
  creation.
- Text exchanged with the native process interface is UTF-8. Platform-native
  path conversion must be explicit and checked.

## 5. Compiler and build requirements

The supported compiler families are:

- GCC with C++20 support;
- Clang with C++20 support;
- MSVC with C++20 support.

CMake must keep compiler-specific warning, linker and sanitizer flags scoped to
the compiler family that accepts them. Optional fuzzing must remain an explicit
Clang/libFuzzer configuration and must not affect ordinary builds.

LLVM integration is optional. Enabling the backend must not make lexer,
parser, semantic analysis, IR validation or reference interpretation depend on
LLVM headers or libraries.

## 6. Target and ABI policy

The compiler host and generated-code target are distinct concepts. The current
native backend invokes Clang for the host target; cross-compilation is not
claimed.

Before a target triple is exposed as a supported option, SAOFARA must define:

- target architecture and operating-system triple;
- data layout and pointer width;
- integer and floating-point ABI;
- calling convention and symbol mangling;
- object format and linker requirements;
- runtime entry point and required symbols;
- target-specific trap and process-exit behavior.

No target-specific layout may be inferred from the compiler host when compiling
for a different target.

## 7. Required portability validation

Every platform promoted to supported status must pass:

1. Clean CMake configure and build with tests enabled.
2. Full CTest suite.
3. CLI smoke tests for check, run, inspect and protocol output.
4. Deterministic output checks that do not depend on absolute paths or host
   timestamps.
5. Sandbox capability tests that assert the reported capabilities rather than
   assuming Linux behavior on other operating systems.
6. Native backend tests, when that backend is declared supported.
7. A documented compiler, OS, architecture and CMake version.

A CI job being added is not equivalent to a passing CI result.

## 8. Portability roadmap

- **P0:** Linux x86-64 reference and native pipeline; Windows compiler build.
- **P1:** macOS compiler and interpreter CI; clarify sandbox degradation.
- **P2:** Linux AArch64 compiler, interpreter and native backend CI.
- **P3:** Windows native backend and explicit Windows isolation guarantees.
- **P4:** cross-compilation and target-triple support.
- **Separate decision:** Android/Termux support, based on available process and
  kernel isolation primitives.

## 9. Exit criteria

Portability is complete only when every claimed platform has a reproducible CI
job, a documented feature matrix, explicit unsupported-capability behavior and
passing tests for the layers it claims to support.
