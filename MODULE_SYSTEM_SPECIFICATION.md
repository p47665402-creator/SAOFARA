SAOFARA Module System Specification

Document: Module System Specification
Language: SAOFARA
Version: 0.1.1
Status: Initial Design
Category: Language Architecture
Related Documents: "SPECIFICATION.md", "GRAMMAR.md", "SEMANTIC_RULES.md", "TYPE_SYSTEM.md", "FUNCTION_SPECIFICATION.md", "COMPILER_ARCHITECTURE.md", "AI_AGENT_INTERFACE.md"

---

1. Purpose

This document defines the initial architectural design of the SAOFARA module system.

It describes the intended organization and management of source code across multiple files and logical modules.

It specifies:

- Module organization.
- Module identity.
- Source file organization.
- Imports and exports.
- Name resolution.
- Module dependencies.
- Dependency validation.
- Modular compilation.
- Module security boundaries.
- Integration with the compiler and AI agent interface.

This document defines design intentions. It does not claim that module declarations, imports, exports or modular compilation are already implemented.

2. Design Principles

The SAOFARA module system MUST aim to provide:

1. Clear source code organization.
2. Deterministic module identification.
3. Explicit dependency relationships.
4. Predictable name resolution.
5. Reliable dependency validation.
6. Compatibility with static type checking.
7. Modular compiler architecture.
8. Structured diagnostics.
9. Compatibility with AI-assisted development.
10. Reproducible builds.

3. Module Definition

A module is a logical unit of source code.

A module MAY contain:

- Function declarations.
- Type declarations in future language versions.
- Constants in future language versions.
- Other module-level declarations supported by the language.

Each module MUST have a unique identity within its compilation package.

A module MUST NOT be treated as an independent executable unless the project configuration explicitly defines an executable entry point.

4. Source File Organization

The module system SHOULD use source files as the primary physical organization unit.

A project MAY contain multiple source files.

The compiler MUST distinguish between:

- Physical source file paths.
- Logical module identities.
- Package identities.
- Generated compiler artifacts.

Physical file names MUST NOT be assumed to define every aspect of logical module identity.

The exact mapping between files and modules MUST be deterministic.

5. Initial Version Compatibility

The SAOFARA 0.1.0 source grammar does not define module declaration, import or export keywords.

Consequently:

- "module" is not an established source keyword.
- "import" is not an established source keyword.
- "export" is not an established source keyword.
- Cross-module visibility is not defined by the initial grammar.

This document reserves an architectural design for future module support.

These constructs MUST NOT be treated as valid SAOFARA 0.1.0 source syntax until the grammar and related specifications are updated.

6. Module Identity

Every module MUST have a stable logical identity.

A module identity SHOULD be independent of temporary build directories and machine-specific absolute paths.

The module identity system MUST prevent accidental identity collisions.

The compiler SHOULD maintain a module registry during compilation.

Each registered module SHOULD include:

- Logical module identifier.
- Source file references.
- Package association.
- Declared dependencies.
- Compilation status.
- Relevant metadata.

7. Module Declarations

A future version MAY introduce explicit module declarations.

A module declaration SHOULD identify the logical module to which a source file belongs.

The syntax MUST be defined in "GRAMMAR.md" before implementation.

The compiler MUST reject malformed or conflicting declarations.

No specific module declaration syntax is standardized by this document for version 0.1.0.

8. Imports

Imports are intended to allow one module to reference declarations provided by another module.

A future import system SHOULD support explicit dependency declarations.

The import mechanism MUST:

- Resolve module identities deterministically.
- Validate that the target module exists.
- Validate that imported declarations are accessible.
- Detect unresolved imports.
- Prevent ambiguous symbol resolution.

Import syntax is not defined in SAOFARA 0.1.0.

9. Exports and Visibility

Exports are intended to define which declarations may be accessed from other modules.

A future visibility system SHOULD distinguish between:

- Module-private declarations.
- Explicitly exported declarations.

The compiler MUST enforce visibility restrictions during semantic analysis.

The initial version does not define public or private modifiers.

Export syntax and access rules MUST be standardized in a future grammar and semantic specification update.

10. Name Resolution

Name resolution determines which declaration an identifier refers to.

The module system MUST provide deterministic name resolution.

The resolution process SHOULD consider:

1. Local scope.
2. Function scope.
3. Module-level declarations.
4. Imported declarations.
5. Applicable language-level declarations.

The exact precedence rules MUST remain consistent with "SEMANTIC_RULES.md".

Ambiguous references MUST produce diagnostics instead of silently selecting an arbitrary declaration.

11. Symbol Tables

The compiler SHOULD maintain symbol tables for each module.

A module symbol table SHOULD record:

- Symbol name.
- Symbol category.
- Declared type, when applicable.
- Declaration location.
- Visibility.
- Owning module.
- Relevant source information.

Symbol tables MUST support deterministic lookup.

The compiler MAY maintain separate tables for functions, types, constants and other declaration categories as the language evolves.

12. Module Dependencies

A module dependency exists when one module requires declarations or services from another module.

The compiler MUST maintain an explicit dependency graph for modular projects.

Each dependency edge MUST identify its source and destination modules.

Dependency relationships MUST NOT be inferred from arbitrary source text.

The compiler SHOULD detect missing dependencies and invalid dependency references.

13. Circular Dependencies

Circular dependencies occur when modules depend on one another directly or indirectly.

The compiler MUST detect dependency cycles.

The initial design does not establish general support for circular module dependencies.

Until explicit cycle semantics are defined, circular dependencies SHOULD produce a deterministic diagnostic.

Future versions MAY support selected forms of cyclic dependencies through a dedicated specification.

14. Dependency Validation

Before final compilation, the compiler SHOULD validate:

1. Module identity uniqueness.
2. Source file association.
3. Dependency existence.
4. Dependency graph consistency.
5. Import resolution.
6. Export visibility.
7. Symbol uniqueness.
8. Circular dependency restrictions.
9. Type compatibility across module boundaries.
10. Dependency version compatibility when package management is introduced.

Validation failures MUST be reported through structured diagnostics.

15. Modular Compilation

The compiler architecture SHOULD support compiling modules independently when their dependencies and interfaces are available.

Modular compilation SHOULD reduce unnecessary recompilation.

The compiler MAY cache validated module information.

Cached artifacts MUST be invalidated when relevant source files, interfaces, compiler versions or dependency metadata change.

A cached artifact MUST NOT be trusted solely because its file name or location is unchanged.

16. Build Reproducibility

The same source code, compiler version, configuration and dependency set SHOULD produce equivalent build results.

The build system MUST avoid relying on unspecified filesystem ordering.

Dependency resolution MUST be deterministic.

The compiler SHOULD record relevant build metadata to support reproducibility and debugging.

17. Module Interface Metadata

A future module interface representation SHOULD expose only information required by dependent modules.

It MAY contain:

- Module identity.
- Exported declarations.
- Function signatures.
- Type information.
- Dependency information.
- Interface version.
- Compiler compatibility metadata.

Private implementation details SHOULD remain separate from public interface metadata.

18. Error Handling and Diagnostics

The module system MUST integrate with "DIAGNOSTICS.md".

The following diagnostic identifiers are reserved for future module validation:

Code| Meaning
SAO-MOD-001| Duplicate module identity
SAO-MOD-002| Invalid module declaration
SAO-MOD-003| Unknown module
SAO-MOD-004| Unresolved import
SAO-MOD-005| Inaccessible declaration
SAO-MOD-006| Ambiguous symbol reference
SAO-MOD-007| Circular dependency
SAO-MOD-008| Invalid dependency relationship
SAO-MOD-009| Invalid module interface
SAO-MOD-010| Incompatible module metadata

These identifiers are reserved design entries. They do not imply that diagnostic implementations already exist.

19. Security Requirements

The module system SHOULD enforce clear boundaries between module interfaces and internal implementation details.

The compiler MUST NOT treat imported source code as trusted merely because it is referenced by another module.

Future package and dependency systems SHOULD support:

- Dependency identity verification.
- Integrity checks.
- Explicit dependency versions.
- Reproducible dependency resolution.
- Clear source provenance.

Module resolution MUST NOT silently load arbitrary files outside the configured project and dependency locations.

Any future external dependency execution mechanism MUST be governed by explicit security rules.

20. AI Agent Integration

The module system SHOULD provide structured information to AI agents through the interface described in "AI_AGENT_INTERFACE.md".

Agent-facing module information MAY include:

- Module identities.
- Source file associations.
- Dependency relationships.
- Exported interfaces.
- Name resolution results.
- Module diagnostics.
- Compilation status.

AI agents MUST NOT assume that an import or export construct is supported merely because it appears in a proposed design document.

Generated module changes SHOULD be validated by the compiler before being considered valid.

21. Compiler Pipeline Integration

The intended module processing architecture SHOULD include:

1. Project discovery.
2. Source file identification.
3. Module registration.
4. Module identity validation.
5. Dependency graph construction.
6. Dependency validation.
7. Symbol collection.
8. Name resolution.
9. Semantic analysis.
10. Type checking.
11. SAO-IR generation.
12. Module linking or equivalent compilation integration.

The implementation MAY adjust internal ordering while preserving the required semantic guarantees.

22. Package System Relationship

A package is a distribution and dependency management unit that MAY contain one or more modules.

The module system and package system MUST remain conceptually distinct.

This document does not define:

- Package manifest syntax.
- Package registries.
- Dependency download protocols.
- Package installation commands.
- Package publishing.
- Semantic versioning requirements.

These subjects require dedicated specifications.

23. Testing Requirements

Future module system implementations MUST include tests for:

- Module identity uniqueness.
- Module registration.
- Import resolution.
- Export visibility.
- Symbol lookup.
- Dependency graph construction.
- Circular dependency detection.
- Cross-module type checking.
- Modular compilation.
- Cache invalidation.
- Reproducible builds.
- Invalid dependency handling.

Tests MUST include both valid and invalid module configurations.

24. Versioning and Compatibility

This document defines the initial module architecture design for SAOFARA 0.1.0.

Changes affecting module identity, imports, exports, dependency resolution or visibility MUST be documented.

Future module syntax MUST be coordinated with:

- "GRAMMAR.md".
- "SEMANTIC_RULES.md".
- "TYPE_SYSTEM.md".
- "FUNCTION_SPECIFICATION.md".
- "COMPILER_ARCHITECTURE.md".
- "AI_AGENT_INTERFACE.md".

Specifications MUST remain mutually consistent.

25. Implementation Status

Status: Initial Design

This document defines the intended module system architecture.

It does not claim that module parsing, import resolution, export validation, dependency management, module caching or modular compilation have been implemented.

The initial SAOFARA 0.1.0 grammar does not define module source syntax.

Implementation MUST follow explicit grammar and semantic updates and MUST be accompanied by tests and conformance checks.

---

End of Document