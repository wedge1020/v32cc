# Requests to the other tools

`v32cc` writes assembly text and relies on **`v32as`** for everything after that. This file lists
what `v32cc` needs or would like from `v32as`, `v32sim`, `v32dos` and `v32io`, and what it does
meanwhile. Items are marked **needed** (blocks a feature), **wanted** (a clear gain) or **idea**.

The documents named below by file name only (`V32DBG-SPEC.md`, `V32CC-PROPOSAL.md`, `V32DOS-PROPOSAL`, `MODULES.md`,
`ARCHITECTURE.md`, `CURRICULUM.md`, `docs/PROPOSALS.md`, `tools/mkuser.sh`, `doc/hints.md`, ...) belong to the other projects (v32as,
v32opt, V32DOS, v32nix) and are not part of this tree; the VC-n, VS-n and P-Cn numbers are the ones those projects use.

Assembly dialect: `v32cc` writes the enhanced syntax by default (labels inside functions are v32as `.local`
labels) and only what the stock `assemble` reads with `--standard` (`--asm-syntax=standard|enhanced`). The two assemble to
identical VBINs (`tests/run.py` with `V32_AS` set checks it for every test). Everything that needs `v32as` extensions (`label + constant`) is enhanced-only.

Verified so far: the output of `v32cc` (all tests, plus separately compiled and archived builds) assembles to
byte-identical VBINs with the stock `assemble -b` and `v32as --standard -b`.

## `v32as`

Delivered by the v32as changes of 2026-10 (and used by v32cc):

- **`label +/- constant` (was item 1).** `[_tab+2]`, `mov R0, _tab+2`, `pointer _tab+1`. In the enhanced syntax `v32cc` now
  addresses `const` data at a constant offset in one instruction (`mov R0, [__const_table+4]`), writes ROM
  initializers such as `{ &table[1], table + 3 }` as `pointer label+N` (`tests/c/t_romoff.c`; `--standard` still refuses them),
  and no longer needs to know whether an `extern` is ROM or RAM (the "declaration decides" rule of `OBJECT-FORMAT.md`
  applies to `--standard` output only).
- **`-r FILE` relocation list (was item 3).** Not used by v32cc itself; for v32dos' `v32mod` it replaces the
  assemble-twice guess.
- **`-g --map FILE` (was item 5).** `v32cc -g` writes `FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`);
  `v32as -g --map FILE.asm.debug FILE.asm` then writes the address -> C file/line debug file that v32sim's C overlay reads
  (checked: `0x20000046,check.h,7,__check`).
- **Objects and `v32asld` (was item 2).** `v32as -C`, `global`/`extern`, `v32asld`. `v32cc` keeps its own object format
  (`OBJECT-FORMAT.md`: it carries what the C link needs, such as dead-code removal and ROM/RAM layout, which come before
  assembly); the assembler's objects are the way to add hand-written assembly modules. `v32cc --asm-objects` writes
  `global`/`extern` for its functions so that `v32as -C`/`v32asld` can link them with such modules (see VC-5 below).

Still open:

- **`label +/- constant` in `--standard`** stays refused, by design.
- **Things v32cc works around** (unchanged): labels must start with `_` in `--standard`; RAM variables are `%define`d names;
  no sections (v32cc writes code first and read-only data last).

## `v32sim`
- **Running a v32cc cartridge: works** (`tests/run.py` with `V32_SIM`, `V32_PACKROM`, `V32_BIOS` set builds
  every test as a cartridge and runs it: `v32cc` -> `assemble` -> `packrom` -> `v32sim`, all 10 tests
  give the same results as `tools/vrun`). Observations from doing so:
  - v32sim exits as soon as the program halts, so RAM cannot be read afterwards; the harness sets
    a breakpoint on the start-up code's final `HLT` and prints the result words there. **wanted**: a
    way to dump memory at exit (`--dump ADDR:COUNT`, or `--exit-commands FILE`).
  - with `-C FILE` the commands seem to run before the BIOS and cart are in memory: `print/D IP`
    says `RET` at `0x10000004` (normal BIOS start; the error vector is `0x10000000`), while the same
    commands on stdin show `CALL 0x10000009` there. Using stdin as a workaround. **check**
  - the old v32sim in the public repo `g7n-org/v32sim` main is behind the project archive (no `-x`,
    `--max-frames`, `--fast`); the tests use the archive's build.
  - v32sim needs a BIOS file (`--biosfile`), and `packrom` needs the (possibly empty) `<textures/>` and
    `<sounds/>` elements.
- C source overlay (`--source -L C`): needs the C debug file described above.
- Symbols: v32cc names RAM variables `global_NAME` (`%define`d), functions `__function_NAME`; a
  `watch global_counter` by C name (`counter`) would be handy. **idea**

## `v32dos` / `v32io`
- v32dos builds with `v32c`/`v32c++` and the stock `compile`; `v32cc` is source compatible with the
  dialect it uses so far (`v32cc` passes `embedded`, `asm {}`, `--freestanding`). Modules want
  `--origin`/relocation output (item 3). `v32cc --freestanding -c` produces the objects; whether a module can be made from them has not been tried.
- `MODULES.md` says v32c cannot declare a pointer to a variadic function; `v32cc` accepts one (compiled, not run on a module).
- Nothing is needed from v32io at present. If a C header for the v32kbd/v32dev ports is added there, `v32cc`
  can include it unchanged.

## `v32nix` (builds with `v32cc` alone)

`tools/nixcheck.py` builds v32nix with `v32cc` instead of `v32c++` + `compile` and runs its tests: the 12 user programs
and 3 `utests` as V32X executables, `out/romfs.img` (with the project's `tools/mkfs.c`), all 14 `tests/t_*.c` as
cartridges (both assembly syntaxes, run on `tools/vrun` with a memory card), and the kernel (`src/main.c`; built, not run).
All pass. What `v32cc` does natively that `tools/mkuser.sh` and the sources work around:

- `main(argc, argv)`: when `main` has parameters they are locals set to `argc = 0`, `argv = NULL`, then passed to the
  program's `char **v32_main_args(int *argc, char **argv)` if it defines one (v32c++'s hook, same name and signature).
  A third parameter, `main(argc, argv, envp)`, is a local too: NULL, or the result of the program's `char **v32_main_envp(void)` if it defines one
  (called after `v32_main_args`). Further parameters are not filled in.
- `void v32_main_exit(int status)`: if defined, the start-up code calls it with `main`'s value instead of halting
  (V32CXX-GAPS G13). `user/ulib.c`'s `_exit0` and the `sed` that patches the start-up `hlt` in `mkuser.sh` are then unnecessary.
- `--data-base N` replaces the `int __v32x_pad[N]` array, `-k NAME` keeps `_exit0` and `__v32x_end`. `__v32_data_end` (VH-2) is
  the end of all the data, the C library's included, which `__v32x_end` (a variable in the program's last file) is not.
- `tools/nixcheck.py` also runs v32nix's `tests/bios/*` under a stub BIOS built from `src/bios/nixbios.c` (`-b` builds; v32cc writes the
  packrom XML with `--rom-xml`). Not covered: `make simtest` (needs `v32dev.py`), and a run of the kernel itself.
  (The counts in this section, and the usage `nixcheck.py --nix DIR --sdk DIR --v32cc BIN --assemble BIN --v32as BIN --packrom BIN
  --vrun BIN --bios FILE`, come from the script and from v32nix's tree; v32nix is not part of this one, so they were not re-run.)
- `vrun --memc FILE` (new) keeps a memory card between runs, like `tools/peek.sh` does with `CART.memc`.

## v32nix's requests to the compiler (docs/PROPOSALS.md there) and what v32cc does

| proposal | v32cc |
|---|---|
| **P-C9** `--warn-error[=kind]` | done: every warning has a kind (`--list-warnings`). `--warn-error` makes all of them errors; `--warn-error=a,b` only those; `all,-a` all but one; `-Werror=kind`; `-Wkind` / `-Wno-kind` switch a kind on/off. Messages end in `[-Wkind]` / `[-Werror=kind]`. v32c++'s G7 (multiple evaluation) and `-Wunsigned` (unsigned is signed-only there) do not exist here: unsigned is implemented, and v32cc has no lowering that evaluates twice. `unused-argument` (off by default, like the stock compiler's note) is the kind v32nix greps for |
| **P-C1** `--yield-points[=N]` | done: see below |
| **P-C4** `__builtin_frame_address` / `__builtin_return_address` | done (level 0) |
| **P-C3** `{&var}`, `{&func}` in asm | done (`mov Rn, {&local}` too) |
| **P-C8** `__atomic_*`, `__sync_*` | done, plus `<stdatomic.h>` |
| **P-C10** ROM data / `#embed` | done: `const` initialised data is ROM, `#embed`, `embedded` |
| **P-C6** extern / object files | done: `.v32o` / `.v32a` (docs/OBJECT-FORMAT.md) |
| **P-C2** `naked` | done (`__attribute__((naked))`) |
| **P-C5** `--origin` | declined upstream (the assembler's job: `v32as -O`); v32cc has no such option, its output does not depend on the load address |
| **P-C7** proper `unsigned` | done |

### `--yield-points[=N]`

Preemption without interrupts: the compiler inserts a check at every function entry, at each loop back-edge (once per completed
iteration, `for`, `while` and `do`) and at the target of every backward `goto`:

```
in   Rs, TIM_CycleCounter
mov  Rt, [v32_yield_deadline]
igt  Rs, Rt
jf   Rs, skip
call yield                     ; registers of an enclosing statement expression are saved around it
skip:
```

`--yield-fn=NAME` and `--yield-deadline=NAME` name the function (`yield`) and the variable (`v32_yield_deadline`, an `int`) that the
scheduler owns; neither has to be declared by the program. With `=N` only every Nth point does the check: a counter of the
compiler's own (`__v32_yield_count`, a tentative definition merged at link time) is incremented at each point, so a point costs
about 4 instructions and the full check one in N. Not instrumented: functions marked `__attribute__((no_yield))` or `naked`, the
yield function itself, and anything inside `asm` blocks. Objects built with the option carry the checks; a program needs a
`yield` and a `v32_yield_deadline` at link time. Cost per check: 5 to 6 instructions (the maintainer's estimate of 8 to 10 cycles
holds). Critical sections (v32nix's spinlocks) still need a no-preempt guard on the scheduler's side: the compiler does not know about
them (mark the code in between `no_yield`, or have `yield` return at once while the guard is set).

## VC-1 .. VC-13 (V32CC-PROPOSAL.md) and build scripts

- **VC-1 `#embed` / `embedded` lookup**: a quoted name is searched next to the including file, then the `-I` directories, then the
  working directory; errors list every place tried. `--embed-paths=auto|absolute|relative|name` picks how the file is written into
  the assembly (auto: relative to the output file's directory when possible). Missing or short files give a one-word zero array
  after the error.
- **VC-2/3/4**: `signed char`, `short`, `unsigned char`, `unsigned short` map to the 8/16-bit integer types; `-MD -MMD -MF -MT`
  write dependency files (includes and embedded files); unknown `__attribute__`s warn (`-Wunknown-attribute`, on).
- **VC-5 `__attribute__((address(N)))`**: the variable lives at RAM address N and takes no RAM from the allocator; an initialiser
  is an error. `--asm-objects` (VC-7, with `global`/`extern` in the output) links C with hand-written modules; C globals are not
  shared between modules: use `address(N)` for shared data.
- **VC-6.2 `--yield-points=loops`**: checks only in functions on a call-graph cycle or making indirect calls, and at loop back-edges.
- **VC-8 `-g`**: also writes `NAME.asm.sym` (kinds F, V, R; addresses as `@label` or `@rodata+OFF`); `tools/v32sym.py` resolves
  them through `v32as -g` (`--nm` for an nm-like listing).
- **VC-9..13**: `-Wall`/`-Wextra` enable `unused-variable`, `unused-function`, `uninitialized`, `missing-return` (all off by
  default); implicit `int` at file scope warns (`implicit-int`); GNU range designators `[a ... b] = x`; `{*p}` in asm operands;
  K&R function definitions.
- **Build scripts** (modelled on v32cxx): `--build-scripts[=sh,bat,make]` writes `Make.sh`, `Make.bat` and/or a `Makefile` after a
  successful build. They carry a "Generated by" marker, are never written over files without it, are not rewritten when
  unchanged, use paths relative to the script's directory (the source directory, or its parent for a `src/` + `obj/` layout), and
  the Makefile uses `-MD -MF` dependency files. `--no-build-scripts`, `--build-script-dir=DIR`, `--assembler=PATH` adjust them.
  Like v32cxx's, they use `v32opt` when it is on the PATH at build time: `v32opt -O3 NAME.asm -o NAMEOpt.asm`, assembled and packed from
  `NAMEOpt.xml` (written beside `NAME.xml`, binary `NAMEOpt.vbin`, title `<title> [optimized]`) into a second cartridge `bin/NAMEOpt.v32`.
  Without `v32opt` a note is printed and only `bin/NAME.v32` is built. `NO_OPT=1` skips the twin, `V32OPT` names another optimizer
  and `V32OPT_FLAGS` replaces `-O3` (from 20261204-dev; the same variables as v32as's scripts). From 20261205-dev the scripts and the
  Makefile convert other media through MEDIAtoVIRCON (`MEDIACONV`, `FORCE_MEDIACONV`) and print the messages that v32as's,
  v32c++'s and v32lua's print (`src/v32build.h`; USAGE.md section 4).

- **VC-11 installed compiler**: `libc.v32a` is built against the source tree's headers and a program against the installed copy, so
  the link step now treats a header function as one definition when the names below the include directory agree
  (`vircon32/video.h`; `header_key()` in `src/link.c`), besides equal or `realpath`-equal paths. The executable's directory is
  absolute and symlink-free on every Unix host (`_NSGetExecutablePath` on macOS, a `PATH` search otherwise), and `realpath` is used
  wherever `V32CC_HAVE_REALPATH` (Linux, macOS, BSDs) is set. Test: `tests/sysinstall.py WORKDIR`.

## v32lua's FFI (its `doc/V32FFI.md`, section 5)

What v32lua settled on 2026-11-24, from v32cc's questions in docs/ARENA.md:

| point | v32lua's answer | v32cc |
|---|---|---|
| RAM words 0..2 (`HEAP_POINTER`, ftoa scratch) against C's globals | v32lua moves: with the FFI on, its RAM starts at a Lua base above the reserve; C keeps word 0 | nothing to do (C's data starts at `--data-base`, default 1) |
| the end of C's data and the size of its heap | v32lua reads `;;FFI_MAX_MEM` and `;;FFI_C_HEAP` when it compiles; the C side is built first | done (2026-11-24): `--ffi-c-heap=WORDS` writes both at the top of the linked assembly, `FFI_MAX_MEM` = `__v32_data_end` |
| the hosted heap's default region inside v32lua's heap | the C heap lives in the reserve and counts toward the Lua base; v32lua's FFI start-up calls `v32_set_heap` before any Lua runs | nothing to do |
| Lua values held by C | v32lua's rule: borrowed for the call; kept only if made outside every arena; checked for C functions marked as keeping values | nothing to do |
| out of memory in C | v32lua installs its OOM screen with `v32_arena_set_oom` | nothing to do |
| marks across the boundary | they do not cross; if they ever do, an `int` | `v32_arena_mark` stays a struct |

## VH-1 .. VH-6 (V32CC-PROPOSAL.md, the hosted library)

| item | v32cc |
|---|---|
| **VH-1** gate outside the kernel's RAM | done (2026-11-22): `__v32_have_kernel()` keeps the stack-pointer test and accepts any non-zero gate outside the user window, so a gate in the cartridge counts |
| **VH-2** end of all the data | done (2026-11-22): `extern int __v32_data_end[];` is given the first word after every global, archive members' included (see `v32cc(1)`, "Memory model"); `-k __v32_data_end` is accepted |
| **VH-3** heap through `sbrk` | done (`libc/malloc.c`, until 20261213-dev in `libc/stdlib.c`) |
| **VH-4**, **VH-6** | covered by `v32_startup` (v32nix D59) |
| **VH-5** `exit` under a kernel | done (2026-11-22): `_Exit` (and so `exit`, `quick_exit`, `abort`, `_exit`) makes `SYS_exit` when there is a kernel, and halts otherwise |

## V32DOS's requests (V32DOS-PROPOSAL, VC-1..VC-10 there)

| request | v32cc |
|---|---|
| **VC-1** `#texture NAME "f"` / `#sound NAME "f"` define NAME | done: an object-like macro, the index in its kind's list in order of appearance (the same file again keeps its id; objects linked together merge equal names). With `-c` the numbers are per translation unit: keep the `#texture`/`#sound` lines in one header that every unit includes |
| **VC-2** converted names in `--rom-xml` | the xml already names `x.vtex`/`x.vsnd` (next to the xml, by base name). `--rom-xml-ext` instead keeps the source's own path with only the extension changed (`gfx/a.png` -> `gfx/a.vtex`) so a Makefile pattern rule can do the conversion |
| `--data-after-text` (v32nix D45) | the globals follow the program: every address is `__data_base+N`, the label `__data_base:` comes after the last word, and `%define __V32X_DATAWORDS N` gives the data size, for `v32as --origin ADDR --v32x` (which writes v32nix's executable header). One pass, no `--data-base`; `address(N)` variables stay absolute |
| **VC-3** data relocations | `--pic-data` (needs v32as with `datasym`): every global's address is written `__data_base+N`, and `v32as -r` lists those words with kind `D` and code addresses with `C`. Checked equal to the old compile-twice method (words that differ by the data-base difference). Not with `-c`/`--asm-objects`; `address(N)` variables stay absolute |
| **VC-4** undeclared callee | already a warning at the call (`implicit-function`, on by default, `--warn-error` promotes it) and the link error carries the call's line. New: the implicit declaration is made at file scope, so a `static` function defined later in the unit is that function (as the stock compiler resolves it) |
| **VC-5** `-E` | done (`-E`, to standard output or `-o`; one source line per output line; `-MD` works with it) |
| **VC-6** retiring `<v32libc.c>` | done: the v32cxx terminal is already in v32cc's hosted library (`<v32term.h>`: 80x24 terminal with scrolling, 16-entry palette, dirty-cell redraw, gamepad, on-screen keyboard; `printf`/`getchar` on it through `v32_stdio_terminal()`; `malloc`). What V32DOS could not do was reach the internals, so they are now public and documented in the header: `v32term_want`, `v32term_shown`, `v32term_dirty`/`_first`/`_last`, `v32term_palette`, plus `v32term_changed(y,x)` ("which cells changed"), `v32term_dirty_range`, `v32term_dirty_all`, `v32term_palette_get/set`. Code that writes `v32term_want` itself calls `v32term_dirty_range` afterwards. Test: `tests/c/t_libc_termstate.c`. The terminal source is shared in one direction only: v32cxx can compile `libc/term.c` as source or link `libc.v32a` |
| **VC-7** one compatibility switch | `--target-compat=v32cxx` (today: `--null 0`); `--target-compat=stock` is the default. v32cc has no signed-shift lowering, so there is nothing else to bundle. The other half lives in v32c++ 20261213-dev: `v32c++ --target=v32cc` (implied by `--compiler=v32cc`) stops writing the `__v32_sar`, `__v32_udiv`/`__v32_umod` and sign-flip rewrites the stock compiler needs and casts unsigned operands to `(unsigned)` instead, and v32c++'s `make realcheck-v32cc` runs its 177 self-checks through `v32cc -S` and `v32as` |
| **VC-8** what survives | `--print-kept` lists the surviving functions (F), variables (V) and ROM data (R) in the `.sym` format on standard output; `-k 'PREFIX*'` keeps every definition with that prefix, also in archives |
| **VC-9** heap statistics from the libc | `void v32_heap_info(int *start, int *end, int *used, int *free, int *largest);` in `<stdlib.h>` (`libc/malloc.c`, which keeps its block list private). Words: the heap's first and last word, the payload in allocated blocks, the payload in free blocks, and the largest free payload (the biggest `malloc` that can succeed). The three-word block headers are counted in none of them; any pointer may be NULL; before the first `malloc` the heap is one free block. It walks the block list, so it costs one step per block. Test: `tests/c/t_libc_stdlib.c` (the numbers move by exactly the sizes allocated and freed, and return to the starting values when everything is freed) |
| **VC-10** include paths by file, not by spelling | a header reached by two paths (a symlinked `inc/` beside the real one, `toolchain/inc` and `src/v32cc/inc`) is one file: the preprocessor keeps the first spelling it met for every later `#include` of that file (guards, `#pragma once`, diagnostics and `-MD` all see one name), and the linker accepts equal header definitions from two objects when `realpath` of their source files is the same. So V32DOS's bootstrap may copy `v32cc` again. Hosts with `realpath` only (Linux); elsewhere spellings are compared as before, and a relative source name in an object is resolved against the linker's directory. Test: `tests/symlinks.py` (part of `make check`) |

## What v32nix is asked for by the C library (docs/POSIX.md)

The POSIX layer of the C library (`libc/posix.c`, `kernel.c`) is written against the numbers in `inc/hosted/sys/syscall.h`;
`docs/POSIX.md` section 2 lists what each new call takes and gives.  In short: `-errno` results; `open(path, flags, mode)`
with Linux flags; a full `struct stat`; `lseek dup2 waitpid getppid rename rmdir getcwd fcntl ioctl time gettimeofday alarm
pause sigaction sigprocmask sigreturn setitimer select poll getuid... access utime symlink readlink truncate uname times`;
termios in the console driver (`TCGETS`/`TCSETS`, canonical mode, `VMIN`/`VTIME`, `O_NONBLOCK` reads); signals with a
delivery frame; `/etc/passwd`, `/etc/group` and `/var/run/utmp` on the root volume; the environment block passed by `exec`.
The library falls back gracefully (and says `ENOSYS`) for everything the kernel does not have yet.
