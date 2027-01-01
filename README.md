# v32cc

**English** | [Español](README.es.md) | [Français](README.fr.md) <!-- langlinks -->

A C compiler for the [Vircon32](https://www.vircon32.com) fantasy console, written in C. It takes the place of the stock
`compile` tool: it reads the Vircon32 C dialect the stock compiler reads, and much more of standard C beyond it, and writes
assembly for `v32as` or for the stock `assemble`. Programs written for the stock compiler build unchanged, with the stock
headers.

**User guide:** [docs/USAGE.md](docs/USAGE.md): installing, a first cartridge, multi-file projects, cartridge hints, the C
library, debugging, and porting from the stock compiler. **Every option:** `man v32cc` ([man/man1/v32cc.1](man/man1/v32cc.1)).

`v32cc --version` prints `20270101-release`. The version is defined once, as `V32CC_VERSION` in `inc/v32cc.h`; `make version VERSION=...`
stamps it into the man pages and these documents.

---

## Contents

- [Getting started](#getting-started)
- [How v32cc differs from the stock compiler](#how-v32cc-differs-from-the-stock-compiler)
- [What it does](#what-it-does)
- [Known limits](#known-limits)
- [The compiler as a pipeline](#the-compiler-as-a-pipeline)
- [Man pages](#man-pages)
- [Tests](#tests)
- [Releases](#releases)
- [More documentation](#more-documentation)

---

## Getting started

### From a release

Download the zip for your system from the project's Releases page and unpack it into your Vircon32 `v32tools` folder
(`/usr/local/Vircon32/v32tools`, or `C:\Program Files\Vircon32\v32tools` on Windows), the one that holds the stock DevTools.
Everything it adds is named for v32cc, so it sits beside v32as, v32lua and the other tools (bundles such as the v32tools
collection or Vircon32's ExtendedDevTools may install them all together). The zip holds:

```
v32tools/
    v32cc[.exe]
    include/v32cc/          headers: freestanding (stdint.h, ...), hosted/ (the C library), vircon32/ (the stock headers)
    library/v32cc/          libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
    docs/v32cc/             this README, docs/*.md, and the man pages under man/man1 and man/man3
```

v32cc finds its headers and libraries next to itself, so the folder can live anywhere; put it on your `PATH`. To read the
manual, `man -l docs/v32cc/man/man1/v32cc.1`, or add `docs/v32cc/man` to `MANPATH`.

To assemble, you also need `v32as` (a separate project, and the default target) or the stock `assemble` (with
`--standard`), and the stock DevTools (`packrom`, `png2vircon`, `wav2vircon`) to make cartridges.

### From source

A C99 compiler and `make` are all it needs (CMake 3.13+ works too):

```
make                    # bin/v32cc and the C library (bin/lib/libc*.v32a); runs in place, no install needed
make check              # the cheap self-test (needs python3; no console or stock tools)
make install            # ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall         # /usr/local/bin/v32cc, headers and libraries under /usr/local/Vircon32/v32tools (may need sudo)

cmake -S . -B build-cmake && cmake --build build-cmake      # the same with CMake
```

The Makefile's header comment lists every target; `PREFIX`, `VROOT`, `MANDIR` and `DESTDIR` can be set for packaging.
`DEST_LANG=en|es|fr` (default `en`) chooses the language of the documents and of the section 1 man pages that `make install` and
`make sysinstall` install, under their usual names: `make sysinstall DEST_LANG=es`. What has no translation is installed in English;
the library pages (section 3) are English only.

### A first program

```
v32cc game.c -o game.asm                 # one step, like `compile`
v32as game.asm                           # -> game.vbin

v32cc --standard game.c -o game.asm      # or assembly for the stock assembler
assemble game.asm -o game.vbin

v32cc -c a.c; v32cc -c b.c               # separate compilation: a.v32o, b.v32o
v32cc a.v32o b.v32o libx.v32a -o game.asm
```

Add `#title "My Game"` and `#texture "sprites.png"` lines to the source and `--rom-xml game.xml` to the command line, and
v32cc also writes the ROM definition for `packrom` and `Make.sh` / `Make.bat` scripts that build the whole cartridge. See
[docs/USAGE.md](docs/USAGE.md). A folder missing in an output path (`-o obj/game.asm`, `--rom-xml out/game.xml`, `-MF`) is created.

## How v32cc differs from the stock compiler

* **Standard C.** `static`, `unsigned`, `volatile`, `inline`, the `?:` operator, `#if` / `#elif` expressions, variadic
  functions, structs and unions passed and returned by value, designated initializers, compound literals, `_Static_assert`,
  `_Generic`, `<stdatomic.h>`, and GNU extensions (statement expressions, `__attribute__`, range designators, K&R
  definitions). What is covered from C89 to C23 is in [docs/CONFORMANCE.md](docs/CONFORMANCE.md).
* **Many files.** Several sources in one command, or separate compilation into `.v32o` objects and `.v32a` archives with
  dependency files (`-MD`). The link removes dead code and reports undefined, duplicate and const-mismatched symbols with
  file and line.
* **Cartridge hints.** `#title`, `#version`, `#texture`, `#sound` in the source; `--rom-xml` writes the `packrom` ROM
  definition and `--build-scripts` the scripts (`Make.sh`, `Make.bat`, a `Makefile`) that convert the assets (PNG and WAV, or other media through MEDIAtoVIRCON) and pack the cartridge.
* **Tile maps.** `#tilemap LEVEL "level.tmx"` makes a layer of a Tiled map the array `LEVEL[y][x]` in ROM, with `LEVEL_WIDTH`,
  `LEVEL_HEIGHT` and the tile size as macros; no conversion step. A converted `.vmap` works too: `"ground.vmap" WIDTH [HEIGHT]`
  ([docs/USAGE.md](docs/USAGE.md), section 4).
* **Music and sound effects from a `.tone` file.** `#tone tunes "music.tone"` adds V32SYNTH: instruments, songs and
  effects written in MML, played note by note on the SPU by a small player (`synth_play(tunes_theme)`, `synth_update()`
  each frame), a few KB instead of long VSND recordings ([docs/SYNTH.md](docs/SYNTH.md)).
* **Optimizer hints.** v32cc does not optimize. `-O1` and up (or `--emit-hints`) annotate the assembly with what the compiler
  knows, for the separate `v32opt` optimizer; the source can ask for more with `#pragma unroll`, `inline`, and
  `__attribute__((always_inline, hot, cold))` ([docs/HINTS.md](docs/HINTS.md)).
* **A C library** (`--hosted`) and a POSIX layer for programs under v32nix (below).
* **Debug information** for `v32sim` (`-g`), warning kinds, two assembly dialects.

Kept from the stock compiler: the stock headers, unmodified and on the default path; `asm { "..." }` blocks; `embedded`
data files; the stock calling convention and start-up code; `NULL` is -1 and a pointer is true when it is not `NULL`
(`--null 0` changes it, `--hosted` uses 0). Every option of the stock `compile` is accepted.

**It replaces the stock compiler.** Run as `compile` (a link or a copy under that name) or with `--stock-mode`, v32cc builds
what the stock compiler builds, and the programs behave the same: it takes the stock compiler's command line, output and
dialect where they differ from C (`Texture* a, b` declares two pointers, structs compare with `==`, globals may have
run-time initializers, `>>` is logical, float constants are rounded as the stock compiler writes them, ...). Existing build
scripts then work unchanged, and the stock `compile` is no longer needed ([docs/USAGE.md](docs/USAGE.md), section 7, has
the full table). Under its own name v32cc compiles C, unchanged, for the projects built on it.

`make realcheck` checks that against the stock compiler (it finds a ComputerSoftware checkout beside the tree, or clones
it, and builds the stock tools): the stock compiler's own test programs run identically except one that stores function
addresses, which differ because the code is laid out differently. `make realcheck CORPUS=1` replays the build scripts of
vircon32/ConsoleSoftware and vircon32/CommunityContent: all 75 programs the stock compiler builds build in the drop-in mode,
and the 69 that run as cartridge programs issue exactly the same GPU and SPU commands over 240 frames.

## What it does

* The stock dialect, C constructs beyond it (above) and `#embed`.
* Whole-program linking with dead code removal, or **separate compilation** into `.v32o` objects and `.v32a`
  archives ([docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md)).
* Two assembly dialects: the default (enhanced) uses `v32as` features (`.local` labels, `label+N` operands);
  `--standard` writes only what the stock `assemble` reads. Both assemble to identical programs.
* Jump tables for dense `switch`es, constant-offset access to ROM data, unsigned and float conversions,
  register spilling for deep expressions, `__atomic_*` / `__sync_*` and `<stdatomic.h>`.
* `-g` writes `;@src` / `;@var` / `;@scope` markers into the assembly ([docs/DEBUG.md](docs/DEBUG.md)) and the stock-style
  `FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`) and `FILE.asm.sym` files; `v32as -g` turns these into the
  address-to-C-line file `v32sim` reads.
* A **C library** (`--hosted`): `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h` and more, built by
  v32cc itself into an archive. There is no terminal or file system on the console, so `stdout` goes through a hook and
  files live in memory (see [inc/hosted/README.md](inc/hosted/README.md)), plus, for programs on the console, a text terminal,
  curses, memory-card files and `scanf` (same file). Under an operating system the library has a **POSIX layer** (system calls
  through the kernel's gate; [docs/POSIX.md](docs/POSIX.md)). `<v32arena.h>` is an experimental arena allocator
  ([docs/ARENA.md](docs/ARENA.md)), and `<v32tlsf.h>` an experimental constant-time heap that `--malloc=tlsf` puts behind
  `malloc`/`free` ([docs/TLSF.md](docs/TLSF.md)). `--long-long=64` makes `long long` 64 bits ([docs/LONGLONG.md](docs/LONGLONG.md)).
* **Two library flavours.** `libc.v32a` (and `libc-std.v32a` for `--standard`) is for the bare console: curses draws on the
  `v32term` screen. `libc-v32nix.v32a` (and `-std`) is for programs run under the v32nix kernel: the same library without the
  terminal, with curses writing cursor-addressing escape sequences to a tty and reading it through termios. Select it with
  `--hosted-libc=v32nix`; there is no run-time switch. `make` builds all four.
* **Self-hosting**: v32cc compiled by v32cc runs on the console (in the emulator) and compiles C files to the same objects
  as the host build (`tests/selfhost.py`).
* Warnings have kinds (`--list-warnings`): `--warn-error` or `--warn-error=kind,-kind`, `-Wkind`, `-Wno-kind`. `--yield-points[=N]` inserts
  preemption checks for a scheduler (function entry, loop back-edges; `no_yield` opts out).
* Conventions for operating-system code: `main(argc, argv)` filled in by a `v32_main_args` hook,
  `v32_main_exit(status)`, `-e` entry function, `-k` keep symbols, `--data-base`, `--data-after-text`, `--asm-objects`
  (link with hand-written modules through `v32as -C`), and `--ffi-c-heap` for C called from v32lua.

`v32cc --help` lists every option.

## Known limits

* Every type is one 32-bit word, so `sizeof(char) == sizeof(int) == sizeof(long long) == sizeof(double) == 1`; `long long`
  is 32 bits, and `double` is a 32-bit float.
* A plain `char` is a whole word and does not wrap (`signed char`, `unsigned char`, `short`, `unsigned short` and
  `int8_t`..`uint16_t` do wrap, but still take a word).
* The start code sets the globals to zero, as C says, whatever a BIOS left in RAM (`--no-clear-globals` leaves it out; a loader does it under `--data-after-text` and `--pic-data`). Division by zero traps on the CPU.
* Not supported, with a diagnostic: file-scope `asm`, computed `goto` and label addresses (`&&label`). `_Alignas` is checked
  and ignored (every object is a whole number of words).
* The C library has no real console or file system behind it unless the environment supplies one.

[NOTES.md](NOTES.md) has the full list and the to-do list.

## The compiler as a pipeline

`make stages` also builds `v32cpp`, `v32cc1` and `v32ld` (preprocessor, front end + code generator, linker) from the same
sources, and `make driver` builds `bin/v32cc-driver`, which has `v32cc`'s command line and runs them as processes:
`v32cpp -E x.c | v32cc1 -c - -o x.v32o`, then `v32ld`. `-` is standard input, `-o -` standard output, `-E` writes
`# line "file"` markers, `--stats` prints memory use. See [docs/STAGES.md](docs/STAGES.md). The release zips carry only the
all-in-one `v32cc`.

## Man pages

`man/man1` holds the manual pages of the tools (`v32cc`, `v32cpp`, `v32cc1`, `v32ld`) and `man/man3` those of the library
and the Vircon32 headers. Read one in the tree with `man -l man/man1/v32cc.1`; `make man-install` (or `make install`, which
uses `~/.local/share/man`, or `make sysinstall`, which uses `$(PREFIX)/share/man`) installs them; `make mancheck` lints them.
The section 1 pages are also in Spanish (`man/es/man1`) and French (`man/fr/man1`); `make install DEST_LANG=es` installs those under
the usual names.

## Tests

```
make check                                    # cheap, no console needed: the compiler, link diagnostics, stages, hints, debug info, man pages
make test                                     # tests/run.py + tests/linkerr.py (needs the stock `assemble` and `vrun`)
tests/run.py ASSEMBLE VRUN V32CC WORKDIR      # self-checking programs: whole-program and separate builds
V32_AS=bin/v32as ...                          # also builds everything in the enhanced syntax
V32_SIM, V32_PACKROM, V32_BIOS ...            # also runs each test as a cartridge in v32sim
tests/linkerr.py V32CC WORKDIR                # link diagnostics, ROM definition output
tests/outdirs.py V32CC WORKDIR                # missing output folders are created
tools/nixcheck.py --nix DIR --sdk DIR ...     # builds and tests v32nix with v32cc alone (python3 tools/nixcheck.py --help)
tests/selfhost.py V32CC V32AS VRUN WORKDIR    # the compiler, built by itself, compiles its own sources on the console
make realcheck [CS=DIR] [CORPUS=1]            # the stock compiler's own tests (and with CORPUS=1 the official and community games) through both compilers
tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c   # your own programs against the stock compiler (needs its `compile`)
scripts/smoke_test.sh bin/v32cc inc bin/lib   # the release smoke test: the zip layout, every library, separate builds
```

`make test` takes `ASSEMBLE=`, `VRUN=` and `V32AS=` (see the Makefile). `ASSEMBLE` is the stock `assemble` (it builds without SDL if
`SDL.h` is stubbed, it only uses it for the base path) and `VRUN` is v32sim's `vrun` (`tools/oracle/bin/vrun`, a wrapper over its one headless runner `v32orun`; v32cc keeps no runner of its own):
`make vrun CS=/path/to/ComputerSoftware` builds v32sim's oracle tools, the stock `assemble` and `compile` among them, through
`V32SIM_HOME` (default `../v32sim`, then `../v32sim-project`, `~/.local/lib/v32sim`, `~/share/v32sim`).
The Makefile sets `PYTHONDONTWRITEBYTECODE`, so running the tests leaves no `__pycache__` behind.

## Releases

Releases are built by GitHub Actions (`.github/workflows/release-builds.yml`, started by hand from the Actions tab): the C
library is built and `make check` run once on Linux, then the compiler is built for Windows, macOS and Linux (x86_64, arm64,
Raspberry Pi) and, when they succeed, OpenBSD and Haiku. Every native build runs `scripts/smoke_test.sh` from the zip layout
and must write byte-for-byte the same output as the Linux build. A `release` run makes a draft release with the zips,
`SHA256SUMS.txt` and the text of `.github/release-notes.md`. `.github/workflows/ci.yml` runs the cheap checks on every push.

**Release zips on your own computer.** `make release-build` makes this system's release zip, tests it and puts it in
`build/dist/`, as the release workflow does; `make release-upload` adds it to the release on GitHub, with its checksum
(it asks first, and needs `gh`). This is for when GitHub has no Mac free: the workflow's macOS zips are optional. On a
Mac, `MAC_ARCH=x86_64` or `arm64` makes the other kind. `make archive` copies these zips to `../` too.

To cut a release: `make version VERSION=YYYYMMDD` (no `-dev`; `V=` still works), add the entry to CHANGES.md, commit, run the
workflow with `build_type: release`, review the draft, publish; then `make version VERSION=<next>-dev`. `make version` alone re-stamps the
header's current version everywhere. `make archive` (which cleans first) writes the sources to `../v32cc-project-YYYYMMDD.zip`, the date being the one in
the version.

## More documentation

* [docs/USAGE.md](docs/USAGE.md): the user guide.
* [docs/DESIGN.md](docs/DESIGN.md): how the compiler works, the ABI, and the decisions behind it.
* [docs/CONFORMANCE.md](docs/CONFORMANCE.md): what the language and library cover, and where they differ from the C standards and the stock tools.

The README, `docs/USAGE.md` and the section 1 man pages (`man/man1`) are also in Spanish and French (`README.es.md`, `README.fr.md`, `docs/USAGE.es.md`, `docs/USAGE.fr.md`, `man/es/man1`, `man/fr/man1`). The other documents in `docs/` (design notes, conformance, formats) and the library man pages (section 3) are English only.
* [docs/HINTS.md](docs/HINTS.md): `-O1` / `--emit-hints`, the `;@` comments that tell `v32opt` the calling convention, which frame words have their address taken, and which accesses are volatile; also what the source asks of the optimizer (`#pragma unroll` / `nounroll`, `inline`, `__attribute__((always_inline, hot, cold))`).
* [docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md): objects, archives and how linking works.
* [docs/TOOLS.md](docs/TOOLS.md): what v32cc needs from, and gives to, `v32as`, `v32sim`, `V32DOS`, `v32nix`, `v32lua`.
* [docs/POSIX.md](docs/POSIX.md): the POSIX layer, and curses on the cartridge and on v32nix.
* [docs/ARENA.md](docs/ARENA.md): `<v32arena.h>`, an experimental arena allocator for programs (and for C behind v32lua's FFI).
* [docs/TLSF.md](docs/TLSF.md): `<v32tlsf.h>` and `--malloc=tlsf`, an experimental constant-time heap with checked `free`.
* [docs/LONGLONG.md](docs/LONGLONG.md): `--long-long=64`, an experimental 64-bit `long long`, and what else stands between v32cc and C99.
* [docs/MEMORY.md](docs/MEMORY.md), [docs/STAGES.md](docs/STAGES.md), [docs/DEBUG.md](docs/DEBUG.md): memory use of the compiler, the three-stage pipeline, the `-g` debug output.
* [NOTES.md](NOTES.md): current status, known limits and the to-do list. [CHANGES.md](CHANGES.md): the dated history, newest first.

Released under the license in [LICENSE](LICENSE). The stock Vircon32 headers in `inc/vircon32` are under their own license
(BSD 3-clause, `inc/vircon32/LICENSE.md`).
