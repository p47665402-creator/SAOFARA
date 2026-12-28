SAOFARA Build System Specification

Document: Build System Specification
Language: SAOFARA
Version: 0.1.1
Status: Initial Design
Target: AI-native systems programming language

---

1. Purpose

This document defines the initial design of the SAOFARA Build System.

The Build System is responsible for configuring, compiling, linking, testing, and packaging SAOFARA compiler components and projects.

It MUST support reproducible builds, native performance, dependency management, and AI-agent-friendly workflows.

This document describes a proposed design. It does not claim that the Build System has been implemented.

2. Design Principles

The Build System MUST follow these principles:

- Reproducible builds.
- Explicit configuration.
- Minimal unnecessary dependencies.
- Cross-platform compatibility.
- Native compilation.
- Clear build errors.
- Automated testing.
- Deterministic dependency resolution where practical.
- CI/CD compatibility.
- AI-agent-friendly commands and diagnostics.

3. Build Technology

The initial compiler implementation is planned to use:

- C++20 as the implementation language.
- CMake as the primary build configuration system.
- LLVM as the planned compiler backend.
- CTest for test orchestration.
- Git for source version control.

The exact minimum supported versions MUST be established before implementation.

4. Build Architecture

The proposed build pipeline consists of:

1. Configuration.
2. Dependency discovery.
3. Source compilation.
4. Object generation.
5. Library generation.
6. Linking.
7. Test execution.
8. Artifact validation.

Each stage MUST report failures explicitly.

5. Project Structure

The proposed source tree is:

SAOFARA/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/
├── include/
│   └── saofara/
├── src/
│   ├── lexer/
│   ├── parser/
│   ├── ast/
│   ├── semantic/
│   ├── typechecker/
│   ├── verification/
│   ├── ir/
│   ├── optimizer/
│   ├── backend/
│   └── driver/
├── runtime/
├── stdlib/
├── tests/
│   ├── unit/
│   ├── integration/
│   └── regression/
├── examples/
├── benchmarks/
├── docs/
└── build/

This structure is a proposed organization and may evolve during implementation.

6. CMake Configuration

CMake MUST be the primary build configuration system.

The root CMake configuration MUST define:

- Project identity.
- Minimum CMake version.
- C++ language requirements.
- Compiler targets.
- Build options.
- External dependencies.
- Test configuration.
- Installation rules.

The project MUST require C++20 or a newer explicitly approved standard.

Compiler extensions SHOULD be disabled unless technically necessary.

7. Build Targets

The build system SHOULD define separate targets for:

- SAOFARA compiler executable.
- Lexer library.
- Parser library.
- AST library.
- Semantic analysis library.
- Type checker library.
- Verification engine.
- SAO-IR library.
- Optimizer.
- LLVM backend.
- Runtime library.
- Test executables.

Targets MUST have clear responsibilities and dependency relationships.

8. Compiler Configuration

The build system MUST support the detection of available C++ compilers.

Initial supported compiler families SHOULD include:

- GCC.
- Clang.

Compiler versions MUST be validated against the project's minimum requirements.

Unsupported compiler configurations MUST produce clear diagnostics.

9. LLVM Integration

LLVM is the planned backend technology.

The build system MUST eventually support:

- LLVM discovery.
- LLVM version validation.
- LLVM library linking.
- LLVM include directories.
- LLVM component selection.
- Backend configuration.

LLVM dependencies MUST be isolated from compiler components that do not require them.

The exact LLVM version policy MUST be established before implementation.

10. Build Configurations

The build system MUST support at least:

Debug

Debug builds SHOULD provide:

- Debug symbols.
- Runtime assertions.
- Useful diagnostics.
- Reduced optimization.

Release

Release builds SHOULD provide:

- Optimized native code.
- Appropriate compiler optimization flags.
- Reduced debugging overhead.
- Production-oriented configuration.

RelWithDebInfo

This configuration SHOULD combine release optimization with debugging information.

11. Build Commands

The intended build workflow SHOULD support commands equivalent to:

cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure

The exact command-line interface MAY evolve.

Build commands MUST remain documented and consistent.

12. Build Presets

The project SHOULD use CMake presets.

Presets SHOULD define:

- Debug configuration.
- Release configuration.
- Testing configuration.
- Platform-specific configurations.
- CI configurations.

Preset definitions MUST remain reproducible.

13. Dependency Management

External dependencies MUST be explicitly declared.

The build system SHOULD support:

- System-installed dependencies.
- CMake package discovery.
- Version constraints.
- Optional dependencies.
- Documented dependency installation.

Unnecessary dependencies SHOULD be avoided.

Dependency versions MUST be controlled to reduce unexpected build failures.

14. Dependency Security

External dependencies MUST be evaluated before inclusion.

The project SHOULD:

- Track dependency versions.
- Monitor security advisories.
- Avoid unmaintained dependencies.
- Minimize dependency privileges.
- Document dependency origins.
- Verify downloaded artifacts where practical.

Dependency updates MUST be tested before adoption.

15. Build Artifacts

The build system MUST define the expected outputs.

Potential artifacts include:

- Compiler executable.
- Static libraries.
- Shared libraries.
- Object files.
- Test executables.
- Debug symbols.
- Generated intermediate files.

Generated artifacts SHOULD remain separate from source files.

16. Installation

The build system SHOULD provide installation rules.

Installation SHOULD support:

- Compiler executable.
- Required runtime libraries.
- Public headers where applicable.
- Standard Library files.
- Documentation.

Installation paths MUST be configurable.

17. Cross-Compilation

The architecture SHOULD support cross-compilation.

Initial platform priorities are:

- Linux x86-64.
- Linux AArch64.

Cross-compilation configurations MUST define the target architecture and toolchain explicitly.

Host and target dependencies MUST remain distinguishable.

18. Testing Integration

CTest SHOULD orchestrate automated tests.

The build system MUST eventually support:

- Unit tests.
- Integration tests.
- Regression tests.
- Compiler tests.
- Runtime tests.
- Contract verification tests.
- Backend tests.

Test failures MUST return a non-zero exit status.

19. Continuous Integration

The project SHOULD support automated CI workflows.

CI MUST eventually validate:

- Configuration.
- Compilation.
- Tests.
- Build artifacts.
- Supported compiler versions.
- Supported target platforms.

CI results MUST be accessible and understandable to contributors and AI agents.

20. Reproducible Builds

The build system SHOULD produce reproducible outputs under equivalent build environments.

It MUST document:

- Compiler versions.
- Dependency versions.
- Build configuration.
- Target architecture.
- Relevant environment settings.

Uncontrolled environmental dependencies SHOULD be minimized.

21. Build Caching

The build system MAY support build caching.

Potential mechanisms include:

- CMake build-system reuse.
- Compiler caching.
- Dependency caching.
- CI artifact caching.

Caching MUST NOT compromise build correctness.

22. Generated Sources

Some compiler components MAY require generated source files.

Generated files MUST:

- Have documented origins.
- Be produced deterministically where practical.
- Remain separate from handwritten source files.
- Be regenerated when their inputs change.

The build system MUST define how generated files participate in compilation.

23. Build Diagnostics

Build failures MUST provide actionable information.

Diagnostics SHOULD identify:

- Failed target.
- Source file where applicable.
- Configuration problem.
- Missing dependency.
- Compiler error.
- Linking error.
- Suggested corrective action where possible.

Diagnostics SHOULD be structured for automated analysis.

24. Resource Management

Build processes SHOULD use system resources efficiently.

Parallel compilation MAY be supported.

The build system MUST avoid unnecessary repeated compilation.

Resource-intensive build options SHOULD be configurable.

25. Build Security

The build process MUST minimize execution of untrusted build scripts.

Build configuration MUST NOT silently execute arbitrary external commands.

External downloads and generated build steps MUST have documented behavior.

Security-sensitive build operations SHOULD be auditable.

26. Packaging

The project MAY eventually provide distributable packages.

Potential formats include:

- Linux distribution packages.
- Compressed binary archives.
- Source archives.
- Container images.

Package formats and release procedures require a separate packaging design.

27. Versioning

Build configuration MUST identify the project version.

The build system SHOULD expose version information to compiler binaries and generated artifacts.

Version metadata MUST remain consistent with the project's release strategy.

28. AI Agent Compatibility

The Build System MUST be usable by AI coding agents.

It SHOULD provide:

- Predictable commands.
- Stable target names.
- Structured diagnostics.
- Explicit build configurations.
- Machine-readable test results where practical.
- Clear dependency requirements.

Build failures SHOULD be easy to classify and reproduce.

29. Documentation Requirements

Build documentation MUST explain:

- Required tools.
- Required dependencies.
- Environment setup.
- Configuration commands.
- Compilation commands.
- Testing commands.
- Installation procedures.
- Troubleshooting.

Instructions MUST be reproducible.

30. Compatibility Rules

This specification MUST remain consistent with:

- SPECIFICATION.md
- COMPILER_ARCHITECTURE.md
- RUNTIME_SPECIFICATION.md
- STANDARD_LIBRARY_SPECIFICATION.md
- MEMORY_SAFETY_SPECIFICATION.md

Conflicting definitions MUST be resolved through explicit specification updates.

31. Implementation Status

This document defines the initial SAOFARA Build System design.

CMake configuration, compiler targets, the optional textual LLVM backend,
GitHub Actions CI workflows and automated tests are implemented. Packaging tools
are not implemented.

Implementation requires source code, build configuration, automated tests, and verification.

---

End of Build System Specification