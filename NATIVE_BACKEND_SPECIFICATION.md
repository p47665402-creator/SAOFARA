# SAOFARA Native Backend Specification

Version: 0.1.0

## 1. Purpose

The native backend lowers validated and optimized SAO-IR to textual LLVM IR and
uses a host `clang` executable to produce an object file or executable. It is
enabled with:

```sh
cmake -S . -B build-llvm \
    -DSAOFARA_BUILD_TESTS=ON \
    -DSAOFARA_ENABLE_LLVM=ON
```

The compiler does not link against the LLVM C++ API. SAO-IR remains independent
of LLVM, and the emitted IR is a portable interchange format. The backend
requires a `clang` that accepts opaque-pointer LLVM IR (`ptr`), which is the
default from LLVM 15 onward.

`SAOFARA_CLANG` overrides the detected compiler. Otherwise the path found by
CMake is used, followed by `clang`.

## 2. Type mapping

| SAO-IR | LLVM |
| --- | --- |
| `bool` | `i1` |
| `i8`, `u8` | `i8` |
| `i16`, `u16` | `i16` |
| `i32`, `u32` | `i32` |
| `i64`, `u64` | `i64` |
| `f32` | `float` |
| `f64` | `double` |
| `str` | `ptr` to a null-terminated byte string |
| `(T1, T2, ...)` | LLVM literal struct `{T1, T2, ...}`, nested as needed |
| `unit` | `void` in return position |

Integer signedness is carried by the selected helper and comparison predicate,
not by the LLVM storage type.

## 3. Module layout

The emitted module contains:

1. external declarations for `write`, `exit` and `strcmp`;
2. private string constants;
3. internal global storage and one initialized flag per global;
4. trap functions with stable diagnostic messages;
5. internal checked-arithmetic and global-load helpers;
6. one internal function per SAO-IR function;
7. an exported `@main` wrapper.

SAO functions use the symbol `sao_fn_<name>`. Globals use
`sao_global_<name>`. String constants use `sao_string_<n>`. The prefix prevents
collisions with the C entry point and runtime helpers.

## 4. Entry point and global initialization

The exported wrapper is:

```llvm
define i32 @main() {
entry:
  call void @sao_fn___saofara_init_globals()
  %result = call i32 @sao_fn_main()
  ret i32 %result
}
```

The initialization call is emitted only when the module has globals. A SAOFARA
`main` returning `unit` is called as `void`, and the wrapper returns `0`.

Global loads go through a generated helper. The helper checks the per-global
initialized flag before loading. A load of an uninitialized global reaches the
`uninitialized_global` trap.

## 5. Checked integer arithmetic

Integer `+`, `-`, `*`, `/`, `%` and unary `-` are lowered to internal helpers.
The helpers use LLVM overflow intrinsics where available and explicit checks for
division and remainder.

Signed addition, subtraction and multiplication distinguish overflow from
underflow using the operand signs. Unsigned subtraction reports underflow.
Signed division traps on `INT_MIN / -1`. Signed remainder returns `0` for
`INT_MIN % -1`, matching the reference interpreter.

Every helper covers `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32` and `u64`.
Floating-point arithmetic uses `fadd`, `fsub`, `fmul` and `fdiv` directly.
Floating-point comparisons use ordered predicates for `<`, `<=`, `>`, `>=` and
`==`, and `une` for `!=`, matching IEEE 754 and the interpreter.

## 6. Runtime traps

Trap functions write a message to standard error and call `exit(1)`:

| Trap | Message category |
| --- | --- |
| `sao_trap_overflow` | integer overflow |
| `sao_trap_underflow` | integer underflow |
| `sao_trap_division_by_zero` | division by zero |
| `sao_trap_remainder_by_zero` | remainder by zero |
| `sao_trap_uninitialized_global` | uninitialized global load |
| `sao_trap_unreachable` | unreachable code executed |
| `sao_trap_contract_violation` | contract violation |

The trap exit status is `1`, which matches the reference interpreter's failure
status.

## 7. Control flow and SSA

Branches, conditional branches, contract traps, returns and phi nodes map to
LLVM instructions. Block identifiers become `bb<id>` labels. Phi incoming
blocks use the same identifiers.

`contracttrap` terminators emit a conditional branch to the success target and
a `contract.fail.<block>` label that calls `sao_trap_contract_violation`.
`unreachable` terminators call the unreachable trap instead of emitting an
undefined native trap.

Tuple construction emits a chain of `insertvalue` instructions into `undef`.
Tuple extraction emits `extractvalue`. Tuple values may cross function
boundaries and phi nodes as aggregate values.

Fixed-size arrays use LLVM `[N x T]` aggregate types. Array construction emits a
chain of `insertvalue` instructions. Array reads store the aggregate into a
stack slot and call a generated bounds-checked load helper. The helper compares
the index with the declared length, calls `sao_trap_bounds` on failure and loads
the selected element on success. Array values may cross function boundaries and
phi nodes.

Structs use anonymous LLVM aggregate types `{ T1, T2, ... }` with fields in
declaration order. Struct construction emits a chain of `insertvalue`
instructions into `undef`; field access emits `extractvalue`. Nominal checking
happens in SAO-IR, so two structurally identical LLVM aggregates still represent
two distinct SAOFARA struct types. Struct values may cross function boundaries
and phi nodes.

## 8. Strings and globals

String literals become private null-terminated `[N x i8]` constants. String
equality and ordering call `strcmp`; equality compares its result with zero.
Global string variables store `ptr` values.

Global stores set the corresponding initialized flag. This preserves the
reference rule that globals are initialized in source order before `main`.

## 9. Command-line interface

With `SAOFARA_ENABLE_LLVM=ON`:

```sh
saofara --emit-llvm FILE
saofara --emit-object FILE -o OUTPUT.o
saofara --emit-exe FILE -o OUTPUT
saofara --run-native FILE
```

`--emit-llvm` prints the textual LLVM module. `--emit-object` and `--emit-exe`
invoke `clang` without a shell and pass every argument separately. Output paths
containing spaces or quotes are therefore data, not shell syntax. The compiler
uses a 60-second timeout, 60-second CPU limit and 1 GiB memory limit for the
clang process.

`--run-native` compiles a temporary executable and returns its exact exit status,
including `127` and `128`. Native execution defaults to a 10-second wall-clock
timeout, a 5-second CPU limit and a 256 MiB address-space limit. On timeout the
process group receives `SIGTERM`, then `SIGKILL` after a 250 ms grace period.
The `NativeExecutionOptions` API overrides these values. Process start failures,
timeouts and terminating signals are reported as backend errors.

Temporary LLVM sources and executables are created in a fresh per-invocation
directory with owner-only permissions. The directory is removed after the
command completes.

All four commands run semantic analysis, lowering, validation, optimization,
validation after every optimizer pass and a final validation before LLVM
emission. These are resource guards and integrity checks, not a sandbox.

## 10. Tests

The native backend test suite covers:

- LLVM emission shape;
- recursive calls, loops and phi nodes;
- globals and global initialization;
- short-circuit `&&` and `||`;
- signed and unsigned integer arithmetic;
- `i8`, `i32`, `u32`, `u64` overflow behavior;
- `INT_MIN / -1` and `INT_MIN % -1`;
- floating-point arithmetic, `f32`, NaN and infinity;
- string literals and global strings;
- overflow, division-by-zero and remainder-by-zero traps;
- preconditions and postconditions, including native contract traps;
- object emission;
- differential execution against the reference interpreter;
- native timeout enforcement and process cleanup;
- object emission to paths containing spaces and quotes;
- rejection of invalid SAO-IR before LLVM emission.

The CMake test target `saofara_backend_tests` is built only when the backend is
enabled and `clang` is available.

## 11. Current limitations

- The backend emits textual LLVM IR rather than using the LLVM C++ API.
- Native artifacts require a host `clang`.
- Trap reporting uses `write` on POSIX-like hosts.
- Debug information, target selection flags, assembly output and linker
  customization are not exposed yet.
- The verification engine covers contracts only. Immutable `&str` values are
  emitted as string pointers. Mutable `&mut str` values use addressable local
  slots and pointer stores. Explicit lifetime annotations are a later milestone.
