SAOFARA Testing Specification

Document: Testing Specification
Version: 0.1.0
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: Partially Implemented

---

1. Purpose

This document defines the initial testing architecture and quality assurance strategy for the SAOFARA programming language and its ecosystem.

The objective is to establish a comprehensive testing framework covering correctness, reliability, security, compatibility, performance, and AI-generated code.

This document describes intended testing requirements. It does not claim that any testing infrastructure or test suite currently exists.

2. Testing Objectives

The SAOFARA testing strategy must aim to:

- Verify language specification compliance.
- Detect compiler defects.
- Validate semantic and type checking.
- Verify memory safety guarantees.
- Validate SAO-IR transformations.
- Verify LLVM backend output.
- Test runtime behavior.
- Validate standard library functions.
- Detect security vulnerabilities.
- Prevent regressions.
- Measure performance.
- Evaluate AI-generated SAOFARA programs.
- Ensure reproducible test results.

3. Testing Principles

The testing system must follow these principles:

1. Correctness before performance.
2. Reproducibility before convenience.
3. Security testing throughout development.
4. Automated regression prevention.
5. Independent validation of critical components.
6. Clear and actionable failure diagnostics.
7. Deterministic testing wherever possible.
8. Traceability between requirements and tests.
9. Continuous integration.
10. Explicit separation between implemented and planned tests.

4. Testing Architecture

The proposed testing architecture contains the following layers:

1. Unit testing.
2. Component testing.
3. Integration testing.
4. End-to-end testing.
5. Regression testing.
6. Conformance testing.
7. Property-based testing.
8. Fuzz testing.
9. Differential testing.
10. Security testing.
11. Performance testing.
12. AI-agent testing.

Each layer must have documented responsibilities and acceptance criteria.

5. Unit Testing

Unit tests validate individual functions, classes, and isolated components.

They should cover:

- Lexer operations.
- Parser functions.
- AST construction.
- Type checking.
- Semantic analysis.
- Diagnostic generation.
- Memory model validation.
- SAO-IR operations.
- Optimization utilities.
- Runtime functions.
- Standard library functions.

Unit tests should be fast, deterministic, and independently executable.

6. Lexer Testing

Lexer tests must validate tokenization.

Test cases should include:

- Keywords.
- Identifiers.
- Integer literals.
- Floating-point literals.
- String literals.
- Boolean literals.
- Operators.
- Delimiters.
- Comments.
- Whitespace.
- Unicode handling, if supported.
- Invalid characters.
- Unterminated strings.
- Invalid numeric literals.

Each test must verify the expected token type, value, and source location where applicable.

7. Parser Testing

Parser tests must validate the conversion of token streams into valid abstract syntax trees.

They should cover:

- Variable declarations.
- Function declarations.
- Expressions.
- Operators and precedence.
- Conditional statements.
- Loops.
- Function calls.
- Modules.
- Type declarations.
- Error handling constructs.
- Invalid syntax.
- Unexpected end of input.

Parser tests must verify both successful parsing and appropriate failure diagnostics.

8. AST Testing

AST tests must validate:

- Node construction.
- Node relationships.
- Source location preservation.
- Tree traversal.
- Node transformation.
- Structural consistency.
- Invalid node rejection.

AST transformations must preserve required semantic information.

9. Semantic Analysis Testing

Semantic analysis tests must verify:

- Name resolution.
- Scope handling.
- Symbol registration.
- Declaration validation.
- Visibility rules.
- Function resolution.
- Module resolution.
- Type compatibility.
- Invalid references.
- Duplicate declarations.
- Unreachable or invalid constructs where specified.

The analyzer must reject programs that violate the semantic specification.

10. Type Checker Testing

The type checker must be tested against valid and invalid programs.

Test categories should include:

- Primitive types.
- Composite types.
- Function types.
- Generic types, if supported.
- Type inference, if supported.
- Explicit conversions.
- Invalid conversions.
- Assignment compatibility.
- Function argument validation.
- Return type validation.
- Reference and ownership constraints.
- Numeric type compatibility.

Type errors must be detected before code generation.

11. Verification Engine Testing

The verification engine must validate the safety properties defined by SAOFARA.

Tests should cover:

- Memory safety constraints.
- Invalid memory access prevention.
- Ownership rules.
- Borrowing constraints.
- Lifetime validation.
- Type invariants.
- Control-flow invariants.
- Data-flow properties.
- Verification failures.
- Verification diagnostics.
- Contract parsing and type-checking.
- Proof-status classification: proved, runtime-checked and violated.
- Interpreter and native contract enforcement.
- `saofara verify` CLI output.

Critical safety properties should have independent test cases.

12. SAO-IR Testing

SAO-IR tests must validate the intermediate representation.

They should cover:

- Instruction construction.
- Operand validation.
- Type consistency.
- Basic blocks.
- Control-flow relationships.
- SSA compatibility.
- Phi nodes.
- Data-flow relationships.
- Invalid instructions.
- Serialization, if supported.
- IR verification.

Every valid transformation must preserve required semantic behavior.

13. SSA Testing

SSA tests must validate:

- Single-assignment properties.
- Variable renaming.
- Phi-node construction.
- Dominance relationships.
- Control-flow consistency.
- Use-def chains.
- SSA verification.
- SSA destruction, if supported.

Invalid SSA structures must be rejected with actionable diagnostics.

14. LLVM Backend Testing

The LLVM backend must be tested for:

- Valid LLVM IR generation.
- Type mapping.
- Function generation.
- Control-flow translation.
- Numeric operations.
- Memory operations.
- Calling conventions.
- Runtime integration.
- Contract traps and contract-violation exit status.
- Target configuration.
- Invalid backend input.
- LLVM verification failures.

Generated output must be validated using the applicable LLVM verification tools.

15. Runtime Testing

Runtime tests must validate:

- Initialization.
- Execution behavior.
- Memory management.
- Allocation and deallocation.
- Runtime errors.
- Panic behavior.
- Resource cleanup.
- Process termination.
- Runtime diagnostics.
- Platform-specific behavior.

Runtime tests should include normal execution and failure scenarios.

16. Standard Library Testing

Each standard library module must have dedicated tests.

Testing should cover:

- Correct outputs.
- Boundary conditions.
- Invalid inputs.
- Error handling.
- Resource management.
- Platform compatibility.
- Performance-sensitive operations.

Public standard library functions must have documented expected behavior.

17. Integration Testing

Integration tests verify communication between compiler components.

Important integration paths include:

- Lexer to parser.
- Parser to AST.
- AST to semantic analysis.
- Semantic analysis to type checker.
- Type checker to verification engine.
- Verification engine to SAO-IR.
- SAO-IR to optimizer.
- Optimizer to LLVM backend.
- LLVM backend to runtime.
- Compiler to standard library.
- Build system to package manager.

Integration tests must identify failures at component boundaries.

18. End-to-End Testing

End-to-end tests validate complete user workflows.

Examples include:

- Compile a valid SAOFARA program.
- Execute a generated native program.
- Compile a program with multiple modules.
- Resolve project dependencies.
- Build a workspace.
- Run an application using the standard library.
- Report an invalid program.
- Reproduce a build using a lockfile.

Each test must validate the complete expected workflow.

19. Regression Testing

Regression tests prevent previously corrected defects from returning.

Every confirmed defect should produce a regression test when technically possible.

Regression tests should cover:

- Compiler crashes.
- Incorrect diagnostics.
- Type checking failures.
- Incorrect generated code.
- Runtime defects.
- Memory safety violations.
- Dependency resolution defects.
- Build reproducibility failures.

Regression tests must remain part of the automated test suite.

20. Conformance Testing

Conformance tests verify compliance with official SAOFARA specifications.

The conformance suite should be derived from:

- Language specification.
- Grammar specification.
- Type system specification.
- Numeric semantics.
- Semantic rules.
- Memory model.
- Function specification.
- Module system specification.
- Error handling specification.
- Runtime specification.
- Memory safety specification.
- Standard library specification.
- Build system specification.
- Package manager specification.

Each specification requirement should have one or more corresponding tests where applicable.

21. Golden Testing

Golden tests compare actual compiler output against approved expected results.

They should cover:

- Token streams.
- AST representations.
- Diagnostic messages.
- SAO-IR output.
- LLVM IR output.
- Compiler-generated metadata.
- Structured test reports.

Golden files must be reviewed before being updated.

Automatic replacement of expected outputs must not silently hide regressions.

22. Property-Based Testing

Property-based testing validates general properties across generated inputs.

Potential properties include:

- Lexer output remains structurally valid.
- Parser output satisfies AST invariants.
- Type checking rejects invalid assignments.
- Valid IR satisfies verification rules.
- Optimization preserves program semantics.
- Serialization and deserialization preserve supported structures.

Generated test inputs must be reproducible through recorded seeds.

23. Fuzz Testing

Fuzz testing must explore unexpected and malformed inputs.

Targets should include:

- Lexer.
- Parser.
- AST processing.
- Type checker.
- SAO-IR verifier.
- LLVM backend interfaces.
- Manifest parser.
- Dependency resolver.
- Package archive handling.
- Runtime input interfaces.

Fuzzing must detect:

- Crashes.
- Memory corruption.
- Undefined behavior.
- Infinite loops.
- Excessive resource consumption.
- Invalid compiler states.
- Incorrect error handling.

Fuzzing should use time and resource limits.

24. Differential Testing

Differential testing compares outputs from independent implementations or execution paths.

Potential comparisons include:

- SAOFARA execution versus a trusted reference implementation.
- Optimized versus unoptimized program execution.
- Different supported compilation targets.
- Alternative implementations of a language operation.

Comparisons must account for documented differences in platform behavior and floating-point semantics.

A difference must be investigated rather than automatically classified as a defect.

25. Security Testing

Security testing must cover the compiler and its ecosystem.

Test areas should include:

- Malformed source files.
- Parser denial-of-service cases.
- Memory corruption.
- Unsafe compiler input handling.
- Archive extraction vulnerabilities.
- Path traversal.
- Dependency substitution.
- Package integrity failures.
- Registry metadata manipulation.
- Unauthorized filesystem access.
- Runtime isolation boundaries.
- Compiler resource exhaustion.

Security tests must use controlled environments and safe test fixtures.

26. Memory Safety Testing

Memory safety tests must validate the guarantees defined by the language.

They should include:

- Use-after-free scenarios.
- Double-free scenarios.
- Invalid references.
- Out-of-bounds access.
- Invalid ownership transfers.
- Lifetime violations.
- Data races, where concurrency is supported.
- Resource leaks.
- Invalid pointer operations.

Where appropriate, external instrumentation and sanitizers should supplement language-level verification.

27. Performance Testing

Performance testing must measure:

- Lexer throughput.
- Parser throughput.
- Semantic analysis time.
- Type checking time.
- Verification time.
- SAO-IR transformation time.
- LLVM backend time.
- Compilation time.
- Runtime performance.
- Memory consumption.
- Dependency resolution time.
- Build system performance.

Performance results must include the test environment and relevant configuration.

Optimization claims must be supported by repeatable benchmarks.

28. AI-Generated Code Testing

SAOFARA must be evaluated against its central objective: reliable AI-assisted programming.

The AI testing framework should assess:

- Syntax generation accuracy.
- Type correctness.
- Semantic correctness.
- Memory safety compliance.
- Compilation success.
- Runtime correctness.
- Diagnostic recovery.
- API usage accuracy.
- Dependency declaration accuracy.
- Build reproducibility.

Test datasets should contain:

- Simple programming tasks.
- Multi-module applications.
- Algorithmic problems.
- Systems programming tasks.
- Invalid code generation challenges.
- Security-sensitive examples.
- Complex refactoring tasks.

Evaluation must distinguish compilation success from actual program correctness.

29. Test Fixtures

Test fixtures provide reusable inputs and expected outputs.

The project should organize fixtures by component and test category.

Each fixture should include, where applicable:

- Test identifier.
- Input source.
- Expected result.
- Expected diagnostic.
- Test category.
- Specification reference.
- Regression issue reference.

Fixtures must be version-controlled.

30. Test Naming and Organization

Tests should use consistent names.

A proposed naming convention is:

"<component>_<behavior>_<expected_result>"

Examples:

- "lexer_integer_literal_success"
- "parser_invalid_expression_error"
- "type_checker_mismatched_assignment_rejected"
- "ir_invalid_phi_node_rejected"
- "runtime_resource_cleanup_success"

Test identifiers should remain stable whenever possible.

31. Test Reporting

Test reports should contain:

- Test identifier.
- Test category.
- Execution status.
- Duration.
- Failure description.
- Relevant diagnostic.
- Environment information.
- Reproduction instructions.

Machine-readable reporting should be supported.

Proposed report formats include JSON and JUnit XML.

32. Continuous Integration

The future CI system should automatically execute relevant tests when code changes.

The proposed pipeline includes:

1. Source validation.
2. Formatting checks.
3. Static analysis.
4. Compilation.
5. Unit tests.
6. Integration tests.
7. Regression tests.
8. Conformance tests.
9. Security checks.
10. Selected fuzz tests.
11. Performance checks where appropriate.
12. Test report publication.

Critical failures should prevent a change from being considered validated.

33. Test Environment Management

Test environments must be documented and reproducible.

They should record:

- Operating system.
- CPU architecture.
- Compiler version.
- LLVM version.
- Build configuration.
- Relevant dependencies.
- Environment variables.
- Test configuration.

Tests must avoid depending on undocumented machine-specific state.

34. Cross-Platform Testing

The testing system should validate every officially supported target.

Coverage should include:

- Operating system compatibility.
- CPU architecture compatibility.
- ABI compatibility.
- Runtime behavior.
- Filesystem behavior.
- Build reproducibility.

Unsupported platforms must not be reported as successfully tested.

35. Test Quality Requirements

Tests must be:

- Deterministic where possible.
- Independently understandable.
- Reproducible.
- Maintained with the implementation.
- Focused on observable behavior.
- Resistant to false positives.
- Documented when complex.

Tests must not merely repeat implementation assumptions.

Critical behavior should be validated through independent expected results.

36. Coverage Strategy

The project should measure:

- Line coverage.
- Branch coverage.
- Function coverage.
- Component coverage.
- Specification requirement coverage.

Coverage metrics are indicators, not proof of correctness.

High-risk components should receive deeper testing than simple utility components.

37. Failure Classification

Test failures should be classified consistently.

Proposed categories:

- "TEST_FAILURE": Expected behavior was not observed.
- "COMPILER_CRASH": Compiler terminated unexpectedly.
- "RUNTIME_FAILURE": Generated program failed unexpectedly.
- "REGRESSION": Previously validated behavior changed.
- "SECURITY_FAILURE": A security property was violated.
- "PERFORMANCE_REGRESSION": Performance exceeded an accepted threshold.
- "ENVIRONMENT_FAILURE": Test infrastructure was unavailable or invalid.
- "NON_DETERMINISTIC": Results changed unexpectedly between equivalent runs.

The classification system should support automated reporting and triage.

38. Release Validation

Before a release, the project should require:

- Successful critical unit tests.
- Successful integration tests.
- Conformance validation.
- Regression validation.
- Security testing.
- Supported platform validation.
- Build reproducibility checks.
- Documentation review.
- Known issue review.

Release readiness must be based on recorded evidence.

39. Testing Implementation Phases

Phase 1 — Test Foundations

- Define test architecture.
- Establish naming conventions.
- Create test fixtures.
- Define test reporting formats.

Phase 2 — Compiler Unit Tests

- Implement lexer tests.
- Implement parser tests.
- Implement AST tests.
- Implement semantic analysis tests.
- Implement type checker tests.

Phase 3 — Compiler Integration

- Add component integration tests.
- Add SAO-IR tests.
- Add SSA tests.
- Add LLVM backend tests.

Phase 4 — Runtime and Ecosystem

- Add runtime tests.
- Add standard library tests.
- Add build system tests.
- Add package manager tests.

Phase 5 — Advanced Testing

- Add property-based tests.
- Add fuzz testing.
- Add differential testing.
- Add security testing.
- Add performance benchmarks.

Phase 6 — AI Evaluation

- Build AI-generated code datasets.
- Define evaluation metrics.
- Measure compilation accuracy.
- Measure runtime correctness.
- Evaluate diagnostic recovery.

Phase 7 — Continuous Validation

- Integrate automated CI.
- Establish release validation.
- Monitor regressions.
- Maintain test coverage and conformance reports.

40. Acceptance Criteria

The testing infrastructure should not be considered production-ready until:

- Core compiler components have automated tests.
- Integration workflows are validated.
- Critical specifications have conformance tests.
- Regression tests are maintained.
- SAO-IR verification is tested.
- Runtime behavior is tested.
- Security testing is established.
- Test results are reproducible.
- CI reports are available.
- Supported targets are validated.
- AI-generated code evaluation is documented.
- Release criteria are enforced.

41. Future Extensions

Potential future improvements include:

- Distributed test execution.
- Advanced mutation testing.
- Automated test-case minimization.
- Differential compiler testing.
- Long-running stability testing.
- Hardware-specific testing.
- Formal verification of selected components.
- AI-assisted test generation.
- Automated specification-to-test traceability.

Each extension requires independent evaluation.

42. Design Principles

The SAOFARA testing system must follow these principles:

1. Test observable behavior, not implementation assumptions.
2. Validate every critical compiler boundary.
3. Preserve every confirmed regression as a test.
4. Treat security as a continuous testing requirement.
5. Use reproducible test inputs and environments.
6. Measure AI code correctness beyond compilation.
7. Keep test results auditable.
8. Never confuse test coverage with correctness.
9. Require evidence before release approval.

43. Implementation Status

Current status: Partial implementation.

This document defines the proposed testing architecture and quality requirements
for SAOFARA.

Implemented components:

- CTest-based automated testing.
- Lexer, parser, semantic, runtime and IR unit tests.
- Contract verification tests.
- Move ownership and use-after-move tests.
- Native backend differential tests.
- Machine protocol unit, schema-fixture and CLI compatibility tests.
- CLI integration tests.
- GitHub Actions continuous integration.
- ASan/UBSan and `-Werror` build checks.

Implemented for the 0.1.0 memory-safety subset:

- mutable-borrow, conflicting-borrow, lexical-lifetime and escaping-reference
  tests in the ownership and CLI suites;
- interpreter, SAO-IR and native differential coverage for accepted `&mut str`
  programs.

Implemented for compiler protocol 1.0:

- JSON writer/parser round-trip and rejection tests;
- diagnostic envelope, span and suggestion schema tests;
- inspection and structured IR export determinism tests;
- JSONL request/response fixtures in `tests/protocol/requests.jsonl` and
  `tests/protocol/responses.jsonl`;
- CLI checks for JSON diagnostics, JSONL streaming, inspection, IR JSON,
  capabilities and the JSONL transport;
- protocol schema parsing in `schema/saofara-protocol-1.0.schema.json`.

Not yet implemented:

- Property-based testing framework.
- Fuzzing infrastructure.
- Allocation, drop, use-after-free, double-free and dangling-pointer tests.
- Security test suite.
- Performance benchmark suite.
- AI-generated code evaluation framework.
- Automated test reporting.

No production-readiness claim is made by this document.

44. Conclusion

The SAOFARA testing architecture is intended to provide systematic evidence of compiler correctness, language conformance, memory safety, runtime reliability, and ecosystem security.

Testing must remain an integral part of the entire development lifecycle.

This specification serves as the initial design reference for future SAOFARA testing infrastructure.

---

End of Document
SAOFARA — Testing Specification v0.1.0