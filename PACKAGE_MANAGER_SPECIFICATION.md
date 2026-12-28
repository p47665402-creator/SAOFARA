SAOFARA Package Manager Specification

Document: Package Manager Specification
Version: 0.1.1
Status: Initial Design
Project: SAOFARA Programming Language
Implementation Status: Not Implemented

---

1. Purpose

This document defines the initial design of the SAOFARA package management system.

The package manager is intended to provide a secure, reproducible, efficient, and AI-agent-friendly way to create, publish, discover, install, update, and manage SAOFARA packages.

This specification describes intended behavior and architecture. It does not claim that any package manager component currently exists.

2. Design Goals

The package manager must aim to provide:

- Reproducible dependency resolution.
- Secure package installation.
- Deterministic dependency management.
- Explicit version constraints.
- Dependency integrity verification.
- Support for local and remote packages.
- Workspace support.
- Offline package management.
- Clear diagnostics.
- Native integration with the SAOFARA build system.
- A machine-readable interface for AI agents.

3. Non-Goals

The initial design does not require:

- A decentralized blockchain registry.
- Automatic execution of arbitrary installation scripts.
- Unrestricted network access during builds.
- Automatic dependency upgrades without user approval.
- A proprietary package hosting service.
- A complete plugin marketplace.

These capabilities may be considered separately in future versions.

4. Terminology

Term| Definition
Package| A distributable unit of SAOFARA code and metadata.
Registry| A repository containing published packages.
Dependency| Another package required by a project.
Resolver| Component responsible for selecting compatible versions.
Lockfile| File recording exact resolved dependencies.
Workspace| A collection of related packages.
Manifest| Project configuration file.
Artifact| A packaged distribution or compiled output.
Integrity| Assurance that package contents have not changed unexpectedly.

5. Architecture Overview

The package manager is designed around the following components:

1. Command-line interface.
2. Manifest parser.
3. Package metadata manager.
4. Dependency resolver.
5. Dependency graph engine.
6. Registry client.
7. Download manager.
8. Integrity verification engine.
9. Installation manager.
10. Local package database.
11. Package cache.
12. Lockfile manager.
13. Build system integration.
14. AI-agent interface.

Each component should have a clearly defined responsibility and a testable interface.

6. Package Identity

Every published package must have a unique identity.

A package identity consists of:

- Package name.
- Package version.
- Optional namespace or publisher.
- Optional registry identifier.

Package names should follow a documented naming convention.

Names must be case-consistent and must not create ambiguous identities.

7. Versioning

SAOFARA packages should use Semantic Versioning.

Format:

"MAJOR.MINOR.PATCH"

Examples:

- "1.0.0"
- "1.2.0"
- "1.2.5"
- "2.0.0"

Version changes:

- MAJOR: incompatible public API changes.
- MINOR: backward-compatible functionality.
- PATCH: backward-compatible fixes.

Pre-release versions may use identifiers such as:

- "0.2.0-alpha.1"
- "0.2.0-beta.1"
- "1.0.0-rc.1"

The resolver must distinguish stable releases from pre-release versions.

8. Project Manifest

The initial manifest filename is:

"saofara.toml"

It defines project metadata, dependencies, build configuration, and package settings.

Example:

[package]
name = "example-app"
version = "0.1.0"
description = "An example SAOFARA application"
authors = ["Developer"]
license = "MIT"

[dependencies]
math = "^1.2.0"
network = "~2.1.0"

[dev-dependencies]
test-utils = "^0.5.0"

[build]
target = "native"
optimization = "debug"

This example defines a proposed format. Exact syntax and supported fields remain subject to implementation and validation.

9. Dependency Declaration

Dependencies must be declared explicitly.

The package manager should support:

- Exact version requirements.
- Compatible version ranges.
- Minimum version requirements.
- Development dependencies.
- Optional dependencies.
- Local path dependencies.
- Git-based dependencies.

The manifest must make dependency intent clear.

10. Dependency Resolution

The dependency resolver is responsible for selecting package versions that satisfy all declared constraints.

It must:

- Evaluate version requirements.
- Detect incompatible constraints.
- Detect dependency conflicts.
- Identify unavailable packages.
- Produce a deterministic resolution.
- Report why a resolution failed.

The resolver should prefer a reproducible result over silently selecting an unexpected version.

11. Dependency Graph

Dependencies form a directed graph.

The graph engine must support:

- Graph construction.
- Dependency traversal.
- Transitive dependency analysis.
- Cycle detection.
- Conflict detection.
- Dependency ordering.

Circular dependencies should be rejected unless a future specification explicitly defines safe support.

12. Lockfile

The proposed lockfile is:

"saofara.lock"

It records the exact dependency resolution used by a project.

It should include:

- Package identity.
- Exact version.
- Registry or source.
- Integrity checksum.
- Dependency relationships.
- Relevant resolution metadata.

The lockfile must allow another environment to reproduce the same dependency selection.

The package manager must not silently rewrite unrelated lockfile entries.

13. Registry Architecture

A registry stores package metadata and published package artifacts.

The architecture should support:

- Official registries.
- Private registries.
- Organization registries.
- Local registries.
- Alternative registry endpoints.

Registry configuration must be explicit and auditable.

A registry must not be trusted solely because it is reachable.

14. Registry Metadata

Package metadata should provide:

- Package name.
- Version.
- Description.
- Publisher identity.
- Release date.
- License.
- Dependencies.
- Artifact location.
- Integrity information.
- Compatibility information.

Metadata must be validated before it is used for dependency resolution.

15. Local Packages

The package manager should support local dependencies through filesystem paths.

Example:

[dependencies]
local-library = { path = "../local-library" }

The package manager must validate the referenced directory and its manifest.

Local paths should be handled carefully to prevent accidental access outside the intended project boundaries.

16. Git Dependencies

Git-based dependencies may be supported.

A Git dependency should identify:

- Repository location.
- Revision, tag, or branch.
- Package metadata.
- Resolved commit identifier.

For reproducibility, lockfiles should record an immutable commit identifier.

Branches alone must not be treated as reproducible dependency references.

17. Package Download

The download manager is responsible for retrieving package artifacts.

It should support:

- Download verification.
- Interrupted download recovery.
- Retry policies.
- Network timeouts.
- Download caching.
- Clear failure reporting.

Downloads must use secure transport protocols.

18. Package Integrity

Every package artifact must have an integrity verification mechanism.

The initial design should support cryptographic checksums, such as SHA-256.

The package manager must verify downloaded artifacts before installation.

A checksum mismatch must stop the installation process.

19. Package Authenticity

Package authenticity should be supported through publisher identity and digital signatures.

The system should eventually support:

- Publisher verification.
- Artifact signatures.
- Trust policies.
- Signature validation.
- Key rotation.
- Revocation information.

A checksum alone proves integrity relative to a known checksum; it does not independently prove publisher identity.

20. Installation Process

The installation process should follow a controlled sequence:

1. Read the project manifest.
2. Validate project metadata.
3. Resolve dependencies.
4. Verify the lockfile.
5. Retrieve required artifacts.
6. Verify artifact integrity.
7. Validate package metadata.
8. Install packages into the designated package area.
9. Update the local package database.
10. Report the result.

Installation must fail safely if required validation steps fail.

21. Package Removal

The package manager should support removing dependencies.

Removal must:

- Update the project manifest when appropriate.
- Recalculate dependency requirements.
- Preserve packages still required by other dependencies.
- Update the lockfile.
- Avoid deleting unrelated user files.

A removal operation should report what will be affected.

22. Package Updates

The package manager should support controlled dependency updates.

Update operations should:

- Identify available versions.
- Evaluate compatibility constraints.
- Detect breaking changes.
- Recalculate dependency resolution.
- Update the lockfile.
- Report modified dependencies.

Updates must not occur silently.

23. Downgrades

The package manager may support explicit dependency downgrades.

Downgrades must respect declared constraints and report compatibility risks.

The system should never silently downgrade packages to hide resolution conflicts.

24. Local Package Database

The local package database should track:

- Installed packages.
- Package versions.
- Installation locations.
- Integrity metadata.
- Dependency relationships.
- Registry sources.
- Installation status.

The database must remain consistent after interrupted or failed operations.

25. Package Cache

The package cache should reduce repeated downloads and improve performance.

It should support:

- Artifact reuse.
- Cache validation.
- Cache cleanup.
- Cache size management.
- Corrupted-entry detection.
- Offline reuse.

Cached artifacts must still be subject to integrity verification.

26. Build System Integration

The package manager must integrate with the SAOFARA build system.

The integration should ensure:

- Dependencies are resolved before compilation.
- Build inputs are reproducible.
- Lockfile information is respected.
- Dependency metadata is available to the compiler.
- Build failures identify dependency problems clearly.

The package manager and build system must share consistent package and target metadata.

27. Workspace Support

A workspace should allow multiple related SAOFARA packages to be managed together.

Workspace support should include:

- Shared configuration.
- Multiple package manifests.
- Shared dependency resolution where appropriate.
- Local package relationships.
- Coordinated builds.
- Consistent lockfile behavior.

Workspace boundaries must be explicit.

28. Security Requirements

Security is a core design requirement.

The package manager must aim to:

- Verify downloaded artifacts.
- Validate package metadata.
- Use secure network connections.
- Prevent path traversal.
- Avoid unsafe automatic script execution.
- Detect corrupted packages.
- Protect local configuration.
- Provide auditable operations.
- Restrict access to sensitive filesystem locations.

Security checks must fail closed when required verification cannot be completed.

29. Installation Isolation

Package installation should be restricted to approved locations.

The system should avoid allowing package archives to write arbitrary filesystem paths.

Archive extraction must validate file paths and reject traversal attempts.

Any future package lifecycle hooks must have explicit permissions and a controlled execution environment.

30. Vulnerability Information

The package ecosystem should eventually support vulnerability metadata.

The system should be able to:

- Identify affected package versions.
- Report known vulnerabilities.
- Identify transitive exposure.
- Recommend compatible updates.
- Generate machine-readable security reports.

Vulnerability information must include its source and update context.

31. Offline Mode

The package manager should support offline operations when the required artifacts and metadata are already available locally.

Offline mode should support:

- Cached package installation.
- Local dependency resolution.
- Existing lockfile validation.
- Local package inspection.

If required data is unavailable, the system must report the limitation instead of silently changing dependency selections.

32. Platform Compatibility

The package manager should support the platforms targeted by the SAOFARA compiler.

Platform-specific packages and artifacts must be identified explicitly.

The system should distinguish:

- Operating system.
- CPU architecture.
- Target environment.
- ABI requirements.
- Compiler compatibility.

Unsupported targets must produce clear diagnostics.

33. AI Agent Compatibility

The package manager must be designed for reliable interaction with AI coding agents.

It should provide:

- Structured command output.
- Machine-readable errors.
- Explicit operation results.
- Dependency inspection.
- Resolution previews.
- Deterministic behavior.
- Non-interactive execution modes.
- Clear permission boundaries.

Agents should be able to inspect proposed changes before applying them.

Destructive operations must require explicit authorization through the relevant interface.

The package manager should not assume that an AI agent is trustworthy simply because it uses the official interface.

34. Performance Requirements

The implementation should aim for:

- Efficient dependency resolution.
- Minimal unnecessary downloads.
- Reusable package metadata.
- Fast lockfile validation.
- Efficient cache access.
- Predictable memory usage.
- Scalable dependency graph processing.

Performance must not weaken integrity or security checks.

35. Diagnostics and Error Handling

The package manager should provide structured diagnostics.

Each error should contain, where applicable:

- Error code.
- Short description.
- Affected package.
- Relevant version constraint.
- Failure context.
- Suggested corrective action.

Examples of diagnostic categories:

- Invalid manifest.
- Unknown package.
- Version conflict.
- Dependency cycle.
- Registry unavailable.
- Download failure.
- Integrity mismatch.
- Invalid signature.
- Installation failure.
- Unsupported platform.

Diagnostics should be understandable to both developers and AI agents.

36. Command-Line Interface

The proposed command-line interface is:

saofara pkg init
saofara pkg add math
saofara pkg remove math
saofara pkg install
saofara pkg update
saofara pkg list
saofara pkg info math
saofara pkg verify
saofara pkg clean
saofara pkg audit

These commands describe the intended interface. They are not currently implemented.

Command behavior, flags, and output formats must be defined in a future CLI specification.

37. Documentation Requirements

The package manager must eventually provide documentation covering:

- Package creation.
- Manifest configuration.
- Dependency declarations.
- Version requirements.
- Registry configuration.
- Publishing packages.
- Installing packages.
- Lockfile management.
- Security verification.
- Troubleshooting.
- AI-agent integration.

Documentation should include practical examples.

38. Compatibility and Evolution

The package manager specification must evolve without unnecessarily breaking existing projects.

Future changes should consider:

- Manifest compatibility.
- Lockfile compatibility.
- Registry protocol compatibility.
- Package metadata evolution.
- Compiler version requirements.
- Migration procedures.

Breaking changes must be documented and versioned.

39. Testing Strategy

The future implementation must be validated through:

- Unit tests.
- Integration tests.
- Dependency resolution tests.
- Lockfile reproducibility tests.
- Registry protocol tests.
- Integrity verification tests.
- Security tests.
- Offline-mode tests.
- Cross-platform tests.
- AI-agent interface tests.
- Regression tests.

Malformed manifests, malicious archives, conflicting dependencies, and interrupted operations must be included in test scenarios.

40. Implementation Phases

The proposed implementation sequence is:

Phase 1 — Foundations

- Define package metadata structures.
- Define manifest parsing.
- Define package identity.
- Define version constraints.

Phase 2 — Dependency Management

- Implement dependency graph.
- Implement dependency resolver.
- Implement lockfile generation.
- Implement lockfile validation.

Phase 3 — Local Operations

- Implement local package database.
- Implement package cache.
- Implement local installation.
- Implement package removal.

Phase 4 — Remote Operations

- Implement registry client.
- Implement package downloads.
- Implement integrity verification.
- Implement registry metadata validation.

Phase 5 — Security

- Implement signature verification.
- Implement safe archive extraction.
- Implement installation restrictions.
- Implement vulnerability reporting.

Phase 6 — Ecosystem

- Integrate with the build system.
- Implement workspace support.
- Implement publishing workflows.
- Implement AI-agent interfaces.

Phase 7 — Validation

- Complete automated tests.
- Conduct security reviews.
- Validate reproducibility.
- Test supported platforms.

41. Acceptance Criteria

The package manager should not be considered production-ready until:

- Manifests are validated reliably.
- Dependency resolution is deterministic.
- Lockfiles reproduce dependency selections.
- Package integrity is verified.
- Installation is restricted to approved locations.
- Registry interactions are validated.
- Errors are structured and actionable.
- Offline behavior is predictable.
- Automated tests cover critical workflows.
- Security testing has been completed.
- Documentation is available.

42. Future Extensions

Potential future capabilities include:

- Multiple registry federation.
- Package namespaces.
- Advanced publisher trust policies.
- Reproducible binary packages.
- Package provenance metadata.
- Automated compatibility analysis.
- Dependency policy enforcement.
- Enterprise package management.
- Advanced AI-agent package workflows.

These extensions require separate design and security reviews.

43. Design Principles

The package manager must follow these principles:

1. Security before convenience.
2. Reproducibility before implicit automation.
3. Explicit dependencies before hidden dependencies.
4. Deterministic resolution before unpredictable upgrades.
5. Verifiable artifacts before trusted assumptions.
6. Clear diagnostics before opaque failures.
7. Human authorization for sensitive operations.
8. Machine-readable interfaces for AI agents.

44. Implementation Status

Current status: Initial Design.

This document defines the proposed architecture and behavior of the SAOFARA package manager.

The following components are not yet implemented:

- Package manager CLI.
- Manifest parser.
- Dependency resolver.
- Dependency graph engine.
- Lockfile manager.
- Registry client.
- Download manager.
- Integrity verification engine.
- Signature verification.
- Installation engine.
- Local package database.
- Package cache.
- Workspace integration.
- AI-agent package interface.

No implementation or production-readiness claim is made by this document.

45. Conclusion

The SAOFARA package manager is intended to provide a secure, deterministic, reproducible, and AI-agent-compatible foundation for the SAOFARA software ecosystem.

Its implementation must follow the language architecture, build system, security model, and testing requirements defined by the project.

This specification serves as the initial design reference for future development.

---

End of Document
SAOFARA — Package Manager Specification v0.1.0