# SAOFARA

SAOFARA is an AI-native systems programming language designed for intelligent
coding agents, memory safety, native performance and formally verifiable
software.

## Current status

The 0.1.1 release implements the 0.1.0 language front end and a reference runtime in C++20:

- lexer with source spans and stable lexical diagnostics;
- recursive-descent parser and typed AST for the complete 0.1.0 grammar;
- semantic analyzer and static type checker;
- compile-time constant folding with checked integer arithmetic;
- tree-walking reference interpreter with runtime traps;
- typed SAO-IR with SSA locals, phi nodes, global initialization, validator and
  textual printer;
- IR optimizer with checked constant folding, copy propagation, common-
  subexpression elimination, CFG simplification, dead-block elimination and
  dead-instruction elimination;
- textual LLVM backend with checked integer helpers, runtime traps, global
  initialization, string constants and native object/executable emission;
- native execution sandbox using Linux Landlock and a seccomp denylist, with a
  Windows job object fallback and explicit required, best-effort and disabled
  modes;
- libFuzzer harnesses for the lexer, parser, semantic analyzer, JSON reader, IR
  validator, IR optimizer and LLVM emitter;
- function contracts with `requires` and `ensures`, static constant proofs,
  runtime enforcement and proof-status reporting;
- move-only `str` ownership with explicit `move`, use-after-move rejection and
  ownership-state merging across branches and loops;
- immutable string references (`&str`) with lexical borrow checking: no move or
  assignment while borrowed, no escaping references and no reference globals;
- exclusive mutable string references (`&mut str`) with conflicting-borrow
  rejection and writes through the reference in the interpreter, SAO-IR and
  native backend;
- tuple types and values with zero-based field access, nested tuples,
  copy-only elements and aggregate support in the interpreter, SAO-IR and
  native backend;
- fixed-size array types and literals with zero-based indexing, nested arrays,
  static constant bounds checks, runtime bounds traps and array support in the
  interpreter, SAO-IR and native backend;
- nominal struct declarations, construction with named fields, nested field
  access, structs in parameters, returns, tuples and arrays, plus struct support
  in the interpreter, SAO-IR and native backend;
- CLI commands for checking, verifying, running, token dumping, AST dumping,
  IR dumping, optimized IR dumping and native compilation;
- versioned machine-readable compiler protocol with JSON/JSONL diagnostics,
  program inspection, structured SAO-IR export and a JSONL request transport.

Enum declarations, variant construction and exhaustive pattern
matching are implemented across semantic analysis, the reference interpreter,
SAO-IR validation/lowering/optimization, protocol export and the LLVM/native
backend. Differential tests cover nested patterns and enum variants. Aggregate
ownership remains limited to copyable values; move-only aggregate payloads,
recursive owning enum layouts, allocation and destructor/drop behavior remain
future work. Explicit lifetime annotations are intentionally not part of the
lexical borrowing model. Allocation, drop, modules, standard library, package
manager and source formatting are also not implemented yet. See
[`ROADMAP.md`](ROADMAP.md) for the milestone plan,
[`NATIVE_BACKEND_SPECIFICATION.md`](NATIVE_BACKEND_SPECIFICATION.md) for the
backend contract and
[`VERIFICATION_SPECIFICATION.md`](VERIFICATION_SPECIFICATION.md) for contracts
and proof-status reporting.

## Build and test

```sh
cmake -S . -B build -DSAOFARA_BUILD_TESTS=ON -DSAOFARA_ENABLE_LLVM=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The build uses C++20 with `-Wall -Wextra -Wpedantic`. CI also runs the
non-LLVM and LLVM configurations with `-Werror` and with AddressSanitizer plus
UndefinedBehaviorSanitizer, and verifies the non-LLVM tests under MSVC on
Windows.

To build and test the native backend, install `clang` and enable
`SAOFARA_ENABLE_LLVM`:

```sh
cmake -S . -B build-llvm -DSAOFARA_BUILD_TESTS=ON -DSAOFARA_ENABLE_LLVM=ON
cmake --build build-llvm --parallel
ctest --test-dir build-llvm --output-on-failure
```

## Usage

```sh
build/saofara check program.sao
build/saofara verify program.sao
build/saofara run program.sao
build/saofara --dump-tokens program.sao
build/saofara --dump-ast program.sao
build/saofara --dump-ir program.sao
build/saofara --dump-ir-opt program.sao
build/saofara inspect program.sao
build/saofara capabilities
build/saofara check program.sao --diagnostics-format=json
build/saofara check program.sao --diagnostics-format=jsonl
build/saofara --dump-ir program.sao --ir-format=json
build/saofara --protocol=jsonl
build/saofara --help
```

With `SAOFARA_ENABLE_LLVM=ON`:

```sh
build-llvm/saofara --emit-llvm program.sao
build-llvm/saofara --emit-object program.sao -o program.o
build-llvm/saofara --emit-exe program.sao -o program
build-llvm/saofara --run-native program.sao
```

`check` lexes, parses and type-checks a file without requiring a `main`
function. `verify` additionally analyzes every function contract and reports
whether it is `proved`, `runtime-checked` or `violated`. `run` compiles and
executes the program with the reference interpreter; the `i32` returned by
`main` becomes the process exit status. `--run-native` performs the same
execution through the LLVM backend. Contracts are enforced by both execution
paths.

## Machine-readable interface

The compiler protocol is versioned independently from the language version.
Every message carries `protocol_version`, `language`, `language_version`,
`request_id` and `kind`. Human output remains the default.

- `--diagnostics-format=json` emits one response object with structured
  diagnostics.
- `--diagnostics-format=jsonl` streams one diagnostic object per line followed
  by a final response object.
- `inspect FILE` exports capabilities, primitive and aggregate types, struct
  declarations, globals, functions, parameters, local symbols and source spans.
- `--dump-ir FILE --ir-format=json` and the same option with `--dump-ir-opt`
  export typed SAO-IR as JSON, without pointers, addresses or timestamps.
- `capabilities` reports the supported operations, compiler stages, backends
  and language features.
- `--protocol=jsonl` reads one request object per line on standard input and
  writes one response object per line on standard output. The supported
  operations are `analyze`, `check`, `compile`, `validate`, `diagnostics`,
  `verify`, `inspect` and `capabilities`. `format` is recognized but returns
  `SAO-AGENT-005` until the formatter is implemented. Request lines are limited
  to 1 MiB; an oversized line is discarded and reported as `SAO-AGENT-008`
  without terminating the session.

The implementation reference is
[`docs/agent/protocol.md`](docs/agent/protocol.md) and the compatibility schema
is [`schema/saofara-protocol-1.0.schema.json`](schema/saofara-protocol-1.0.schema.json).
Protocol error codes are `SAO-AGENT-001..008`.

The source-level write builtins `print(&str)`, `println(&str)` and
`print_i32(i32)` are implemented for interpreter and native execution
(PR #106). Native stdout capture and JSONL output accumulation are bounded
(PR #110), and malformed UTF-8 text is rejected at the lexer/runtime boundary
(PR #111). M17.1 remains incomplete: independent-host interpreter reuse and
the remaining I/O conformance gates must pass before the I/O milestone is
declared complete. Source-level input and `read_line` are not implemented.

## Language core (0.1.0)

```sao
let mut total: i32 = 0;

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() -> i32 {
    let mut index: i32 = 0;

    while index < 3 {
        total = add(total, index);
        index = index + 1;
    }

    if total == 3 {
        return 0;
    } else {
        return 1;
    }
}
```

Implemented rules:

- Explicit types only; no type inference and no implicit conversions.
- `let` and `let mut`; assignments to immutable variables are rejected.
- Primitive types: `bool`, `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`,
  `u64`, `f32`, `f64`, `str`.
- Functions with typed parameters, optional `-> type`, recursion and forward
  calls.
- Function contracts with `requires` and `ensures`; `result` names the
  returned value inside postconditions.
- `str` is move-only. Explicit `move` transfers ownership; use-after-move,
  implicit copies, moves from globals and moves inside contracts are rejected.
- `&str` is an immutable borrow of a string and `&mut str` is an exclusive
  mutable borrow. Take a borrow with `&name` or `&mut name`, pass it to matching
  parameters and compare it with owned strings or literals. While a borrow is
  active, the owner cannot be moved or assigned, and a mutable borrow excludes
  every other borrow. Writes through a `&mut str` update the owner. References
  cannot be returned, stored in globals or rebound. String literals can
  initialize `&str` values because they have static storage.
- Top-level global variables, nested blocks and lexical shadowing.
- `if`/`else`, `while`, `return`, expression statements, assignment statements
  and block statements.
- Arithmetic, comparison, equality and short-circuit logical operators.
- Integer literals adapt to an expected type and default to `i32`; floating
  literals default to `f64`.
- Checked integer arithmetic at compile time and runtime; no silent wrapping.
- IEEE 754 floating point, including infinities, NaN and signed zero.

## Execution semantics

- Global initializers run in source order. A global initializer may only refer
  to globals declared before it. A function called during initialization that
  reads a not-yet-initialized global produces a runtime error.
- `main` must have no parameters and return `i32` or unit.
- The interpreter limits execution to 512 nested calls and 10,000,000 steps.
- Native execution defaults to a 10-second wall-clock timeout, a 5-second CPU
  limit, a 256 MiB address-space limit, a 16 MiB output-file limit and a process
  limit. On Linux the backend requires Landlock filesystem confinement, a
  seccomp denylist, process-group containment and rlimits. If Landlock or
  seccomp is unavailable, required mode refuses to run the program. Windows uses
  a job object for memory, time, process and UI restrictions; filesystem and
  syscall isolation are not available there. `NativeExecutionOptions` exposes
  the policy, and the CLI accepts
  `--native-sandbox=required|best-effort|disabled`.
- String escapes decoded by the implementation are `\n`, `\r`, `\t`, `\\`
  and `\"`. The `\0` escape and raw NUL bytes are rejected with `SAO-LEX-006`.
  Unknown escapes keep the escaped character.

## Security and fuzzing

Linux native execution applies Landlock ABI 4 or newer for filesystem
confinement and a seccomp denylist for network, process-creation, namespace,
mount and privilege syscalls. The filter blocks `fork`, `vfork` and `clone`, so a
sandboxed program cannot create child processes. Required mode fails closed when
the kernel does not provide the mandatory controls. Capability status is
available from `saofara capabilities`, including the `native_sandbox` object and
the `native_sandbox` language feature.

Use `--native-sandbox=best-effort` only for development hosts with partial kernel
support and `--native-sandbox=disabled` only for trusted programs. Disabling the
sandbox leaves only the resource limits and process-group or job-object timeout
cleanup.

The fuzzing harness is opt-in and documented in
[`FUZZING.md`](FUZZING.md). The project uses seven libFuzzer targets with ASan
and UBSan, a seed corpus per target and a ten-second-per-target CI smoke run.

## Diagnostics

Diagnostics use stable identifiers and include severity, source location,
phase and an explanation. The implemented registries are:

- `SAO-LEX-001..005`: lexical errors and source/token limits;
- `SAO-PARSE-001..007`: syntax errors, nesting and AST limits;
- `SAO-SEM-001..004`: declarations, scopes, entry point and depth limits;
- `SAO-TYPE-001..011`: type checking, return checking and contract validity;
- `SAO-NUM-001..007`: numeric validation;
- `SAO-RUN-001..005`: runtime failures, including contract violations;
- `SAO-OWN-001..015`: ownership transfer, borrow checking and reference safety;
- `SAO-VER-001..002`: contract verification status and violations;
- `SAO-IR-001..004`: IR lowering, validation and resource limits;
- `SAO-AGENT-001..008`: machine protocol requests, transport and operation errors.

## Repository layout

```text
include/saofara/lexer       tokenization
include/saofara/parser      recursive-descent parser
include/saofara/ast         AST and AST printer
include/saofara/types       primitive types and checked arithmetic
include/saofara/sema        scopes, declarations and type checking
include/saofara/runtime     values and reference interpreter
include/saofara/ir          typed SAO-IR, lowering, validator and printer
include/saofara/verify      contract verification engine
include/saofara/backend     textual LLVM backend interface
include/saofara/protocol    JSON writer/parser, exports and JSONL transport
schema                      versioned machine protocol JSON Schema
include/saofara/diagnostics diagnostic model and code registry
src/                        implementation files
tests/lexer                 lexer unit tests
tests/parser                parser unit tests
tests/sema                  semantic and type-checking tests
tests/ownership             move, borrow and ownership-flow tests
tests/runtime               interpreter tests
tests/ir                    SAO-IR lowering and validation tests
tests/verify                contract verification tests
tests/backend               native LLVM backend and differential tests
tests/sandbox               native sandbox isolation and failure-path tests
tests/fuzz                  libFuzzer targets, support code and seed corpora
tests/cli                   CLI integration fixtures and CMake checks
```

## Roadmap

1. SAO-IR core, SSA lowering, validator and golden tests: implemented.
2. Optimizer: constant folding, copy propagation, CSE, CFG simplification,
   dead blocks and dead-instruction elimination implemented and checked against
   the interpreter.
3. Textual LLVM backend behind `SAOFARA_ENABLE_LLVM`: implemented.
4. Contracts and verification engine: contract slice, `str` ownership, and
   immutable `&str` and mutable `&mut str` borrow checking implemented;
   explicit lifetime annotations remain.
5. Modules, standard library, package manager, source formatter and advanced AI tooling.

The detailed milestone plan, exit criteria and non-goals are in
[`ROADMAP.md`](ROADMAP.md).
