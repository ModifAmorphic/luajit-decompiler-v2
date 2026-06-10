# TODO — luajit-decompiler-v2

Outstanding items verified against source code. Neither item from the original README TODO section has been implemented.

---

## 0. Build & Test Workflow

### Prerequisites

- **CMake 3.16+** and a C++20 compiler (GCC, Clang, or MSVC)
- **LuaJIT** — needed to compile `.lua` → bytecode for test inputs (`luajit -b`)

### Build (Manual)

```bash
mkdir -p build && cd build
cmake ..
cmake --build .
```

Executable: `build/bin/luajit-decompiler-v2`

### Run

```bash
# Single file
./build/bin/luajit-decompiler-v2 myfile.bc

# Directory of bytecode files (auto-skip errors, force overwrite)
./build/bin/luajit-decompiler-v2 ./bytecode/ -e .bc -s -f

# Custom output directory
./build/bin/luajit-decompiler-v2 myfile.bc -o ./output/ -f
```

Default output goes to `build/bin/output/`.

### Generate Test Bytecode

```bash
luajit -b myfile.lua myfile.bc
```

### Testing (Manual)

The testing loop is: **write Lua → compile with `luajit -b` → decompile → compare output to original source**. No automated test suite exists.

**Big-endian testing** requires either:
- Hex-editing a bytecode file to set the `BC_F_BE` flag and reversing all multi-byte values
- Obtaining bytecode compiled on a big-endian system

**Conditional assignment testing** — create Lua scripts that exercise specific patterns (ternary `cond and a or b`, compound loop conditions, single-use variables, if-chain/elseif), compile to bytecode, decompile, and compare output quality.

### CI / GitHub Workflow (Future)

Once the manual build and test process is validated, the next step is automating it with a GitHub Actions workflow:

- **Build job:** Build the project on `ubuntu-latest` (and optionally `windows-latest`) using CMake
- **Test job:** Compile a set of Lua test fixtures to bytecode with LuaJIT, run the decompiler, and diff the output against expected results
- **Triggers:** On push/PR to `main`
- **Artifacts:** Upload the built executable as a workflow artifact

This would be implemented in `.github/workflows/ci.yml` once the manual workflow is stable.

---

## 1. Bytecode Big-Endian Support

### Current State

The decompiler **hard-rejects** big-endian bytecode files at `bytecode/bytecode.cpp:35`:

```cpp
assert(!(header.flags & BC_F_BE), "Big endian support not implemented", filePath, DEBUG_INFO); //TODO
```

The `BC_F_BE` flag is defined in `bytecode/constants.h:4` (`= 0x01`) and recognized during header parsing, but only used to abort. No byte-swapping infrastructure exists anywhere in the codebase.

All multi-byte reads in `bytecode/prototype.cpp` assemble values in little-endian order (low byte first). ULEB128 reads are endianness-agnostic since they process single bytes.

### Implementation Plan

#### Step 1: Store big-endian flag in header (`bytecode/bytecode.h`)

Add an `isBigEndian` field to the `Header` struct so downstream code can query it:

```cpp
struct Header {
    uint8_t version;
    uint8_t flags;
    bool isBigEndian = false; // NEW
    bool hasDebugInfo = false;
    uint32_t firstLine;
    uint32_t lineCount;
    std::string chunkname;
};
```

#### Step 2: Remove hard assert, set flag (`bytecode/bytecode.cpp:35`)

Replace:
```cpp
assert(!(header.flags & BC_F_BE), "Big endian support not implemented", filePath, DEBUG_INFO); //TODO
```
With:
```cpp
header.isBigEndian = (header.flags & BC_F_BE) != 0;
```

#### Step 3: Add endian-aware read helpers (`bytecode/prototype.cpp`)

Add helper methods to `Prototype` that conditionally swap byte order based on `bytecode.header.isBigEndian`. The prototype already has access to `bytecode` as a const reference.

For 16-bit reads (used in instructions and upvalues):
```cpp
uint16_t Prototype::get_next_uint16() {
    uint8_t lo = get_next_byte();
    uint8_t hi = get_next_byte();
    return bytecode.header.isBigEndian ? (uint16_t)(hi << 8 | lo) : (uint16_t)(lo | hi << 8);
}
```

For 32-bit reads (used in debug line maps):
```cpp
uint32_t Prototype::get_next_uint32() {
    uint8_t b0 = get_next_byte();
    uint8_t b1 = get_next_byte();
    uint8_t b2 = get_next_byte();
    uint8_t b3 = get_next_byte();
    return bytecode.header.isBigEndian
        ? (uint32_t)(b3 | b2 << 8 | b1 << 16 | b0 << 24)
        : (uint32_t)(b0 | b1 << 8 | b2 << 16 | b3 << 24);
}
```

#### Step 4: Replace inline multi-byte assembly with helpers

Affected locations in `bytecode/prototype.cpp`:

| Line(s) | Function | Current Code | Replace With |
|----------|----------|-------------|--------------|
| 66-68 | `read_instructions()` | `d = get_next_byte(); d \|= (uint16_t)get_next_byte() << 8;` | `d = get_next_uint16();` |
| 74-75 | `read_upvalues()` | `upvalues[i] = get_next_byte(); upvalues[i] \|= (uint16_t)get_next_byte() << 8;` | `upvalues[i] = get_next_uint16();` |
| 147 | `read_debug_info()` | Single byte read (lineCount < 256) | No change needed |
| 151-152 | `read_debug_info()` | Two-byte line read | `get_next_uint16()` |
| 155-159 | `read_debug_info()` | Four-byte line read | `get_next_uint32()` |
| 265-266 | `get_table_constant()` | `number = get_uleb128(); number \|= (uint64_t)get_uleb128() << 32;` | ULEB128 is endian-agnostic — no change |

#### Step 5: Test with big-endian bytecode

- Create or obtain a LuaJIT bytecode file compiled on a big-endian platform (or manually flip the header bytes and set `BC_F_BE`)
- Verify all prototype data is read correctly
- Verify decompiled output matches expected Lua source

### Risk Assessment

- **Complexity:** Medium
- **Risk:** Low — changes are isolated to `bytecode/` module
- **Note:** LuaJIT itself only runs on little-endian architectures natively, so big-endian bytecode is rare. This would primarily benefit edge cases where bytecode was serialized/transformed.

---

## 2. Improved Decompilation Logic for Conditional Assignments

### Current State

There are **4 `//TODO` comments** in `ast/ast.cpp`, all related to incomplete conditional assignment optimization:

---

### TODO #1 — `ast/ast.cpp:375` — Loop-condition pattern matching

**Function:** `build_loops()` — `BC_OP_LOOP` case

**Current Code:**
```cpp
if (function.block[i]->block.size()
    //TODO
    && function.block[i]->block.back()->type == AST_STATEMENT_CONDITION
    && function.is_valid_label(function.block[i]->instruction.label)
    && breakTarget != function.block[i]->instruction.id) {
```

**Problem:** When building `LOOP` statements, the code checks if the last statement in the loop body is a condition (to potentially create a `while`/`repeat-until` pattern). However:
- It only examines the **last** condition, potentially missing earlier patterns
- It doesn't handle compound conditions (multiple conditions combining into one loop exit)
- Some valid loop patterns fall through without optimization

**Proposed Improvement:**

1. Iterate through all trailing conditions in the loop body, not just the last one
2. Detect patterns where multiple conditions combine into a single break:
   ```
   -- Current output:
   while true do
       if not cond1 then break end
       if not cond2 then break end
       ...
   end
   
   -- Improved output:
   while cond1 and cond2 do
       ...
   end
   ```
3. Handle the case where the condition is at the loop start (→ `while`) vs. at the end (→ `repeat-until`)

**Complexity:** Medium-High  
**Files:** `ast/ast.cpp`

---

### TODO #2 — `ast/ast.cpp:1977` — Slot elimination for single-use variables

**Function:** `eliminate_slots()` — `AST_VARIABLE_SLOT` case

**Current Code:**
```cpp
} else {
    if ((*block[i]->assignment.variables.back().slotScope)->usages == 1
        && (i == block.size() - 1
            || block[i + 1]->type != AST_STATEMENT_DECLARATION))
        break;
    //TODO
}
```

**Problem:** When a slot variable has exactly 1 usage but isn't at the end of the block or before a declaration, the code breaks out of the optimization without doing anything. The variable could potentially be inlined into its single usage point, but the code doesn't attempt it.

**Proposed Improvement:**

1. When `usages == 1` and the variable isn't at the block boundary, find the single usage location
2. Check if the expression can be safely inlined (no side effects, no dependency ordering issues)
3. Replace the usage with the assignment expression and remove the intermediate variable
4. Handle conditional contexts specifically — when the single usage is in an `ISTC`/`ISFC` test-and-copy instruction:
   ```lua
   -- Current output:
   local x = expr
   if x then ... end
   
   -- Improved output:
   if expr then ... end
   ```

**Complexity:** Medium  
**Files:** `ast/ast.cpp`

---

### TODO #3 — `ast/ast.cpp:2478` — Conditional assignment → goto conversion

**Function:** `eliminate_conditions()` — `AST_STATEMENT_ASSIGNMENT` case

**Current Code:**
```cpp
if (i
    && block[i]->instruction.type == Bytecode::BC_OP_JMP
    && block[i]->assignment.expressions.back()->type == AST_EXPRESSION_CONSTANT
    && block[i]->assignment.expressions.back()->constant->type == AST_CONSTANT_FALSE
    && !function.is_valid_label(block[i]->instruction.label)
    && block[i - 1]->type == AST_STATEMENT_ASSIGNMENT
    && block[i - 1]->assignment.variables.size() == 1
    && block[i - 1]->assignment.variables.back().type == AST_VARIABLE_SLOT
    && block[i - 1]->assignment.expressions.size() == 1
    && get_constant_type(block[i - 1]->assignment.expressions.back())) {
    //TODO
    function.remove_jump(block[i]->instruction.id, block[i]->instruction.target);
    block[i]->assignment.expressions.clear();
    block[i]->type = AST_STATEMENT_GOTO;
```

**Problem:** This detects the pattern: `assignment of a constant → jump-if-false`. Instead of recognizing this as a conditional assignment (e.g., a ternary-like expression), it converts the assignment to a goto, producing less readable output.

**Proposed Improvement:**

1. Recognize the Lua ternary idiom pattern (`cond and a or b`):
   ```lua
   -- Bytecode pattern:
   --   ISTC slot cond_value   (if cond, copy to slot)
   --   JMP skip
   --   MOV slot alt_value
   --   skip: ...
   
   -- Current output:
   if cond then
       x = cond_value
   else
       x = alt_value
   end
   
   -- Improved output:
   local x = cond and cond_value or alt_value
   ```

2. Recognize simple conditional assignments:
   ```lua
   -- Current:
   if cond then
       x = value
   end
   
   -- Improved (when appropriate):
   x = cond and value
   ```

3. Only apply when the pattern is safe (no side effects, correct truthiness semantics — note: `cond and false or nil` ≠ `cond and nil` in Lua)

**Complexity:** High  
**Files:** `ast/ast.cpp`

---

### TODO #4 — `ast/ast.cpp:2959` — Block cleanup improvements

**Function:** `clean_up_block()`

**Current Code:**
```cpp
void Ast::clean_up_block(Function& function, std::vector<Statement*>& block, uint32_t& variableCounter, uint32_t& iteratorCounter, BlockInfo* const& previousBlock) {
    //TODO
    BlockInfo blockInfo = { .block = block, .previousBlock = previousBlock };
```

**Problem:** The `clean_up_block` function handles post-processing optimizations (loop → `while`/`repeat` conversion, removing redundant gotos, etc.). The TODO suggests the overall cleanup strategy needs enhancement.

**Proposed Improvements:**

1. **Dead code elimination:** Remove unreachable statements after `return` or `break`:
   ```lua
   -- Current output:
   if cond then
       return x
       y = 1  -- dead code
   end
   
   -- Improved output:
   if cond then
       return x
   end
   ```

2. **If-chain → elseif conversion:** Merge sequential `if` blocks with the same target into `elseif` chains:
   ```lua
   -- Current output:
   if cond1 then
       ...
   end
   if cond2 then
       ...
   end
   
   -- Improved output:
   if cond1 then
       ...
   elseif cond2 then
       ...
   end
   ```

3. **Early return pattern:** Convert `if x then return end` → guard clause style when appropriate

4. **Redundant variable removal:** Remove variables that are assigned but only used once immediately after, inlining the expression

**Complexity:** Medium  
**Files:** `ast/ast.cpp`

---

### Implementation Order (Recommended)

1. **TODO #2** (slot elimination) — Most self-contained, lowest risk, directly improves output quality
2. **TODO #1** (loop conditions) — Medium scope, well-bounded changes
3. **TODO #4** (block cleanup) — Broader scope but straightforward optimizations
4. **TODO #3** (conditional assignment) — Highest complexity, requires careful handling of Lua truthiness semantics
5. **Big-endian support** — Independent of the above, can be done in parallel

### Testing Strategy

For all TODO items:
- Test against existing LuaJIT bytecode files to ensure no regressions
- Create targeted test cases for each pattern being improved
- Compare decompiled output against original source for correctness
- Pay special attention to edge cases: nested conditions, `repeat-until` with complex conditions, `and`/`or` short-circuit semantics