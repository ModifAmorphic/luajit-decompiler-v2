cmake_minimum_required(VERSION 3.16)
project(luajit-decompiler-v2 LANGUAGES CXX)

# Require C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Collect source files
set(SOURCES
    main.cpp
    platform/platform.cpp
    ast/ast.cpp
    bytecode/bytecode.cpp
    bytecode/prototype.cpp
    lua/lua.cpp
)

# Create executable
add_executable(${PROJECT_NAME} ${SOURCES})

# Include directories
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# MSVC-specific settings
if(MSVC)
    # /J: Make char unsigned by default (required by main.h)
    target_compile_options(${PROJECT_NAME} PRIVATE /J)
    
    # Link shlwapi library (Windows path utilities)
    target_link_libraries(${PROJECT_NAME} PRIVATE shlwapi)
endif()

# GCC/Clang settings (make char unsigned, required by main.h)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE -funsigned-char)
endif()

# MinGW settings (for cross-compilation or MinGW-w64 on Windows)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE shlwapi)
endif()

# POSIX (Linux/macOS) settings
if(UNIX AND NOT APPLE)
    # Linux: link with dl for executable path detection
    target_link_libraries(${PROJECT_NAME} PRIVATE dl)
endif()

# Set output name without version suffix
set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "luajit-decompiler-v2"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
