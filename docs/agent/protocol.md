# SAOFARA compiler protocol 1.0

Status: implemented. This document is the implementation reference for AI agents
and tools that consume the SAOFARA compiler. The design rationale is in
[`AI_AGENT_INTERFACE.md`](../../AI_AGENT_INTERFACE.md). The compatibility schema
is [`schema/saofara-protocol-1.0.schema.json`](../../schema/saofara-protocol-1.0.schema.json).

The protocol version is independent from the language version. Protocol `1.0`
reports language version `0.1.0`.

## Entry points

Human output remains the default.

```sh
saofara check FILE --diagnostics-format=json
saofara check FILE --diagnostics-format=jsonl
saofara inspect FILE
saofara capabilities
saofara --dump-ir FILE --ir-format=json
saofara --dump-ir-opt FILE --ir-format=json
saofara --protocol=jsonl
```

`--request-id=ID` sets the response identifier for command-line invocations. It
defaults to `cli`. The JSONL transport uses each request's `request_id` instead
and ignores the command-line option.

## Envelope

Every diagnostic and response carries:

| Field | Value |
| --- | --- |
| `protocol_version` | `"1.0"` |
| `language` | `"SAOFARA"` |
| `language_version` | `"0.1.0"` |
| `request_id` | correlation identifier |
| `kind` | `"diagnostic"` or `"response"` |

A response adds `operation`, `status`, and exactly one of `result` or `error`.

```json
{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1",
  "request_id": "req-1",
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
```

`status` describes the protocol operation. Program validity is reported by
`result.valid`. A program with compile errors still returns a successful
`analyze`, `validate`, `diagnostics` or `compile` operation with
`result.valid: false`.

## Diagnostic object

```json
{
  "protocol_version": "1.0",
  "language": "SAOFARA",
  "language_version": "0.1.1",
  "request_id": "req-2",
  "kind": "diagnostic",
  "diagnostic": {
    "code": "SAO-LEX-001",
    "severity": "error",
    "phase": "lexical_analysis",
    "message": "Unexpected character '@'",
    "explanation": "The character cannot begin a SAOFARA token.",
    "source": "tests/cli/invalid.sao",
    "range": {
      "start": { "offset": 17, "line": 1, "column": 18 },
      "end": { "offset": 18, "line": 1, "column": 19 }
    },
    "related": [],
    "suggestions": [
      { "message": "The character cannot begin a SAOFARA token." }
    ]
  }
}
```

- Offsets are zero-based byte offsets into the decoded source.
- Lines and columns are one-based.
- `related` is reserved and currently empty.
- `suggestions` currently carries the explanation as prose. It does not modify
  source and does not contain structured replacements.
- Severity values are `error`, `warning` and `information`.
- Phase names are stable; see `DIAGNOSTICS.md`.

`--diagnostics-format=jsonl` emits one diagnostic object per line, then one
response object. `--diagnostics-format=json` emits only the response object.

## JSONL transport

`saofara --protocol=jsonl` reads standard input line by line and writes exactly
one compact JSON response per request line. Blank lines are ignored.

Request:

```json
{
  "protocol_version": "1.0",
  "request_id": "req-3",
  "operation": "inspect",
  "input": {
    "source": "fn main() -> i32 { return 0; }",
    "source_name": "inline.sao"
  }
}
```

Request fields:

| Field | Required | Description |
| --- | --- | --- |
| `protocol_version` | no | If present, must be `"1.0"`. Omitted means the current version. |
| `request_id` | no | Echoed in the response. Falls back to `request-N` using the one-based line number. |
| `operation` | yes | Operation name. |
| `input` | for source operations | Object containing `source` and optional settings. |
| `input.source` | yes for source operations | SAOFARA source text. |
| `input.source_name` | no | Diagnostic source label. Falls back to `path`, then `<request>`. |
| `input.path` | no | Accepted alias for `source_name`. |
| `input.optimize` | no | Boolean used by `compile`. Defaults to `false`. |

Unknown request fields are ignored. Requests refer to inline source text only;
the transport does not read arbitrary files or execute programs.

### Operations

| Operation | Status | Result |
| --- | --- | --- |
| `analyze` | supported | `valid`, `diagnostics`, `globals`, `functions` |
| `check` | supported | `valid`, `diagnostics` |
| `validate` | supported | `valid`, `diagnostics` |
| `diagnostics` | supported | `valid`, `diagnostics` |
| `compile` | supported | `valid`, `diagnostics`, `ir` |
| `verify` | supported | `valid`, `diagnostics`, `verification_ok`, `contracts` |
| `inspect` | supported | `valid`, `diagnostics`, `program` |
| `capabilities` | supported | capability object, no source required |
| `format` | reserved | structured `SAO-AGENT-005` error |

`compile` returns `"ir": null` when analysis or lowering fails. It returns a
structured IR object when lowering and validation succeed. `optimize: true`
runs the validated optimizer and validates the result again.

`verify` runs contract verification after successful analysis. Each entry in
`contracts` contains `function`, `kind`, `status` and `span`; status values are
`proved`, `runtime-checked` and `violated`. Verification failures are reported
through `verification_ok` and diagnostics while `valid` still describes only
analysis success.

`inspect` returns `"program": null` when analysis fails. A valid program returns
an object with `source`, `capabilities`, `types`, `globals`, `functions` and
`symbols`. Functions include parameters, contracts and local declarations with
spans. Symbol kinds are `global`, `function`, `parameter` and `local`.

`capabilities` reports:

- `diagnostic_formats`: `human`, `json`, `jsonl`;
- `protocol_transport`: `jsonl`;
- `operations` with a `supported` flag, including `check` and `verify`;
- `compiler_stages`;
- `backends`: `interpreter`, `sao_ir`, `llvm`;
- `language_features`, including `tuple_types`, `fixed_size_arrays`,
  `struct_types`, `native_backend` only when LLVM is enabled and
  `native_sandbox` when the mandatory operating-system sandbox is available;
- `native_sandbox`: `backend`, `required_available`, `filesystem_restriction`,
  `syscall_filter`, `process_containment`, `resource_limits` and `detail`.

## Structured SAO-IR

`--dump-ir --ir-format=json` exports the validated module. The response result
contains `valid`, `diagnostics`, `optimized` and `ir`. The `ir` object contains
`source`, `globals` and `functions`.

Functions contain `name`, `return_type`, `entry`, `parameters`, `values` and
`blocks`. Blocks use stable `bbN` labels. Instructions use stable kinds and
integer value identifiers scoped to the function. The export contains no
pointers, addresses or timestamps and is deterministic for a validated module.

## Error codes

Protocol failures use `status: "error"` with `error.code` and `error.message`.

| Code | Meaning |
| --- | --- |
| `SAO-AGENT-001` | Invalid request shape or field |
| `SAO-AGENT-002` | Unsupported protocol version |
| `SAO-AGENT-003` | Invalid JSON |
| `SAO-AGENT-004` | Unsupported operation |
| `SAO-AGENT-005` | Source formatting unsupported |
| `SAO-AGENT-006` | Requested source unavailable |
| `SAO-AGENT-007` | Internal protocol failure |
| `SAO-AGENT-008` | JSONL request exceeds the size limit |

Source diagnostics are not protocol errors.

## Determinism and safety

- Output ordering follows request order and source order.
- Map-like data uses explicit insertion order, never hash iteration order.
- Floating literals are printed with 17 significant digits.
- Diagnostics and IR export avoid unstable pointers, addresses and timestamps.
- JSON parsing enforces a maximum nesting depth of 128 and rejects trailing
  content, invalid escapes, unpaired surrogates and leading zeros.
- JSONL request lines are limited to 1 MiB. An oversized line is consumed
  without buffering and returns `SAO-AGENT-008`; subsequent requests continue.
- The local transport performs no filesystem writes, program execution or
  network access.
- The process returns status 0 for a completed JSONL session, including
  sessions that contain per-request protocol errors. An input stream failure
  emits one structured `SAO-AGENT-007` response and returns status 1.

## Compatibility

Protocol `1.0` is frozen by
`schema/saofara-protocol-1.0.schema.json` and the fixtures in
`tests/protocol/requests.jsonl` and `tests/protocol/responses.jsonl`.
Additive fields may be introduced within a compatible release. Removing fields
or changing their meaning requires a new protocol version.
