# SAOFARA Portability Specification

- Version: 0.1.1
- Status: Engineering contract
- Implementation language: C++20
- Build system: CMake 3.20+

## 1. Purpose

This document distinguishes platforms that are implemented and continuously tested from platforms that are only architectural targets. A platform is not supported merely because source code contains a conditional compilation branch.

## 2. Portability layers

SAOFARA has four independently assessed portability layers:

1. **Compiler host** — building and running the C++ compiler.
2. **Reference execution** — interpreting SAOFARA programs on the host.
3. **Native toolchain** — emitting and linking native programs through Clang and LLVM-compatible textual IR.
4. **Native process isolation** — applying timeout, resource, filesystem and process restrictions to native executions.

A platform may support the first two layers without supporting the last two.

## 3. Current support evidence

| Host/platform | Compiler build | Reference interpreter | Native backend | Isolation |
| --- | --- | --- | --- | --- |
| Linux x86-64 | CI-tested with GCC/Clang | CI-tested | CI-tested in LLVM jobs | Linux-specific seccomp/Landlock path |
| Windows x86-64 | CI-tested with MSVC | CI-tested | Not covered by current CI | Windows job-object implementation |
| macOS (runner architecture) | CI-tested only after the macOS job passes | CI-tested only after the macOS job passes | Not covered by current CI | POSIX path; no Linux seccomp/Landlock |
| Linux AArch64 | Not yet CI-proven | Not yet CI-proven | Not yet CI-proven | Kernel and distribution dependent |
| Android/Termux | Not a declared release target | Not yet CI-proven | Not yet CI-proven | Kernel restrictions may prevent mandatory isolation |

This table is an evidence ledger, not a promise that every feature is available on every machine. CI results are authoritative.

## 4. Platform abstraction rules

- Platform-specific process creation, resource limits and isolation belong behind the backend sandbox interface.
- Portable compiler stages must not include operating-system headers or call platform APIs directly.
- Linux-only headers and syscalls must remain inside Linux-specific translation units or preprocessor guards.
- Windows APIs must remain inside Windows-specific translation units.
- POSIX availability must not be interpreted as equivalent sandbox strength.
- Capability probes must report each capability independently.
- Required isolation must fail closed when a mandatory capability is absent.
- Best-effort mode must expose degraded isolation to the caller.
- Temporary paths should use `std::filesystem`, except where secure platform primitives are required.
- Native process text is UTF-8; platform path conversion must be explicit and checked.

## 5. Build requirements

Supported compiler families targeted by the project are GCC, Clang and MSVC with C++20 support. Compiler-specific warning, linker and sanitizer flags must be scoped to the compiler family that accepts them. Optional fuzzing must remain an explicit Clang/libFuzzer configuration.

LLVM integration is optional. Front-end and reference-interpreter targets must not require LLVM headers or libraries.

## 6. Target and ABI policy

The compiler host and generated-code target are distinct concepts. The current native backend invokes Clang for the host target; cross-compilation is not claimed.

Before exposing a target triple as supported, SAOFARA must define target architecture, OS triple, data layout, pointer width, integer and floating-point ABI, calling convention, symbol mangling, object format, linker requirements, runtime entry point and trap behavior.

## 7. Required portability validation

Every platform promoted to supported status must pass:

1. Clean CMake configure and build with tests enabled.
2. Full CTest suite.
3. CLI smoke tests for check, run, inspect and protocol output.
4. Deterministic output checks independent of absolute paths and timestamps.
5. Sandbox capability tests that assert reported capabilities rather than assuming Linux behavior.
6. Native backend tests when that backend is declared supported.
7. A documented compiler, OS, architecture and CMake version.

Adding a CI job is not equivalent to a passing CI result.

## 8. Roadmap

- **P0:** Linux x86-64 reference and native pipeline; Windows compiler build.
- **P1:** macOS compiler and interpreter CI; clarify sandbox degradation.
- **P2:** Linux AArch64 compiler, interpreter and native backend CI.
- **P3:** Windows native backend and explicit Windows isolation guarantees.
- **P4:** Cross-compilation and target-triple support.
- **Separate decision:** Android/Termux support based on process and kernel isolation primitives.

## 9. Exit criteria

Portability is complete only when every claimed platform has reproducible CI, a documented feature matrix, explicit unsupported-capability behavior and passing tests for the layers it claims to support.
