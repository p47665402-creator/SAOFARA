SAOFARA Package Manager Specification

Document: Package Manager Specification
Language: SAOFARA
Version: 0.1.0
Status: Initial Design
Target: AI-native systems programming language

---

1. Purpose

This document defines the initial design of the SAOFARA Package Manager.

The Package Manager is responsible for discovering, resolving, downloading, verifying, installing, updating, and removing software packages.

It MUST support reliable dependency management, secure package distribution, reproducible environments, and AI-agent-friendly workflows.

This document describes a proposed design. It does not claim that the Package Manager has been implemented.

2. Design Principles

The Package Manager MUST follow these principles:

- Secure by default.
- Reproducible dependency resolution.
- Explicit version management.
- Dependency integrity verification.
- Predictable installation behavior.
- Minimal unnecessary dependencies.
- Cross-platform compatibility.
- Clear diagnostics.
- Reliable package metadata.
- AI-agent-friendly interfaces.

3. Package Manager Architecture

The proposed architecture consists of:

1. Command-line interface.
2. Package metadata parser.
3. Registry client.
4. Dependency resolver.
5. Version resolver.
6. Integrity verification engine.
7. Download manager.
8. Installation engine.
9. Local package database.
10. Cache manager.
11. Security validation engine.

Each component MUST have a clearly defined responsibility.

4. Package Identity

Every package MUST have a unique identity within its registry namespace.

Package metadata SHOULD define:

- Package name.
- Publisher or namespace.
- Version.
- Description.
- License.
- Source location.
- Supported platforms.
- Dependencies.
- Integrity information.

Package names MUST follow documented naming rules.

Conflicting package identities MUST be rejected or explicitly resolved.

5. Package Versioning

The Package Manager SHOULD use Semantic Versioning.

A version SHOULD contain:

- Major version.
- Minor version.
- Patch version.

Prerelease versions MAY be supported.

Version comparison MUST be deterministic.

The resolver MUST distinguish compatible updates from breaking updates according to declared version constraints.

6. Package Manifest

Every SAOFARA project SHOULD define its dependencies in a manifest.

The proposed manifest filename is:

"saofara.toml"

The manifest SHOULD contain:

- Project identity.
- Project version.
- Compiler requirements.
- Dependency declarations.
- Build configuration.
- Target platforms.
- Optional development dependencies.

The exact manifest schema MUST be defined in a separate technical design or implementation specification.

7. Dependency Declaration

Projects MUST declare external dependencies explicitly.

Dependency declarations SHOULD support:

- Exact versions.
- Version ranges.
- Registry references.
- Git-based dependencies.
- Local path dependencies.
- Optional dependencies.

Implicit dependency installation SHOULD be avoided.

8. Dependency Resolution

The dependency resolver MUST identify a compatible set of package versions.

It MUST:

- Read dependency constraints.
- Detect incompatible requirements.
- Detect dependency cycles.
- Resolve transitive dependencies.
- Report resolution failures.
- Produce deterministic results under equivalent inputs.

Unresolved dependencies MUST prevent successful installation or build operations that require them.

9. Dependency Graph

Dependencies MUST be represented internally as a directed graph.

The graph SHOULD support:

- Direct dependencies.
- Transitive dependencies.
- Version constraints.
- Dependency provenance.
- Conflict detection.
- Cycle detection.

The resolver MUST detect dependency cycles and report the affected packages.

10. Lockfile

The Package Manager MUST support a dependency lockfile.

The proposed filename is:

"saofara.lock"

The lockfile SHOULD record:

- Resolved package identities.
- Exact package versions.
- Registry or source locations.
- Dependency relationships.
- Integrity hashes.
- Relevant target information.

The lockfile MUST allow reproducible dependency resolution.

Equivalent installations using the same valid lockfile and compatible environment SHOULD resolve to the same package set.

11. Package Registries

The Package Manager SHOULD support remote package registries.

A registry MAY provide:

- Package metadata.
- Package versions.
- Download locations.
- Integrity information.
- Publisher information.
- Security advisories.
- Deprecation notices.

Registry protocols MUST be documented.

The initial registry implementation strategy remains undecided.

12. Local Packages

The Package Manager SHOULD support local packages.

Potential sources include:

- Local directories.
- Local archives.
- Local Git repositories.
- Development workspaces.

Local dependencies MUST have clearly defined version and integrity behavior.

13. Git Dependencies

The Package Manager MAY support Git-based dependencies.

Git dependencies SHOULD support:

- Repository URLs.
- Specific commits.
- Tags.
- Branch references.

Immutable commit references SHOULD be preferred for reproducible builds.

Unpinned branches MUST be identified as potentially changing dependencies.

14. Package Downloading

Package downloads MUST use secure transport.

The download manager SHOULD support:

- Download progress.
- Retry policies.
- Timeout configuration.
- Interrupted download recovery.
- Download integrity verification.

Incomplete or corrupted downloads MUST NOT be treated as successfully installed packages.

15. Package Integrity

Every distributed package MUST have verifiable integrity information.

The Package Manager SHOULD support cryptographic hashes.

SHA-256 or a stronger approved algorithm SHOULD be used for integrity verification.

A package whose computed integrity value differs from its declared value MUST be rejected.

16. Package Authenticity

The Package Manager SHOULD support digital signatures.

Signature verification SHOULD establish whether a package was signed by an accepted publisher or trusted signing authority.

The trust model MUST define:

- Trusted signing keys.
- Key distribution.
- Key rotation.
- Revocation.
- Signature validation.
- Invalid signature handling.

A valid hash alone MUST NOT be treated as proof of publisher authenticity.

17. Package Installation

The installation engine MUST install packages in a controlled and predictable manner.

Installation SHOULD include:

1. Metadata validation.
2. Dependency resolution.
3. Download.
4. Integrity verification.
5. Signature verification where supported.
6. Package extraction.
7. Installation.
8. Local database update.

Failed installations MUST NOT leave the package database in an inconsistent state.

18. Package Removal

The Package Manager MUST support package removal.

Removal MUST:

- Identify installed files.
- Respect package ownership.
- Preserve unrelated files.
- Update dependency metadata.
- Report dependent packages.
- Avoid deleting files owned by other packages.

Removing a package that is required by another installed package SHOULD require explicit resolution.

19. Package Updates

The Package Manager SHOULD support controlled package updates.

Update operations MUST:

- Identify available versions.
- Evaluate compatibility constraints.
- Resolve transitive dependencies.
- Verify package integrity.
- Preserve reproducibility where required.
- Report breaking changes.

Major version updates SHOULD require explicit review when they violate declared compatibility constraints.

20. Package Downgrades

The Package Manager MAY support downgrades.

Downgrades MUST validate dependency compatibility.

Potentially destructive changes MUST be identified before execution.

The Package Manager SHOULD support recovery from failed downgrade operations.

21. Local Package Database

The Package Manager MUST maintain a local record of installed packages.

The database SHOULD track:

- Package identity.
- Installed version.
- Installation location.
- Installed files.
- Dependencies.
- Integrity metadata.
- Installation state.

Database updates MUST be consistent and recoverable.

22. Package Cache

The Package Manager SHOULD maintain a local package cache.

The cache MAY store:

- Downloaded archives.
- Verified package metadata.
- Registry responses.
- Previously resolved dependencies.

Cached packages MUST be verified before installation.

Cache corruption MUST NOT compromise package integrity.

23. Build Integration

The Package Manager MUST integrate with the SAOFARA Build System.

It SHOULD support workflows equivalent to:

saofara add package-name
saofara remove package-name
saofara update
saofara install
saofara build

These commands describe intended behavior and are not currently implemented.

The exact command-line interface MUST be defined before implementation.

24. Workspace Management

The Package Manager SHOULD support project workspaces.

A workspace MAY contain multiple related SAOFARA packages.

Workspace operations SHOULD provide consistent dependency resolution.

Package boundaries and dependency relationships MUST remain explicit.

25. Security Requirements

The Package Manager MUST prioritize supply-chain security.

It MUST:

- Verify package integrity.
- Validate package metadata.
- Reject corrupted archives.
- Avoid silent dependency substitution.
- Identify untrusted sources.
- Protect package database consistency.
- Report security-relevant failures.

Packages MUST NOT automatically receive unrestricted system privileges.

26. Package Execution Isolation

Installing a package MUST NOT automatically execute arbitrary package code with unrestricted privileges.

Any lifecycle scripts or installation hooks MUST have explicitly defined execution rules.

The security model SHOULD support restricted execution environments.

Users MUST be informed when installation requires potentially dangerous actions.

27. Vulnerability Management

The Package Manager SHOULD support dependency vulnerability information.

It MAY provide:

- Known vulnerability notifications.
- Affected version ranges.
- Security advisory references.
- Recommended upgrade versions.
- Deprecated package warnings.

Vulnerability information MUST identify its source and update status.

28. Offline Mode

The Package Manager SHOULD support offline operations.

Offline functionality MAY include:

- Installing cached packages.
- Resolving dependencies from available metadata.
- Building projects with already available dependencies.
- Inspecting installed packages.

Missing offline dependencies MUST produce clear diagnostics.

29. Platform Compatibility

The Package Manager SHOULD support multiple operating systems.

Initial platform priorities are:

- Linux x86-64.
- Linux AArch64.

Package metadata MUST identify platform compatibility.

Incompatible packages MUST NOT be installed as if they were supported.

30. AI Agent Compatibility

The Package Manager MUST be designed for reliable AI-agent interaction.

It SHOULD expose:

- Predictable command syntax.
- Structured command results.
- Machine-readable package metadata.
- Explicit dependency information.
- Clear conflict diagnostics.
- Security warnings.
- Reproducible installation operations.

AI agents SHOULD be able to inspect proposed dependency changes before applying them.

Destructive operations SHOULD require explicit authorization.

31. Performance Requirements

The Package Manager SHOULD optimize:

- Dependency resolution.
- Registry queries.
- Download operations.
- Cache reuse.
- Metadata processing.
- Installation performance.

Performance improvements MUST NOT weaken integrity or security checks.

32. Logging and Diagnostics

Package operations MUST produce useful diagnostics.

Diagnostics SHOULD identify:

- Failed operation.
- Affected package.
- Dependency conflict.
- Registry error.
- Integrity failure.
- Signature failure.
- Installation problem.
- Suggested corrective action.

Logs SHOULD avoid exposing credentials, tokens, and other secrets.

33. Documentation Requirements

Package documentation MUST explain:

- Manifest structure.
- Dependency declarations.
- Version constraints.
- Registry configuration.
- Installation commands.
- Update behavior.
- Lockfile behavior.
- Security verification.
- Troubleshooting.

All public commands MUST have documented behavior.

34. Compatibility Rules

This specification MUST remain consistent with:

- SPECIFICATION.md
- MODULE_SYSTEM_SPECIFICATION.md
- BUILD_SYSTEM_SPECIFICATION.md
- STANDARD_LIBRARY_SPECIFICATION.md
- SECURITY_SPECIFICATION.md

Conflicting definitions MUST be resolved through explicit specification updates.

35. Implementation Status

This document defines the initial SAOFARA Package Manager design.

It does not establish that a package registry, dependency resolver, lockfile implementation, installation engine, or package command-line interface exists.

Implementation requires source code, automated tests, security validation, and verification.

---

End of Package Manager Specification