SAOFARA

Official AI Agent Interface Specification

Version: 0.1.1
Status: Implemented for compiler protocol 1.0
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the initial interface between SAOFARA and external AI agents.

The interface is designed to make SAOFARA understandable, predictable and controllable by automated programming agents.

It establishes a machine-readable communication model for code analysis, compilation, diagnostics and validation.

---

2. Design Goals

The AI Agent Interface must prioritize:

1. Machine-readable communication.
2. Deterministic responses.
3. Structured diagnostics.
4. Explicit operation status.
5. Reliable code validation.
6. Reproducible compilation requests.
7. Safe tool execution.
8. Clear error reporting.
9. Compatibility with automated workflows.
10. Minimal ambiguity for AI agents.

---

3. Interface Architecture

The interface is designed as a communication layer between:

- AI agents.
- SAOFARA development tools.
- The SAOFARA compiler.
- The diagnostic system.
- The verification engine.

The interface must not depend on a specific AI provider.

Different agents must be able to use the same protocol.

---

4. Communication Format

JSON is the primary structured communication format.

JSONL may be used for streaming and multi-message communication.

All messages must use UTF-8 encoding.

The protocol must define stable field names and predictable response structures.

---

5. Protocol Versioning

Every protocol message must identify its protocol version.

Example:

{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1"
}

The protocol version is independent of the SAOFARA language version.

Protocol changes must follow explicit compatibility rules.

---

6. Request Structure

An AI agent request should contain:

- Request identifier.
- Protocol version.
- Operation.
- Input data.
- Optional configuration.

Example:

{
  "protocol_version": "1.0",
  "request_id": "req-001",
  "operation": "analyze",
  "input": {
    "source": "fn main() { return; }"
  }
}

Request identifiers must allow responses to be associated with their originating requests.

---

7. Supported Operations

The initial interface design defines these operation categories:

7.1 Analyze

Analyze source code without requiring executable output.

7.2 Compile

Request compilation of a valid SAOFARA program.

7.3 Validate

Check whether source code satisfies the applicable language specifications.

7.4 Diagnostics

Retrieve structured information about detected problems.

7.5 Inspect

Retrieve available information about language features, types and compiler capabilities.

7.6 Format

Request source formatting according to official formatting rules.

Protocol 1.0 implements `analyze`, `check`, `compile`, `validate`,
`diagnostics`, `verify`, `inspect` and `capabilities`. `format` is recognized
but returns `SAO-AGENT-005` until the source formatter is implemented.

---

8. Response Structure

Every response must include:

- Protocol version.
- Request identifier.
- Operation.
- Status.
- Result or error information.

Example:

{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1",
  "request_id": "req-001",
  "kind": "response",
  "operation": "analyze",
  "status": "success",
  "result": {
    "valid": true,
    "diagnostics": [],
    "globals": 0,
    "functions": 1
  }
}

`status` reports whether the operation itself completed. Program validity is
reported by `result.valid`; verification uses `result.verification_ok` and
execution uses `result.runtime_ok` and `result.exit_code`. A failed protocol
operation returns a structured error.

---

9. Error Response

Errors must be machine-readable.

Example:

{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1",
  "request_id": "req-002",
  "kind": "response",
  "operation": "compile",
  "status": "error",
  "error": {
    "code": "SAO-AGENT-001",
    "message": "The request must provide an 'input' object."
  }
}

Protocol errors use `SAO-AGENT-001..008` and follow the diagnostic conventions
defined in "DIAGNOSTICS.md". Source diagnostics are not protocol errors: an
invalid program still returns `status: "success"` with `result.valid: false`
and a populated `result.diagnostics` array.

---

10. Diagnostic Integration

AI agents must be able to consume structured compiler diagnostics.

Diagnostic information should include:

- Diagnostic code.
- Severity.
- Message.
- Source location.
- Explanation.
- Suggested correction when available.

The diagnostic schema must remain compatible with "DIAGNOSTICS.md".

Agents must not assume that every diagnostic includes an automatic correction.

---

11. Source Code Generation

AI agents may generate SAOFARA source code.

Generated code must be validated before being considered correct.

The interface should support workflows involving:

1. Source generation.
2. Syntax analysis.
3. Semantic analysis.
4. Type checking.
5. Diagnostic retrieval.
6. Code correction.
7. Revalidation.

An agent must not treat generated source code as valid without successful validation.

---

12. Verification Workflow

The interface should eventually support a structured verification process.

The process includes:

1. Receive generated source code.
2. Analyze syntax.
3. Check semantic rules.
4. Verify types.
5. Check applicable memory safety rules.
6. Return diagnostics.
7. Report verification status.

A successful syntax analysis must not be confused with complete program verification.

---

13. Tool Execution Safety

AI agents must not automatically receive unrestricted access to the host system.

The interface must distinguish between:

- Read-only analysis.
- Compilation.
- File modification.
- Program execution.
- External system access.

Operations that modify files, execute programs or access external resources must require explicit authorization through the applicable execution environment.

The protocol must expose operation boundaries clearly.

---

14. Determinism

For identical source input, compiler version and configuration, deterministic operations should produce equivalent results.

Nondeterministic operations must be explicitly identified.

The interface must not silently change compilation settings.

---

15. Streaming and JSONL

JSONL may be used for streaming responses.

Each line must contain one complete JSON message.

Messages must be independently parseable.

A streaming implementation must define how completion, failure and cancellation are represented.

---

16. Capability Discovery

The interface should eventually allow agents to discover:

- Supported language version.
- Supported protocol version.
- Available compiler operations.
- Supported target platforms.
- Available verification features.
- Implemented language features.
- Unsupported features.

An agent must not assume that a planned feature is already available.

---

17. Compatibility

The interface must remain independent of any particular AI model or provider.

Compatibility must be maintained through:

- Stable message schemas.
- Explicit versioning.
- Documented operation behavior.
- Structured errors.
- Predictable response formats.

Breaking changes must be documented.

---

18. Testing Requirements

The implementation must eventually include tests for:

1. Valid JSON requests.
2. Invalid JSON requests.
3. Missing required fields.
4. Unknown operations.
5. Invalid protocol versions.
6. Successful analysis responses.
7. Failed compilation responses.
8. Diagnostic serialization.
9. JSONL streaming.
10. Request-response correlation.
11. Unauthorized operations.
12. Capability discovery.

---

19. Implementation Status

Compiler protocol 1.0 is implemented for the local command-line transport. The
implementation reference is [`docs/agent/protocol.md`](docs/agent/protocol.md).

- `saofara --protocol=jsonl` reads one request per line, bounded to 1 MiB, from
  standard input and writes one response per line to standard output;
- `--diagnostics-format=json` emits a single response with diagnostics;
- `--diagnostics-format=jsonl` streams diagnostic messages followed by a final
  response;
- `inspect FILE` exports capabilities, types, struct declarations, globals,
  functions, parameters, locals, symbols and spans;
- `--dump-ir FILE --ir-format=json` exports typed SAO-IR without addresses or
  timestamps;
- `capabilities` reports operations, compiler stages, backends, native sandbox
  capabilities through `native_sandbox`, and language features, including
  `tuple_types` for tuple types and field access,
  `fixed_size_arrays` for array types, literals and indexing, and
  `struct_types` for nominal struct declarations, construction and field access;
- the versioned schema is
  `schema/saofara-protocol-1.0.schema.json`;
- JSONL fixtures live in `tests/protocol/requests.jsonl` and
  `tests/protocol/responses.jsonl`.

The protocol is local and does not itself grant filesystem writes, program
execution or external network access. Source formatting is reserved and returns
a structured unsupported-operation error.

---

20. Future Design Work

Future versions must define:

1. Complete operation contracts for source formatting and patch application.
2. Structured correction replacements and source maps.
3. Streaming lifecycle.
4. Cancellation protocol.
5. Agent authentication.
6. Execution sandbox integration.
7. Compiler service architecture.
8. Interoperability tests across implementations.

---

Project: SAOFARA
Document: Official AI Agent Interface Specification
Version: 0.1.1
Status: Implemented for compiler protocol 1.0
Repository: p47665402-creator/SAOFARA