
cmake_minimum_required(VERSION 3.20)

project(SAOFARA
    VERSION 0.1.1
    DESCRIPTION "SAOFARA AI-native programming language"
    LANGUAGES CXX
)

# C++ standard configuration
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for development tools
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Project options
option(SAOFARA_BUILD_TESTS "Enable SAOFARA tests" ON)
option(SAOFARA_ENABLE_LLVM "Enable LLVM backend integration" OFF)
option(SAOFARA_BUILD_FUZZERS "Build libFuzzer targets (requires Clang)" OFF)

if(SAOFARA_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR
            "SAOFARA_BUILD_FUZZERS requires Clang with libFuzzer support."
        )
    endif()

    add_compile_options(
        -fsanitize=fuzzer-no-link,address,undefined
        -fno-omit-frame-pointer
        -g
    )
    add_link_options(-fsanitize=address,undefined)
endif()

# Shared compiler configuration
add_library(saofara_options INTERFACE)

if(MSVC)
    target_compile_options(saofara_options INTERFACE
        /W4
        /permissive-
    )

    # The recursive interpreter permits 512 frames; Windows' default
    # 1 MiB stack overflows before that limit in Debug builds.
    target_link_options(saofara_options INTERFACE /STACK:67108864)
else()
    target_compile_options(saofara_options INTERFACE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# Lexer library
add_library(saofara_lexer STATIC
    src/lexer/lexer.cpp
)

target_include_directories(saofara_lexer
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(saofara_lexer
    PUBLIC saofara_options
)

# Parser library
add_library(saofara_parser STATIC
    src/parser/parser.cpp
)

target_link_libraries(saofara_parser
    PUBLIC saofara_lexer
)

# Semantic analysis library
add_library(saofara_sema STATIC
    src/sema/semantic_analyzer.cpp
)

target_link_libraries(saofara_sema
    PUBLIC saofara_parser
)

# Reference runtime library
add_library(saofara_runtime STATIC
    src/runtime/interpreter.cpp
)

target_link_libraries(saofara_runtime
    PUBLIC saofara_sema
)

# AST printer library
add_library(saofara_ast_printer STATIC
    src/ast/ast_printer.cpp
)

target_link_libraries(saofara_ast_printer
    PUBLIC saofara_sema
)

# Contract verification library
add_library(saofara_verify STATIC
    src/verify/verifier.cpp
)

target_link_libraries(saofara_verify
    PUBLIC saofara_sema
)

# SAO-IR library
add_library(saofara_ir STATIC
    src/ir/lowerer.cpp
    src/ir/validator.cpp
    src/ir/printer.cpp
    src/ir/optimizer.cpp
)

target_link_libraries(saofara_ir
    PUBLIC saofara_sema
)

# Machine-readable compiler protocol
add_library(saofara_protocol STATIC
    src/protocol/json.cpp
    src/protocol/compiler.cpp
    src/protocol/export.cpp
    src/protocol/transport.cpp
)

target_link_libraries(saofara_protocol
    PUBLIC saofara_ir saofara_sandbox
)

# Compiler executable
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
    add_executable(saofara
        src/main.cpp
    )

    target_compile_definitions(saofara
        PRIVATE SAOFARA_PROJECT_VERSION="${PROJECT_VERSION}"
    )

    target_link_libraries(saofara
        PRIVATE
            saofara_runtime
            saofara_ast_printer
            saofara_ir
            saofara_verify
            saofara_protocol
    )
else()
    message(STATUS
        "SAOFARA compiler entry point not created yet."
    )
endif()

# Native process isolation is available even when the LLVM backend is off,
# so its capabilities can be probed and tested on every platform.
add_library(saofara_sandbox STATIC
    src/backend/sandbox.cpp
)

target_include_directories(saofara_sandbox
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(saofara_sandbox
    PUBLIC saofara_options
)

# LLVM backend integration
if(SAOFARA_ENABLE_LLVM)
    add_library(saofara_backend STATIC
        src/backend/llvm_emitter.cpp
        src/backend/toolchain.cpp
    )

    target_link_libraries(saofara_backend
        PUBLIC saofara_ir saofara_sandbox
    )

    target_compile_definitions(saofara_backend
        PUBLIC SAOFARA_HAS_LLVM_BACKEND=1
    )

    find_program(SAOFARA_CLANG_EXECUTABLE
        NAMES clang-19 clang
    )

    if(SAOFARA_CLANG_EXECUTABLE)
        target_compile_definitions(saofara_backend
            PUBLIC
                SAOFARA_CLANG_EXECUTABLE="${SAOFARA_CLANG_EXECUTABLE}"
        )
    else()
        message(WARNING
            "LLVM backend enabled but clang was not found; "
            "--emit-object, --emit-exe and --run-native will fail."
        )
    endif()

    if(TARGET saofara)
        target_link_libraries(saofara
            PRIVATE saofara_backend
        )
    endif()
endif()

# Compiler fuzzing targets
if(SAOFARA_BUILD_FUZZERS)
    function(add_saofara_fuzzer target source library)
        add_executable(${target} ${source})

        target_link_libraries(${target}
            PRIVATE ${library}
        )

        target_include_directories(${target}
            PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz"
        )

        target_compile_options(${target} PRIVATE -fsanitize=fuzzer)
        target_link_options(${target} PRIVATE -fsanitize=fuzzer)
    endfunction()

    add_saofara_fuzzer(saofara_fuzz_lexer
        tests/fuzz/lexer_fuzzer.cpp saofara_lexer)
    add_saofara_fuzzer(saofara_fuzz_parser
        tests/fuzz/parser_fuzzer.cpp saofara_parser)
    add_saofara_fuzzer(saofara_fuzz_sema
        tests/fuzz/sema_fuzzer.cpp saofara_sema)
    add_saofara_fuzzer(saofara_fuzz_json
        tests/fuzz/json_fuzzer.cpp saofara_protocol)
    add_saofara_fuzzer(saofara_fuzz_ir_validator
        tests/fuzz/ir_validator_fuzzer.cpp saofara_ir)
    add_saofara_fuzzer(saofara_fuzz_ir_optimizer
        tests/fuzz/ir_optimizer_fuzzer.cpp saofara_ir)

    if(TARGET saofara_backend)
        add_saofara_fuzzer(saofara_fuzz_llvm_emitter
            tests/fuzz/llvm_emitter_fuzzer.cpp saofara_backend)
    endif()
endif()

# Testing configuration
include(CTest)

if(SAOFARA_BUILD_TESTS AND BUILD_TESTING)
    enable_testing()

    # Lexer unit tests
    add_executable(saofara_lexer_tests
        tests/lexer/lexer_tests.cpp
    )

    target_link_libraries(saofara_lexer_tests
        PRIVATE saofara_lexer
    )

    add_test(
        NAME saofara_lexer_tests
        COMMAND saofara_lexer_tests
    )

    # Parser unit tests
    add_executable(saofara_parser_tests
        tests/parser/parser_tests.cpp
    )

    target_link_libraries(saofara_parser_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_parser_tests
        COMMAND saofara_parser_tests
    )

    # Semantic analysis unit tests
    add_executable(saofara_sema_tests
        tests/sema/sema_tests.cpp
    )

    target_link_libraries(saofara_sema_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_sema_tests
        COMMAND saofara_sema_tests
    )

    # Numeric arithmetic tests
    add_executable(saofara_numeric_tests
        tests/numeric/numeric_tests.cpp
    )

    target_link_libraries(saofara_numeric_tests
        PRIVATE saofara_sema
    )

    add_test(
        NAME saofara_numeric_tests
        COMMAND saofara_numeric_tests
    )

    # Floating-point conversion tests
    add_executable(saofara_float_conversion_tests
        tests/numeric/float_conversion_tests.cpp
    )

    target_link_libraries(saofara_float_conversion_tests
        PRIVATE saofara_sema
    )

    add_test(
        NAME saofara_float_conversion_tests
        COMMAND saofara_float_conversion_tests
    )

    # Interpreter unit tests
    add_executable(saofara_interpreter_tests
        tests/runtime/interpreter_tests.cpp
    )

    target_link_libraries(saofara_interpreter_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_interpreter_tests
        COMMAND saofara_interpreter_tests
    )

    # SAO-IR unit tests
    add_executable(saofara_ir_tests
        tests/ir/ir_tests.cpp
    )

    target_link_libraries(saofara_ir_tests
        PRIVATE saofara_runtime saofara_ir
    )

    add_test(
        NAME saofara_ir_tests
        COMMAND saofara_ir_tests
    )

    # Verification tests
    add_executable(saofara_verify_tests
        tests/verify/verifier_tests.cpp
    )

    target_link_libraries(saofara_verify_tests
        PRIVATE saofara_runtime saofara_verify
    )

    add_test(
        NAME saofara_verify_tests
        COMMAND saofara_verify_tests
    )

    # Ownership and move checking tests
    add_executable(saofara_ownership_tests
        tests/ownership/ownership_tests.cpp
    )

    target_link_libraries(saofara_ownership_tests
        PRIVATE saofara_runtime
    )

    add_test(
        NAME saofara_ownership_tests
        COMMAND saofara_ownership_tests
    )

    # Machine-readable compiler protocol tests
    add_executable(saofara_protocol_tests
        tests/protocol/protocol_tests.cpp
    )

    target_link_libraries(saofara_protocol_tests
        PRIVATE saofara_protocol saofara_runtime saofara_verify
    )

    target_compile_definitions(saofara_protocol_tests
        PRIVATE
            SAOFARA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )

    add_test(
        NAME saofara_protocol_tests
        COMMAND saofara_protocol_tests
    )

    # Native backend tests
    if(TARGET saofara_backend AND SAOFARA_CLANG_EXECUTABLE)
        add_executable(saofara_backend_tests
            tests/backend/llvm_backend_tests.cpp
        )

        target_link_libraries(saofara_backend_tests
            PRIVATE saofara_runtime saofara_ir saofara_backend
        )

        add_test(
            NAME saofara_backend_tests
            COMMAND saofara_backend_tests
        )

        set_tests_properties(
            saofara_backend_tests
            PROPERTIES
                RUN_SERIAL TRUE
        )
    endif()

    # Native execution sandbox tests
    add_executable(saofara_sandbox_child
        tests/sandbox/sandbox_child.cpp
    )

    target_link_libraries(saofara_sandbox_child
        PRIVATE saofara_options
    )

    if(NOT MSVC)
        # The helper exercises the sandbox, not sanitizer behavior. Keeping
        # sanitizer runtimes out of the sandboxed child avoids ptrace-based
        # leak checking conflicting with the seccomp filter.
        target_compile_options(saofara_sandbox_child
            PRIVATE -fno-sanitize=address,undefined)
        target_link_options(saofara_sandbox_child
            PRIVATE -fno-sanitize=address,undefined)
    endif()

    add_executable(saofara_sandbox_tests
        tests/sandbox/sandbox_tests.cpp
    )

    target_link_libraries(saofara_sandbox_tests
        PRIVATE saofara_sandbox
    )

    target_compile_definitions(saofara_sandbox_tests
        PRIVATE
            SAOFARA_SANDBOX_CHILD="$<TARGET_FILE:saofara_sandbox_child>"
    )

    add_test(
        NAME saofara_sandbox_tests
        COMMAND saofara_sandbox_tests
    )

    set_tests_properties(
        saofara_sandbox_tests
        PROPERTIES
            RUN_SERIAL TRUE
            TIMEOUT 30
    )

    # CLI integration test
    if(TARGET saofara)
        add_test(
            NAME saofara_cli_dump_tokens
            COMMAND saofara --dump-tokens
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/tokens.sao"
        )

        set_tests_properties(
            saofara_cli_dump_tokens
            PROPERTIES
                PASS_REGULAR_EXPRESSION "EndOfFile"
        )

        add_test(
            NAME saofara_cli_banner
            COMMAND saofara
        )

        set_tests_properties(
            saofara_cli_banner
            PROPERTIES
                PASS_REGULAR_EXPRESSION
                    "Version: 0.1.1;Compiler status: .*SAO-IR.*interpreter"
        )

        add_test(
            NAME saofara_cli_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_diagnostics.cmake
        )

        add_test(
            NAME saofara_cli_check_valid
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/valid.sao
                -DEXPECTED=0
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_source_size_limit
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/oversized-source.sao
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/source_size_limit.cmake
        )

        add_test(
            NAME saofara_cli_check_semantic
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/semantic_error.sao
                -DEXPECTED=1
                -DCODE=SAO-TYPE-003
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_dump_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=fn main
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_dump_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=module saofara-ir
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_dump_ir_opt
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                -DPATTERN=module saofara-ir
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir_opt.cmake
        )

        add_test(
            NAME saofara_cli_array_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_array_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DPATTERN=array-access
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_array_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                -DPATTERN=array.get
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_struct_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DEXPECTED=42
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_struct_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DPATTERN=struct-literal Segment
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_struct_ir
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                -DPATTERN== field
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ir.cmake
        )

        add_test(
            NAME saofara_cli_verify
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts.sao
                -DEXPECTED=0
                -DPATTERN=always ensures: proved
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/verify_output.cmake
        )

        add_test(
            NAME saofara_cli_verify_violated
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts_violated.sao
                -DEXPECTED=1
                -DPATTERN=violated
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/verify_output.cmake
        )

        add_test(
            NAME saofara_cli_ownership_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/ownership_move.sao
                -DPATTERN=move source
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_ownership_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/ownership_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-001
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_borrow_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_move.sao
                -DPATTERN=borrow owner
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_borrow_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-007
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_ast
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                -DPATTERN=borrow mut owner
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/dump_ast.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_run
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                -DEXPECTED=0
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_exit.cmake
        )

        add_test(
            NAME saofara_cli_borrow_mut_error
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut_invalid.sao
                -DEXPECTED=1
                -DCODE=SAO-OWN-013
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/check_file.cmake
        )

        add_test(
            NAME saofara_cli_json_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao;--diagnostics-format=json;--request-id=req-json"
                -DEXPECTED=1
                "-DPATTERNS=req-json;protocol_version;SAO-LEX-001;kind;response;valid"
                "-DFORBIDDEN=error\\[;0x"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_json_valid
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/valid.sao;--diagnostics-format=json;--request-id=req-valid"
                -DEXPECTED=0
                "-DPATTERNS=req-valid;protocol_version;true;diagnostics"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_jsonl_diagnostics
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=check;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/invalid.sao;--diagnostics-format=jsonl;--request-id=req-jsonl"
                -DEXPECTED=1
                "-DPATTERNS=req-jsonl;diagnostic;response;SAO-LEX-001;SAO-LEX-003"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_verify_json
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=verify;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/contracts.sao;--diagnostics-format=json;--request-id=req-verify-cli"
                -DEXPECTED=0
                "-DPATTERNS=req-verify-cli;verification_ok;contracts;proved;runtime-checked;requires;ensures"
                "-DFORBIDDEN=error\\[;2026-"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_inspect
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=inspect;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao;--request-id=req-inspect"
                -DEXPECTED=0
                "-DPATTERNS=req-inspect;capabilities;functions;globals;symbols;types;operations;&mut str"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_ir_json
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=--dump-ir;${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao;--ir-format=json;--request-id=req-ir"
                -DEXPECTED=0
                "-DPATTERNS=req-ir;blocks;instructions;alloca;store_indirect;values;entry"
                "-DFORBIDDEN=0x;2026-"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_capabilities
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                "-DARGS=capabilities;--request-id=req-cap"
                -DEXPECTED=0
                "-DPATTERNS=req-cap;diagnostic_formats;language_features;backends;operations;check;verify;llvm"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/machine_command.cmake
        )

        add_test(
            NAME saofara_cli_protocol_jsonl
            COMMAND ${CMAKE_COMMAND}
                -DSAOFARA=$<TARGET_FILE:saofara>
                -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/protocol/requests.jsonl
                -DEXPECTED_OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/protocol/responses.jsonl
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/protocol_transport.cmake
        )

        if(TARGET saofara_backend AND SAOFARA_CLANG_EXECUTABLE)
            add_test(
                NAME saofara_cli_emit_llvm
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DPATTERN=define i32 @main
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_llvm.cmake
            )

            add_test(
                NAME saofara_cli_run_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_io_sum
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io.sao
                    -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io_valid.txt
                    -DEXPECTED_EXIT=0
                    -DCHECK_SUM=ON
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_io.cmake
            )

            add_test(
                NAME saofara_cli_native_io_invalid
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io.sao
                    -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io_invalid.txt
                    -DEXPECTED_EXIT=1
                    -DCHECK_SUM=OFF
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_io.cmake
            )

            add_test(
                NAME saofara_cli_native_io_i32_overflow
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io.sao
                    -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/standard_io_overflow.txt
                    -DEXPECTED_EXIT=1
                    -DCHECK_SUM=OFF
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_io.cmake
            )

            add_test(
                NAME saofara_cli_native_best_effort
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=42
                    -DMODE=best-effort
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_sandbox.cmake
            )

            add_test(
                NAME saofara_cli_native_invalid_sandbox
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DEXPECTED=2
                    -DMODE=unsafe
                    -DPATTERN=unsupported
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_sandbox.cmake
            )

            add_test(
                NAME saofara_cli_borrow_mut_llvm
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                    -DPATTERN=store ptr
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_llvm.cmake
            )

            add_test(
                NAME saofara_cli_borrow_mut_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/borrow_mut.sao
                    -DEXPECTED=0
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_array_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/arrays.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_struct_native
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/structs.sao
                    -DEXPECTED=42
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_exit_127
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/exit_127.sao
                    -DEXPECTED=127
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_native_exit_128
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/exit_128.sao
                    -DEXPECTED=128
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/run_native_exit.cmake
            )

            add_test(
                NAME saofara_cli_emit_object
                COMMAND ${CMAKE_COMMAND}
                    -DSAOFARA=$<TARGET_FILE:saofara>
                    -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/program.sao
                    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/saofara_cli_program.o
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/emit_object.cmake
            )
        endif()
    endif()

    message(STATUS
        "SAOFARA compiler tests configured."
    )
endif()

# Configuration summary
message(STATUS "SAOFARA version: ${PROJECT_VERSION}")
message(STATUS "C++ standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "LLVM enabled: ${SAOFARA_ENABLE_LLVM}")
message(STATUS "Tests enabled: ${SAOFARA_BUILD_TESTS}")
