
cmake_minimum_required(VERSION 3.20)

project(SAOFARA
    VERSION 0.1.0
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

# Shared compiler configuration
add_library(saofara_options INTERFACE)

if(MSVC)
    target_compile_options(saofara_options INTERFACE
        /W4
        /permissive-
    )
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

# Compiler executable
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
    add_executable(saofara
        src/main.cpp
    )

    target_link_libraries(saofara
        PRIVATE saofara_runtime saofara_ast_printer saofara_ir
    )
else()
    message(STATUS
        "SAOFARA compiler entry point not created yet."
    )
endif()

# LLVM integration
if(SAOFARA_ENABLE_LLVM)
    message(FATAL_ERROR
        "LLVM integration is not implemented yet."
    )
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
