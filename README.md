# SAOFARA
SAOFARA is an AI-native systems programming language designed for intelligent coding agents, memory safety, native performance, and formally verifiable software.

## Current status

The lexer is implemented in C++20. It produces tokens with source spans and stable lexical diagnostics. The parser and later compiler stages are not implemented.

## Build and test

```sh
cmake -S . -B build -DSAOFARA_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Usage

```sh
saofara --dump-tokens tests/cli/tokens.sao
saofara --help
```

