SAOFARA Security Specification

Document: Security Specification
Version: 0.1.1
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: implemented for compiler, protocol, native sandbox and fuzzing; ecosystem controls remain design

---

1. Purpose

This document defines the proposed security architecture and security requirements for the SAOFARA programming language and its ecosystem.

It establishes security principles, threat models, compiler protections, runtime requirements, memory safety constraints, dependency security, package integrity, and validation procedures.

This document describes an initial design only. It does not claim that any security mechanism has been implemented.

2. Security Objectives

SAOFARA aims to provide:

- Memory-safe programming by default.
- Strong static type checking.
- Explicit control over unsafe operations.
- Protection against common software vulnerabilities.
- Secure compiler behavior.
- Reliable package integrity.
- Safe dependency management.
- Runtime isolation where supported.
- Verifiable security properties.
- Clear diagnostics for security violations.
- Secure integration with AI coding agents.

Security must be treated as a core language property rather than an optional compiler feature.

3. Fundamental Security Principles

The design must follow these principles:

1. Secure by default.
2. Least privilege.
3. Defense in depth.
4. Explicit unsafe operations.
5. Memory safety.
6. Type safety.
7. Input validation.
8. Fail-safe behavior.
9. Reproducible builds.
10. Dependency integrity.
11. Auditable transformations.
12. Clear security diagnostics.

Convenience must not silently weaken security guarantees.

4. Security Scope

The security architecture covers:

- SAOFARA source code.
- Lexer and parser.
- Abstract syntax tree.
- Semantic analysis.
- Type checker.
- Verification engine.
- SAO-IR.
- SSA representation.
- Optimization passes.
- LLVM backend.
- Runtime.
- Standard library.
- Build system.
- Package manager.
- External dependencies.
- Compiler plugins, if introduced.
- AI agent interfaces.
- Generated binaries.
- Development and distribution infrastructure.

Each component must have documented security responsibilities.

5. Threat Model

The project should consider threats from:

- Malicious source code.
- Malformed source files.
- Malicious dependencies.
- Compromised package repositories.
- Malformed intermediate representations.
- Compiler implementation vulnerabilities.
- Unsafe native interoperability.
- Runtime attacks.
- Supply-chain compromise.
- Resource exhaustion.
- Incorrect compiler optimizations.
- Malicious AI-generated code.
- Compromised build environments.

The threat model must evolve as the language and ecosystem develop.

6. Security Assumptions

The initial design assumes:

- Compiler inputs may be untrusted.
- Package metadata may be malicious.
- Dependencies may contain vulnerabilities.
- AI-generated programs may contain unsafe operations.
- External native libraries may violate language guarantees.
- Build environments may be misconfigured.
- Runtime inputs may be adversarial.

The compiler must not assume that source code or dependencies are trustworthy.

7. Security Architecture

The proposed security architecture includes:

1. Source input validation.
2. Parser robustness.
3. Static type checking.
4. Semantic validation.
5. Memory safety verification.
6. Intermediate representation validation.
7. Safe optimization.
8. Backend validation.
9. Runtime protections.
10. Dependency verification.
11. Package integrity checks.
12. Security testing.

Each stage must reject invalid inputs or preserve explicit security boundaries.

8. Secure Language Defaults

The language should prefer secure defaults.

Potential requirements include:

- Strict type checking.
- No implicit unsafe pointer conversion.
- Explicit mutability.
- Controlled memory access.
- Defined integer overflow behavior.
- Explicit error handling.
- Restricted unsafe operations.
- Clear ownership and borrowing rules.
- No implicit privilege escalation.

Any exception to a secure default must be documented.

9. Type Safety

The type system must prevent invalid operations wherever possible.

It should enforce:

- Type compatibility.
- Valid conversions.
- Function signature correctness.
- Module interface consistency.
- Safe access to typed values.
- Valid generic constraints, if supported.
- Correct handling of nullable or optional values, if supported.

Unsafe type conversions must require explicit authorization and appropriate validation.

10. Memory Safety

Memory safety is a primary security objective.

The design must address:

- Use-after-free.
- Double-free.
- Buffer overflow.
- Out-of-bounds access.
- Invalid pointer dereferencing.
- Dangling references.
- Data races.
- Invalid object lifetimes.
- Memory corruption.

The ownership, borrowing, lifetime, and memory model specifications define the intended language-level guarantees.

The security architecture must ensure that compiler transformations preserve those guarantees.

11. Unsafe Operations

Some programs may require low-level operations that cannot be expressed safely through ordinary language constructs.

The language may provide an explicit unsafe mechanism.

Its design should require:

- Clearly identifiable unsafe regions.
- Documented safety requirements.
- Restricted access to unsafe functionality.
- Compiler diagnostics.
- Reviewable boundaries.
- Appropriate validation.
- Clear interoperability rules.

Unsafe code must not silently make surrounding safe code unsafe.

12. Pointer and Reference Security

Pointer and reference operations must follow explicit validity rules.

The design should address:

- Pointer provenance.
- Reference validity.
- Alignment.
- Lifetime.
- Mutability.
- Ownership.
- Nullability.
- Aliasing.
- Bounds.

Invalid pointer operations must be rejected where statically detectable or handled according to documented runtime rules.

13. Integer and Numeric Security

Numeric operations must follow the official numeric semantics.

The security design must address:

- Integer overflow.
- Integer underflow.
- Division by zero.
- Invalid shifts.
- Narrowing conversions.
- Signedness errors.
- Floating-point exceptional values.
- Size calculations.
- Allocation length calculations.

The compiler must not introduce arithmetic transformations that invalidate documented security guarantees.

14. Input Validation

All external inputs must be treated as untrusted.

The compiler and runtime should provide mechanisms for validating:

- Source files.
- Command-line arguments.
- Environment variables.
- File paths.
- Network data.
- Configuration files.
- Serialized values.
- Package metadata.
- Compiler options.

Validation must be explicit and appropriate to the input type.

15. Lexer and Parser Security

The lexer and parser must safely process malformed or adversarial input.

They should protect against:

- Excessively long tokens.
- Deeply nested expressions.
- Malformed syntax.
- Invalid encodings.
- Excessive recursion.
- Parser stack exhaustion.
- Integer overflow in source offsets.
- Excessive memory allocation.

Errors must produce controlled diagnostics rather than uncontrolled crashes.

16. Compiler Resource Limits

Compilation may consume significant CPU time and memory.

The compiler should support configurable limits for:

- Source file size.
- Token count.
- AST node count.
- Nesting depth.
- Compilation time.
- Memory consumption.
- Optimization time.
- Generated code size.

Resource exhaustion must be handled predictably.

Implemented in 0.1.0: `include/saofara/support/limits.hpp` defines source bytes
(8 MiB), tokens (1,048,576), AST nodes (1,048,576), parser and semantic depth
(512 each), IR functions, blocks, values and instructions, and optimizer
iterations. The lexer emits `SAO-LEX-004..005`, the parser emits
`SAO-PARSE-006..007`, the semantic analyzer emits `SAO-SEM-004`, and the IR
validator emits `SAO-IR-004`. The CLI rejects oversized files before loading
their complete contents.

17. Semantic Analysis Security

Semantic analysis must reject invalid program structures.

It should validate:

- Symbol resolution.
- Scope boundaries.
- Type constraints.
- Function signatures.
- Module visibility.
- Ownership rules.
- Lifetime constraints.
- Invalid control flow.
- Unsupported language constructs.

The compiler must not continue as though invalid semantic information were trustworthy.

18. Verification Engine

The verification engine is intended to validate required program properties.

Potential verification targets include:

- Type correctness.
- Memory safety conditions.
- Ownership invariants.
- Immutable and mutable borrowing rules (implemented).
- Lexical lifetime constraints (implemented); explicit lifetime annotations are
  future work.
- Control-flow validity.
- SSA consistency.
- Required unsafe boundaries.

Verification results should be explicit and traceable.

A failed mandatory verification must prevent the affected compilation output from being accepted.

19. Intermediate Representation Security

SAO-IR must be treated as a security-sensitive compiler representation.

Validation should cover:

- Instruction validity.
- Operand types.
- Control-flow structure.
- Definition-use consistency.
- Memory operation constraints.
- Function boundaries.
- Metadata validity.
- SSA invariants.

Malformed or inconsistent IR must be rejected before unsafe transformations or code generation.

Implemented in 0.1.0: the validator checks values, types, block targets,
terminators, SSA dominance, phi predecessors and configured size limits. The
LLVM emitter calls the validator and refuses to emit invalid modules.

20. Optimization Security

Optimization passes must preserve program semantics and security guarantees.

The optimizer must not:

- Remove required security checks.
- Introduce invalid memory access.
- Violate ownership rules.
- Create data races.
- Break control-flow invariants.
- Assume unverified pointer properties.
- Remove observable side effects.
- Generate invalid backend operations.

Every optimization pass should have documented preconditions and postconditions.

Critical transformations should be followed by appropriate verification.

Implemented in 0.1.0: the optimizer validates its input, validates after every
pass that changes the module, and returns `ok: false` with diagnostics if an
invariant fails. CFG simplification removes newly unreachable blocks before the
post-pass validation.

21. LLVM Backend Security

The LLVM backend must receive valid and verified compiler input.

The integration should address:

- LLVM version compatibility.
- Target configuration.
- Data layout consistency.
- Calling conventions.
- ABI compatibility.
- Pointer representation.
- Instruction validity.
- External library interfaces.

The compiler must validate its own assumptions rather than relying exclusively on backend behavior.

Implemented in 0.1.0: LLVM emission requires validated SAO-IR. Clang is launched
without a shell, with separate arguments, a 60-second timeout, a 60-second CPU
limit and a 1 GiB memory limit. Object and executable paths containing spaces or
quotes are passed as data.

22. Runtime Security

The runtime should provide secure execution support.

Potential requirements include:

- Safe allocation management.
- Valid memory access.
- Controlled resource handling.
- Defined failure behavior.
- Secure error propagation.
- Safe interaction with native libraries.
- Optional isolation facilities.

Runtime guarantees must be documented independently from operating-system security guarantees.

Implemented in 0.1.0: `NativeExecutionOptions` defines a 10-second wall-clock
timeout, 250 ms termination grace, 5-second CPU limit and 256 MiB memory limit.
POSIX uses process groups and `setrlimit`; Windows uses `CreateProcessW` and job
objects when available.

Implemented in 0.1.1: Linux native execution runs under Landlock filesystem
confinement and a seccomp denylist that rejects network, process-creation,
namespace, mount, privilege and tracing syscalls. Required mode fails closed when
the controls are unavailable. Limits include a 16 MiB output-file limit and a
process limit. Windows job objects add active-process, UI-handle and kill-on-close
limits but do not provide filesystem or syscall isolation. See
`SECURITY_AUDIT_REPORT.md` and `NATIVE_BACKEND_SPECIFICATION.md`.

23. Standard Library Security

The standard library should follow secure API design principles.

Potential requirements include:

- Safe file operations.
- Validated path handling.
- Safe string processing.
- Checked numeric operations.
- Explicit error handling.
- Secure resource cleanup.
- Safe network interfaces, if provided.
- Clear permission requirements.

Unsafe functionality must be isolated and documented.

24. Concurrency Security

Concurrency support must prevent or control unsafe shared-state access.

The design should address:

- Data races.
- Race conditions.
- Deadlocks.
- Resource starvation.
- Synchronization correctness.
- Atomic operations.
- Shared ownership.
- Memory ordering.

Concurrency guarantees must be explicit.

The compiler must not introduce concurrency-related behavior that violates the language memory model.

25. Native Interoperability

Interaction with C, C++, operating-system APIs, and other native interfaces may expose programs to unsafe behavior.

The design should require:

- Explicit foreign-function interfaces.
- ABI validation.
- Type compatibility checks.
- Ownership documentation.
- Lifetime documentation.
- Error boundary handling.
- Clear unsafe boundaries.

External native code must not automatically inherit SAOFARA memory safety guarantees.

26. Build System Security

The build system must protect the compilation process.

Potential requirements include:

- Explicit build configuration.
- Controlled environment variables.
- Safe temporary files.
- Validated paths.
- Restricted build scripts.
- Reproducible build options.
- Dependency verification.
- Clear toolchain identification.

Build scripts must not be assumed safe merely because they belong to a project.

27. Package Manager Security

The package manager must protect package installation and dependency resolution.

Potential mechanisms include:

- Package integrity verification.
- Cryptographic checksums.
- Authenticated package metadata.
- Secure transport.
- Dependency version constraints.
- Lockfile validation.
- Dependency provenance.
- Repository configuration.
- Clear installation permissions.

Package installation must not silently execute untrusted code without an explicit and documented mechanism.

28. Dependency Security

Dependencies must be treated as potential attack surfaces.

The ecosystem should support:

- Dependency inventory.
- Version tracking.
- Vulnerability reporting.
- Integrity verification.
- Provenance information.
- Dependency update procedures.
- Removal of compromised packages.

The project should define a process for responding to vulnerable dependencies.

29. Supply-Chain Security

The software supply chain must be considered part of the security architecture.

Potential controls include:

- Signed releases.
- Verified source archives.
- Reproducible builds.
- Protected release workflows.
- Build provenance.
- Dependency integrity checks.
- Published security advisories.
- Release artifact checksums.

Release procedures must be documented and auditable.

30. Cryptographic Security

Cryptographic functionality should rely on established and reviewed implementations.

The project should avoid designing proprietary cryptographic algorithms.

Potential requirements include:

- Trusted cryptographic libraries.
- Secure random number generation.
- Appropriate key handling.
- Safe comparison operations.
- Documented cryptographic interfaces.
- Explicit algorithm selection.
- Deprecation of insecure algorithms.

Cryptographic implementation choices require separate security review.

31. AI Agent Security

SAOFARA is designed with AI agents as an important target audience.

The AI agent interface must be designed to reduce unsafe code generation.

Potential capabilities include:

- Machine-readable security diagnostics.
- Explicit unsafe-operation reporting.
- Structured verification results.
- Clear type errors.
- Ownership and lifetime explanations.
- Security constraint metadata.
- Rejection reasons for invalid transformations.

AI agents must not be granted implicit authority to bypass compiler security rules.

Generated code remains subject to the same compiler verification requirements as manually written code.

32. Compiler Plugin Security

If compiler plugins are introduced, their security model must be documented.

The design should consider:

- Plugin permissions.
- Plugin provenance.
- Version compatibility.
- Input validation.
- Execution isolation.
- Resource limits.
- API stability.
- Failure containment.

Untrusted plugins must not receive unrestricted access by default.

33. Runtime Isolation

Optional runtime isolation may be considered for executing untrusted programs.

Potential mechanisms include:

- Process isolation.
- Operating-system permissions.
- Resource limits.
- Restricted filesystem access.
- Restricted network access.
- Sandboxing integrations.

These mechanisms may depend on the host operating system.

Implemented in 0.1.1: Linux uses Landlock, seccomp, process groups and rlimits.
Windows uses a job object. The sandbox is defense in depth and does not replace a
container, virtual machine or host policy. Capabilities are reported through
`probe_sandbox()` and the protocol `capabilities` response.

SAOFARA must clearly distinguish language-level guarantees from external sandbox protections.

34. Error Handling and Failure Safety

Security-sensitive failures must be explicit.

The compiler and runtime should handle:

- Invalid input.
- Failed verification.
- Allocation failure.
- Resource exhaustion.
- Invalid package metadata.
- Backend errors.
- Runtime safety violations.
- External library failures.

Failures must not silently result in acceptance of invalid output.

Sensitive internal information should not be exposed unnecessarily through diagnostics.

35. Security Diagnostics

Security diagnostics should be precise and actionable.

A diagnostic may contain:

- Security issue identifier.
- Severity.
- Source location.
- Affected component.
- Explanation.
- Relevant security rule.
- Suggested corrective action.
- Verification status.

The diagnostic system should support human-readable and machine-readable output.

36. Security Testing

The security architecture should be validated through:

- Unit tests.
- Integration tests.
- Regression tests.
- Parser fuzzing.
- IR fuzzing.
- Property-based testing.
- Differential testing.
- Memory safety tests.
- Dependency audits.
- Static analysis.
- Dynamic analysis.
- Adversarial input testing.

Security testing must be continuous throughout implementation.

Implemented evidence for 0.1.0 and 0.1.1:

- hostile parser nesting, AST-node and semantic-depth tests;
- default 64-level parser and semantic nesting regression tests;
- lexer source and token limit tests;
- seven libFuzzer targets with seed corpora and a CI smoke run;
- optimizer invalid-input, zero-iteration and IR-limit tests;
- IR type-depth validation tests;
- native timeout and process-cleanup tests;
- shell-free object emission with spaces and quotes in the path;
- invalid SAO-IR rejection before LLVM emission;
- JSONL oversized-line, malformed-JSON recovery and stream-failure tests;
- non-LLVM and LLVM warning-as-error, ASan and UBSan suites;
- Windows MSVC CI build and test.

37. Vulnerability Management

The project should establish a vulnerability management process.

It should define:

- Vulnerability reporting channels.
- Severity classification.
- Reproduction requirements.
- Affected version identification.
- Remediation procedures.
- Security patch releases.
- Advisory publication.
- Resolution tracking.

Security reports should be handled responsibly.

38. Security Severity Classification

The project may use the following severity categories:

- Critical: severe compromise of security guarantees or broad impact.
- High: significant vulnerability with serious consequences.
- Medium: limited but meaningful security impact.
- Low: minor security weakness.
- Informational: security-relevant observation without a demonstrated vulnerability.

Severity assessment must consider impact, exploitability, and affected components.

39. Security Auditing

The project should support independent security reviews.

Audit targets may include:

- Compiler architecture.
- Memory model.
- Unsafe operations.
- Runtime implementation.
- Package manager.
- Cryptographic integration.
- Native interoperability.
- Build infrastructure.
- Release process.

Audit findings should be documented, tracked, and retested after remediation.

40. Security Documentation

The project should maintain:

- Security architecture documentation.
- Threat model documentation.
- Unsafe code guidelines.
- Dependency security policy.
- Vulnerability disclosure policy.
- Release security procedures.
- Runtime security documentation.
- Security diagnostics reference.

Documentation must accurately distinguish implemented protections from planned protections.

41. Security Implementation Phases

Phase 1 — Security Foundations

- Define the threat model.
- Document security boundaries.
- Define secure language defaults.
- Establish security requirements.

Phase 2 — Static Safety

- Implement type safety.
- Implement ownership rules (initial move-only `str` subset implemented).
- Implement lifetime validation.
- Define unsafe operation boundaries.

Phase 3 — Compiler Security

- Harden lexer and parser.
- Validate semantic structures.
- Validate SAO-IR.
- Protect optimization transformations.

Phase 4 — Runtime Security

- Implement memory safety mechanisms.
- Define runtime failure behavior.
- Validate native interoperability.
- Establish resource handling rules.

Phase 5 — Ecosystem Security

- Implement package integrity checks.
- Establish dependency auditing.
- Secure build configuration.
- Document release integrity procedures.

Phase 6 — Security Validation

- Add fuzz testing. Implemented for lexer, parser, semantic analyzer, JSON, IR
  validator, IR optimizer and LLVM emitter in 0.1.1.
- Add adversarial tests.
- Perform security audits.
- Establish vulnerability management.

Phase 7 — AI Security Integration

- Provide machine-readable security diagnostics.
- Expose verification results.
- Define safe agent interfaces.
- Test adversarial AI-generated code.

42. Acceptance Criteria

The security architecture should not be considered production-ready until:

- The threat model is documented.
- Security boundaries are defined.
- Type safety rules are implemented and tested.
- Memory safety guarantees are validated.
- Unsafe operations are controlled.
- IR verification is operational.
- Optimization safety is tested.
- Runtime security requirements are validated.
- Dependency integrity is enforced.
- Build and release procedures are documented.
- Security testing is automated.
- Vulnerability handling procedures exist.
- Security documentation matches actual implementation.

43. Implementation Status

Current status for compiler, protocol, native sandbox and fuzzing: implemented
and validated.

Implemented:

- compiler resource limits and controlled diagnostics;
- parser and semantic recursion bounds with 64-level defaults;
- IR validation before optimization, after changing passes and before LLVM;
- shell-free clang and native process launch;
- native timeout, CPU, memory, output-file and process limits;
- Linux Landlock filesystem confinement and seccomp syscall denial;
- Windows job-object resource and lifetime limits;
- fail-closed required sandbox mode and explicit degraded mode;
- JSONL size, malformed-input, stream-error and out-of-memory handling;
- seven libFuzzer targets, seed corpora and CI fuzzing smoke tests;
- regression tests, ASan/UBSan suites and MSVC CI.

Still outside the implemented scope:

- a complete virtual-machine or container boundary for untrusted native
  programs; the Linux sandbox is defense in depth, not a VM;
- filesystem and syscall isolation on Windows and other non-Linux hosts;
- package-manager and dependency integrity enforcement;
- secure release infrastructure;
- compiler plugin isolation;
- a complete AI-agent security certification;
- independent external penetration testing.

This document distinguishes implemented compiler protections from proposed
ecosystem protections. No production-readiness claim is made, and the native
sandbox is not a complete isolation boundary for arbitrary hostile code.

44. Conclusion

SAOFARA aims to make security a fundamental property of its language design, compiler architecture, runtime, and ecosystem.

Its security model must be explicit, testable, and consistent across all compilation stages.

Security guarantees must be supported by implementation evidence and independent validation.

This document serves as the initial security design reference for future SAOFARA development.

---

End of Document
SAOFARA — Security Specification v0.1.0