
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

# Modular build configuration
include(CTest)
include(cmake/SAOFARAOptions.cmake)
include(cmake/SAOFARATargets.cmake)
include(cmake/SAOFARATests.cmake)
