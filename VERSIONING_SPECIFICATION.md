SAOFARA Versioning Specification

Document: Versioning Specification
Version: 0.1.1
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: Not Implemented

---

1. Purpose

This document defines the proposed versioning policy for the SAOFARA programming language and its ecosystem.

It establishes version identification, compatibility rules, release management, deprecation policies, package versioning, compiler versioning, and migration requirements.

This document describes an initial design only. It does not claim that a versioning system or release infrastructure currently exists.

2. Versioning Objectives

The versioning system should:

- Identify language releases unambiguously.
- Communicate compatibility changes.
- Support predictable upgrades.
- Track compiler development.
- Manage package compatibility.
- Protect existing projects from unexpected breaking changes.
- Support reproducible builds.
- Provide clear release history.
- Make version information accessible to AI agents.

3. Fundamental Principles

SAOFARA versioning should follow these principles:

1. Explicit version identifiers.
2. Predictable compatibility rules.
3. Transparent release history.
4. Semantic versioning where applicable.
5. Documented breaking changes.
6. Reproducible release metadata.
7. Stable package references.
8. Controlled deprecation.
9. Traceable compiler versions.
10. Clear migration procedures.

4. Versioning Scope

The versioning policy applies to:

- SAOFARA language specification.
- SAOFARA compiler.
- SAO-IR specification.
- Runtime.
- Standard library.
- Build system.
- Package manager.
- Official tools.
- Public APIs.
- Packages and dependencies.
- Documentation.
- Release artifacts.

Each component must have an identifiable version.

5. Semantic Versioning

The project should adopt Semantic Versioning for stable public components.

The standard format is:

"MAJOR.MINOR.PATCH"

Where:

- MAJOR indicates incompatible public changes.
- MINOR indicates backward-compatible functionality additions.
- PATCH indicates backward-compatible fixes.

Examples:

- "1.0.0"
- "1.1.0"
- "1.1.1"
- "2.0.0"

Semantic versioning applies only when a component has an established public compatibility contract.

6. Pre-1.0 Versioning

Before the first stable release, SAOFARA components should use versions beginning with "0".

Examples:

- "0.1.0"
- "0.2.0"
- "0.2.1"
- "0.9.0"

During this period:

- Public interfaces may change.
- Specifications may be revised.
- Compiler behavior may evolve.
- Compatibility guarantees remain limited.
- Breaking changes must still be documented.

A pre-1.0 version must not imply production stability.

7. Language Version

The SAOFARA language specification should have its own version identifier.

The language version represents the set of language rules supported by a particular release.

It should identify:

- Grammar version.
- Type system version.
- Numeric semantics.
- Memory model.
- Module system.
- Error handling rules.
- Standard language behavior.

A compiler must declare which language versions it supports.

8. Compiler Version

The compiler should have an independent version identifier.

Compiler versioning should communicate:

- Compiler implementation changes.
- Bug fixes.
- New compiler capabilities.
- Backend integration changes.
- Diagnostic changes.
- Performance improvements.
- Compatibility changes.

The compiler version must not be confused with the language version.

9. Runtime Version

The runtime should be versioned independently when its public interfaces and compatibility requirements justify it.

Its version metadata should identify:

- Runtime API.
- Memory management interfaces.
- Execution support.
- Native interoperability requirements.
- Required compiler compatibility.

10. Standard Library Version

The standard library should have a documented version.

Its compatibility rules should address:

- Public API changes.
- New modules.
- Removed functions.
- Behavior changes.
- Type changes.
- Error handling changes.

The standard library version must be compatible with the language and runtime requirements it depends on.

11. Package Versioning

SAOFARA packages should use Semantic Versioning where applicable.

Each package should declare:

- Package name.
- Package version.
- Supported language version.
- Required compiler version, when necessary.
- Dependency constraints.
- Package metadata version.

Package versioning must remain independent from the overall SAOFARA release number.

12. Version Identifiers

Version identifiers should use a consistent textual representation.

The canonical stable format should be:

"MAJOR.MINOR.PATCH"

All numeric components should be non-negative integers.

Leading zeros should be prohibited in numeric version components, except for the value zero itself.

13. Pre-release Versions

Pre-release versions may be used for development releases.

Examples:

- "0.8.0-alpha.1"
- "0.8.0-beta.1"
- "1.0.0-rc.1"

The proposed identifiers are:

- "alpha": early development.
- "beta": feature-complete testing.
- "rc": release candidate.

Pre-release versions should be considered less stable than their corresponding final releases.

14. Build Metadata

Build metadata may be appended to a version identifier.

Example:

"1.2.0+build.45"

Build metadata may identify:

- Build number.
- CI run identifier.
- Source revision.
- Build environment information.

Build metadata must not change the semantic precedence of a version.

15. Version Precedence

Version comparison should follow the rules of Semantic Versioning.

The system must distinguish:

- Stable versions.
- Pre-release versions.
- Build metadata.

Version comparisons must be deterministic and consistent across the compiler, package manager, and development tools.

16. Compatibility Categories

SAOFARA should document compatibility across several dimensions:

- Source compatibility.
- Binary compatibility.
- ABI compatibility.
- Package compatibility.
- Runtime compatibility.
- Standard library compatibility.
- Compiler compatibility.

Compatibility in one dimension must not automatically imply compatibility in another.

17. Backward Compatibility

A release is backward-compatible when existing supported programs continue to work under the documented compatibility contract.

Backward compatibility should be evaluated against:

- Language syntax.
- Type behavior.
- Standard library APIs.
- Runtime interfaces.
- Package interfaces.
- Binary interfaces.

Compatibility claims must be supported by tests and release documentation.

18. Breaking Changes

A breaking change modifies a public contract in a way that may require users to update existing projects.

Examples include:

- Removing language features.
- Changing type rules incompatibly.
- Changing public function signatures.
- Removing public APIs.
- Changing package metadata incompatibly.
- Changing required runtime interfaces.

Breaking changes must be documented and associated with an appropriate version increment.

19. Language Evolution

The language specification should evolve through controlled revisions.

Each revision should identify:

- Added syntax.
- Removed syntax.
- Modified semantics.
- New type capabilities.
- Memory model changes.
- Compatibility impact.
- Migration requirements.

Language evolution must preserve a traceable history of design decisions.

20. Specification Versioning

Each official specification document should have its own version.

The specification metadata should include:

- Document name.
- Document version.
- Status.
- Related language version, when applicable.
- Revision history.
- Implementation status.

A specification version does not imply that its described features are implemented.

21. Compiler and Language Compatibility

The compiler should explicitly report its supported language version or version range.

Compilation should fail with a clear diagnostic when a requested language version is unsupported.

The compiler must not silently interpret source code using incompatible language rules.

22. Runtime Compatibility

Compiler-generated programs may depend on specific runtime interfaces.

The compiler should record the runtime compatibility requirements of generated artifacts.

Incompatible runtime combinations should be rejected or reported clearly.

23. Package Compatibility Constraints

Packages should be able to declare acceptable dependency version ranges.

The package manager should resolve dependencies according to documented version constraints.

It must not silently replace an incompatible dependency with a different major version.

24. Lockfile Versioning

The package manager lockfile should include its own format version.

The lockfile format version identifies the structure and interpretation of the lockfile.

Changes to lockfile structure must be documented.

Older lockfiles should be migrated or rejected with clear diagnostics when incompatible.

25. API Stability Levels

Public APIs may have documented stability levels.

The proposed levels are:

- Experimental.
- Unstable.
- Stable.
- Deprecated.
- Removed.

Each stability level should have explicit compatibility expectations.

26. Experimental Features

Experimental features may evolve without stable compatibility guarantees.

They should be clearly identified in documentation and diagnostics.

The compiler should provide a documented mechanism for enabling experimental functionality if such functionality is supported.

Experimental features must not be presented as stable language guarantees.

27. Deprecation Policy

Public functionality should normally be deprecated before removal.

A deprecation notice should identify:

- Deprecated feature.
- Reason for deprecation.
- Recommended replacement.
- First affected version.
- Expected removal conditions.

Deprecation warnings should be actionable and clear.

28. Feature Removal

Feature removal should follow documented compatibility rules.

The project should consider:

- Previous deprecation notices.
- Migration availability.
- Ecosystem impact.
- Security implications.
- Maintenance cost.
- Release compatibility policy.

A feature must not be removed without appropriate release documentation.

29. Migration Policy

Breaking changes should be accompanied by migration guidance.

Migration documentation should include:

- Affected versions.
- Changed behavior.
- Required source modifications.
- Replacement APIs.
- Migration examples.
- Known limitations.

Automated migration tools may be developed in the future.

30. Release Channels

SAOFARA may use separate release channels.

Proposed channels include:

- Development.
- Nightly.
- Alpha.
- Beta.
- Release candidate.
- Stable.

Each channel should clearly communicate its intended stability level.

Development releases must not be confused with stable production releases.

31. Release Identification

Every official release should have a unique identifier.

Release metadata should include:

- Component name.
- Version.
- Release channel.
- Source revision.
- Build information.
- Publication date.
- Supported platforms.
- Compatibility information.

32. Release Notes

Every public release should include release notes.

Release notes should describe:

- New features.
- Bug fixes.
- Breaking changes.
- Security fixes.
- Deprecations.
- Performance changes.
- Compatibility changes.
- Known issues.
- Migration requirements.

Release notes should be understandable to developers and AI agents.

33. Release Artifacts

Official release artifacts should be traceable to their source revision.

The release process should provide:

- Artifact names.
- Version identifiers.
- Cryptographic checksums.
- Build metadata.
- Supported platform information.
- Verification instructions.

Release artifacts should be protected against accidental replacement.

34. Reproducible Version Information

Builds should record sufficient version information to support reproducibility.

Relevant metadata may include:

- Compiler version.
- Language version.
- Runtime version.
- Standard library version.
- Dependency versions.
- Backend version.
- Target configuration.
- Source revision.

Version metadata should be available through documented compiler interfaces.

35. Version Queries

The compiler and related tools should eventually support version inspection.

Potential queries include:

- Compiler version.
- Language version.
- Runtime version.
- Standard library version.
- Supported language versions.
- Build metadata.

The output should be suitable for scripts and AI agents.

36. Versioning and Security

Versioning must support security maintenance.

The project should be able to identify:

- Vulnerable releases.
- Patched releases.
- Affected package versions.
- Security advisory references.
- Supported maintenance branches.

Security fixes should be traceable to the versions they affect.

37. Supported Release Branches

The project may maintain selected release branches.

The maintenance policy should define:

- Supported versions.
- Security maintenance duration.
- Bug-fix eligibility.
- End-of-life dates.
- Upgrade recommendations.

Unsupported versions must be clearly identified.

38. End-of-Life Policy

A component may reach end of life when maintenance ends.

End-of-life announcements should identify:

- Affected component.
- Last supported version.
- End-of-life date.
- Security maintenance status.
- Recommended upgrade path.

The package manager and documentation should communicate unsupported versions where practical.

39. Versioning and AI Agents

AI agent interfaces should expose structured version information.

Potential capabilities include:

- Machine-readable version metadata.
- Compatibility information.
- Deprecation information.
- Migration guidance.
- Supported feature identification.
- Version mismatch diagnostics.

AI agents must not assume that features from a newer specification exist in an older compiler.

40. Versioning Tests

The versioning system should be validated through:

- Version parsing tests.
- Version comparison tests.
- Semantic precedence tests.
- Compatibility tests.
- Lockfile migration tests.
- Package resolution tests.
- Release metadata tests.
- Compiler compatibility tests.
- Regression tests.

Version interpretation must remain consistent across the ecosystem.

41. Versioning Implementation Phases

Phase 1 — Versioning Foundations

- Define version formats.
- Establish component version identifiers.
- Document compatibility categories.
- Define pre-1.0 policy.

Phase 2 — Compiler Integration

- Expose compiler version.
- Expose language version.
- Validate requested language versions.
- Add version diagnostics.

Phase 3 — Package Integration

- Implement package version parsing.
- Implement dependency constraints.
- Version lockfile formats.
- Validate package compatibility.

Phase 4 — Release Management

- Define release channels.
- Establish release metadata.
- Generate release notes.
- Publish checksums.

Phase 5 — Compatibility Management

- Establish deprecation rules.
- Document migration procedures.
- Define maintenance branches.
- Publish end-of-life notices.

Phase 6 — Ecosystem Integration

- Expose version metadata to AI agents.
- Integrate compatibility checks.
- Add automated versioning tests.
- Establish release validation workflows.

42. Acceptance Criteria

The versioning system should not be considered production-ready until:

- Version formats are documented.
- Component version identifiers are defined.
- Compatibility categories are explicit.
- Compiler and language versions are distinguishable.
- Package version constraints are supported.
- Lockfile format versions are tracked.
- Breaking changes are documented.
- Deprecation procedures exist.
- Migration guidance is available.
- Release metadata is traceable.
- Security maintenance versions are identifiable.
- Automated versioning tests are established.

43. Implementation Status

Current status: Initial Design.

The following components are not yet implemented:

- Complete versioning infrastructure.
- Compiler version query interface.
- Language compatibility validation.
- Package version resolution.
- Lockfile migration system.
- Release channel infrastructure.
- Automated release metadata.
- Deprecation diagnostics.
- Migration tooling.
- End-of-life tracking.
- Version compatibility test suite.

This document defines proposed policies and requirements only.

No implementation or production-readiness claim is made.

44. Conclusion

The SAOFARA versioning system is intended to provide predictable evolution across the language, compiler, runtime, standard library, and package ecosystem.

Version identifiers must communicate compatibility clearly and support reliable upgrades.

All versioning and release policies must remain documented, testable, and traceable.

This document serves as the initial versioning design reference for future SAOFARA development.

---

End of Document
SAOFARA — Versioning Specification v0.1.0