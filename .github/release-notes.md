**v32cc** is a C compiler for [Vircon32](https://www.vircon32.com), written in C. It takes the place of the stock `compile` tool: C goes in, Vircon32 assembly comes out, and you finish the build with the usual tools (`v32as` or the stock `assemble`, then `packrom`). Programs written for the stock compiler build unchanged, with the stock headers. Run as `compile` (a link or a copy under that name) or with `--stock-mode`, v32cc **replaces the stock compiler**: it builds whatever the stock compiler builds, and the programs behave the same, so existing build scripts work unchanged.

## What's different from the stock C compiler

- **Normal C.** Much more of standard C than the stock dialect: `static`, `unsigned`, `volatile` and `inline`, the `?:` operator, full `#if` / `#elif` expressions, variadic functions, structs and unions passed and returned by value, designated initializers, compound literals, `_Static_assert`, `<stdatomic.h>`, and useful GNU extensions (statement expressions, `__attribute__`, range designators). `docs/CONFORMANCE.md` lists what is covered from C89 to C23 and what isn't.
- **A drop-in for the stock compiler.** Run as `compile` (or with `--stock-mode`), v32cc takes the stock compiler's command line, its assembly output and its dialect wherever that differs from C: `Texture* a, b` declares two pointers, structs compare with `==`, globals may be initialized at run time, `>>` is logical, float constants are rounded as the stock compiler writes them, include names are found as on Windows. Checked against the stock compiler on its own test programs and on the official and community games (vircon32/ConsoleSoftware, CommunityContent): every one of the 75 programs it builds builds, and the cartridges draw and play the same. Under its own name v32cc stays a C compiler.
- **Multiple source files.** Compile a whole project in one command (`v32cc a.c b.c -o game.asm`), or compile each file to a `.v32o` object (`-c`), pack objects into `.v32a` libraries (`--archive`) and link them later, with `make`-style dependency files (`-MD`). The linker drops unused code and reports undefined or duplicate symbols with their file and line.
- **Cartridge hints in the source.** `#title`, `#version`, `#texture`, `#sound` and `#tone` lines in your C source let v32cc write the cartridge's ROM definition for `packrom` (`--rom-xml`), plus ready-to-run `Make.sh` / `Make.bat` / Makefile build scripts that convert the images and sounds and pack the cartridge (`--build-scripts`).
- **Music and maps from their own files.** `#tone` brings in a V32SYNTH `.tone` file (instruments, songs and sound effects written as notes) with its player, `<v32synth.h>`; `#tilemap` puts a layer of a [Tiled](https://www.mapeditor.org) map in ROM as an array.
- **Hints for the optimizer.** v32cc's code is straightforward on purpose; with `-O1` and up it annotates its assembly with what it knows (calling convention, which locals have their address taken, volatile accesses) so the separate `v32opt` optimizer can work safely. Your source can ask for more: `#pragma unroll`, `inline`, and `__attribute__((always_inline, hot, cold))`.
- **A C library.** `--hosted` links a real C library built for the console: `stdio` (with exact float `printf` and `scanf`), `stdlib` and `malloc`, `string`, `math`, `time`, `setjmp`, `assert`, `errno`, plus an on-screen text terminal, curses, and files on the memory card. A second flavour (`--hosted-libc=v32nix`) runs programs under the v32nix operating system, with a POSIX layer, threads, regular expressions, System V IPC and asynchronous I/O.
- **Both assemblers.** By default v32cc writes assembly for `v32as` (local labels, `label+N` operands); `--standard` writes only what the stock `assemble` reads. Both give the same program.
- **Debugging and diagnostics.** `-g` writes the line and variable information that `v32as` and the `v32sim` debugger use to step through C source. Warnings have named kinds you can switch on, off, or into errors one by one (`-Wkind`, `--warn-error=kind`, `--list-warnings`).
- **Self-hosting.** v32cc compiled by v32cc runs on the console and compiles its own sources to the same objects as the host build.

Still the same as the stock compiler: every type is one 32-bit word (`sizeof(char) == sizeof(int) == 1`, `long long` is 32 bits unless you build with `--long-long=64`), `NULL` is -1 by default (`--null 0` changes it; `--hosted` uses 0), `asm { ... }` blocks and `embedded` data files work as they do there. The README and `NOTES.md` list the known limits.

## Downloads

Pick the zip for your system: `v32cc-@VERSION@-<os>-<arch>.zip`.

| System | Architectures |
| --- | --- |
| Windows | x86_64, arm64 |
| macOS | x86_64 (Intel), arm64 (Apple silicon), once they are built: GitHub does not always have a Mac free |
| Linux | x86_64, arm64, armv7 and armv8 (Raspberry Pi) |
| OpenBSD 7.9, Haiku R1/beta6 | included when their (optional) builds succeeded |

Each zip unpacks straight into your `v32tools` folder (`/usr/local/Vircon32/v32tools`, or `C:\Program Files\Vircon32\v32tools` on Windows) and holds `v32cc`, its headers (`include/v32cc/`), the C libraries (`library/v32cc/`), the documentation and the manual pages (`docs/v32cc/`: the README, the user guide `docs/USAGE.md` and the section 1 man pages in English, Spanish (`es/`) and French (`fr/`)). v32cc finds its headers and libraries next to itself, so it works wherever you unpack it. Check a download against `SHA256SUMS.txt`. Everything in the zip is named for v32cc, so it sits beside v32as, v32lua and the other tools, also when a bundle such as the v32tools collection or Vircon32's ExtendedDevTools installs them together; it does not replace the stock `compile` unless you link it under that name. You also need an assembler (`v32as`, a separate project, or the stock `assemble` with `--standard`) and the Vircon32 DevTools (`packrom`, `png2vircon`, `wav2vircon`) on your `PATH` to make cartridges.

## What's new since 20261207-release

**New**

- **V32SYNTH, a tone synth** (`#tone NAME "file.tone"`, `<v32synth.h>`, `docs/SYNTH.md`): 12 voices on SPU channels 4 to 15, with separate volumes for music, effects and each voice. The `.tone` format is the one v32as, v32c++, v32lua, v32csharp, V32BASIC and MEDIAtoVIRCON use too.
- **Tile maps** (`#tilemap`): a layer of a Tiled `.tmx` map, or a converted `.vmap` with its width, as `NAME[y][x]` in ROM, with its sizes as macros.
- **64-bit `long long`**, opt-in and experimental: `--long-long=64` (`docs/LONGLONG.md`).
- **A constant-time heap**, opt-in and experimental: `<v32tlsf.h>`, or `--malloc=tlsf` to put `malloc` on it (`docs/TLSF.md`).
- **More of the hosted C library**: `<regex.h>`, `<fnmatch.h>`, `<glob.h>`, `<semaphore.h>`, `<aio.h>`, System V shared memory, semaphores and message queues, and more POSIX calls. Those that need a kernel work under v32nix. `v32_card_file()` lists the files on the memory card.
- **Hints for v32opt** about calls through pointers and checks that do not return, so that it can keep more values in registers.

**Changed**

- **The start code now zeroes the globals.** It used to rely on RAM being zero, which is not so when the BIOS has left data there. `--no-clear-globals` gives the old start code.
- `fwrite` and `fread` move whole blocks on memory card files, which makes large saves much faster.

**Fixed**

- `fwrite` and `fread` stopped at a word of -1, so a save that held one was cut short.
- `--stock-mode`: the first element of a global array may be set at start-up, a global struct may be copied from another, and an initializer may call a function that returns a struct.
- `--rom-xml` wrote a wrong path to the `.vbin` on macOS, the BSDs and Windows when the output was in a folder.
- A plain label in an `asm` block no longer breaks the function's own local labels under v32as.

See [CHANGES.md](https://github.com/wedge1020/v32cc/blob/main/CHANGES.md) for the full history.

## Quick start

```sh
v32cc game.c -o game.asm                      # one step, like the stock compile
v32as game.asm                                # -> game.vbin

v32cc --standard game.c -o game.asm           # or for the stock assembler
assemble game.asm -o game.vbin

v32cc -c player.c; v32cc -c level.c           # separate compilation
v32cc player.v32o level.v32o -o game.asm

v32cc game.c -o game.asm --rom-xml game.xml   # with #title / #texture lines: the ROM definition and Make.sh / Make.bat
```

See the [README](https://github.com/wedge1020/v32cc#readme) and `docs/USAGE.md` for the full guide, and `man v32cc` for every option. Bug reports and feature requests are welcome in the issues.
