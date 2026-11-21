# Changes

The dated history of v32cc, newest first. It was kept as "status snapshot" paragraphs in NOTES.md; the paragraphs are moved
here unchanged (square brackets mark a later remark). NOTES.md holds the current status and the to-do list. The version string
(`v32cc --version`, `V32CC_VERSION` in `inc/v32cc.h`) is `20261121-dev` (the 2026-11-09 entry is `-dev` work on top of it); no numbered release is recorded in this file.

## 2026-11-21 (VI-1 .. VI-3 from v32nix, D79)

- **FIFOs, `flock` and record locks in the C library.** `<sys/syscall.h>`: `SYS_mkfifo` 77, `SYS_flock` 78. `mkfifo` calls the kernel (it was an `ENOSYS` stub); new `<sys/file.h>` (`LOCK_SH 1`, `LOCK_EX 2`, `LOCK_NB 4`, `LOCK_UN 8`, `flock`); `<fcntl.h>` has `F_RDLCK 0`, `F_WRLCK 1`, `F_UNLCK 2`, `struct flock` (five one-word fields in the order `l_type l_whence l_start l_len l_pid`, all `int`-sized: the kernel reads five words) and `SEEK_SET/SEEK_CUR/SEEK_END` (guarded, so `<unistd.h>` and `<stdio.h>` agree). `fcntl` takes its third argument as `va_arg(ap, void *)` converted to `int`, so `fcntl(fd, F_SETLK, &lk)` and integer arguments both work. `<unistd.h>`: `F_ULOCK 0`, `F_LOCK 1`, `F_TLOCK 2`, `F_TEST 3`, `lockf`, built on `fcntl` (`l_whence` `SEEK_CUR`, `l_start` 0, `l_len` `len`; `F_TEST` is `F_GETLK` and gives -1/`EACCES` if the answer is not `F_UNLCK`; an unknown command is `EINVAL`). Without a kernel `mkfifo`, `flock` and `lockf` fail with `ENOSYS`. `examples/molay/ls2.c` shows `p` for a FIFO. Test: `tests/c/t_libc_ipc.c` (constants, layout, bare failure, fake kernel). `docs/POSIX.md` and `v32cc-libc(3)` updated. No separate man pages: the tree has none for individual libc calls.

## 2026-11-09 (version `20261109-dev`)

- **Macro origins in `-g`**: `;@src` for code that comes from a macro body names the file and line of the use (outermost
  `Token->origin`), not the header line; `-E` (v32cpp) places macro tokens the same way so the staged pipeline stays byte-identical. Test: `tests/debuginfo.py` ("macros: ;@src names the use, never the header").

## 2026-11-08 (version `20261108-dev`)

- **A CMake build** (`CMakeLists.txt`, `cmake/cmake_uninstall.cmake.in`), laid out after v32lua's, alongside the
  Makefile (the two never share products; build in `build-cmake`, not `build`). It builds the compiler, then the four
  `libc*.v32a` archives with it; `-DV32CC_BUILD_STAGES=ON` adds `v32cpp`, `v32cc1`, `v32ld` and `v32cc-driver`.
  Installs as `make sysinstall` does; on Windows (MSYS2/MinGW) under `<Program Files>/Vircon32/v32tools`. `ctest`
  runs the version, coverage, link-error, symlink, man-page and (with the stages) stage/hints/debug-info tests.
- Headers and libraries are also looked for in `include/v32cc` and `library/v32cc` beside the program (the Windows
  install layout, moved).
- **`type=char`** for `char`, `signed char`, `unsigned char` and the 8-bit `__int8` types in `-g` (V32DBG-SPEC lists `char`; v32sim 20261108
  shows the code and the character). `short`, `__int16` and enums stay `int` / `uint`. `tests/debuginfo.py`: 198 checks. Only the `type=` text
  changes, never an instruction.
- `tests/coverage.py`: the `#embed` case names `tests/c/embed_data.bin` relative to the script, not as `/home/claude/v32cc/...` (it failed in any other directory).
- Version `20261108-dev`.

## 2026-11-05 (SC-2, SC-3; version `20261105-dev`)

- **`vrun` is v32sim's now.** `tools/vrun.cpp` and `tools/build-vrun.sh` are gone: `vrun` (same command line and output: `--bios/--cart/--memc/--keys`, `prog.vbin`, `-f -d -a`, `STATUS halted|timeout`) is `v32orun --compat=vrun`, built by v32sim's `tools/oracle/build.sh`. The Makefile looks for it at `$(V32SIM_HOME)/tools/oracle/bin/vrun` (`V32SIM_HOME` defaults to `../v32sim`, `../v32sim-project`, `~/share/v32sim`); `make vrun CS=...` builds v32sim's oracle tools. `VRUN=` still overrides.
- **Headers and libc beside the program, also for a moved install.** v32cc already looked for `inc/` and `../inc/` next to the executable. It now also tries `../Vircon32/v32tools/include/v32cc` (with `hosted/` and `vircon32/`) and, for `--hosted`, `../Vircon32/v32tools/library/v32cc/libc*.v32a`: the layout `make sysinstall` writes, so an install moved to another prefix still works. On Windows the executable's directory comes from `GetModuleFileNameA` and both `/` and `\` separate it (not compiled here). Checked on Linux: `make sysinstall PREFIX=/opt/x DESTDIR=...` moved elsewhere compiles with `<video.h>` and `--hosted`. `make test` needs `vrun`/`assemble` and was not run.
- **Globals in `-g` (SC-2).** One `;@var NAME loc=global_NAME type=T` per kept global, at the top of the program, outside any function
  (`loc=__data_base+N` under `--data-after-text`; none with `--pic-data`). Needs the v32as of 2026-11-05 (a variable outside a function
  lasts to the end of the program; before, the first `;@src -` ended it). A separately compiled object stores the type in an optional
  `dbgtype` record (flag `g`; docs/OBJECT-FORMAT.md); objects without it still link.
- **Struct members (SC-3).** `type=struct:TAG:WORDS{x:int@0;y:int@1}` (union likewise; nested aggregates spelled out to depth 6, anonymous
  members flattened). The `struct:TAG:WORDS` prefix is unchanged, so a reader that stops at `{` still sees the old type.
- **SC-4** is answered by v32as (`NAME.vbin.sym`). **SC-5** (macro origins) stays a known limit. **SC-1** was done on 2026-11-04.
- `make version [V=... VDATE=...]` stamps the version everywhere it is written (the header, the man pages, README / NOTES / CHANGES lines);
  `make showversion` prints it. `install` and `sysinstall` were already there.
- `tests/debuginfo.py` skips the `# lang c` first line that v32as 20261105 writes to `.debug` / `.vars` (it failed on it), checks globals
  and struct members (193 checks).

## 2026-11-04 (release audit)

`-g` writes `;@src -` after the last instruction of every C function, so `v32as -g` ends a function's `;@var`/`;@scope` ranges there and
no longer at the end of the program (`NAME.vbin.vars`); `docs/DEBUG.md` documents it and `#line N "file"` as the way to hand a front end's
own file and line through `-g`; regression test in `tests/debuginfo.py` (`tests/debug_ranges.c`).

Language: `_Generic`, `__builtin_types_compatible_p`, `typeof` family, `_Alignas` (ignored), `_Atomic(T)`, `[[attributes]]`,
`nullptr`, `constexpr` (integers), digit separators, `u8`/`u`/`U` literals, `enum E : type`, `__VA_OPT__`, `_Pragma`, `__has_include`,
`__STDC_NO_COMPLEX__/VLA/THREADS__`; new headers `stdalign.h stdnoreturn.h iso646.h uchar.h`; fixes: `# ## #` pasting, unsigned `#if`
arithmetic, float-literal casts, `L"..."` decodes UTF-8 to code points.
Library: C99 `<math.h>` completed (and `cos tan asin exp hypot round atan2` rewritten for accuracy), `<float.h>` completed, `<inttypes.h>`
functions, `llabs lldiv mblen mbtowc wctomb mbstowcs wcstombs strtold aligned_alloc quick_exit strxfrm freopen timespec_get`,
new `<wchar.h> <wctype.h> <fenv.h>`. Docs: man pages (`man/`), `docs/CONFORMANCE.md`, `tests/coverage.py`, `--help` cleaned of duplicates.

## 2026-11-02 (v32nix's VC-1 / VC-3)

Curses is split into `libc/curses.c` (windows, mode calls, `refresh()` from a signal handler is queued)
over a back end: `curses_term.c` (v32term, the bare cartridge) or `curses_tty.c` (escape sequences on fd 1, termios on fd 0: ECHO off,
cbreak/raw/nl, `nodelay`/`halfdelay` by `poll`, `keypad` decoding, `FIONREAD` for a bare ESC).  A second library flavour,
`bin/lib/libc-v32nix.v32a` (+ `-std`), has `curses_tty.o` and no `term.o`; `--hosted-libc=v32nix` links it.  `raw cbreak echo nl keypad
nodelay halfdelay curs_set ...` are functions now, not macros.  stdio flushes all output before a blocking read from any tty.

## 2026-10-27 (for v32nix's on-system toolchain, its D44-D46)

`--data-after-text`; `V32A 2` archives (an index, objects cut into the
pieces that link alone, members read on demand) and a linker that keeps function text packed and releases its scratch; `malloc` over
`sbrk` under a kernel; `#line`; `<getopt.h>` (`getopt_long`), `realpath`, `truncf`, `roundf`, `int_least*_t`; the lazy predefined
macros and the `read_linemarker` fix (2026-10-26).  Linked hello world on the console: the link's peak 963 K -> 111 K words.

## 2026-10-25 (the stages; the date is the one in docs/STAGES.md)

Stages (docs/STAGES.md, v32nix's VS-1..6): `make stages` builds v32cpp / v32cc1 / v32ld from the same sources, `make driver` a v32cc that runs them as
processes; `-E` writes `# line "file"` markers, `-` is stdin and `-o -` stdout, `--stats` prints memory use. `make stagetest` (part of `make check`): pipe objects are
byte-identical to direct ones for tests/c. Measured: the image splits well (~41K / ~95K / ~64K words) but heap, not image, limits a kernel file (tokens are never freed).
[Later: docs/MEMORY.md, VM-1 .. VM-9, made the stages streaming and region-based.]

## 2026-10-24 and earlier (the status snapshot of that date)

Done: the full C front end (stock Vircon dialect + standard C + GNU bits + #embed), whole-program linking
and separate compilation (`-c`, .v32o, `--archive` .v32a; docs/OBJECT-FORMAT.md), stock-ABI codegen,
`--asm-syntax` (default enhanced: v32as .local labels and label+N; `--standard`: stock `assemble`),
link errors with file:line, warning kinds (--warn-error=kind, -Wkind, -Wno-kind, --list-warnings), --yield-points[=N],
attributes (naked/used/no_yield/noreturn take effect; noinline is accepted),
asm {sym}/{&sym}/mov Rn,{&local} (several per line), __builtin_frame/return_address(0), -g (.debug CSV;
`v32as --map` makes the C-line file for v32sim), #texture/#sound + --rom-xml, __atomic_*/__sync_*/
<stdatomic.h>, jump tables, unsigned<->float, register spilling (any expression: a node that does not fit in the registers left saves the live ones and runs from R0), main(argc,argv) via
v32_main_args and v32_main_exit, ROM const data, unsigned div/mod.
The stock Vircon32 headers ship unmodified in inc/vircon32 (default include path, BSD 3-clause); pointers follow
the stock null convention (NULL is -1, a pointer is true when not NULL; `--null 0` for ISO).
`--hosted`: an ISO C library (libc/, inc/hosted/, built into lib/libc*.v32a by `make -C src` [now `make` in the top directory, into bin/lib]): string, ctype,
stdlib (next-fit malloc, strtod, qsort), stdio (memory files, stdout/stdin hooks, exact float printf), math, time,
setjmp, assert, errno, scanf; and, for programs on the console, the v32term terminal + gamepad + on-screen keyboard
(`v32_stdio_terminal()`), curses, memory-card files behind stdio (`v32_card_use`, via the `v32_set_store` hook), stat/unistd/signal
stubs (now a full POSIX layer for Molay's programs: docs/POSIX.md, examples/molay, tests/molay.py, `%a`), `#title`/`#version` (tests: t_libc_curses/scanf/store, tests/card.py; tests/rogue.py builds and plays v32cxx's Rogue demo).
Self-hosting: v32cc built by v32cc runs on the console and compiles its own sources to byte-identical objects, and links them with the C library (`tests/selfhost.py --link`; ~954K words of assembly, streamed through `v32_file_sink` into RAM above the heap) -- also byte-identical. The console is run by
(tests/selfhost.py, 14 files in ~10 s). docs/DESIGN.md describes the compiler.
Tests: self-check programs (+ sep_link/multi_link, libc) each whole/separate/enhanced/cartridge (118 builds),
stock-dialect differential tests (tests/stock) and the stock compiler's own Tests (30/34 identical, 4 known
differences), tests/linkerr.py, tools/nixcheck.py (v32nix: kernel, user programs, 14 tests + tests/bios).

The to-do list of that snapshot is the starting point of the list in NOTES.md:

* streaming v32cpp and a v32cc1 that frees a function's tokens (the heap for src/fs.c is ~hundreds of K words) [largely done: docs/MEMORY.md]
* (v32nix's proposals P-C9 --warn-error=kind and P-C1 --yield-points are done; P-C5 --origin was declined upstream)
* peephole optimisation belongs in the separate `v32opt` tool (the generated build scripts call it when it is on the PATH, producing bin/NAMEOpt.v32 as well)
* real 64-bit long long; truncating plain char/short (they are whole words on purpose)
