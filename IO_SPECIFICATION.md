# SAOFARA Runtime I/O Specification

Document: Runtime I/O Boundary Specification  
Language: SAOFARA  
Version: 0.1.1  
Status: stdout builtins implemented (PR #106), captured output bounded (PR #110), malformed UTF-8 rejected at source/runtime text boundaries (PR #111); full host-reuse and I/O conformance validation pending

## 1. Purpose and scope

This document defines the host boundary for standard input, standard output
and standard error. The current implementation slice exposes only three
write-only stdout builtins; stdin, stderr and general-purpose I/O remain outside
the source-level language API.

The first implementation slice is deliberately limited to standard streams.
Filesystem, networking, process creation, terminal control and asynchronous
I/O are out of scope and require separate capability and security contracts.

## 2. Design constraints

The I/O boundary MUST:

- keep operating-system stream details out of the AST, semantic analyzer and
  SAO-IR;
- be injectable into the reference interpreter for deterministic tests;
- distinguish end-of-file from an I/O error;
- preserve the exact byte sequence supplied by the program;
- report short writes and failures rather than silently discarding output;
- define UTF-8 validation at the language/runtime boundary;
- avoid hidden global mutable state and implicit stream replacement;
- remain usable by the native backend through a versioned ABI adapter;
- make sandbox restrictions explicit and consistent across platforms.

The interpreter remains the semantic oracle. Its I/O implementation MUST be
replaceable without changing program semantics.

## 3. Runtime host interface

The runtime host interface MUST expose three independent operations:

1. Read one line from standard input.
2. Write a byte sequence to standard output.
3. Write a byte sequence to standard error.

The interface MUST NOT expose `std::istream`, `std::ostream`, file descriptors,
Windows handles or other platform-specific types to compiler front-end or IR
headers.

### 3.1 Read result

A line read MUST distinguish these outcomes:

- Data: a line was read; the returned payload excludes the line terminator.
- End-of-file: no more bytes are available and no line was produced.
- Error: the host could not complete the read.

A final non-empty line without a trailing newline MUST be returned as data.
An empty line MUST be returned as data with a zero-length payload, not EOF.
The implementation MUST define CRLF handling and preserve all other payload
bytes. It MUST impose a documented maximum line size and report limit
exhaustion as an error rather than truncating silently.

### 3.2 Write result

A write operation MUST report the number of bytes accepted and its status.
The runtime MUST handle partial writes until the complete payload is written
or an error occurs. A zero-byte write with bytes remaining MUST be treated as
failure to avoid an infinite loop.

Writes to each individual stream MUST preserve call order. No ordering
guarantee is made between stdout and stderr unless a future API explicitly
requests synchronization.

## 4. Encoding

SAOFARA source strings are byte-backed UTF-8 text values. U+0000 is excluded
from `str` values: both the `\0` escape and a raw NUL byte are rejected by
the lexer with `SAO-LEX-006`. This invariant is required by the current native
C-string lowering. The external text contract for standard streams is UTF-8.

Before writing a language string as text, the runtime MUST validate UTF-8 or
use a separately specified byte-oriented API. It MUST NOT reinterpret an
arbitrary byte offset as a Unicode character index.

Input bytes MUST be validated before they become a language `str`. Invalid
UTF-8 MUST produce a defined I/O/encoding error; replacement characters MUST
NOT be inserted implicitly.

The language must distinguish byte length from Unicode scalar count. Grapheme
segmentation is outside this initial I/O boundary.

## 5. Interpreter integration

The interpreter MUST receive an explicit I/O host dependency through its
construction or run configuration. A default process-backed host MAY be
provided by the CLI, but tests MUST be able to inject an in-memory host.

The evaluator MUST NOT call `std::cin`, `std::cout` or `std::cerr` directly.
The host dependency MUST have a documented lifetime and MUST NOT outlive the
objects it references.

Tests MUST cover:

- exact stdout and stderr bytes;
- ordered repeated writes;
- empty input line versus EOF;
- final line without newline;
- CRLF behavior;
- invalid UTF-8;
- partial writes;
- zero-byte writes;
- read and write failures;
- maximum input line size;
- interpreter reuse with independent host instances.

## 6. Native backend and ABI adapter

The native backend MUST use a narrow C-compatible adapter. Platform stream
objects and handles MUST remain behind the adapter.

The initial ABI is versioned and C-compatible:

- `int32_t sao_io_write_v1(const void *data, uint64_t length, uint64_t *bytes_written)`;
- status `0` means success; nonzero means failure;
- `bytes_written` reports the accepted byte count, including on partial failure;
- the adapter completes partial writes before returning success;
- the adapter MUST NOT retain the supplied pointer after returning.

The generated program MUST NOT depend on C++ standard-library ABI details.
The compiler's internal C-string and integer-formatting helpers are not public
source-language APIs.

The sandbox policy MUST state whether standard streams are inherited,
redirected or denied. Standard stream access MUST NOT implicitly grant
filesystem, network or process capabilities.

## 7. Initial source-level write API contract

ADR-001 authorizes a deliberately bounded write-only source API before
public Result/error propagation exists. The initial compiler-known builtins
are:

- print(value: &str) -> unit: write exact UTF-8 bytes, without newline;
- println(value: &str) -> unit: write exact UTF-8 bytes followed by one
  LF byte (U+000A);
- print_i32(value: i32) -> unit: write base-10 signed decimal digits,
  without locale formatting or newline.

The string argument is an immutable borrow of valid UTF-8 text without U+0000.
The call MUST NOT consume, move, mutate or retain the referenced string. An owned local string is passed by
explicit borrow (print(&message)); string literals may use the existing
literal-to-&str coercion. Each call writes to stdout only and preserves
call order.

Because these signatures return unit, a write error cannot be returned as
a typed value in the current language. A host write error, zero-progress write
with bytes remaining, or invalid UTF-8 at the text boundary MUST produce the
runtime trap SAO-IO-001. Partial writes MUST be completed or trapped; output
MUST NOT be silently truncated. Interpreter and native execution MUST expose
the same language-level failure category.

The interpreter receives an explicit injected IoHost; it MUST NOT use
process-global C++ streams in expression evaluation. Native execution uses a
versioned C-compatible stdout adapter with pointer-plus-length input, explicit
status/byte-count results and no retained buffer pointer. This API grants no
stdin, stderr, filesystem, network, process or terminal-control capability.

This contract does not authorize read_line, stderr APIs, or a general
formatting framework. The complete decision and constraints are recorded in
docs/architecture/ADR-001-functional-language-contracts.md.

## 8. Security and sandboxing

Standard streams are explicit capabilities. The CLI may attach the process
standard streams; embedded interpreter users may provide an isolated host.
Native sandbox behavior MUST be identical in documented policy, even where
operating-system enforcement differs.

Native process stdout capture is bounded by `SandboxPolicy::max_output_bytes`,
which defaults to 16 MiB. A zero limit is invalid. If a child emits more than
the configured limit, the sandbox retains at most the limit, terminates the
contained process group (POSIX) or Job Object (Windows), and reports an
explicit output-limit error; it MUST NOT silently truncate and report success.
The JSONL machine execution host separately caps each accumulated stream at
16 MiB and turns an over-limit write into a runtime I/O failure.

I/O errors MUST NOT include untrusted input as terminal control sequences in
diagnostic output. Diagnostic rendering MUST escape or safely encode control
characters.

The runtime MUST enforce input limits and avoid unbounded buffering. It MUST
not perform filesystem access, network access or process creation as a side
effect of standard stream operations.

## 9. Implementation status and completion gates

Status: the internal C++ host interface (`IoHost`), process-backed adapter
(`StdioIoHost`), bounded write helper and deterministic adapter tests are
merged into `main` (PR #74). PR #106 implements semantic checking, interpreter
execution, SAO-IR lowering/validation, CLI stdout handling, native LLVM calls,
a versioned C adapter and native process stdout capture. It also adds a native
versus interpreter stdout/exit-status comparison. Native I/O failure-path
conformance and the full CI matrix for the current native changes remain to be
verified. Therefore M17.1 remains incomplete; do not advertise the builtins as
fully supported until all conformance gates pass.

M17.1 implementation is complete only when:

1. the host interface and process-backed adapter exist;
2. the interpreter consumes the injected host through runtime operations;
3. deterministic tests cover adapter semantics and interpreter reuse with
   independent host instances;
4. native stdout behavior is defined and tested before being advertised;
5. diagnostics and sandbox policy are documented;
6. all affected CTest, `-Werror`, ASan/UBSan and native backend jobs pass;
7. README, AGENTS.md and capabilities output state the exact supported subset.

---
End of Document
