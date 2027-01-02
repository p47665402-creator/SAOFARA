# SAOFARA repository memory

## Project

SAOFARA is an AI-native systems programming language. The specification version is
0.1.1. The compiler implements the 0.1.0 language in C++20 with CMake.

## Implemented compiler stages

The repository currently contains a complete front end, a typed SAO-IR lowering
with SSA locals and phi nodes, and a reference tree-walking runtime for the
0.1.0 core grammar:

- lexer: `include/saofara/lexer`, `src/lexer`
- token and source model: `include/saofara/support`, `include/saofara/lexer/token.hpp`
- AST: `include/saofara/ast/ast.hpp`
- parser: `include/saofara/parser`, `src/parser`
- semantic analyzer and type checker: `include/saofara/sema`, `src/sema`
- primitive types and checked integer arithmetic: `include/saofara/types`
- reference interpreter: `include/saofara/runtime`, `src/runtime`
- typed SAO-IR, lowering, validator, printer and optimizer:
  `include/saofara/ir`, `src/ir`
- contract verification: `include/saofara/verify`, `src/verify`
- textual LLVM backend with checked integer helpers, traps, native output and a
  Linux Landlock + seccomp execution sandbox:
  `include/saofara/backend`, `src/backend`
- machine-readable protocol with JSON/JSONL diagnostics, inspection,
  structured IR export and JSONL transport:
  `include/saofara/protocol`, `src/protocol`
- AST printer: `include/saofara/ast/ast_printer.hpp`, `src/ast`
- CLI: `src/main.cpp`

The optimizer performs constant folding, copy propagation, common-subexpression
elimination, CFG simplification, dead-block elimination and dead-instruction
elimination. The textual LLVM backend emits checked native code through a host
`clang` when `SAOFARA_ENABLE_LLVM=ON`. Function contracts (`requires`,
`ensures`) are parsed, type-checked, classified by the verifier and enforced by
both execution paths. Ownership checking is implemented for move-only `str`, and
both immutable `&str` and exclusive mutable `&mut str` references are supported.
Tuple types, fixed-size arrays and nominal structs are supported for local
variables, parameters and returns with zero-based field/index access and
nesting; components are copyable non-reference values or nested aggregates in
version 0.1.0. Enum declarations, variant construction, typed payload checking,
`match` exhaustiveness/reachability checks and nested pattern execution are
implemented across semantic analysis and the reference interpreter. SAO-IR
supports enum metadata, construction, tag/payload operations and recursive
pattern lowering; the validator, optimizer, protocol exporter, IR evaluator and
LLVM/native backend preserve the same semantics. Differential tests cover
nested patterns and enum variants. Move-only aggregate payloads, recursive
owning enum layouts, allocation and drop behavior remain deferred to M10.
Borrows are checked with lexical lifetimes: moving or assigning a borrowed owner
is rejected, conflicting borrows are rejected, references cannot escape through
returns or globals, and reference bindings cannot be reassigned. Writes through
`&mut str` work in the interpreter, SAO-IR and native backend. The compiler
exports a versioned machine-readable protocol: JSON and JSONL diagnostics,
program inspection, structured SAO-IR JSON and a local JSONL request transport.
Explicit lifetime annotations, allocation, drop, modules, the standard library,
the package manager and source formatting are not implemented. The protocol
implementation reference is `docs/agent/protocol.md`; the milestone plan is in
`ROADMAP.md`; the backend contract is in
`NATIVE_BACKEND_SPECIFICATION.md` and the contract model is in
`VERIFICATION_SPECIFICATION.md`.

## Build and test

```sh
cmake -S . -B build -DSAOFARA_BUILD_TESTS=ON -DSAOFARA_ENABLE_LLVM=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The build uses `-Wall -Wextra -Wpedantic`. Keep the build warning-free. CI
also builds both configurations with `-Werror`, runs ASan/UBSan suites and
verifies the non-LLVM tests with MSVC on Windows.

## CLI

```sh
build/saofara check FILE
build/saofara verify FILE
build/saofara run FILE
build/saofara --dump-tokens FILE
build/saofara --dump-ast FILE
build/saofara --dump-ir FILE
build/saofara --dump-ir-opt FILE
build/saofara inspect FILE
build/saofara capabilities
build/saofara check FILE --diagnostics-format=json
build/saofara check FILE --diagnostics-format=jsonl
build/saofara --dump-ir FILE --ir-format=json
build/saofara --protocol=jsonl
build/saofara --run-native --native-sandbox=required FILE
```

`run` returns the `i32` value returned by `main` as the process exit status.
`check` does not require a `main` function. `verify` reports each contract as
`proved`, `runtime-checked` or `violated`. Ownership violations are reported by
`check` with `SAO-OWN-*` before IR lowering.

## Language semantics implemented

- Explicit types only; no inference and no implicit numeric conversion.
- `let` and `let mut`; parameters and globals are immutable unless declared `mut`.
- Primitive types: `bool`, `i8`-`i64`, `u8`-`u64`, `f32`, `f64`, `str`.
- Functions, recursion, top-level global variables, nested blocks and shadowing.
- Function contracts: `requires` and `ensures` clauses with a contextual
  `result` name in postconditions. Contract expressions are pure and boolean.
- `str` is move-only. Explicit `move` transfers ownership. Moves are required
  for initializers, assignments, arguments and returns; globals and contracts
  cannot move. Control-flow ownership state is merged conservatively.
- `&str` is an immutable borrow and `&mut str` is an exclusive mutable borrow.
  Borrows last for the lexical scope of their binding or until the enclosing
  statement of a temporary call argument completes. Borrowed owners cannot be
  moved or assigned; references cannot be returned, stored in globals or rebound.
  Multiple `&str` borrows may coexist, while `&mut str` excludes all other
  borrows and writes through to the owner. String literals coerce to `&str`.
  Lifetimes are inferred lexically; explicit annotations remain future work.
- Mutable borrows require an addressable owner slot. SAO-IR represents locals
  that are mutably borrowed with `alloca.str`, `load.local`, `store.local` and
  `store.indirect`; the interpreter uses shared reference cells.
- Tuple types are `(T1, T2, ...)` with at least two copyable non-reference
  components or nested aggregates; `str`, `&str` and `&mut str` elements are
  rejected until nested borrow tracking is specified. Tuple literals use the
  same syntax and fields use zero-based indices (`pair.0`, nested `pair.0.1`).
  Tuple globals and tuple field assignment are not implemented. SAO-IR uses
  `tuple` and `extract`; the interpreter and LLVM backend support both.
- Fixed-size array types are `[T; N]` with a positive length and copyable
  non-reference elements or nested aggregates. Array literals are `[a, b]`;
  indexing is `values[i]`. Constant out-of-bounds indices are type errors and
  dynamic out-of-bounds reads trap with `SAO-RUN-006`. Array globals and element
  assignment are not implemented. SAO-IR uses `array` and `array.get`; the
  LLVM backend emits `[N x T]` values and bounds-checked load helpers.
- Enum declarations are `enum Name { Variant, Variant(Type, ...) }`. Variants
  are constructed as `Name::Variant(...)`; `match` supports variant patterns,
  nested subpatterns, bindings and `_`. The checker rejects invalid payloads,
  non-exhaustive matches and unreachable arms. Enum construction and matching
  are supported by the reference interpreter, SAO-IR and LLVM/native backend.
- Struct declarations are `struct Name { field: Type, ... }` with at least one
  unique field. Struct types are nominal. Literals are
  `Name { field: value, ... }`; fields are read as `value.field`. Every field
  must be initialized exactly once. Fields must be copyable non-reference
  values or nested aggregates; `str` fields and recursive structs are rejected.
  Struct globals and field assignment are not implemented; whole local structs
  may be reassigned. SAO-IR uses `struct` and `field`; the interpreter and LLVM
  backend support both.
- `if`/`else`, `while`, `return`, expression statements and assignment statements.
- Integer literals default to `i32`; floating-point literals default to `f64`.
- Checked integer arithmetic at compile time and runtime. Traps use `SAO-NUM-*`.
- IEEE 754 floating point: NaN compares unequal to itself, ordered comparisons with
  NaN are false, floating-point division by zero produces infinity or NaN.
- Global initializers run in source order. An initializer can only refer to earlier
  globals. A function called during initialization that reads a later global traps.
- `main` must take no parameters and return `i32` or unit.
- Runtime limits: 512 call frames, 10,000,000 execution steps and 1 MiB per
  JSONL request line.
- Compiler resource limits default to 8 MiB of source, 1,048,576 tokens,
  1,048,576 AST nodes, 64 levels of parser and semantic nesting, and the IR
  limits in `include/saofara/support/limits.hpp`.
- Native execution defaults to a 10-second timeout, 5-second CPU limit,
  256 MiB memory limit, 16 MiB output-file limit and a process limit. The
  backend rejects non-positive timeouts and memory limits below 16 MiB.
  `NativeExecutionOptions` exposes the policy and the CLI accepts
  `--native-sandbox=required|best-effort|disabled`.
- Linux native execution requires Landlock ABI 4 or newer and a seccomp
  denylist. Required mode fails closed when either control is unavailable.
  Filesystem writes, network syscalls and process creation are denied. Windows
  uses a job object; filesystem and syscall isolation are not available there.
- String escapes decoded by the implementation: `\n`, `\r`, `\t`, `\0`, `\\`, `\"`.
  Unknown escapes keep the escaped character.

## Diagnostics

Codes are registered in `include/saofara/diagnostics/diagnostic.hpp`:

- `SAO-LEX-001..005`
- `SAO-PARSE-001..007`
- `SAO-SEM-001..004`
- `SAO-TYPE-001..011`
- `SAO-NUM-001..007`
- `SAO-OWN-001..015`
- `SAO-RUN-001..005`
- `SAO-VER-001..002`
- `SAO-IR-001..004`
- `SAO-AGENT-001..008`

Literal range errors use `SAO-TYPE-006`; `SAO-NUM-005` remains reserved.

## Tests

- `tests/lexer/lexer_tests.cpp`
- `tests/parser/parser_tests.cpp`
- `tests/sema/sema_tests.cpp`
- `tests/ownership/ownership_tests.cpp`
- `tests/runtime/interpreter_tests.cpp`
- `tests/ir/ir_tests.cpp`
- `tests/verify/verifier_tests.cpp`
- `tests/ir/ir_eval.hpp` evaluates IR for differential optimizer tests
- `tests/protocol/protocol_tests.cpp` tests JSON, protocol, inspection and IR export
- `tests/protocol/requests.jsonl` and `responses.jsonl` lock down the JSONL protocol
- `tests/backend/llvm_backend_tests.cpp` emits and runs native code
- `tests/sandbox/sandbox_tests.cpp` and `tests/sandbox/sandbox_child.cpp` verify
  filesystem, network, process and resource-limit enforcement
- `tests/fuzz/*_fuzzer.cpp` plus `tests/fuzz/corpus/` provide seven libFuzzer
  targets; see `FUZZING.md`
- `tests/cli/*.sao` plus CMake driver scripts
- `tests/support/test_support.hpp` compiles a source string through lexer, parser
  and semantic analyzer for unit tests.

Build and test the native backend:

```sh
cmake -S . -B build-llvm -DSAOFARA_BUILD_TESTS=ON -DSAOFARA_ENABLE_LLVM=ON
cmake --build build-llvm --parallel
ctest --test-dir build-llvm --output-on-failure
```

`SAOFARA_CLANG` overrides the detected `clang`. Build the fuzzers with Clang:

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ \
  -DSAOFARA_BUILD_TESTS=OFF -DSAOFARA_ENABLE_LLVM=ON \
  -DSAOFARA_BUILD_FUZZERS=ON
cmake --build build-fuzz --parallel
tests/fuzz/run_fuzz_smoke.sh build-fuzz 10
```

Use sanitizers for compiler changes:

```sh
cmake -S . -B build-asan -DSAOFARA_BUILD_TESTS=ON \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g"
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```


## Runtime I/O boundary (M17.1)

PR #106 adds the write-only source builtins `print`, `println` and
`print_i32`, interpreter host injection, SAO-IR/native lowering and the
versioned native stdout adapter. M17.1 remains incomplete until the remaining
UTF-8, interpreter-reuse and failure-path conformance gates in
`IO_SPECIFICATION.md` pass. Do not claim stdin, stderr source APIs or a
complete general-purpose I/O library.

Native stdout capture defaults to a 16 MiB maximum through
`SandboxPolicy::max_output_bytes`; exceeding it terminates the contained
process and returns an explicit error. The JSONL machine execution host caps
each accumulated output stream at 16 MiB.
