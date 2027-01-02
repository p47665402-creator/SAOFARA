# ADR-001: Functional language feature contracts

- Status: Accepted; implementation tracked by the relevant roadmap milestones
- Date: 2027-01-02
- Owners: SAOFARA maintainers
- Baseline: `main` after P1 integration, PRs #104–#111

## Context

The functional-language work is sequenced as P1 standard output, P2 control
flow and mutable struct fields, and P3 end-to-end numeric `as` lowering.
P1 source-level output builtins are implemented through the interpreter and
native backend (PR #106); bounded stdout capture was added in PR #110 and
UTF-8 validation in PR #111. M17.1 remains open until interpreter reuse and
the remaining I/O conformance requirements are verified. The `else if`
control-flow extension is merged in PR #109. Checked numeric conversion
lowering is under review in PR #102 and is not considered complete until its
full CI matrix passes.

## Decisions

### D1. Source-level output builtins

The initial source API consists of three compiler-known builtins:

```sao
fn main() -> i32 {
    let message: str = "Hello";
    print(&message);
    println(&message);
    print_i32(42);
    return 0;
}
```

The user-facing signatures are:

- `print(value: &str) -> unit`
- `println(value: &str) -> unit`
- `print_i32(value: i32) -> unit`

A string literal may coerce to `&str` under the existing literal-borrow
rule. An owned `str` local may be passed by an implicit shared borrow only
if the existing language rules already permit that coercion; otherwise the
caller writes `&value`. The builtins never take ownership, move, mutate or
retain the string. The borrow lasts only for the call.

`print` writes the exact UTF-8 byte sequence without a line terminator.
`println` writes the same bytes followed by one LF byte (U+000A); it does
not translate to the host platform's native newline. `print_i32` writes the
base-10 signed decimal representation, with no grouping, locale dependence
or trailing newline. Calls preserve stdout call order.

The builtins write only to the injected `IoHost` stdout operation. They do
not write to stderr and do not gain filesystem, network, process, terminal
control or stdin capabilities.

### D2. I/O failure policy: explicit runtime trap

Because the requested signatures return `unit` and the language does not
yet have stable public `Result`/error propagation, a failed write MUST NOT
be reported as success. Any host write error, zero-progress write with bytes
remaining, or invalid UTF-8 encountered at the text boundary terminates the
current program through a deterministic runtime trap:

- diagnostic code: `SAO-IO-001`
- category: runtime I/O failure
- message: concise, stable and free of untrusted terminal control bytes
- native process result: non-zero failure status, distinct from a successful
  `main` return; the exact numeric process status remains a runtime/CLI
  implementation detail and must be consistent across backends.

The host adapter MUST complete partial writes or report failure. It MUST NOT
silently truncate. The interpreter MUST surface the same language-level trap
as native execution. Tests use injected in-memory/failing hosts; no test
depends on a real terminal.

This is an explicit, bounded exception to the current IO specification's
source-API dependency gate. It is acceptable for this initial write-only API
because the trap is observable and cannot be mistaken for success. It does
not authorize `read_line`, stderr APIs, or any filesystem/network operation.

### D3. Interpreter and native host boundary

The interpreter receives an explicit `IoHost` dependency through its
construction or run configuration. No evaluator path may use process-global
`std::cout`/ `std::cerr`.

Native output uses a versioned, C-compatible stdout adapter. The generated
program passes a pointer plus byte length; the adapter does not retain the
pointer. The adapter returns status and accepted byte count, handles partial
writes, and exposes only stdout. The sandbox may inherit or redirect stdout
as already allowed by the native execution policy; this does not weaken
filesystem, network or process restrictions. The ABI version and symbols
must be documented and tested before native output is advertised.

### D4. `else if`

The grammar accepts an `else if` chain as syntactic sugar for an `else`
block containing another `if`. Conditions are evaluated in source order,
exactly once, and evaluation stops at the first true condition. At most one
branch body executes. The final `else` is optional. Existing block scoping,
ownership merging and boolean-condition requirements remain unchanged.

### D5. Struct field assignment

A direct named-field assignment has the form `place.field = expression;`.
The base must be a mutable local struct place (declared with `let mut`).
The field must exist, and the RHS must have exactly the field's declared
type; no implicit numeric conversion is introduced. The base place and RHS
are evaluated exactly once. The assignment mutates only that field and
preserves all other fields.

The first implementation slice supports one direct field selector only
(`point.x = 2`); nested paths, tuple/array element assignment, globals,
assignment through shared references, and move-only struct fields remain
out of scope. Existing copy-only aggregate restrictions continue to apply.
A field write is rejected while the struct is immutably borrowed, and is
allowed only when the existing borrow checker proves exclusive access.

### D6. C-style `for` loop

The initial loop syntax is:

```sao
for (let mut i: i32 = 0; i < 10; i = i + 1) {
    print_i32(i);
}
```

The initializer is a mutable local declaration (`let mut name: Type = value`)
or omitted; the condition is a boolean expression or omitted (omitted means
true); the update is an assignment or expression statement or omitted. The body is a block. The
initializer's binding is scoped to the loop. Execution order is initializer
once, then condition, body, update, and repeat. A false condition exits.
This slice does not add `break` or `continue`; those require a separate
control-flow and ownership contract.

Ownership state at the loop back-edge must be validated conservatively,
consistent with the existing `while` loop rules. The IR must represent the
loop with explicit CFG edges and phi nodes where values merge; the optimizer
must preserve observable side effects and trap behavior.

### D7. Numeric `as` end-to-end

The existing explicit numeric `as` syntax and checked-conversion semantics
remain authoritative. The implementation must lower the AST conversion to a
typed SAO-IR operation, validate it, preserve it through optimization, and
lower it to LLVM with the same trap/result behavior as the reference
interpreter. This ADR does not redefine numeric ranges, rounding, NaN,
infinity or overflow rules; those remain governed by the numeric semantics
specification and the M7 conversion contract.

### D8. IR side-effect ordering

Output operations are observable side effects. SAO-IR must represent them as
explicit side-effecting instructions with ordered effects. Validation and
optimization MUST NOT remove, duplicate, speculate, merge, or reorder output
operations relative to one another or across potentially trapping operations.
The same rule applies to future observable host effects.

## Required conformance gates

Every source-level feature in this ADR is accepted only when:

1. positive and negative lexer/parser/sema tests exist;
2. the interpreter executes it with injected hosts where applicable;
3. SAO-IR dump and validation represent it without losing semantics;
4. optimized and unoptimized IR agree with the reference interpreter;
5. `run` and `--run-native` produce equivalent stdout, exit status and
   runtime trap behavior on supported native hosts;
6. sandbox tests prove stdout is allowed while filesystem, network and
   process capabilities remain denied;
7. normal, warnings-as-errors, ASan/UBSan, LLVM and platform CI jobs pass;
8. documentation and `capabilities` report only implemented functionality.

## Wave dependencies

- Wave 0: Agent 01 owns this architecture decision; Agent 02 translates it
  into grammar and language specifications. No implementation before both
  contracts are reviewed.
- Wave 1: P1 output builtins, interpreter host injection and native stdout ABI.
  Merge P1 before P2.
- Wave 2: implement `else if`, direct struct field assignment, then `for`,
  each as a separate PR and merge gate.
- Wave 3: finish `as` in SAO-IR and LLVM, including optimizer preservation.
- Wave 4: MIT license, examples, documentation reconciliation and final
  cross-backend verification.

## Explicit non-goals

No input API, stderr API, general formatting framework, implicit numeric
conversion, nested field assignment, array mutation, `break`/`continue`,
modules, generic `Result`, or sandbox capability expansion is authorized by
this ADR.
