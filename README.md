# LuaJIT Decompiler v2

A tool for decompiling [LuaJIT](https://luajit.org/) bytecode back into readable Lua source code. This is a fork of [marsinator358/luajit-decompiler-v2](https://github.com/marsinator358/luajit-decompiler-v2) — credit to the original author for the decompilation engine and bytecode processing logic.

## Features

- Decompile LuaJIT bytecode files (`.bc`, `.luac`, etc.) into `.lua` source
- Full support for `goto` statements
- Handles stripped bytecode — recovers locals and upvalues even when debug info is removed
- Batch processing — pass a single file or an entire directory tree
- Filter by file extension when processing directories
- Optional diff-minimizing output formatting
- Cross-platform: Windows and Linux
- CMake-based build with MinGW cross-compilation support

## Building

### Linux (native)

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

The executable will be at `build/bin/luajit-decompiler-v2`.

### Windows (cross-compile from Linux with MinGW-w64)

```bash
mkdir build-win && cd build-win
cmake .. -DCMAKE_TOOLCHAIN_FILE=../cmake/x86_64-w64-mingw32.cmake
cmake --build .
```

The executable will be at `build-win/bin/luajit-decompiler-v2.exe`.

### Windows (native with MSVC)

Open the project in Visual Studio or build from a Developer Command Prompt:

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

MSVC will automatically use the `/J` flag (unsigned char) and link the required Windows libraries.

## Usage

```
luajit-decompiler-v2 INPUT_PATH [options]
```

`INPUT_PATH` can be a single LuaJIT bytecode file or a directory. When a directory is given, all bytecode files within it are decompiled recursively.

### Options

| Short | Long | Description |
|-------|------|-------------|
| `-h`, `-?` | `--help` | Show usage and options |
| `-o` | `--output <path>` | Override the default output directory |
| `-e` | `--extension <ext>` | Only decompile files with the specified extension |
| `-s` | `--silent_assertions` | Suppress error pop-ups and auto-skip files that fail |
| `-f` | `--force_overwrite` | Overwrite existing output files without prompting |
| `-i` | `--ignore_debug_info` | Ignore bytecode debug info during decompilation |
| `-m` | `--minimize_diffs` | Optimize output formatting to minimize diffs |
| `-u` | `--unrestricted_ascii` | Disable default UTF-8 encoding and string restrictions |

### Examples

Decompile a single file:
```bash
luajit-decompiler-v2 myfile.bc
```

Decompile all `.bc` files in a directory:
```bash
luajit-decompiler-v2 ./bytecode/ -e .bc
```

Decompile to a specific output directory:
```bash
luajit-decompiler-v2 ./bytecode/ -o ./decompiled/
```

By default, decompiled `.lua` files are placed in an `output` directory next to the executable.

## TODO

- Bytecode big-endian support
- Improved decompilation logic for conditional assignments