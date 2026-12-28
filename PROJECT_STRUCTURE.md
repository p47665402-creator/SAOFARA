SAOFARA Project Structure

Document: Project Structure
Version: 0.1.0
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: Partially Implemented (lexer, parser, AST, semantic analysis, type checking, move ownership checking, immutable and mutable borrow checking, contracts and verification, SAO-IR, optimizer, LLVM backend, reference interpreter, JSON/JSONL compiler protocol)
Target Language: C++20
Planned Build System: CMake
Planned Compiler Backend: LLVM

---

1. Purpose

This document defines the proposed directory structure and organization of the SAOFARA source code repository.

It establishes a maintainable foundation for implementing the SAOFARA compiler and its supporting tools.

This document describes the intended project organization. The lexer, parser, AST, semantic analyzer, type checker, move-ownership checker, immutable `&str` and mutable `&mut str` borrow checker, typed SAO-IR, IR validator, IR printer, optimizer, contract verifier, textual LLVM backend, reference interpreter, the check/verify/run/inspect/capabilities/dump/native CLI commands and the versioned machine-readable compiler protocol are implemented. Explicit lifetime annotations, modules, the standard library, the package manager and source formatting are not implemented.

2. Design Principles

The project structure should prioritize:

- Modular architecture.
- Clear separation of responsibilities.
- Maintainable C++20 code.
- Testability.
- Security.
- Extensibility.
- Build reproducibility.
- AI-agent readability.
- Documentation consistency.

3. Technology Choices

The initial implementation is planned around:

Component| Technology
Programming language| C++20
Build system| CMake
Compiler backend| LLVM
Testing| CTest
Version control| Git
Repository hosting| GitHub
Documentation| Markdown

These are planned technology choices, not evidence of completed integration.

4. Repository Root

The proposed repository root should contain:

SAOFARA/
├── README.md
├── ROADMAP.md
├── LICENSE
├── .gitignore
├── CMakeLists.txt
├── CMakePresets.json
├── CONTRIBUTING.md
├── SECURITY.md
├── CHANGELOG.md
├── docs/
├── include/
├── src/
├── tests/
├── schema/
├── examples/
├── tools/
├── scripts/
├── cmake/
├── runtime/
├── stdlib/
├── benchmarks/
└── .github/

The exact contents may evolve during implementation.

5. Documentation Directory

The "docs/" directory should contain developer documentation and architectural references.

Proposed structure:

docs/
├── agent/
│   └── protocol.md
├── architecture/
├── compiler/
├── language/
├── memory/
├── security/
├── development/
├── testing/
├── packaging/
└── releases/

Existing root-level specifications may remain at the repository root until a deliberate documentation reorganization is approved.

6. Include Directory

The "include/" directory contains public and internal C++ header files.

Current structure:

include/
└── saofara/
    ├── lexer/
    ├── parser/
    ├── ast/
    ├── semantic/
    ├── types/
    ├── verify/
    ├── ir/
    ├── optimizer/
    ├── backend/
    ├── diagnostics/
    ├── runtime/
    ├── protocol/
    └── support/

Headers should expose only the interfaces required by their consumers.

7. Source Directory

The "src/" directory contains compiler implementation files.

Current structure:

src/
├── main.cpp
├── driver/
├── lexer/
├── parser/
├── ast/
├── sema/
├── types/
├── verify/
├── ir/
├── optimizer/
├── backend/
├── diagnostics/
├── runtime/
├── protocol/
└── support/

Each subsystem should have a clearly defined responsibility.

8. Compiler Driver

The "driver/" subsystem should coordinate the compilation pipeline.

Its responsibilities should include:

- Command-line argument handling.
- Input file management.
- Compilation configuration.
- Pipeline orchestration.
- Output selection.
- Diagnostic reporting.
- Exit status management.

The driver should not contain the implementation of individual compiler stages.

9. Lexer Module

The lexer should transform source text into tokens.

Planned responsibilities:

- Character stream processing.
- Token recognition.
- Keyword recognition.
- Literal recognition.
- Source location tracking.
- Lexical diagnostics.

10. Parser Module

The parser should transform tokens into an abstract syntax tree.

Planned responsibilities:

- Grammar implementation.
- Syntax validation.
- AST construction.
- Parse error reporting.
- Source location preservation.

11. AST Module

The AST module should define the representation of SAOFARA source programs.

It should contain:

- Expression nodes.
- Statement nodes.
- Declaration nodes.
- Type syntax nodes.
- Function nodes.
- Module nodes.
- Source location metadata.

AST ownership and memory management must follow the project's memory safety requirements.

12. Semantic Analysis Module

Semantic analysis should validate program meaning beyond syntax.

Planned responsibilities:

- Symbol resolution.
- Scope management.
- Name validation.
- Declaration checking.
- Function validation.
- Semantic diagnostics.

13. Type System Module

The type system should implement the rules defined in "TYPE_SYSTEM.md".

It should support:

- Type representation.
- Type checking.
- Type compatibility.
- Type inference where specified.
- Generic type validation.
- Type diagnostics.

14. Verification Module

The verification subsystem should validate required program properties.

Potential responsibilities:

- Static safety checks.
- Control-flow validation.
- Memory safety analysis.
- Verification diagnostics.
- Verification result reporting.

The implementation must follow the formal verification requirements defined in the relevant specifications.

15. SAO-IR Module

The IR subsystem implements the initial typed SAO-IR representation.

It currently supports:

- IR values with SSA local values and parameters.
- Typed constants, unary and binary instructions, calls and global access.
- Basic blocks and phi instructions.
- Functions and modules.
- Branch, conditional branch, return and unreachable terminators.
- Source-order global initialization.
- CFG, type, phi-consistency and dominance validation.
- Deterministic textual IR printing.
- Constant folding, copy propagation, CSE, CFG simplification, dead-block
  elimination and dead-instruction elimination with a fixed-point pass manager;
- textual LLVM emission, checked integer helpers, runtime traps and native
  object/executable generation.

The implementation follows the architecture in "COMPILER_ARCHITECTURE.md".
A standalone instruction-set and serialization specification remains future
work.

16. Optimizer Module

The optimizer should contain independently testable optimization passes.

Potential components:

- Constant folding.
- Dead code elimination.
- Control-flow simplification.
- Common subexpression elimination.
- SSA-related transformations.

Optimization must preserve program semantics.

17. Backend Module

The backend should translate validated SAOFARA intermediate representation into native output.

The LLVM integration is isolated behind the `saofara_backend` interface and the
`SAOFARA_ENABLE_LLVM` build option.

Backend responsibilities include:

- Target configuration.
- LLVM IR generation.
- Target machine configuration.
- Object generation.
- Native output integration.

18. Diagnostics Module

The diagnostics subsystem should centralize compiler messages.

It should provide:

- Diagnostic severity.
- Error codes.
- Source locations.
- Contextual messages.
- Suggestions where appropriate.
- Machine-readable output support.

19. Support Module

The support module should contain shared infrastructure.

Potential components:

- File utilities.
- String utilities.
- Source buffers.
- Configuration utilities.
- Logging.
- Common identifiers.
- Internal error handling.

Shared utilities must not become an uncontrolled dependency between unrelated compiler subsystems.

20. Runtime Directory

The "runtime/" directory should contain the planned SAOFARA runtime implementation.

Proposed structure:

runtime/
├── include/
├── src/
├── tests/
└── CMakeLists.txt

The runtime should have explicit interfaces and compatibility requirements.

21. Standard Library Directory

The "stdlib/" directory should contain standard library source modules and related metadata.

Proposed structure:

stdlib/
├── core/
├── collections/
├── strings/
├── io/
├── math/
├── system/
└── tests/

The actual module structure must follow the standard library specification.

22. Testing Directory

The "tests/" directory should contain automated tests.

Proposed structure:

tests/
├── unit/
├── integration/
├── compiler/
├── lexer/
├── parser/
├── semantic/
├── types/
├── ownership/
├── verification/
├── ir/
├── backend/
├── protocol/
├── diagnostics/
├── regression/
└── CMakeLists.txt

Tests should be organized by subsystem and behavior.

23. Examples Directory

The "examples/" directory should contain small SAOFARA programs.

Proposed structure:

examples/
├── hello_world/
├── basics/
├── functions/
├── types/
├── modules/
├── memory/
└── systems/

Examples must be labeled according to the language features actually supported by the compiler.

24. Tools Directory

The "tools/" directory should contain auxiliary development tools.

Potential tools include:

- Formatter.
- Documentation generator.
- Test utilities.
- Compiler inspection tools.
- Development helpers.

Tools should not be confused with compiler core components.

25. Scripts Directory

The "scripts/" directory should contain reproducible development scripts.

Examples include:

- Build scripts.
- Test scripts.
- Formatting checks.
- Documentation validation.
- Development environment checks.

Scripts should document their dependencies and expected behavior.

26. CMake Directory

The "cmake/" directory should contain reusable CMake modules.

Potential contents:

- Compiler configuration.
- Dependency discovery.
- LLVM discovery.
- Build options.
- Testing helpers.
- Platform configuration.

CMake modules should remain small and reusable.

27. GitHub Workflows

The ".github/" directory should contain repository automation.

Proposed structure:

.github/
└── workflows/
    ├── build.yml
    ├── tests.yml
    ├── formatting.yml
    └── security.yml

Workflows should be introduced only when their corresponding build and test procedures are defined.

28. CMake Configuration

The root "CMakeLists.txt" should eventually define:

- Minimum CMake version.
- Project identity.
- C++ standard.
- Build options.
- Compiler targets.
- Subdirectories.
- Testing integration.
- Optional LLVM backend integration.

The project should require C++20 explicitly.

29. C++ Coding Standards

The implementation should follow consistent C++20 conventions.

Requirements include:

- Clear naming.
- Explicit ownership.
- RAII.
- Const correctness.
- Controlled use of templates.
- Minimal global state.
- Well-defined interfaces.
- Consistent error handling.

30. Dependency Management

External dependencies should be limited and documented.

Each dependency should have:

- A clear purpose.
- A supported version range.
- A license review.
- A security review.
- A reproducible acquisition method.

LLVM integration uses a host `clang` that accepts opaque-pointer textual IR
(LLVM 15 or newer) and is documented in `NATIVE_BACKEND_SPECIFICATION.md`.

31. Module Boundaries

Compiler subsystems should communicate through explicit interfaces.

Avoid:

- Circular dependencies.
- Unnecessary global state.
- Hidden subsystem coupling.
- Duplicate implementations.
- Uncontrolled shared headers.

The dependency graph should remain understandable and testable.

32. Error Handling

Errors should be handled consistently.

The project should distinguish:

- User source errors.
- Configuration errors.
- File system errors.
- Internal compiler errors.
- Dependency errors.

Internal failures should not be reported as ordinary source-code errors.

33. Build Outputs

Build artifacts should be kept separate from source files.

The default build directory should be:

build/

Generated files should not be committed unless explicitly required.

The ".gitignore" file should exclude temporary build artifacts and local development files.

34. Testing Requirements

Each compiler subsystem should have focused tests.

The project should eventually support:

- Unit tests.
- Integration tests.
- Regression tests.
- Negative tests.
- Compatibility tests.
- Security tests.

A subsystem should not be considered complete solely because it compiles.

35. Documentation Requirements

Every major subsystem should have documentation describing:

- Purpose.
- Public interfaces.
- Dependencies.
- Internal responsibilities.
- Testing approach.
- Implementation status.

Documentation must distinguish planned functionality from implemented functionality.

36. AI-Agent Development Support

The repository should remain easy for AI coding agents to inspect.

Potential supporting files include:

- "AGENTS.md"
- "CONTRIBUTING.md"
- Architecture references.
- Module ownership descriptions.
- Build instructions.
- Test instructions.
- Coding conventions.

AI agents should be instructed to inspect existing code and specifications before making changes.

37. Security Requirements

The project structure should support secure development practices.

Requirements include:

- Dependency review.
- Build isolation where practical.
- Input validation.
- Secure release processes.
- Automated security checks.
- Clear reporting of vulnerabilities.

Security-sensitive code should have focused tests and documentation.

38. Implementation Order

The proposed implementation order is:

1. Create the project root structure.
2. Add the CMake configuration.
3. Establish C++20 build settings.
4. Create the compiler entry point.
5. Implement the support infrastructure.
6. Implement the lexer.
7. Implement the parser.
8. Implement AST structures.
9. Implement semantic analysis.
10. Implement type checking.
11. Implement verification.
12. Implement SAO-IR.
13. Implement optimization.
14. Integrate LLVM.
15. Generate the first native program.

Each stage must be tested before progressing.

39. Acceptance Criteria

The initial project structure will be considered established when:

- Directory responsibilities are documented.
- C++20 is configured.
- CMake can configure the project.
- Source and header organization is consistent.
- Testing directories are prepared.
- Build outputs are separated from source files.
- Dependencies are documented.
- Compiler modules have clear boundaries.
- Documentation accurately reflects implementation status.

40. Implementation Status

Current status: Partial implementation.

Implemented elements:

- CMake build configuration for the compiler and tests.
- Lexer headers and implementation.
- Parser, AST and AST printer.
- Semantic analyzer and static type checker.
- Primitive types and checked integer arithmetic.
- Move ownership checking for the move-only `str` type, including explicit
  `move`, use-after-move rejection and control-flow ownership merging.
- Immutable `&str` and exclusive mutable `&mut str` borrow checking.
- Function contracts, constant proof-status reporting and runtime enforcement.
- Reference tree-walking interpreter with runtime traps.
- Diagnostics with stable SAO-LEX, SAO-PARSE, SAO-SEM, SAO-TYPE, SAO-NUM,
  SAO-OWN, SAO-RUN, SAO-VER, SAO-IR and SAO-AGENT identifiers.
- Typed SAO-IR lowering with SSA locals, phi nodes, global initialization,
  CFG/type/dominance validation, textual printing, JSON export and an optimizer.
- Textual LLVM backend with native object and executable emission.
- Versioned JSON/JSONL protocol, program inspection and JSONL request transport.
- CLI commands: check, verify, run, inspect, capabilities, --dump-tokens,
  --dump-ast, --dump-ir, --dump-ir-opt and native emission commands.
- Automated build and test workflow.
- Lexer, parser, semantic, ownership, verification, interpreter, IR, protocol,
  backend and CLI integration tests.

Planned elements:

- Explicit lifetime annotations, allocation and drop.
- Modules, standard library and package manager.
- Source formatter, patch validation and source maps.
- Remaining project directories and tools.

This specification defines the proposed repository organization. Only the elements listed as implemented are present.

41. Conclusion

The SAOFARA project structure should provide a modular foundation for implementing a secure, maintainable, and extensible compiler.

Every subsystem should have a clear responsibility, explicit interfaces, and independent testing requirements.

The structure may evolve as implementation reveals new technical requirements.

---

End of Document
SAOFARA — Project Structure v0.1.0