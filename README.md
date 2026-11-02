# v32cc

An alternate C compiler for the [Vircon32](https://www.vircon32.com) fantasy console. It reads the
Vircon32 C dialect the stock `compile` tool reads (and ordinary C beyond it) and writes assembly for
`v32as` or the stock `assemble`.

```
make                                     # builds bin/v32cc and the C library (bin/lib/libc*.v32a); a C99 compiler and make are all it needs
v32cc game.c -o game.asm                 # one step, like `compile`
v32cc -c a.c; v32cc -c b.c               # separate compilation: a.v32o, b.v32o
v32cc a.v32o b.v32o libx.v32a -o game.asm
v32as game.asm                           # -> game.vbin
```

## The compiler as a pipeline

`make stages` also builds `v32cpp`, `v32cc1` and `v32ld` (preprocessor, front end + code generator, linker) from the same sources, and
`make driver` a `v32cc` that runs them as processes: `v32cpp -E x.c | v32cc1 -c - -o x.v32o`, then `v32ld`. `-` is standard input,
`-o -` standard output, `-E` writes `# line "file"` markers, `--stats` prints memory use. See docs/STAGES.md.

## What it does

* The full stock dialect (`asm { "..." }` blocks, `embedded` data files, `#include`, the stock ABI and
  start-up code), standard C beyond that (structs and unions by value, function pointers, `_Static_assert`,
  designated initializers, compound literals, GNU statement expressions, `__attribute__((naked, used, ...))`)
  and `#embed`. Anything the stock compiler compiles gives the same result when run (`tests/difftest.py`).
* Whole-program linking with dead code removal, or **separate compilation** into `.v32o` objects and `.v32a`
  archives ([docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md)).
* Two assembly dialects: the default (enhanced) uses `v32as` features (`.local` labels, `label+N` operands);
  `--standard` writes only what the stock `assemble` reads. Both assemble to identical programs.
* Jump tables for dense `switch`es, constant-offset access to ROM data, unsigned and float conversions,
  register spilling for deep expressions, `__atomic_*` / `__sync_*` and `<stdatomic.h>`.
* `-g` writes the stock `asmfile,asmline,cfile,cline[,function]` debug file; `v32as -g --map` turns it into
  the address-to-C-line file `v32sim` reads.
* The **stock Vircon32 headers** (`video.h`, `string.h`, `misc.h`, ...) are included unmodified and on the default path, so
  programs written for the stock `compile` build as they are; `NULL` is -1 and pointers are true when not `NULL`, as there.
* An **ISO C library** (`--hosted`): `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h`, built by
  v32cc itself into an archive. There is no terminal or file system on the console, so `stdout` goes through a hook and
  files live in memory (see [inc/hosted/README.md](inc/hosted/README.md)), plus, for programs on the console, a text terminal,
  curses, memory-card files and `scanf` (same file). Under an operating system the library has a **POSIX layer** (system calls
  through the kernel's gate; [docs/POSIX.md](docs/POSIX.md)).
* **Two library flavours.** `libc.v32a` (and `libc-std.v32a` for `--standard`) is for the bare console: curses draws on the
  `v32term` screen. `libc-v32nix.v32a` (and `-std`) is for programs run under the v32nix kernel: the same library without the
  terminal, with curses writing cursor-addressing escape sequences to a tty and reading it through termios. Select it with
  `--hosted-libc=v32nix`; there is no run-time switch. `make` builds all four.
* **Self-hosting**: v32cc compiled by v32cc runs on the console (in the emulator) and compiles C files to the same objects
  as the host build (`tests/selfhost.py`).
* Warnings have kinds (`--list-warnings`): `--warn-error` or `--warn-error=kind,-kind`, `-Wkind`, `-Wno-kind`. `--yield-points[=N]` inserts
  preemption checks for a scheduler (function entry, loop back-edges; `no_yield` opts out).
* Conventions for operating-system code: `main(argc, argv)` filled in by a `v32_main_args` hook,
  `v32_main_exit(status)`, `-e` entry function, `-k` keep symbols, `--data-base`, `#texture` / `#sound` with
  `--rom-xml` for `packrom`.

`v32cc --help` lists every option. Known limits: `long long` is 32 bits, a plain `char`/`short` is a whole word (only `int8_t`..`uint16_t` wrap), RAM is assumed zeroed at start-up. The ISO library has no real console or file system behind it unless the environment supplies one.

## Tests

```
tests/run.py ASSEMBLE VRUN V32CC WORKDIR      # self-checking programs: whole-program and separate builds
V32_AS=bin/v32as ...                          # also builds everything in the enhanced syntax
V32_SIM, V32_PACKROM, V32_BIOS ...            # also runs each test as a cartridge in v32sim
tests/linkerr.py V32CC WORKDIR                # link diagnostics, ROM definition output
tools/nixcheck.py ...                         # builds and tests v32nix with v32cc alone
make check                                    # cheap: compiler, link diagnostics, stages, hints, debug info (no console needed)
make test                                     # tests/run.py + tests/linkerr.py (needs the stock assemble and vrun)
tests/selfhost.py V32CC V32AS VRUN WORKDIR    # the compiler, built by itself, compiles its own sources on the console
tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c   # against the stock compiler (needs its `compile`)
```

`ASSEMBLE` is the stock `assemble` (it builds without SDL if `SDL.h` is stubbed, it only uses it for the base
path) and `VRUN` is `tools/vrun` ([tools/build-vrun.sh](tools/build-vrun.sh), against the ComputerSoftware sources).

## More

* [docs/DESIGN.md](docs/DESIGN.md): how the compiler works, the ABI, and the decisions behind it.
* [docs/HINTS.md](docs/HINTS.md): `-O1` / `--emit-hints`, the `;@` comments that tell `v32opt` the calling convention, which frame words have their address taken, and which accesses are volatile; also what the source asks of the optimizer (`#pragma unroll` / `nounroll`, `inline`, `__attribute__((always_inline, hot, cold))`).
* [docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md): objects, archives and how linking works.
* [docs/TOOLS.md](docs/TOOLS.md): what v32cc needs from, and gives to, `v32as`, `v32sim`, `V32DOS`, `v32nix`.
* [docs/POSIX.md](docs/POSIX.md): the POSIX layer, and curses on the cartridge and on v32nix.
* [docs/MEMORY.md](docs/MEMORY.md), [docs/STAGES.md](docs/STAGES.md), [docs/DEBUG.md](docs/DEBUG.md): memory use of the compiler, the three-stage pipeline, the `-g` debug output.
* [NOTES.md](NOTES.md): status and the to-do list.

Released under the license in [LICENSE](LICENSE).
