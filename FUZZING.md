# SAOFARA Fuzzing Guide

Version: 0.1.1

## 1. Scope

The fuzzing harness covers every parser boundary that consumes untrusted input:

| Target | Component | Entry point |
| --- | --- | --- |
| `lexer` | source tokenization | `lexer::Lexer` |
| `parser` | recursive-descent parser | `parser::parse` |
| `sema` | semantic analyzer and type checker | `sema::analyze` |
| `json` | JSON and JSONL reader | `protocol::json::parse` |
| `ir_validator` | SAO-IR validator | `ir::validate_module` |
| `ir_optimizer` | optimizer and per-pass validation | `ir::optimize_module` |
| `llvm_emitter` | textual LLVM emitter | `backend::emit_llvm` |

Targets receive raw bytes, derive structured inputs from the bytes when the
component consumes a typed interface, and return only on successful processing.
They use libFuzzer, AddressSanitizer and UndefinedBehaviorSanitizer in one
process.

The native sandbox is not fuzzed by these targets. It is covered by targeted
unit tests, including filesystem denial, network denial, process-creation
denial, timeout and memory enforcement. Fuzzing the sandbox would require
generating complete programs, compiling them with `clang`, and executing each
candidate under the target kernel; the cost makes it unsuitable for pull-request
CI.

## 2. Building

Fuzzing requires Clang with libFuzzer. It is enabled only on request:

```sh
cmake -S . -B build-fuzz \
    -DCMAKE_CXX_COMPILER=clang++ \
    -DSAOFARA_BUILD_TESTS=OFF \
    -DSAOFARA_ENABLE_LLVM=ON \
    -DSAOFARA_BUILD_FUZZERS=ON
cmake --build build-fuzz --parallel 2
```

`SAOFARA_ENABLE_LLVM=OFF` also builds six targets; `llvm_emitter` is omitted
because the emitter is compiled only with the LLVM backend.

The option instruments every target with
`-fsanitize=fuzzer-no-link,address,undefined`. The fuzz executables use
`-fsanitize=fuzzer,address,undefined`. `SAOFARA_BUILD_TESTS=OFF` avoids mixing
instrumented and uninstrumented test targets in one build.

## 3. Running

Each target has a seed corpus under `tests/fuzz/corpus/<target>/`. The smoke
script copies the corpus to a temporary directory, runs each target for a
bounded time, and exits non-zero on the first crash or timeout:

```sh
tests/fuzz/run_fuzz_smoke.sh build-fuzz 10
```

Run one target longer with a persistent corpus:

```sh
mkdir -p /tmp/saofara-fuzz-work/parser
cp -a tests/fuzz/corpus/parser/. /tmp/saofara-fuzz-work/parser/
build-fuzz/saofara_fuzz_parser /tmp/saofara-fuzz-work/parser \
    -max_total_time=300 \
    -timeout=5 \
    -rss_limit_mb=1024 \
    -artifact_prefix=/tmp/saofara-fuzz-work/parser/
```

Crash inputs are written to the artifact prefix. Reproduce a crash with:

```sh
build-fuzz/saofara_fuzz_parser crash-<hash>
```

Add reduced, deterministic inputs that exercise a fixed defect to the matching
seed corpus before closing the issue.

## 4. Continuous integration

The `Fuzzing smoke tests` job builds all seven targets with Clang and runs each
target for ten seconds with:

```sh
tests/fuzz/run_fuzz_smoke.sh build-fuzz 10
```

The job uploads crash artifacts as `saofara-fuzz-artifacts`. A failure fails the
workflow. The ten-second budget is a regression check, not a coverage claim;
longer runs remain a developer or scheduled activity.

## 5. Defect found in 0.1.1

The parser target found a stack overflow:

```text
DeadlySignal
AddressSanitizer: stack-overflow
crash-5c59a725...
```

The input contained deeply nested parentheses. The parser had a depth limit, but
the default `max_parse_depth` was 512, which exceeded the available stack when
combined with sanitizer frames. The default parser and semantic nesting limits
are now 64. Regression tests cover deeply nested parentheses and IR recursion.
The reduced input is represented by `tests/fuzz/corpus/parser/deep_nesting.sao`
and the parser regression tests; raw fuzz artifacts are not committed.

A Clang ASan run also found that the interpreter's 1024-frame default exceeded
the main-thread stack before its controlled error path. The default is now 512
frames and the interpreter tests cover both deep recursion and the limit.

## 6. Limitations

- Fuzzing cannot prove the absence of defects. It samples input space.
- The targets stop at the compiler API. They do not run generated native code,
  invoke `clang`, or exercise operating-system sandbox failure paths.
- Corpus files are inputs, not golden outputs. A seed may become invalid when a
  language rule is tightened.
- The CI run is time-bounded. Run longer local campaigns when changing the
  lexer, parser, validator or emitter.
