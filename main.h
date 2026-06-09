/*
Requirements:
  C++20 Compiler
  Default char must be unsigned (use /J on MSVC or -funsigned-char on GCC/Clang)

Cross-platform: Windows (MSVC/MinGW) and Linux (GCC/Clang)
*/

#include "platform/platform.h"

// Verify char is unsigned - critical for bytecode processing
#if !(__CHAR_UNSIGNED__ || defined(_CHAR_UNSIGNED))
    #ifndef PLATFORM_WINDOWS
        #warning "char is signed! Compiler flag for unsigned char may be missing (-funsigned-char)"
    #endif
#endif

#ifdef PLATFORM_WINDOWS
    #pragma comment(linker, "/stack:268435456")
    #pragma comment(lib, "shlwapi.lib")
#endif

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef PLATFORM_WINDOWS
    #include <conio.h>
#else
    #include <unistd.h>
#endif

#define DEBUG_INFO __FUNCTION__, __FILE__, __LINE__

constexpr char PROGRAM_NAME[] = "LuaJIT Decompiler v2";
constexpr uint64_t DOUBLE_SIGN = 0x8000000000000000;
constexpr uint64_t DOUBLE_EXPONENT = 0x7FF0000000000000;
constexpr uint64_t DOUBLE_FRACTION = 0x000FFFFFFFFFFFFF;
constexpr uint64_t DOUBLE_SPECIAL = DOUBLE_EXPONENT;
constexpr uint64_t DOUBLE_NEGATIVE_ZERO = DOUBLE_SIGN;

void print(const std::string& message);
//std::string input();
void print_progress_bar(const double& progress = 0, const double& total = 100);
void erase_progress_bar();
void assert(const bool& assertion, const std::string& message, const std::string& filePath, const std::string& function, const std::string& source, const uint32_t& line);
std::string byte_to_string(const uint8_t& byte);

class Bytecode;
class Ast;
class Lua;

#include "bytecode/bytecode.h"
#include "ast/ast.h"
#include "lua/lua.h"
