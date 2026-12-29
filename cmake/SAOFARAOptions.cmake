# Compiler and build options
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
