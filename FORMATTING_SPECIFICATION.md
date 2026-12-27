SAOFARA Formatting Specification

Document: Formatting Specification
Version: 0.1.0
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: Not Implemented

---

1. Purpose

This document defines the proposed source-code formatting rules for the SAOFARA programming language.

Its purpose is to establish consistent formatting conventions across SAOFARA projects, improve readability, reduce formatting ambiguity, and make source code easier for humans and AI agents to generate and maintain.

This document describes an initial design only. It does not claim that a formatter or formatting tool currently exists.

2. Formatting Objectives

The formatting system should:

- Provide consistent source-code appearance.
- Improve code readability.
- Reduce unnecessary stylistic differences.
- Support predictable code generation by AI agents.
- Simplify code reviews.
- Encourage maintainable source files.
- Support automatic formatting.
- Preserve program semantics.
- Integrate with the compiler and development tools.

3. Fundamental Principles

Formatting rules should follow these principles:

1. Consistency.
2. Readability.
3. Simplicity.
4. Predictability.
5. Minimal ambiguity.
6. Stable formatting output.
7. Semantic preservation.
8. Tool-assisted enforcement.
9. Explicit conventions.
10. Compatibility with the language grammar.

Formatting must never change program behavior.

4. Canonical Formatting

SAOFARA should define one canonical formatting style.

The official formatter should produce a consistent representation of equivalent source-code structures.

Projects may define limited configuration options, but these options must not undermine the canonical language conventions.

5. Character Encoding

SAOFARA source files should use UTF-8 encoding.

The formatting system should:

- Preserve valid Unicode identifiers where permitted by the language specification.
- Reject invalid source encodings.
- Avoid unnecessary encoding conversions.
- Produce stable output across supported platforms.

The exact identifier character rules remain governed by the grammar specification.

6. Line Endings

The canonical formatter should produce LF line endings.

It should handle existing CRLF files safely and normalize them during formatting when configured to do so.

Mixed line endings should be discouraged.

7. Indentation

The canonical indentation style should use four spaces per indentation level.

Tabs should not be used for indentation in formatted SAOFARA source files.

Indentation should reflect logical structure, including:

- Functions.
- Modules.
- Conditional blocks.
- Loops.
- Type declarations.
- Nested expressions.
- Error-handling blocks.

8. Line Length

The recommended maximum line length should be 100 characters.

Long expressions may be wrapped when doing so improves readability.

The formatter should avoid unnecessary line breaks in short expressions.

The line-length rule should initially be a formatting preference rather than a language syntax restriction.

9. Whitespace

Whitespace should be used consistently.

The formatter should:

- Remove trailing whitespace.
- Avoid unnecessary repeated spaces.
- Preserve required token separation.
- Apply consistent spacing around operators.
- Use predictable spacing around delimiters.
- Avoid unnecessary blank lines.

Whitespace normalization must preserve token boundaries and program semantics.

10. Blank Lines

Blank lines should separate logically distinct sections.

The canonical style should generally use:

- One blank line between related declarations.
- One blank line between functions.
- One blank line between logical code sections.
- No unnecessary blank lines inside short expressions.
- A maximum of two consecutive blank lines.

11. File Structure

A SAOFARA source file should follow a predictable organization.

The proposed order is:

1. Module declaration, when required.
2. Imports.
3. Public constants.
4. Type declarations.
5. Global declarations, where supported.
6. Function declarations.
7. Entry-point declaration, where applicable.

The formatter must not reorder declarations unless the language specification explicitly permits that transformation.

12. Naming Conventions

The initial naming conventions should be:

- Modules: "snake_case".
- Functions: "snake_case".
- Variables: "snake_case".
- Constants: "UPPER_SNAKE_CASE".
- Types: "PascalCase".
- Traits or interfaces, if supported: "PascalCase".
- Generic parameters: "PascalCase".

These conventions are stylistic and do not replace the identifier rules defined by the grammar.

13. Function Formatting

Function declarations should use consistent spacing and block layout.

The formatter should:

- Keep short parameter lists on one line when readable.
- Wrap long parameter lists consistently.
- Place function bodies in clearly structured blocks.
- Use consistent spacing around return-type annotations.
- Preserve attributes and modifiers in their defined positions.

14. Parameter Formatting

Function parameters should be formatted consistently.

The formatter should support:

- One-line parameter lists.
- Multiline parameter lists.
- Consistent comma placement.
- Consistent spacing around type annotations.
- Stable formatting of default values, if supported.

Trailing commas should follow one documented canonical rule.

15. Expression Formatting

Expressions should use consistent spacing and line wrapping.

The formatter should:

- Apply spaces around binary operators.
- Avoid unnecessary spaces inside parentheses.
- Preserve operator precedence.
- Use line breaks for long expressions.
- Maintain readable grouping.
- Avoid changing expression structure.

The formatter must not perform algebraic simplification or other semantic optimization.

16. Operator Spacing

The canonical style should generally use one space around binary operators.

Examples include arithmetic, comparison, assignment, and logical operators.

Unary operators should follow the lexical and grammar conventions without introducing ambiguous spacing.

17. Conditional Formatting

Conditional expressions and blocks should use a consistent layout.

The formatter should:

- Use consistent spacing around conditions.
- Indent nested blocks.
- Keep short conditions on one line.
- Wrap long conditions at logical boundaries.
- Preserve branch ordering.

18. Loop Formatting

Loop declarations and bodies should follow the same block indentation rules.

The formatter should preserve:

- Loop conditions.
- Iteration expressions.
- Loop variable declarations.
- Nested control flow.
- Break and continue statements, if supported.

19. Type Declaration Formatting

Type declarations should be formatted consistently.

The formatter should support the language's declared type structures, including:

- Structures.
- Enumerations.
- Generic declarations.
- Type aliases.
- Traits or interfaces, if supported.

Members should use consistent indentation and spacing.

20. Module and Import Formatting

Module and import declarations should follow the module system specification.

The formatter may normalize whitespace and line layout.

It must not silently change module paths, import visibility, or dependency resolution.

Import sorting may be introduced as an optional feature only after its semantic safety rules are defined.

21. Comments

Comments should remain readable and consistently formatted.

The formatter should preserve:

- Line comments.
- Block comments.
- Documentation comments.
- Comment placement.
- Relevant comment content.

The formatter must not delete comments merely because they appear redundant.

22. Documentation Comments

Documentation comments should follow a consistent structure.

They should support documentation for:

- Modules.
- Functions.
- Types.
- Public constants.
- Public interfaces.
- Relevant safety requirements.

The documentation generator may use these comments as input, but formatting and documentation generation are separate responsibilities.

23. String Formatting

String literals must be preserved exactly unless the language specification explicitly defines an equivalent canonical representation.

The formatter must not modify:

- String contents.
- Escape sequences.
- Raw string contents.
- Unicode characters.
- Interpolation expressions.

24. Numeric Literal Formatting

Numeric literals should follow the numeric semantics and grammar specifications.

The formatter may normalize whitespace around numeric expressions.

It must not change literal values, precision, radix, suffixes, or overflow-related semantics.

25. Array and Collection Formatting

Array and collection declarations should use consistent spacing and line wrapping.

The formatter should support:

- Short single-line collections.
- Multiline collections.
- Consistent comma placement.
- Nested collections.
- Long element expressions.

Element order must always be preserved.

26. Error-Handling Formatting

Error-handling constructs should follow the official error-handling grammar.

The formatter should preserve:

- Error propagation operators.
- Result handling.
- Error branches.
- Cleanup blocks.
- Recovery logic.

No error-handling construct may be removed or rewritten as a formatting operation.

27. Unsafe Code Formatting

Unsafe blocks should be visually identifiable.

The formatter should preserve explicit unsafe boundaries and use consistent indentation.

It must never merge, remove, or introduce unsafe regions as a formatting transformation.

28. Attribute and Annotation Formatting

Attributes and annotations should follow the grammar-defined placement rules.

The formatter should preserve their order unless the language explicitly declares a set of attributes order-independent.

29. File Naming

SAOFARA source files should use the extension defined by the official language specification.

The initial naming convention should use lowercase "snake_case" for file names where practical.

File names must remain compatible with supported filesystems.

30. Formatter Behavior

The proposed formatter should:

- Parse valid SAOFARA source.
- Identify formatting structures.
- Apply canonical layout rules.
- Preserve comments.
- Preserve literal contents.
- Produce deterministic output.
- Report unsupported syntax clearly.

The formatter should not silently repair semantic errors.

31. Idempotence

The formatter must be idempotent.

Formatting an already formatted file should produce no additional changes.

Formally:

"format(format(source)) = format(source)"

This property should be verified through automated tests.

32. Semantic Preservation

Formatting must preserve the program's meaning.

The formatter must not:

- Change identifier names.
- Change literal values.
- Change operator semantics.
- Reorder expressions.
- Remove statements.
- Change control flow.
- Alter imports.
- Change visibility.
- Modify unsafe boundaries.

Any transformation beyond layout normalization requires a separate tool and specification.

33. Configuration

The formatter may support a project-level configuration file.

Potential options include:

- Indentation width.
- Maximum line length.
- Line ending policy.
- Formatting of multiline expressions.
- Comment layout.
- Trailing comma policy.
- Formatting exclusions.

The project must document defaults and supported configuration keys.

34. Formatting Check Mode

The formatter should provide a check mode.

Check mode should:

- Inspect source files.
- Detect formatting differences.
- Report affected files.
- Avoid modifying source files.
- Return a meaningful process status.

This mode should support automated CI workflows.

35. Formatting Diff Mode

The formatter may provide a diff mode that shows proposed changes without applying them.

The output should be readable and suitable for code review.

36. Editor Integration

Future development tools should support formatter integration with code editors.

Potential capabilities include:

- Format document.
- Format selected range, where safe.
- Format on save.
- Display formatting diagnostics.
- Respect project configuration.

Editor integration must use the same canonical formatting rules as the command-line formatter.

37. AI Agent Integration

SAOFARA should make canonical formatting easy for AI coding agents.

Potential capabilities include:

- Machine-readable formatting rules.
- Stable formatter output.
- Formatting diagnostics.
- Configuration discovery.
- Automatic formatting checks.
- Clear explanations of formatting violations.

AI-generated source code should be passed through the official formatter before being considered canonically formatted.

38. Formatting Testing

The formatter should be tested using:

- Unit tests.
- Golden-file tests.
- Parser compatibility tests.
- Idempotence tests.
- Unicode tests.
- Comment preservation tests.
- String preservation tests.
- Malformed source tests.
- Regression tests.
- Cross-platform tests.

Tests must verify that formatting does not alter program semantics.

39. Performance

The formatter should handle normal project files efficiently.

Performance evaluation should consider:

- Small files.
- Large files.
- Deeply nested expressions.
- Large modules.
- Many source files.
- Repeated formatting operations.

Performance improvements must not weaken correctness.

40. Failure Handling

The formatter should report failures clearly.

Potential failures include:

- Invalid encoding.
- Malformed syntax.
- Unsupported language constructs.
- File access errors.
- Invalid configuration.
- Resource limits exceeded.

The formatter should avoid partially overwriting files after an unsuccessful formatting operation.

41. Formatting Implementation Phases

Phase 1 — Formatting Rules

- Finalize canonical style.
- Define naming conventions.
- Define whitespace rules.
- Document formatting examples.

Phase 2 — Formatter Foundations

- Implement source parsing integration.
- Define formatting representation.
- Implement basic whitespace normalization.
- Preserve comments and literals.

Phase 3 — Canonical Formatting

- Implement declarations and expressions.
- Implement block formatting.
- Implement multiline layout.
- Establish idempotence.

Phase 4 — Developer Tools

- Add check mode.
- Add diff mode.
- Add project configuration.
- Add editor integration.

Phase 5 — AI and CI Integration

- Provide machine-readable diagnostics.
- Integrate formatting checks into CI.
- Support AI agent workflows.
- Establish regression testing.

42. Acceptance Criteria

The formatting system should not be considered production-ready until:

- Canonical formatting rules are documented.
- The formatter parses supported syntax correctly.
- Formatting is deterministic.
- Idempotence is verified.
- Comments and literals are preserved.
- Semantic preservation is tested.
- Configuration is documented.
- Check mode works reliably.
- Diff mode is available or explicitly deferred.
- Regression tests are established.
- Editor and CI integration requirements are documented.

43. Implementation Status

Current status: Initial Design.

The following components are not yet implemented:

- Canonical SAOFARA formatter.
- Formatting parser integration.
- Formatting engine.
- Project configuration reader.
- Check mode.
- Diff mode.
- Editor integration.
- CI integration.
- AI formatting diagnostics.
- Complete formatting test suite.

This document defines proposed conventions and requirements only.

No implementation or production-readiness claim is made.

44. Conclusion

The SAOFARA formatting system is intended to provide one consistent, predictable, and machine-friendly source-code style.

Canonical formatting should improve readability, simplify collaboration, and reduce unnecessary differences between human-written and AI-generated code.

All formatting operations must preserve source semantics.

This document serves as the initial design reference for future SAOFARA formatting tools.

---

End of Document
SAOFARA — Formatting Specification v0.1.0