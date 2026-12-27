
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

# Compiler executable
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
    add_executable(saofara
        src/main.cpp
    )

    target_link_libraries(saofara
        PRIVATE saofara_lexer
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
    endif()

    message(STATUS
        "SAOFARA lexer tests configured."
    )
endif()

# Configuration summary
message(STATUS "SAOFARA version: ${PROJECT_VERSION}")
message(STATUS "C++ standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "LLVM enabled: ${SAOFARA_ENABLE_LLVM}")
message(STATUS "Tests enabled: ${SAOFARA_BUILD_TESTS}")
