# v32cc: status and to-do

The current state of the project. The dated history is in [CHANGES.md](CHANGES.md); how the compiler works is in
[docs/DESIGN.md](docs/DESIGN.md). The version string is `20261124-dev` (`inc/v32cc.h`).

## Status

* **Front end:** the stock Vircon dialect, C constructs beyond it, GNU extensions (statement expressions, `__attribute__`s,
  range designators, K&R function definitions) and `#embed`.
* **Back end and link:** stock-ABI code generation; whole-program linking with dead-code removal; separate compilation (`-c`,
  `.v32o`, `--archive` into `.v32a`; docs/OBJECT-FORMAT.md); `--asm-syntax` enhanced (default: `v32as` `.local` labels and
  `label+N`) or `--standard` (the stock `assemble`); link errors with file and line; jump tables for dense `switch`es; unsigned
  and float conversions; register spilling for any expression.
* **Options and conventions:** warning kinds (`--warn-error=kind`, `-Wkind`, `-Wno-kind`, `--list-warnings`);
  `--yield-points[=N]`; attributes `naked`, `used`, `no_yield`, `noreturn`, `address(N)` take effect (`noinline` is accepted);
  `asm { {sym} {&sym} }` operands; `__builtin_frame_address` / `__builtin_return_address` (level 0); `main(argc, argv)` via
  `v32_main_args` and `v32_main_exit`; ROM `const` data; `#texture` / `#sound` with `--rom-xml`; `-g` (docs/DEBUG.md); `-O1` and up
  and `--emit-hints` (hints for `v32opt`, which does the optimizing: docs/HINTS.md); build scripts (`--build-scripts`, which use
  `v32opt` when it is on the PATH and write `bin/NAMEOpt.v32` as well).
* **Headers and C library:** the stock Vircon32 headers ship unmodified in `inc/vircon32` (default include path, BSD 3-clause);
  pointers follow the stock null convention (`NULL` is -1, a pointer is true when it is not `NULL`; `--null 0`, and `--hosted`,
  use 0). `--hosted` selects the C library in `libc/` and `inc/hosted/`, built by v32cc itself by `make` into `bin/lib/libc*.v32a`:
  string, ctype, stdlib (next-fit `malloc`, `strtod`, `qsort`), stdio (memory files, stdout/stdin hooks, exact float `printf`,
  `scanf`), math, time, setjmp, assert, errno; for programs on the console the `v32term` terminal with gamepad and on-screen
  keyboard (`v32_stdio_terminal()`), curses, and memory-card files behind stdio (`v32_card_use`); and a POSIX layer for Molay's
  programs (docs/POSIX.md, `examples/molay`, `tests/molay.py`), with v32nix's FIFOs, locks, sockets and threads (`<pthread.h>`, `errno` per thread). Two flavours: `libc*.v32a` for the bare console and
  `libc-v32nix*.v32a` (`--hosted-libc=v32nix`) for programs run by the v32nix kernel. A statement of what the language and the library
  cover is in docs/CONFORMANCE.md.
* **Self-hosting:** v32cc built by v32cc runs on the console and compiles its own sources to byte-identical objects, and
  links them with the C library (`tests/selfhost.py`; `--link` for the link too). All 17 files of `src/` pass (checked
  2026-11-25).
* **Stages:** `make stages` builds `v32cpp`, `v32cc1` and `v32ld` from the same sources and `make driver` builds
  `bin/v32cc-driver`, which runs them as processes; pipe objects are byte-identical to direct ones (`make stagetest`, part of
  `make check`). The stages are streaming and region-based; figures in docs/MEMORY.md.
* **Tests:** self-checking programs in `tests/c` (and `sep_link`, `multi_link`) built whole-program, separately, in both assembly
  syntaxes and optionally as cartridges (`tests/run.py`); stock-dialect differential tests (`tests/stock`, `tests/difftest.py`)
  and the stock compiler's own tests (30 of 34 identical, re-run 2026-11-25; the four differences: `ArrayPositions` assigns to
  `(B += 17)` and `StructTest` compares structs with `==`, invalid C that v32cc rejects; `Const` puts a `const` global in ROM, not
  RAM; `FunctionPointersArray` stores function addresses in RAM, which differ because the code is laid out differently); `tests/linkerr.py`; `tools/nixcheck.py` (builds v32nix with v32cc alone). `make check` is the cheap subset and needs
  no assembler or console.

## Known limits

* Every type is one 32-bit word (`sizeof(char) == sizeof(int) == sizeof(long long) == sizeof(double) == 1`). `long long` is 32 bits
  (warning kind `long-long`); `double` and `long double` are 32-bit floats.
* A plain `char` is a whole word and does not wrap. `signed char`, `unsigned char`, `short`, `unsigned short` and `int8_t`..`uint16_t`
  wrap and sign-extend as 8 and 16 bit integers, but still take a word each.
* RAM is assumed zeroed at start-up. Division by zero traps on the CPU (infinity and NaN are made from bits).
* Not supported (the compiler says so): file-scope `asm` (`src/parse_decl.c`), computed goto and label addresses `&&label`
  (`src/parse_stmt.c`, `src/parse_grammar.c`). `_Alignas` is checked and ignored (`src/parse_decl.c`): every object is a whole
  number of words. Unknown `#embed` parameters and unknown `__atomic_*` builtins are errors.
* The staged driver (`bin/v32cc-driver`) passes `-O...` options to every stage, so `-Os` is rejected by the first stage rather
  than ignored.
* Threads: the library is not checked against a real v32nix kernel here (only on a fake kernel, `tests/c/t_libc_thread.c`);
  `strtok`, `localtime`/`gmtime`, `rand`, `getenv`/`setenv` keep unprotected static state.
* `--build-scripts` is refused by the staged driver (the scripts would name `v32ld`, not `v32cc`).

## To do (in rough order of value)

* A v32cc1 that does less per declaration (docs/MEMORY.md, "What is left": no `Obj` for an unused prototype, smaller `Type`,
  `Token` and `Node`, a binary `.v32o`).
* Real 64-bit `long long`; truncating plain `char` (it is a whole word on purpose).
* Computed goto, file-scope `asm`.
* `#title` / `#version` are not stored in `.v32o` objects: a link of separately compiled objects writes the output name as
  the title and 1.0 as the version in `--rom-xml` (give the source holding them to the link, or build in one step). Carry
  them in the object format.
* Nothing checks that the globals fit in the console's RAM; `--data-base` and `--null` take their number with `atoi`
  (garbage is 0).
* Peephole optimisation belongs in the separate `v32opt` tool; v32cc only tells it what it knows (docs/HINTS.md).
* `<v32arena.h>` (experimental, docs/ARENA.md; `tests/c/t_libc_arena.c` passes under `vrun` in all four builds since
  2026-11-25): settle the open questions there
  (growth by chunks, link-time `malloc` replacement). v32lua's FFI answers are in docs/TOOLS.md; `--ffi-c-heap=` is done.

## Decisions

* No `--origin` option: the load address is the assembler's business (`v32as -O`); v32cc's output does not depend on it
  (v32nix's proposal P-C5, declined).
* The linker is v32cc itself and links assembly text, not binaries (docs/DESIGN.md, section 6).
* Threads (v32nix VI-11): one recursive lock per `FILE` plus one for the table of files, not the single stdio lock the proposal
  asked for, so a thread waiting in `fgets(stdin)` does not stop another thread's `printf`; curses holds its lock only while it
  writes to the terminal (not while `getch` waits). The C library itself is compiled without `--yield-points`: inside it a thread
  loses the CPU only in a system call that waits.

## Tools the tests use

`assemble` and `compile` (stock, ComputerSoftware/DevelopmentTools; `SDL.h` is only used for the base path, a 5-line stub header
builds them; build only the files `CMakeLists.txt` lists), `vrun` (v32sim's, `make vrun CS=...`), `packrom`, `v32sim`,
`v32as`. Build: `make` (compiler and C library; `make check` is the cheap self-test). Tests: `tests/run.py <assemble> <vrun> <v32cc> <workdir>`
(see README.md).
