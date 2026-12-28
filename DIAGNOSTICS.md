SAOFARA

Official Diagnostics Specification

Version: 0.1.1
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the diagnostic system of the SAOFARA programming language.

The diagnostic system must identify, describe and locate problems detected during compilation and verification.

It must provide information that is understandable by human developers and machine-readable by AI coding agents.

2. Design Principles

The diagnostic system follows these principles:

1. Stable Identification: Every diagnostic must have a unique identifier.
2. Precise Location: Diagnostics must identify the relevant source location whenever available.
3. Clear Explanation: Every diagnostic must explain the detected problem.
4. Machine Readability: Diagnostics must support structured output.
5. Deterministic Behavior: Equivalent errors must produce consistent diagnostics.
6. Safe Suggestions: Suggested corrections must not silently change program semantics.
7. Traceability: Diagnostics must identify the compiler phase that produced them.
8. Version Compatibility: Diagnostic identifiers must remain stable across compatible releases.

3. Diagnostic Severity Levels

SAOFARA defines three primary diagnostic severity levels.

Severity| Meaning
error| A problem that prevents successful compilation or validation.
warning| A potentially problematic condition that does not necessarily prevent compilation.
information| An informational message about the program or compilation process.

3.1 Error

An error identifies an invalid program or an operation that cannot be accepted under the language rules.

3.2 Warning

A warning identifies suspicious or potentially unsafe code.

Warnings must not be presented as proven vulnerabilities unless the compiler has sufficient evidence.

3.3 Information

An informational diagnostic provides useful context without indicating a programming error.

4. Diagnostic Identifier Format

Diagnostic identifiers use the following format:

"SAO-CATEGORY-NNN"

Where:

- "SAO" identifies the SAOFARA project.
- "CATEGORY" identifies the diagnostic category.
- "NNN" is a unique numeric identifier.

Examples:

- "SAO-LEX-001"
- "SAO-PARSE-001"
- "SAO-TYPE-001"
- "SAO-NUM-001"
- "SAO-OWN-001"
- "SAO-MEM-001"
- "SAO-VER-001"

Identifiers must never be reused for unrelated diagnostic meanings.

5. Diagnostic Categories

The initial diagnostic categories are:

Category| Description
LEX| Lexical analysis
PARSE| Syntax analysis
SEM| Semantic analysis
TYPE| Type checking
NUM| Numeric operations
OWN| Ownership and move checking
IR| Intermediate representation lowering and validation
MEM| Memory safety
VER| Program verification and contracts
AGENT| AI agent interface
BUILD| Compilation and build process
INTERNAL| Internal compiler errors

Categories may be extended through future specifications.

6. Required Diagnostic Fields

Every structured diagnostic must contain the following fields:

Field| Description
code| Stable diagnostic identifier
severity| Diagnostic severity
message| Short explanation
phase| Compiler phase
source| Source file information
range| Source location
explanation| Detailed description

Optional fields include:

- Related source locations.
- Suggested corrections.
- Diagnostic notes.
- Documentation references.
- Machine-readable metadata.

7. Source Location Model

Diagnostics must identify the location of the relevant source code whenever available.

A source location must support:

- File path.
- Start line.
- Start column.
- End line.
- End column.

Line and column positions must use one-based indexing.

The compiler must define a consistent column-counting convention for Unicode source text.

If a precise location cannot be determined, the diagnostic must explicitly indicate that the location is unavailable.

8. Human-Readable Diagnostics

Human-readable diagnostics must contain:

1. Severity.
2. Diagnostic identifier.
3. Short message.
4. Source location.
5. Detailed explanation.
6. Optional correction suggestion.

Example:

error[SAO-TYPE-001]: incompatible types

  --> src/main.sao:8:19

  Expected: i32
  Found: f64

  Explanation:
  The expression contains incompatible numeric types.

  Help:
  Use operands with compatible types.

The exact terminal presentation may evolve without changing diagnostic identifiers or meanings.

9. Machine-Readable Diagnostics

SAOFARA supports structured diagnostic output.

The machine-readable format is JSON. For streaming output, the compiler uses
JSON Lines (JSONL), with one complete JSON object per line.

Every diagnostic message carries the protocol envelope:

```json
{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1",
  "request_id": "req-001",
  "kind": "diagnostic",
  "diagnostic": {
    "code": "SAO-TYPE-001",
    "severity": "error",
    "phase": "type_checking",
    "message": "type mismatch",
    "explanation": "SAOFARA 0.1.0 uses strong static typing.",
    "source": "src/main.sao",
    "range": {
      "start": { "offset": 120, "line": 8, "column": 19 },
      "end": { "offset": 125, "line": 8, "column": 24 }
    },
    "related": [],
    "suggestions": [
      { "message": "SAOFARA 0.1.0 uses strong static typing." }
    ]
  }
}
```

`--diagnostics-format=json` emits one response object whose `result` contains
`valid` and `diagnostics`. `--diagnostics-format=jsonl` emits one diagnostic
message per line followed by one final response object. The response envelope
also carries `operation` and `status`.

The compatibility schema is
`schema/saofara-protocol-1.0.schema.json`. The protocol version identifies the
structure and is independent of the language version.

10. Related Diagnostics

A diagnostic may include related locations when multiple source positions contribute to the same problem.

Example:

A variable is declared in one location and used incorrectly elsewhere.

Related information must identify:

- The related source location.
- Its relationship to the primary diagnostic.
- An optional explanatory message.

Related locations must not replace the primary diagnostic location.

11. Correction Suggestions

The compiler may provide correction suggestions.

Each suggestion must contain:

- A description.
- The affected source range.
- The proposed replacement, when applicable.
- A confidence level.
- An explanation of the intended correction.

Suggestions must follow these rules:

1. They must not silently modify source code.
2. They must not change program semantics without explicit approval.
3. They must distinguish verified corrections from possible alternatives.
4. They must preserve the original source when no correction is applied.
5. They must provide enough context for an AI agent to evaluate the proposal.

A suggestion is not proof that the proposed correction is correct.

12. AI Agent Integration

The diagnostic system must provide reliable information to AI coding agents.

Agents should be able to:

- Identify the diagnostic category.
- Locate the affected source code.
- Understand the expected and actual values.
- Inspect related locations.
- Evaluate correction suggestions.
- Determine whether compilation can continue.
- Validate a proposed correction through another compilation or verification step.

Agents must not assume that every suggested correction is safe.

The compiler must distinguish between confirmed errors, warnings and informational messages.

13. Diagnostic Stability

Diagnostic identifiers are part of the public compiler interface.

The following rules apply:

- Existing identifiers must not be reassigned.
- The meaning of an existing identifier must not change incompatibly.
- Message wording may improve without changing the diagnostic meaning.
- New diagnostic identifiers may be introduced in compatible releases.
- Removed diagnostics must remain documented in the diagnostic history.

14. Compiler Phase Association

Each diagnostic must identify its originating compiler phase whenever possible.

Initial phases include:

1. Lexical analysis.
2. Parsing.
3. Semantic analysis.
4. Type checking.
5. Numeric validation.
6. Memory analysis.
7. Program verification.
8. Code generation.
9. Build processing.
10. Runtime execution.

An internal compiler error must be distinguished from a normal user-code diagnostic.

15. Standard Diagnostic Registry

The following diagnostic identifiers are already reserved by the initial SAOFARA specifications.

15.1 Type Diagnostics

Code| Description
SAO-TYPE-001| Type mismatch
SAO-TYPE-002| Invalid operation for type
SAO-TYPE-003| Assignment to immutable variable
SAO-TYPE-004| Invalid function argument
SAO-TYPE-005| Invalid return type
SAO-TYPE-006| Numeric literal out of range
SAO-TYPE-007| Invalid condition type
SAO-TYPE-008| Invalid operand combination
SAO-TYPE-009| Invalid function call
SAO-TYPE-010| Missing return value
SAO-TYPE-011| Invalid contract expression
SAO-TYPE-012| Non-exhaustive match expression
SAO-TYPE-013| Unreachable match arm
SAO-TYPE-014| Invalid match pattern

Struct diagnostics use the existing type and semantic identifiers:
`SAO-TYPE-001` reports nominal struct mismatches and field value type mismatches,
while `SAO-TYPE-002` reports unknown struct types, unsupported or recursive
fields, missing or unknown fields in literals, duplicate field initializers and
field access on a non-struct value. Duplicate struct or field declarations use
`SAO-SEM-002`.

Enum and match diagnostics use these identifiers:

- `SAO-TYPE-002` reports unknown enum types in annotations or constructions;
- `SAO-TYPE-009` reports a variant construction or variant pattern whose
  argument count differs from the declared payload count;
- `SAO-TYPE-004` reports a payload argument whose type does not match;
- `SAO-TYPE-001` reports an enum value used where another type is expected and
  match arms whose result types differ;
- `SAO-TYPE-012` reports a non-exhaustive match expression. The message lists
  every variant of the matched enum that no arm covers;
- `SAO-TYPE-013` reports an unreachable match arm: an arm after a catch-all
  binding or wildcard arm, or a variant arm whose variant is already fully
  covered by earlier arms;
- `SAO-TYPE-014` reports an invalid match pattern: a match on a non-enum value,
  a variant pattern naming another enum, or an unknown variant name;
- `SAO-SEM-002` reports duplicate enum names, duplicate variant names and
  duplicate pattern bindings within one arm.

15.2 Numeric Diagnostics

Code| Description
SAO-NUM-001| Integer overflow
SAO-NUM-002| Integer underflow
SAO-NUM-003| Division by zero
SAO-NUM-004| Remainder by zero
SAO-NUM-005| Invalid numeric literal range
SAO-NUM-006| Invalid numeric type combination
SAO-NUM-007| Invalid floating-point operation
SAO-NUM-008| Checked numeric conversion failed at runtime

15.3 Lexical Diagnostics

Code| Description
SAO-LEX-001| Unexpected character
SAO-LEX-002| Unterminated string literal
SAO-LEX-003| Line break in string literal
SAO-LEX-004| Source exceeds the configured byte limit
SAO-LEX-005| Token count exceeds the configured limit

These identifiers must retain their existing meanings.

15.4 Syntax Diagnostics

Code| Description
SAO-PARSE-001| Expected token
SAO-PARSE-002| Unexpected token
SAO-PARSE-003| Invalid top-level declaration
SAO-PARSE-004| Expected type
SAO-PARSE-005| Expected expression
SAO-PARSE-006| Syntax nesting exceeds the configured depth limit
SAO-PARSE-007| AST node count exceeds the configured limit

15.5 Semantic Diagnostics

Code| Description
SAO-SEM-001| Undeclared identifier or function
SAO-SEM-002| Duplicate declaration
SAO-SEM-003| Invalid entry point
SAO-SEM-004| Semantic analysis nesting exceeds the configured depth limit

15.6 Runtime Diagnostics

Code| Description
SAO-RUN-001| Call depth limit exceeded
SAO-RUN-002| Execution step limit exceeded
SAO-RUN-003| Missing entry point
SAO-RUN-004| Internal runtime state error
SAO-RUN-005| Contract violation
SAO-RUN-006| Array index out of bounds

15.7 SAO-IR Diagnostics

Code| Description
SAO-IR-001| IR lowering failure
SAO-IR-002| Invalid SAO-IR module
SAO-IR-003| Unsupported construct during IR lowering
SAO-IR-004| SAO-IR resource limit exceeded

15.8 Ownership Diagnostics

Code| Description
SAO-OWN-001| Use after move
SAO-OWN-002| Non-copyable value requires explicit move
SAO-OWN-003| Cannot move a global variable
SAO-OWN-004| Cannot move a copyable value
SAO-OWN-005| Move inside a contract expression
SAO-OWN-006| Self move
SAO-OWN-007| Cannot move a value while it is borrowed
SAO-OWN-008| Cannot assign to a value while it is borrowed
SAO-OWN-009| Owned string requires an explicit borrow
SAO-OWN-010| Invalid borrow target
SAO-OWN-011| Reference escape through a return type or global
SAO-OWN-012| Reference binding reassignment
SAO-OWN-013| Conflicting immutable and mutable borrows
SAO-OWN-014| Mutable borrow of an immutable owner
SAO-OWN-015| Mutable borrow of a mutable global

15.9 Verification Diagnostics

Code| Description
SAO-VER-001| Contract is false for every execution
SAO-VER-002| Contract requires runtime checking

15.10 Agent Protocol Diagnostics

Code| Description
SAO-AGENT-001| Invalid machine protocol request
SAO-AGENT-002| Unsupported protocol version
SAO-AGENT-003| Invalid JSON request
SAO-AGENT-004| Unsupported protocol operation
SAO-AGENT-005| Source formatting is not supported
SAO-AGENT-006| Requested source is unavailable
SAO-AGENT-007| Internal protocol failure
SAO-AGENT-008| JSONL request exceeds the size limit

Additional categories require dedicated diagnostic definitions before implementation.

15.11 Current Implementation Note

The reference compiler emits SAO-TYPE-006 for numeric literal range errors and
keeps SAO-NUM-005 reserved. Runtime integer traps reuse SAO-NUM-001 through
SAO-NUM-004 with the runtime phase. Contract type errors use SAO-TYPE-011;
contract runtime failures use SAO-RUN-005. The verifier reports violated
contracts with SAO-VER-001 and reserves SAO-VER-002 for runtime-checked
contracts. Ownership and borrow analysis emits SAO-OWN-001 through SAO-OWN-015
during semantic analysis, before IR lowering. Match exhaustiveness and
unreachable-arm diagnostics use SAO-TYPE-012 and SAO-TYPE-013 during type
checking. Valid match expressions are lowered recursively to SAO-IR and LLVM
and execute in both the reference interpreter and native backend. SAO-OWN-013
covers both
directions of mutable/immutable borrow conflicts, SAO-OWN-014 rejects `&mut` of
a non-mutable owner and SAO-OWN-015 rejects `&mut` of a mutable global.
JSON diagnostics serialize every diagnostic with its code, severity, phase,
message, explanation, source, range, related locations and suggestions. Related
locations are currently an empty array. The compiler exposes the explanation as
a prose suggestion; structured replacements are reserved for a later
formatter/patch protocol.

16. Testing Requirements

The diagnostic implementation must be tested for:

- Correct diagnostic identifiers.
- Correct severity levels.
- Accurate source locations.
- Stable diagnostic meanings.
- Valid JSON serialization.
- Valid JSONL output.
- Multiple diagnostics in one compilation.
- Related source locations.
- Missing source location handling.
- Correction suggestion validity.
- AI agent compatibility.
- Regression behavior.

Tests must verify both the diagnostic content and its structured representation.

17. Implementation Status

The compiler implements structured in-memory diagnostics with stable
identifiers, severity, phase, source range, explanation and human-readable
terminal output. Lexer, parser, semantic, type, numeric, runtime, ownership,
verification and SAO-IR diagnostics are covered by unit and CLI tests.

JSON and JSONL diagnostic protocols are implemented with a versioned schema,
request identifiers and deterministic output. Related locations are reserved as
empty arrays. Suggestions currently carry the diagnostic explanation as prose;
structured replacement ranges and patch suggestions are future work.

All diagnostic rules must continue to be validated through compiler tests,
protocol tests and regression tests.

---

Project: SAOFARA
Document: Official Diagnostics Specification
Version: 0.1.1
Status: Initial Design
Repository: p47665402-creator/SAOFARA