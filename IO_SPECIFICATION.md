# SAOFARA Runtime I/O Specification

Document: Runtime I/O Boundary Specification  
Language: SAOFARA  
Version: 0.1.1  
Status: Internal host adapter implemented; interpreter integration and public I/O pending

## 1. Purpose and scope

This document defines the host boundary required before SAOFARA exposes
standard input, standard output or standard error to source programs. It
specifies runtime behavior and testability; it does not claim that source-level
I/O or a production runtime is implemented.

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

SAOFARA source strings are byte-backed values. The external text contract for
standard streams is UTF-8.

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

The ABI MUST define symbol names, integer widths, ownership of buffers,
calling convention, error representation and versioning before implementation.
The generated program MUST NOT depend on C++ standard-library ABI details.

The adapter MUST return explicit status and byte counts. It MUST NOT retain a
pointer to a temporary SAOFARA string after the call returns.

The sandbox policy MUST state whether standard streams are inherited,
redirected or denied. Standard stream access MUST NOT implicitly grant
filesystem, network or process capabilities.

## 7. Source-level API dependency gate

No source-level `print`, `println`, `read_line` or `io::*` function is
declared implemented by this document.

A source API that can fail MUST return a typed error value or use an explicitly
specified propagation mechanism. It MUST NOT silently convert I/O failure to
success, empty input or an empty string.

The final API must be coordinated with:

- `MODULE_SYSTEM_SPECIFICATION.md` for import and module identity;
- `ERROR_HANDLING_SPECIFICATION.md` for recoverable errors and propagation;
- `STANDARD_LIBRARY_SPECIFICATION.md` for public API names;
- `MEMORY_MODEL.md` and `MEMORY_SAFETY_SPECIFICATION.md` for owned input;
- `SAO_IR_SPECIFICATION.md` and the native ABI for side-effect representation.

Until these dependencies are resolved, the host boundary may be implemented
and tested internally, but user-facing I/O functions MUST remain unadvertised.

## 8. Security and sandboxing

Standard streams are explicit capabilities. The CLI may attach the process
standard streams; embedded interpreter users may provide an isolated host.
Native sandbox behavior MUST be identical in documented policy, even where
operating-system enforcement differs.

I/O errors MUST NOT include untrusted input as terminal control sequences in
diagnostic output. Diagnostic rendering MUST escape or safely encode control
characters.

The runtime MUST enforce input limits and avoid unbounded buffering. It MUST
not perform filesystem access, network access or process creation as a side
effect of standard stream operations.

## 9. Implementation status and completion gates

Status: the internal C++ host interface (`IoHost`), process-backed adapter
(`StdioIoHost`) and bounded write helper exist on the M17.1 branch. The current
tests exercise these adapters directly. The injected `Interpreter` dependency
is not yet consumed by evaluation, and interpreter-reuse tests with independent
hosts are not yet present. Therefore interpreter-level I/O integration is
incomplete. No source-level I/O function, native I/O ABI or standard-library
I/O module is claimed implemented.

M17.1 implementation is complete only when:

1. the host interface and process-backed adapter exist;
2. the interpreter consumes the injected host through runtime operations;
3. deterministic tests cover adapter semantics and interpreter reuse with
   independent host instances;
4. native output/input behavior is defined and tested before being advertised;
5. diagnostics and sandbox policy are documented;
6. all affected CTest, `-Werror`, ASan/UBSan and native backend jobs pass;
7. README, AGENTS.md and capabilities output state the exact supported subset.

---
End of Document
