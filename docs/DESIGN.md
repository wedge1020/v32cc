# v32cc: how it works

This is the map of the compiler: what the stages are, what the main data structures hold, the conventions the generated
code follows, and why a few unusual choices were made. The sources are about 16,000 lines of C99 (17 files in `src/`, and `inc/v32cc.h`; counted 2026-11-04), plus a C
library of about 7,600 lines in `libc/` that v32cc compiles with itself.

## 1. What it is for

Vircon32 is a fantasy console with a 32-bit word-addressed CPU: no bytes, no interrupts, no operating system, 4 M words
of RAM, a program in ROM. The stock tools (`compile`, `assemble`) define the language ("Vircon C") and the assembly. v32cc
has three jobs:

1. be a **drop-in alternative** to `compile`: the same dialect, the same ABI, the same stock headers, so that programs and
   libraries written for the stock tools work and interoperate;
2. accept **C beyond that dialect** (structs by value, unions, function pointers, initializers, `switch`,
   `_Static_assert`, ...), come with a C library, and compile separately (the extent is stated in `CONFORMANCE.md`);
3. be able to compile **itself**, so that the tool chain can run on the console (v32dos, v32nix).

The compiler writes assembly. It does not assemble or pack: that is `v32as` (or the stock `assemble`) and `packrom`.

## 2. The pipeline

```
 C source ──tokenize──▶ tokens ──preprocess──▶ tokens ──parse──▶ Program (Obj list, ASTs)
                                                                      │
              ┌───────────────── -c ───────────────┐                  │
              ▼                                    │                  ▼
        gen_function_text (per function)      write_object ◀── gen_function_text
              │                                                       
        .v32o  ──read_object──▶ Program ─┐                           
        .v32a  ──pull members──▶ Program ┤
        C source ───────────────────────┘
                                  │
                         link_programs: pick definitions, drop what is unreachable,
                         give every live object a label and every variable an address
                                  │
                     gen_image: generate any code not yet generated, resolve the
                     relocation markers, emit the start-up code, RAM names, ROM data
                                  │
                              program.asm  ──▶  v32as / assemble  ──▶  .vbin
```

| file | stage |
|---|---|
| `tokenize.c` | characters to tokens; `File`, `Token` (with the line/column and the macro it came from) |
| `preprocess.c` | `#include`, `#define` (object and function-like, with hidesets), conditionals, `#embed`, `#texture`/`#sound`, `#pragma once`, builtin macros |
| `parse_decl.c` | declarations, declarators, types of variables, attributes, function definitions, scopes, the top-level loop |
| `parse_expr.c`, `parse_grammar.c` | expression nodes (typed as they are built: `new_binary`, `new_cast`, ...) and the precedence-climbing grammar |
| `parse_init.c` | initializers: local ones become assignments, global ones become an *initializer image* (`InitCell`s) |
| `parse_stmt.c` | statements, `asm { ... }` blocks |
| `parse_atomic.c` | the `__atomic_*` / `__sync_*` builtins, expanded to expressions |
| `type.c` | the type constructors and predicates |
| `link.c` | symbol resolution, reachability, labels and addresses, relocation of generated code |
| `gen.c` | code generation, data emission, the start-up code |
| `objfile.c` | `.v32o` / `.v32a` reading and writing |
| `main.c` | command line and `--help`, driver, archive member selection (compiled four more times as the stage programs and the driver, see `STAGES.md`) |
| `stages.c` | which stage takes which option (`option_stages`), and the driver that runs the stages as processes |
| `lint.c` | the optional warnings `unused-variable`, `unused-function`, `uninitialized`, `missing-return` |
| `buildscript.c` | `Make.sh` / `Make.bat` / `Makefile` written next to the sources (`--build-scripts`) |
| `util.c` | strings, vectors, maps, diagnostics and the table of warning kinds |

## 3. The data model

* **Everything is a word.** `char`, `short`, `int`, `long`, `long long`, pointers and `float`/`double` are all one
  32-bit word. `sizeof` counts words, so `sizeof(int) == 1` and a pointer difference is a word difference. Arrays of
  `char` are arrays of words, which is why strings are `int*` in the stock headers. A plain `char` is a whole word and does not wrap (as in the stock compiler and as the
  libraries assume), but `signed char`, `unsigned char`, `short`, `unsigned short` and the fixed-width `int8_t`, `uint8_t`,
  `int16_t`, `uint16_t` of `<stdint.h>` keep their range: they are types with a `bits` field (`__int8`, `__int16` in the
  source), values stored in them are wrapped (`and`, and for the signed ones `xor`/`isub` to sign-extend), constants wrap
  when folded, and in expressions they promote to `int`, so `uint8_t a=1; a-2` is -1. They still occupy a whole word each.
* **Types** (`Type`): a kind, a size in words, a base/array length/members/parameters as the kind needs, and `const`/
  `volatile`/`unsigned` flags. Struct and union layouts are plain word offsets.
* **Objects** (`Obj`) are functions and variables, global or local, and also string literals and `embedded` files. A
  translation unit parses into a list of them (`Program`); linking works on the lists of all units.
* **Nodes** (`Node`) are the expression and statement tree. Expressions are typed when they are built (there is no
  separate typing pass); implicit conversions are explicit `ND_CAST` nodes.
* **Initializers** of globals are *images*: a list of cells (integer, float, or "the address of this object plus N"),
  not code. Small ones are turned into stores in the start-up function; larger ones become a ROM block that is copied
  with one `movs` instruction; read-only (`const`) data stays in ROM and is never copied.

### Null pointers

The stock compiler defines `NULL` as -1 and treats a pointer as true when it is not -1. The stock headers depend on
this (`misc.h`'s `malloc` begins with `if (!malloc_first_block)` where the variable was set to `NULL`). So v32cc does the
same by default: the integer constant 0 converted to a pointer *is* `NULL`, and a pointer is true when it differs from
`NULL`, whatever `--null` says `NULL` is. Uninitialised globals are zero, which is not -1; stock programs initialise their
pointers. ISO C wants `NULL == 0`, so `--hosted` (and v32nix) use `--null 0`, where everything degenerates to the usual
"non-zero is true".

## 4. The ABI (the stock one, so objects and headers agree)

* Registers `R0`..`R10` hold temporaries; `R0` returns values. **No register survives a call**: the caller saves the ones
  it still needs in its own frame, which is what makes hand-written `asm` blocks and the stock headers safe to call from
  anywhere, and what means a callee never saves anything.
* A frame is `push BP; mov BP, SP; isub SP, N`. Argument *i* is at `BP+2+i` (the caller stores it at `[SP+i]` before
  `call`), the return address at `BP+1`, locals at `BP-1` downwards, then temporaries and the outgoing-argument area.
* Structs and unions are passed and returned by address/copy in the argument area; a function that returns one gets a hidden
  first argument, a pointer to the caller's buffer. `...` arguments are simply the following words (`va_list` is an `int*`).
* Start-up code: `call __global_scope_initialization` (if any global needs a store), `call main`, `hlt`; a BIOS (`-b`) starts
  with the error vector. Names: functions `__function_NAME`, RAM variables `global_NAME` (assembler `%define`s for their
  address), constants `__const_NAME`, string literals `__literal_string_N`.
* `main(argc, argv)`: the start-up code passes nothing, so the parameters of the entry function are locals that
  `v32_main_args` fills in if the program defines it (a third parameter, `envp`, is filled in by `char **v32_main_envp(void)`, NULL without it); if it defines `v32_main_exit(status)` the start-up code calls that with
  `main`'s value instead of halting. (With `--hosted` the library provides `v32_main_exit`, so returning from `main` runs
  the `atexit` handlers.)

## 5. Code generation (`gen.c`)

A tree walker with a register stack: `gen_expr(n, r)` leaves the value of `n` in `Rr` and may use `R(r+1)`..`R10`. Values of
struct, union, array and function type are represented by their address.

* **Memory operands** are described by a `Mem` (frame slot, global + offset, register + offset) so that loads, stores and
  address computations share one path.
* **Registers and spilling**: `regs_needed` gives an upper bound, per node and cached, of the registers an expression uses from
  the one it is evaluated in. `gen_expr` compares it with what is left: if the subtree would run past `R10`, the registers that
  hold earlier results are saved in frame temporaries, the subtree is evaluated from `R0`, and the result is moved into place.
  A binary operation whose right operand does not fit parks the left value in a temporary instead and swaps the operands back
  with a pseudo-node (`ND_PREG`), which needs no more than the registers of one operation at a time. Calls spill the live
  registers around the call.
* **Conditions** (`gen_branch`) turn `&&`, `||`, `!` and comparisons directly into jumps; a pointer condition compares with
  `NULL`; floats go through `cfb`.
* **`switch`** uses a comparison chain, or, for five or more dense cases, a table of code addresses placed inline after the
  indirect `jmp`, so that function-local labels are in scope.
* **Unsigned** arithmetic: the CPU is signed. Division and modulo call a small shared routine (`__v32cc_udivmod`),
  comparisons flip the sign bit, shifts are logical; conversions to and from float compensate above 2^31.
* **Inline assembly**: `asm { "text" ... }`. `{x}` is replaced by the operand for variable `x` (`[BP-3]`, `[global_x]`),
  `{&f}` by the label of a global or function, and `mov Rn, {&local}` by `lea Rn, [BP+off]`.
* **Floats** are 32-bit; float instructions take literals as values to convert, so float constants go through a register
  (`mov` copies bits). Division by zero traps on this CPU, so nothing in the compiler or the library does it.
* `naked` functions get no prologue/epilogue.

### Two assembly dialects

`--standard` writes only what the stock `assemble` reads: global labels (made unique per unit with a suffix),
`label` operands only. The default (*enhanced*) writes for `v32as`: function-local `.labels`, and `label+N` operands, which
let constant-offset accesses to ROM data take one instruction and let `const` initializers hold `&table[1]`. Both give
identical programs. The choice is made when code is generated, recorded in objects (an enhanced object cannot be linked
into a `--standard` program), and the choice of an `extern`'s ROM/RAM class (see below) is only needed in `--standard`.

## 6. Linking and separate compilation

The surprising choice: **the linker is v32cc itself, and it links assembly text**, not binaries. The reasons are that the
stock assembler has no relocations, and that what is linked needs the compiler's knowledge: dead code removal, RAM layout and
ROM placement (const data lives in the cartridge, RAM data in a layout chosen at link time), and the C-level check that
declarations agree.

* **Code is generated with markers.** A function's assembly is produced as soon as it is parsed (`gen_function_text`) and
  contains markers (`\x01 KIND KEY [+OFF] \x02`) wherever it refers to something whose final label or address is decided by
  the link: a function (`F`), read-only data (`R`), a RAM operand (`M`), or the suffix that keeps local labels of different
  units apart (`U`). `relocate_text` (in `link.c`) resolves them at the end. This is also why separate compilation costs
  nothing at run time: a whole-program build and a link of objects give the same assembly.
* **Objects (`.v32o`)** store the generated text of every function with the list of symbols it refers to, the sizes and
  initializer images of the variables, string literals, embedded files, and the `#texture`/`#sound` lists
  (`docs/OBJECT-FORMAT.md`).
* **Archives (`.v32a`)** hold objects; a member is used only if it defines a symbol that is needed and not yet defined, so a
  library can carry alternatives and unused members cost nothing.
* **Link** (`link_programs`): pass 1 gives every unit a number and finds the one definition of each external name (the same
  header definition seen by several units is one; tentative definitions merge; two strong definitions are an error with the
  file and line). Pass 2 marks what is reachable from the entry point, `-k` names and `used` functions, following the `refs`
  lists. Pass 3 assigns labels and RAM addresses to the live objects, in order. Then `gen_image` emits the start-up code,
  the functions (generating any not yet generated, relocating all), the RAM `%define`s, and the ROM data.
* **ROM or RAM for an `extern`?** In `--standard` code a ROM object and a RAM object are accessed differently (no
  `label+N`), but an `extern` declaration does not say which the definition is. So the declaration decides (`const` means ROM)
  and the link checks it (`'table' is read-only data but 'main' treats it as writable`). The enhanced syntax does not care.

## 7. Headers and libraries

* `inc/`: the freestanding headers of the compiler (`stdint.h`, `stdarg.h`, `limits.h`, `stdatomic.h`, ...).
* `inc/vircon32/`: the stock Vircon32 headers (`video.h`, `string.h`, `misc.h`, ...), unmodified, on the default path.
  They are not ISO C (`strcpy` returns nothing, `exit()` takes no argument).
* `inc/hosted/` and `libc/`: a **C library** for `--hosted`. It is written in C and compiled by v32cc into archives
  (`bin/lib/libc.v32a`, and `libc-std.v32a` for `--standard`; `libc-v32nix.v32a` and `libc-v32nix-std.v32a` for programs run by
  the v32nix kernel, see `inc/hosted/README.md`), so only what a program uses is linked. The environment is what a
  console has: no terminal and no files. `stdout` goes through a hook (`v32_set_stdout`), files are in memory (`fopen`,
  plus `v32_file_add`/`v32_file_data` for the host side), `malloc` manages a region of RAM (1 M to 3.75 M words by default;
  the stock `misc.h` stops at 3 M), `printf` converts floats exactly (a small decimal bignum), and the math functions use the console's
  instructions (`sin`, `acos`, `atan2`, `pow`, `log`, `flr`, ...).
* `--hosted` also means `--null 0`, headers before the stock ones, `libc.v32a` linked, and `v32_main_exit` kept.

## 8. Testing

* `tests/c`: self-checking programs (each `CHECK` counts; RAM[0] is the number of failures) run on `tools/vrun`, the
  emulator core of the stock tools. Each is built whole-program and from objects, in both assembly dialects, and (optionally)
  as a cartridge in `v32sim`.
* `tests/stock`, `tests/difftest.py`: stock-dialect programs compiled by the stock `compile` and by v32cc must leave
  identical RAM. The stock compiler's own test suite is run by `make realcheck` (`tests/realcheck.py`), v32cc in its
  `compile` drop-in mode: 32 of the 36 programs both build are identical on 2026-11-25; `tests/realcheck_expect.txt` gives
  the reason for every other outcome, none is a miscompilation.
* `tests/linkerr.py`: diagnostics at link time, the ROM definition output.
* `tools/nixcheck.py`: builds the whole v32nix operating system with v32cc alone and runs its tests.
* `tests/selfhost.py`: **self-hosting**. v32cc is compiled by v32cc (`--hosted`) into a program for the console, which runs
  on the emulator and compiles C files (the compiler's own sources, with all the headers they include, held in the
  in-memory file system); the objects it writes must be byte-identical to those of the host build.

## 9. Decisions worth remembering

* The compiler writes assembly and links text, because the stock assembler cannot relocate and because link-time knowledge is
  needed anyway. The assembler's own objects (`v32as -C`, `v32ld`) are for hand-written assembly modules.
* Types are assigned at construction; there is no separate pass. This keeps the parser simple and is why most conversions are
  visible in the tree.
* Optimisation is not done here: peephole work on the generated assembly belongs in `v32opt`. The code generator aims at
  simple, correct and fairly compact code (immediates, jump tables, `label+N` operands).
* Warnings have kinds (`util.c`): each can be on or off and an error or not, so a build can fail on the dangerous ones only.
* `--yield-points` is done in the code generator (`gen_yield_point`), from facts the parser records (`fn->yield_pts`, the label
  nodes that backward `goto`s jump to), so the checks are in the objects and a link needs nothing special but the two symbols.
