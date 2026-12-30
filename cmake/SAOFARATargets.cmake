# Library, executable and fuzzing targets
# CLI argument parsing library
add_library(saofara_cli STATIC
    src/cli/options.cpp
    src/cli/commands.cpp
    src/cli/command_handlers.cpp
    src/cli/command_frontend.cpp
    src/cli/command_machine.cpp
    src/cli/command_diagnostics.cpp
    src/cli/command_native.cpp
)

target_include_directories(saofara_cli
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_definitions(saofara_cli
    PRIVATE SAOFARA_PROJECT_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(saofara_cli
    PUBLIC saofara_options
)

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
    src/sema/semantic_analyzer_declarations.cpp
    src/sema/semantic_analyzer_expressions.cpp
    src/sema/semantic_analyzer_literals.cpp
    src/sema/semantic_analyzer_patterns.cpp
    src/sema/semantic_analyzer_scopes.cpp
    src/sema/semantic_analyzer_ownership.cpp
    src/sema/semantic_analyzer_types.cpp
    src/sema/semantic_analyzer_constants.cpp
    src/sema/semantic_analyzer_aggregates.cpp
    src/sema/semantic_analyzer_operators.cpp
    src/sema/semantic_analyzer_statements.cpp
)

target_link_libraries(saofara_sema
    PUBLIC saofara_parser
)

# Reference runtime library
add_library(saofara_runtime STATIC
    src/runtime/interpreter.cpp
    src/runtime/io_host.cpp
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

# The CLI dispatcher uses the compiler services directly. Keep their static
# link dependencies on the CLI target so they are linked after its objects.
target_link_libraries(saofara_cli
    PRIVATE
        saofara_runtime
        saofara_ast_printer
        saofara_ir
        saofara_verify
        saofara_protocol
)

# Compiler executable
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
    add_executable(saofara
        src/main.cpp
    )

    target_link_libraries(saofara
        PRIVATE saofara_cli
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

if(UNIX)
    target_sources(saofara_sandbox
        PRIVATE src/backend/sandbox_unix.cpp
    )
endif()

if(WIN32)
    target_sources(saofara_sandbox
        PRIVATE src/backend/sandbox_windows.cpp
    )
endif()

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
        PUBLIC saofara_ir
        PRIVATE saofara_sandbox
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

    if(TARGET saofara_cli)
        target_link_libraries(saofara_cli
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
