# Using v32cc: from a `.c` file to a cartridge

This page is a walk through the everyday jobs: installing the compiler, building a first cartridge, splitting a
project into several files, describing the cartridge from the source, using the C library, debugging and optimizing,
and moving a program over from the stock `compile`. It assumes you know C and the stock toolchain
(`compile` -> `assemble` -> `packrom`). Every command here was run; the output shown is real.

The details live elsewhere: the full option list is `v32cc --help` and [`man v32cc`](../man/man1/v32cc.1);
the dialect and its deviations from ISO C are in [CONFORMANCE.md](CONFORMANCE.md); the C library is
[`man v32cc-libc`](../man/man3/v32cc-libc.3) and [`inc/hosted/README.md`](../inc/hosted/README.md).

---

## 1. Installing

### From a release zip

Unpack the zip into the Vircon32 tools folder, so that you get:

```
v32tools/
    v32cc            (v32cc.exe on Windows)
    include/v32cc/   the headers: stock Vircon32 (vircon32/), freestanding, and the C library's (hosted/)
    library/v32cc/   libc.v32a  libc-std.v32a  libc-v32nix.v32a  libc-v32nix-std.v32a
    docs/v32cc/      this guide, the design notes, the man pages
```

Put `v32tools` on your `PATH` (or call `v32cc` by its path) and check:

```bash
v32cc --version
```

The zip's layout is the `v32tools` folder's, and every file it adds is named for v32cc (`include/v32cc/`, `library/v32cc/`,
`docs/v32cc/`), so it unpacks beside v32as, v32lua and the other tools without touching theirs. Bundles of the Vircon32
tools (the v32tools collection, or Vircon32's ExtendedDevTools) may install it together with them; it does not replace
the stock `compile` unless you link it under that name (section 7).

The compiler needs no environment variable and no option to find its headers and library: it looks beside its own executable
(after following symbolic links). Moving the whole folder is fine.

### How the compiler finds its files

Relative to the directory `<dir>` that holds the executable, then the locations compiled in at build time
(`V32CC_INCDIR`, `V32CC_LIBDIR`; the default build uses `/usr/local/Vircon32/v32tools/include/v32cc` and `.../library/v32cc`):

| Looked for | in, in this order |
|---|---|
| headers | `<dir>/inc`, `<dir>/../inc`, compiled-in include dir, `<dir>/../Vircon32/v32tools/include/v32cc`, `<dir>/include/v32cc` |
| the same, with `--hosted` | each of those followed by `/hosted` |
| the same, unless `--freestanding` | each of those followed by `/vircon32` (the stock headers) |
| library archives (`--hosted`) | `<dir>/lib`, `<dir>/../lib`, compiled-in library dir, `<dir>/../Vircon32/v32tools/library/v32cc`, `<dir>/library/v32cc` |

So these all work, and they are the layouts the build produces:

| Layout | Compiler | Headers | Library |
|---|---|---|---|
| in the source tree (`make`) | `bin/v32cc` | `inc/` | `bin/lib/` |
| `make install` | `~/.local/lib/v32cc/bin/v32cc`, linked from `~/bin/v32cc` | `~/.local/lib/v32cc/inc/` | `~/.local/lib/v32cc/bin/lib/` |
| `make sysinstall`, `cmake --install` (Unix) | `/usr/local/bin/v32cc` | `/usr/local/Vircon32/v32tools/include/v32cc/` | `/usr/local/Vircon32/v32tools/library/v32cc/` |
| release zip, Windows CMake install | `v32tools/v32cc[.exe]` | `v32tools/include/v32cc/` | `v32tools/library/v32cc/` |

`-I dir` adds to the front of the header path; `--nostdinc` removes all of it.
The stock Vircon32 headers (`video.h`, `input.h`, ...) are in the `vircon32/` subfolder and are on the path by default, so
`#include "video.h"` works as it does with the stock compiler. `-MD` (section 3) lists what was actually read; `-v` only prints `compiling file.c` for each source.

### From source

You need a C99 compiler and `make`; nothing else (the lexer and parser are hand-written; Python 3 only for the tests).

```bash
make                 # bin/v32cc, and the C library: bin/lib/libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
make check           # the cheap self-test (needs python3, no console)
make install         # into ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall      # system-wide, may need sudo: /usr/local/bin, /usr/local/Vircon32/v32tools/..., docs and man pages
```

`make sysinstall DEST_LANG=es` (or `fr`; the default is `en`) installs the documents and the section 1 man pages in Spanish (or French) under their
usual names; whatever is not translated is installed in English.

`make sysinstall PREFIX=/opt` (or `VROOT=`, `MANDIR=`, `DESTDIR=`) changes the places; the header and library directories are compiled into the
binary as a fallback, so the Makefile rebuilds it when they change. A clean `make` takes a few seconds.

With CMake (the same layout; Windows installs under `v32tools/` as in the zip):

```bash
cmake -S . -B build-cmake            # MSYS2/MinGW: add -G "MSYS Makefiles"; not in ./build, which the Makefile owns
cmake --build build-cmake
cmake --install build-cmake          # --prefix DIR or -DCMAKE_INSTALL_PREFIX=DIR to choose where
```

The man pages are installed with either; read one from the tree with `man -l man/man1/v32cc.1`.

### What else you need

`v32cc` writes assembly, so you need an assembler: **`v32as`** (default; understands everything `v32cc` writes) or the stock `assemble`
(then add `--standard`). To make a cartridge you need `packrom`, and for pictures and sounds `png2vircon` and `wav2vircon`, all from
the stock Vircon32 tools. Optional: `v32opt` (optimizer, section 6) and `v32sim` (debugger, section 6).

---

## 2. A first program

`hello.c`, with the stock headers:

```c
// hello.c -- Hello, Vircon32
#include "video.h"
#include "time.h"

int main( void )
{
    while( 1 )
    {
        clear_screen( color_black );
        print_at( 100, 100, "Hello from v32cc!" );
        end_frame();
    }
    return 0;
}
```

### With v32as

```bash
v32cc hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as hello.asm                       # -> hello.vbin
packrom hello.xml -o hello.v32        # -> the cartridge
```

`--rom-xml` writes the ROM definition that `packrom` reads. You could write it by hand, but `packrom` insists on `<textures>` and `<sounds>`
elements, even empty ones, and `v32cc` writes them:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="hello" version="1.0" />
    <binary path="hello.vbin" />
    <textures>
    </textures>
    <sounds>
    </sounds>
</rom-definition>
```

Without `--no-build-scripts`, `--rom-xml` also writes `Make.sh` and `Make.bat` next to the source and a second definition, `helloOpt.xml`
(section 4). I left them out to keep the example small.

### With the stock assembler

The stock `assemble` reads only the stock syntax, so ask for it:

```bash
v32cc --standard hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
assemble hello.asm                    # -> hello.vbin
packrom hello.xml -o hello.v32
```

The default ("enhanced") and `--standard` output assemble to the identical program: the two `hello.vbin` (728 bytes) and the two `hello.v32` (856 bytes)
compared equal. `--asm-syntax=enhanced` and `--asm-syntax=standard` are the long forms.

### Running it

Load `hello.v32` in any Vircon32 emulator. To check from a script, v32sim's headless runner works on the same files:

```bash
v32orun --bios StandardBios.v32 --cart hello.v32 -f 700 -g | grep 'pt=(100,100)' | head -1
# F250 GPU DrawRegion tex=-1 reg=72 pt=(100,100) ... SCREEN=(100.00,100.00 10.00x20.00)
```

(`reg=72` is `H`; the BIOS start-up screen runs for the first 250 frames.)

Other options to know on day one: `-o` names the output (default: the first input with `.asm`; `-o -` is standard output; a missing folder in the path is created, so `-o obj/game.asm` works in a fresh tree, and so do `--rom-xml`, `-MF` and the other output files);
`-b` builds a BIOS instead of a cartridge (you must define `error_handler()`); `-E` only preprocesses; `-v` names each input as it is compiled;
`--stats` prints sizes and memory use; `--help` lists everything.

### Warnings

```bash
v32cc -Wall w.c -o w.asm
```
```
w.c:6:16: warning: 'x' is used uninitialized [-Wuninitialized]
w.c:3:9: warning: unused variable 'unused' [-Wunused-variable]
w.c:1:5: warning: control reaches the end of non-void function 'f' [-Wmissing-return]
w.c:8:25: warning: 'long long' is a 32-bit word on Vircon32 [-Wlong-long]
```

Each warning has a kind: `-Wkind` / `-Wno-kind` switch it, `--warn-error` (all) or `--warn-error=kind,-kind` make some of them errors, `-w` silences all,
`--list-warnings` lists the kinds and which are off by default. `-Wall` and `-Wextra` are the same and turn on the four lint kinds above and `tag-as-type` (a struct tag used as a type name, section 7).

---

## 3. Projects with several files

### Objects, archives, linking

`-c` compiles each source to an object (`.v32o`) without linking; the linker is `v32cc` itself, which takes sources, objects and archives
(`.v32a`) in any mix, recognised by content:

```bash
v32cc -c main.c                                  # -> main.v32o
v32cc -c util.c                                  # -> util.v32o
v32cc --archive -o libutil.v32a util.v32o        # pack objects into an archive
v32cc main.v32o libutil.v32a -o prog.asm         # link: -> prog.asm
v32as prog.asm
```

The link keeps only what can be reached from `main` (or the function named by `-e`). `--archive` first cuts each object into the pieces that
can be linked alone, so a program that calls one function of a library gets that function and what it needs. Members of an archive are
pulled in only when they define something that is needed. To keep something nobody calls, use `-k name` (or `-k 'PREFIX*'`, quoted) or
`__attribute__((used))`, and see what survived with `--print-kept`:

```bash
v32cc main.c util.c -k 'util_*' --print-kept -o prog.asm
```
```
# v32cc symbols v1: kind,name,address,words,cfile,cline
F,end_frame,@__function_end_frame,0,.../inc/vircon32/time.h,174
F,clear_screen,@__function_clear_screen,0,.../inc/vircon32/video.h,453
F,main,@__function_main,0,main.c,4
F,util_a,@__function_util_a,0,util.c,1
F,util_b,@__function_util_b,0,util.c,2
F,util_unused_c,@__function_util_unused_c,0,util.c,3
# rodata-words 0
```

`--keep-data` keeps all global variables, `--allow-undefined` lets the link finish with a call to a label that the assembler step must supply.

Rules to remember:

* Options that affect parsing and code generation (`-I -D -U --hosted --freestanding --null --standard --long-long= --malloc= -g --yield-points -O --emit-hints`)
  belong to the `-c` step; link options (`-b -e -k --data-base --keep-data --allow-undefined`) belong to the link.
  `--hosted` is given again at the link, which is where the library is added. `-g` and `--emit-hints` go to both steps.
* An object records the assembly syntax it was compiled for: an enhanced object cannot be linked into a `--standard` program.
  Objects are tied to the compiler version that wrote them; rebuild after upgrading.
* Files named by `embedded` and `#embed` are read at link time from the path recorded when the object was compiled: keep the working
  directory, or use `--embed-paths=absolute`.
* `#title`, `#version` and the `#texture` / `#sound` lists **are** stored in objects, and a link uses them (section 4).
* The same headers should be seen by every file; `#texture` / `#sound` numbering is per translation unit with `-c`.

### Dependency files

`-MD` writes a Make rule next to the output (`main.v32o` gives `main.d`), listing the source and every header read, and
`-MMD` leaves out the compiler's own headers (the stock ones), which is what you usually want:

```bash
v32cc -c -MMD src/player.c -o obj/player.v32o
cat obj/player.d
# obj/player.v32o: src/player.c src/game.h src/player.h
```

`-MF file` names the dependency file (needed when reading standard input) and `-MT target` the target in it. At the link, `-MD` writes
`prog.d` for `prog.asm`, naming the objects and archives given at the link as well.

### A small Makefile

This builds the project in `src/` (`main.c`, `player.c`, headers, a texture and a sound) through separate objects. It was run with `png2vircon` and
`wav2vircon` standing in as stubs; with the real tools the last step makes the cartridge.

```make
V32CC = v32cc
V32AS = v32as
NAME  = game

MAIN  = src/main.c
OTHER = $(filter-out $(MAIN),$(wildcard src/*.c))
OBJ   = $(OTHER:src/%.c=obj/%.v32o)

all: $(NAME).v32

$(NAME).v32: $(NAME).xml $(NAME).vbin ship.vtex beep.vsnd
	packrom $(NAME).xml -o $@

# main.c (with #title, #version and the #texture / #sound lines) is compiled in the link command here;
# it could as well be an object: all of these travel in .v32o files to the link's ROM definition.
$(NAME).asm: $(MAIN) $(OBJ)
	$(V32CC) -MMD $(MAIN) $(OBJ) -o $@ --rom-xml $(NAME).xml --no-build-scripts

$(NAME).xml: $(NAME).asm ;

$(NAME).vbin: $(NAME).asm
	$(V32AS) $<

obj/%.v32o: src/%.c
	@mkdir -p obj
	$(V32CC) -c -MMD $< -o $@

ship.vtex: src/gfx/ship.png
	png2vircon $< -o $@
beep.vsnd: src/sfx/beep.wav
	wav2vircon $< -o $@

clean:
	rm -rf obj $(NAME).asm $(NAME).xml $(NAME).vbin $(NAME).v32 $(NAME).d *.vtex *.vsnd

-include $(OBJ:.v32o=.d) $(NAME).d
.PHONY: all clean
```

`make` then prints:

```
v32cc -c -MMD src/player.c -o obj/player.v32o
v32cc -MMD src/main.c obj/player.v32o -o game.asm --rom-xml game.xml --no-build-scripts
v32as game.asm
png2vircon src/gfx/ship.png -o ship.vtex
wav2vircon src/sfx/beep.wav -o beep.vsnd
packrom game.xml -o game.v32
```

Touching `src/game.h` rebuilds both files; touching `src/player.c` rebuilds `player.v32o` and relinks.

If you prefer not to write the Makefile, `--build-scripts=make` writes one for you (section 4).

---

## 4. Describing the cartridge in the source

The stock tools want a hand-written XML for each cartridge. `v32cc` reads six directives (all but `#tilemap` are v32c++'s, not the stock
compiler's) and writes the XML, and the scripts that build the cartridge, itself:

| Directive | Meaning |
|---|---|
| `#title "text"` | Cartridge title; at most 63 characters are kept. The last one seen wins. Default: the output file's name without extension. |
| `#version text` | Cartridge version, written as it is, as `major.minor` (`1.2`, `3.0`): `packrom` refuses a version without a dot, so v32cc warns (`-Wrom-hint`) about one such as `3`. Default `1.0`. |
| `#texture NAME "path/image.png"` | Adds a texture. `NAME` becomes a macro for its index (0, 1, 2, ... in order of appearance; the same file again keeps its index). |
| `#sound NAME "path/sound.wav"` | The same for a sound. |
| `#tone NAME "path/music.tone"` | V32SYNTH: reads the `.tone` file, adds one `#sound` per waveform it uses, puts the bank in ROM and defines `NAME_song`, `NAME_instrument`, ... for `synth_play` and the rest of `<v32synth.h>` ([SYNTH.md](SYNTH.md)). |
| `#tilemap NAME "level.tmx" ["Layer"]`, `"ground.vmap" WIDTH [HEIGHT]` | A layer of a Tiled map (or a converted `.vmap`) as `static const int NAME[height][width]` in ROM, with `NAME_WIDTH` ... (below). |

Put them in one header that every unit includes. `src/game.h`:

```c
// game.h -- cartridge hints, in one header every unit includes
#title   "Space Shooter"
#version 1.2
#texture TEX_SHIP "gfx/ship.png"
#sound   SND_BEEP "sfx/beep.wav"
```

and `src/game.c`:

```c
#include "video.h"
#include "time.h"
#include "audio.h"
#include "game.h"

int main( void )
{
    select_texture( TEX_SHIP );
    define_region_topleft( 0, 0, 15, 15 );
    select_region( 0 );
    select_sound( SND_BEEP );
    while( 1 )
    {
        clear_screen( color_black );
        draw_region_at( 312, 172 );
        end_frame();
    }
}
```

Paths in the directives are searched relative to the including file, then the `-I` directories. A `.png` or `.wav` that is not found is a warning (`-Wrom-hint`)
that names the path as written and the folders looked in; the build scripts then expect the file where the including file's folder would have it.
With `-c` (and through `-E`) the object carries that place too, as an absolute path (the file where it was found, or where the including file's folder would have it),
so a later link run from another folder converts the same file a whole-program build does.

### Tile maps: `#tilemap`

```c
#tilemap LEVEL "maps/level.tmx"            // the map's first tile layer
#tilemap WALLS "maps/level.tmx" "walls"    // the layer called "walls"
```

The line behaves as if this had been written there (for a 40 x 30 map of 16 x 16 tiles):

```c
#define LEVEL_WIDTH 40
#define LEVEL_HEIGHT 30
#define LEVEL_TILE_WIDTH 16
#define LEVEL_TILE_HEIGHT 16
static const int LEVEL[30][40] = { ... };
```

so `LEVEL[y][x]` is the tile at column `x`, row `y` (top row first). The numbers are those of the stock `tiled2vircon`: the tile's id
minus the map's first id, so an empty place and tile 0 are both 0. Flipped and turned tiles lose their flip marks (a `-Wrom-hint`
warning). The array is in ROM, also with `--stock-mode`, and needs no conversion step or ROM definition entry. Being `static`, it can
sit in a header that several units include: each unit that reads it has its own copy in the cartridge, and a unit that does not
stores nothing (but `--stock-mode` and `--keep-data` keep unused data).

The file is looked for like that of the other directives (below); a full path is accepted, and `-MD` lists it. Layer data may be CSV,
Base64 (plain, zlib or gzip) or XML. A missing file or layer, a damaged or infinite map, and a second `#tilemap` of the same name with
another file or layer are errors; the same line again (a header read twice) is ignored. `-E` writes the array out, so its output no
longer needs the `.tmx`.

**Maps already converted (`.vmap`).** The stock `tiled2vircon` and `MEDIAtoVIRCON map.tmx` write one `.vmap` for each layer: only the
tile numbers, a 32-bit word each, row by row.

```c
#tilemap GROUND "ground.vmap" 40 30        // 40 x 30 tiles
#tilemap SKY "sky.vmap" 40                 // 40 wide; the height is worked out
```

The file does not say how wide the map is, so `WIDTH` is needed, in tiles; `HEIGHT` is checked if given. Both are plain whole numbers,
not macros. Give both: a wrong width that happens to divide the number of tiles gives a skewed map unnoticed. There is
`GROUND_WIDTH` and `GROUND_HEIGHT`, but no tile size. A number below 0 stays as it is. A missing width, a size the tiles do not fill and
a file that is no `.vmap` (empty, or not 4 bytes per tile) are errors. `tiled2vircon` writes 0 for a tile flipped horizontally; releases
up to v26.11.05 also write a broken file from a map whose Tile Layer Format is Base64 (use CSV there, or `MEDIAtoVIRCON`). If you
have the `.tmx`, naming that is simpler.

### The ROM definition: `--rom-xml`

```bash
cd src
v32cc game.c -o ../game.asm --rom-xml ../game.xml -v
```
```
compiling game.c
wrote build scripts (sh,bat) to /.../src
```

writes `../game.asm`, `../game.xml`, `../gameOpt.xml`, and `Make.sh` / `Make.bat` in `src/`. (`gameOpt.xml`, the definition of the optimized twin, is written whenever
`--rom-xml` is given, also with `--no-build-scripts`: whatever a script or Makefile runs makes every file it needs later.) `game.xml`:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="Space Shooter" version="1.2" />
    <binary path="game.vbin" />
    <textures>
        <texture path="ship.vtex" />
    </textures>
    <sounds>
        <sound path="beep.vsnd" />
    </sounds>
</rom-definition>
```

As `packrom` reads every path relative to the XML file, `v32cc` names the binary by its path from the XML's folder (`<binary path="../build/g.vbin" />`
for `-o build/g.asm --rom-xml obj/g.xml`) and names the converted files (`.vtex`, `.vsnd`) next to the definition, by
base name (a name that clashes gets `_2`, `_3`, ...). `gameOpt.xml` is the same cartridge for the optimized build (section 6): binary
`gameOpt.vbin`, title `Space Shooter [optimized]`. `-b` makes `type="bios"`.

**`--rom-xml-ext`** names the converted resources by the source's own path with only the extension changed (`gfx/ship.png` becomes `gfx/ship.vtex`),
so a Makefile pattern rule `%.vtex: %.png` can do the conversion in place. Put the XML next to the sources then, because the paths are relative to it:

```
$ v32cc src/game.c -o game2.asm --rom-xml game2.xml --rom-xml-ext --no-build-scripts
    <texture path="gfx/ship.vtex" />
    <sound path="sfx/beep.vsnd" />
```

**With separate compilation** the `#title`, `#version`, `#texture` and `#sound` hints all travel in the objects: a link of `.v32o` files writes the title and version
the objects carry (the last one seen wins; two different ones give a `-Wrom-hint` warning). Only a link that sees no hints at all writes `title="game" version="1.0"` (name of the output;
default version). The Makefile of section 3 compiles `main.c` in the link command, which works as well.

### Build scripts: `--build-scripts`

Whenever `--rom-xml` is given, `v32cc` also writes `Make.sh` and `Make.bat` (the default `--build-scripts=sh,bat`), next to the first source, or in its parent when
the source is in a `src/` folder and the output in a sibling such as `obj/`. They change into their own folder first. `--build-scripts=sh,bat,make` adds a `Makefile`; `--build-scripts`
alone also works without `--rom-xml` (the definition is then `output.xml`). `--no-build-scripts` never writes them (use it when your own Makefile is the build),
`--build-script-dir=DIR` puts them in another directory (created if need be), and `--assembler=CMD` (or the environment variable `V32CC_ASSEMBLER`) names the assembler they use; the default is `v32as`. The stock assembler (`assemble`) does not read
the enhanced syntax v32cc writes by default, so naming it without `--standard` is a warning (`-Wbuild-script`): add `--standard`.

`src/Make.sh` of the example (shortened):

```bash
V32CC="${V32CC:-v32cc}"; need_tool "$V32CC"; need_tool v32as      # PACKROM, PNG2VIRCON, ... in the same way
"$V32CC" game.c -o ../game.asm --rom-xml ../game.xml --no-build-scripts || abort_build
if [ "$HAVE_OPT" = 1 ]; then "$V32OPT" $V32OPT_FLAGS ../game.asm -o ../gameOpt.asm || ...; fi   # v32opt -O3 by default
v32as -c ../game.asm -o ../game.vbin || abort_build
"$TEXCONV" gfx/ship.png -o ../ship.vtex || abort_build            # png2vircon, or MEDIAtoVIRCON
"$SNDCONV" sfx/beep.wav -o ../beep.vsnd || abort_build            # wav2vircon, or MEDIAtoVIRCON
"$PACKROM" ../game.xml -o bin/game.v32 || abort_build             # and bin/gameOpt.v32 with v32opt
```

A script that already exists and does not carry the line "Generated by v32cc" is never overwritten (warning kind `build-script`); one whose text would not change is left alone.
The script runs the compiler again with `--no-build-scripts`, so it does not rewrite itself. The generated `Makefile` runs the compiler once for the assembly and both XML files
(the XML files depend on the assembly and have no recipe of their own), and its pack rules create `bin/`.

#### Makefile, other media formats and messages

The following works the same way in the build scripts of v32as, v32cc, v32c++ and v32lua.

* **Which scripts.** `--build-scripts=sh,bat,make` takes any of the three. `--rom-xml` writes `sh,bat` by default. `--build-script-dir=DIR` (or `--build-script-dir DIR`) puts them elsewhere. `--title-opt=TEXT` and `--no-diff-opt-title` set the title of the optimized cartridge. The scripts change into their own folder first, so they can be run from anywhere.
* **The Makefile** (GNU make) has the steps of `Make.sh`: `make` builds, `make clean` removes what it built. It rebuilds what changed, following the sources and headers. A `Makefile` without the `Generated by v32cc` mark is never replaced.
* **Variables**, in the environment of `Make.sh` / `Make.bat` or on the `make` command line: `V32CC`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` and `V32OPT` name programs; `V32OPT_FLAGS` replaces `-O3`; `NO_OPT=1` skips the optimized build.
* **Textures and sounds.** `.png` and `.wav` files are converted by the DevTools' `png2vircon` and `wav2vircon`; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) stands in when the stock converter is not found, or always with `FORCE_MEDIACONV=1`. Other media (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... textures; `.mp3`, `.ogg`, `.flac`, `.opus`, ... sounds) are converted by `MEDIAtoVIRCON`, which only a project that declares such a file needs. In a BIOS build the sounds it converts get `--bios` (the BIOS sound limit). A `.vtex` or `.vsnd` needs no conversion.
* **Equal names.** Two files that would become the same converted file (`a.png` and `a.jpg` in one folder) are written as `a.vtex` and `a_2.vtex`.
* **A failing optimized step** is a warning, and the regular cartridge is still built (`make` goes on too). An older `bin/NAMEOpt.v32` is removed.

The messages:

```
note: v32opt not used -- skipping the optimized (Opt) build
warning: v32opt failed -- skipping the optimized (Opt) build
warning: the optimized code did not assemble -- skipping the optimized (Opt) build
warning: the optimized cartridge was not packed
ERROR: NAME is needed to build, but was not found in PATH
ERROR: NAME is needed to convert media other than PNG and WAV, but was not found in PATH
```

```
v32cc ... --build-scripts=sh,bat,make ...
make
make NO_OPT=1
MEDIACONV=/opt/v32/MEDIAtoVIRCON ./Make.sh
```

---

## 5. The C library

Programs for the console use the stock headers, which are small and word-oriented. If you want ISO C (`printf`, `malloc`, `strtod`, `qsort`, `setjmp`, ...):

```bash
v32cc --hosted hello.c -o hello.asm
```

`--hosted` searches the library's headers before the stock ones (where both have a `string.h`, `math.h` or `time.h`, the library's wins; `video.h`, `input.h` and the other console
headers stay available, and the library's `time.h` still declares `end_frame()`), sets `NULL` to 0 (unless you give `--null`), links `libc.v32a` (`libc-std.v32a` with `--standard`),
and makes returning from `main` call `exit`. Give it again at the link of separately compiled objects. Dead-code removal still applies, so you pay only for what you use.

The console has no terminal and no file system, so output goes through a hook. A program that just wants to print connects the library's 80x24 text terminal first:

```c
#include <stdio.h>
#include <v32term.h>

int main( void )
{
    v32_stdio_terminal();               /* stdout/stderr/stdin go to the 80x24 text screen */
    printf( "Hello, %s! 6 * 7 = %d, pi = %.3f\n", "v32cc", 6 * 7, 3.14159 );
    return 0;
}
```

```bash
v32cc --hosted hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as hello.asm && packrom hello.xml -o hello.v32
```

Run, the screen shows `Hello, v32cc! 6 * 7 = 42, pi = 3.142` and, below it, `[Press START]` (when `main` returns with the terminal in use, the exit prompt waits for START and restarts the
cartridge; set `v32_exit_prompt = NULL` to skip it). With `--standard` and `assemble` the program is identical (43,704 bytes in both). Size: this one is large because `printf`'s exact float
conversion and the terminal font come with it; the stock hello of section 2 is 728 bytes.

What is there (see [inc/hosted/README.md](../inc/hosted/README.md) and [CONFORMANCE.md](CONFORMANCE.md)):

| Area | Notes |
|---|---|
| `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h inttypes.h locale.h signal.h` | memory files for `fopen`; `stdout`/`stdin` through hooks; `printf`/`scanf` with floats; `malloc` over a RAM region; `qsort`, `strtod`; math from the console's instructions |
| `<v32term.h>` | the terminal, the gamepad and an on-screen keyboard ([`man v32term`](../man/man3/v32term.3)) |
| `<curses.h>` | classic curses on the terminal, or on a tty under v32nix ([`man v32-curses`](../man/man3/v32-curses.3)) |
| `<v32card.h>` | files on the memory card behind `fopen` ([`man v32card`](../man/man3/v32card.3)) |
| POSIX layer | `unistd.h`, `fcntl.h`, `pthread.h`, ... for programs under an operating system; system calls go through the kernel's gate when there is one ([POSIX.md](POSIX.md)) |
| `<v32arena.h>` | an experimental arena allocator ([ARENA.md](ARENA.md)) |
| `<v32tlsf.h>` | an experimental constant-time heap; `--malloc=tlsf` puts `malloc`/`free` on it, bare or hosted ([TLSF.md](TLSF.md)) |
| `--long-long=64` | 64-bit `long long`, `int64_t`, `%lld`, `strtoll` (experimental, [LONGLONG.md](LONGLONG.md)) |
| not there | `complex.h`, `tgmath.h`, `threads.h`, wide-character I/O, 64-bit `double` |

For a program that runs under the **v32nix** kernel, use the other flavour of the library: `--hosted-libc=v32nix` (the same library without the terminal, with
curses writing escape sequences to a tty). It is `--hosted` plus `libc-v32nix.v32a`; there is no run-time switch.

`--freestanding` leaves out the stock headers, and `--nostdinc` all the compiler's own; with them you supply your own headers with `-I`.

The library's own man pages: [`v32cc-libc(3)`](../man/man3/v32cc-libc.3) is the entry point, with `v32-stdio`, `v32-main`, `v32-heap`, `v32-yield`, `v32-arena`, `v32term`,
`v32-curses`, `v32card`; and one `vircon32-*(3)` page for each stock header (`vircon32-video`, `vircon32-audio`, ...). In the tree, read one with `man -l man/man3/v32cc-libc.3`.

---

## 6. Debugging and optimizing

### Debugging: `-g`

```bash
v32cc -g hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as -g hello.asm
```

`-g` makes `v32cc` write comment markers into the assembly (`;@src FILE:LINE` before each statement, `;@var` for parameters, locals and globals, `;@scope` for blocks), and, next to the output:

| File | What |
|---|---|
| `hello.asm.debug` | `asmfile,asmline,cfile,cline[,function]`, one line per statement: `hello.asm,173,hello.c,5,main` |
| `hello.asm.sym` | the symbols (functions `F`, variables `V`, read-only data `R`) in the format of `--print-kept` |

Then `v32as -g` reads the markers directly and writes the files that the debugger uses, next to `hello.vbin`: `hello.vbin.debug` (address, file, line, function),
`hello.vbin.vars` (the locals as address ranges, e.g. `var,0x20000005,0x2000000B,texture_id,BP+2,int,...`) and `hello.vbin.sym`. The instructions are exactly those of a build
without `-g`. The older way, `v32as -g --map hello.asm.debug hello.asm`, uses the `.debug` side file instead.

With separate compilation give `-g` to the compile and to the link (a link without it removes the markers). Not with `-o -`. The marker format is in [DEBUG.md](DEBUG.md).

In **v32sim**, put the cartridge and its `.vbin.debug` / `.vbin.vars` / `.vbin.sym` files together; they are found next to the cartridge, and with source mode on (`-L C`, or
`set mode = C`) `step` and `next` go by C line, `break FILE:LINE` and `list` work, and `locals` shows the variables of the selected frame. See v32sim's own README
("Source-Level Debugging"); I did not run v32sim for this page.

Note that the stock headers' functions are compiled with your program, so a `step` into `clear_screen` shows lines of `video.h`; a statement that comes from a macro maps to the line of the macro's use.

### Optimizing: `-O1` and `--emit-hints`

**`v32cc` does not optimize.** `-O0`, `-O1`, `-O2`, `-O3` generate exactly the same code. The optimizer is a separate program, `v32opt`, which reads the assembly; `v32cc` helps it
by writing what it knows about its own output as comments that start with `;@`:

```c
static inline int sq( int x ) { return x * x; }

int sum_squares( int* v, int n )
{
    int total = 0;
    #pragma unroll 4
    for( int i = 0; i < n; i++ )
        total += sq( v[i] );
    return total;
}

int main( void )
{
    int data[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    return sum_squares( data, 8 );
}
```

```bash
v32cc -O1 h.c -o h.asm            # same as --emit-hints; --no-emit-hints overrides -O
grep '^;@' h.asm
```

```
;@hints 1 abi=caller-save
;@fn __function_sq_s0 inline leaf escapes=none
;@fn __function_sum_squares escapes=none
;@loop unroll=4
;@fn __function_main escapes=-8..-1
```

The comments say which functions are leaves, which frame words have their address taken (`escapes=`), which accesses are volatile (`;@v`), and what you asked of the optimizer in the source.
They do not change the program. `v32opt` itself is a separate tool: the generated `Make.sh` calls `v32opt -O3 game.asm -o gameOpt.asm` and builds a second, optimized cartridge when
`v32opt` is on the `PATH` (`NO_OPT=1 ./Make.sh` skips it; `make NO_OPT=1` with the generated Makefile). `V32OPT=PATH` uses another
v32opt and `V32OPT_FLAGS="-O2"` other options (the default is `-O3`), in the environment of `Make.sh` and `Make.bat` or on the `make`
command line, as in the scripts v32as writes. If an optimized step fails, `Make.sh` and `Make.bat` print a warning and still build the
regular cartridge (`warning: v32opt failed -- skipping the optimized (Opt) build`), and so does the Makefile. The scripts
delete an older `bin/NAMEOpt.v32` first, so a twin in `bin/` is always from this build; the Makefile deletes it when it builds
no twin (`make NO_OPT=1`, no v32opt).

What you can ask for in the source:

| In the source | Effect on the hints |
|---|---|
| `inline` (keyword), `__attribute__((always_inline))` | the function is a candidate for inlining (`always_inline` whatever its length, up to a limit) |
| `__attribute__((noinline))` | never inlined |
| `__attribute__((hot))` / `((cold))` | like `inline` for the inliner and hot loops / not inlined, loops not unrolled |
| `#pragma unroll N`, `#pragma GCC unroll N`, `#pragma unroll`, `#pragma nounroll` | on the next `for` / `while` / `do`: `;@loop unroll=N`, `unroll=full`, `nounroll` |
| `#pragma v32cc loop hot unroll 8` | both words in one pragma |

With separate compilation give the option to both steps (`v32cc -c -O1 a.c`, then `v32cc -O1 a.v32o -o prog.asm`): the function lines are written by the compile, the header by the link.
Everything is in [HINTS.md](HINTS.md).

---

## 7. Porting from the stock compiler

### As a drop-in for `compile`

With v32cc installed you do not need the stock compiler: whatever the stock `compile` builds, v32cc builds too, and the
program behaves the same, once v32cc runs in its **drop-in mode**. Get it either way:

* install, link or copy v32cc under the name `compile` (`compile.exe` on Windows), ahead of the stock one on the `PATH` or
  in its place, and leave the build scripts (`Make.sh`, `Make.bat`, a Makefile, an IDE) as they are; or
* add `--stock-mode` to a `v32cc` command line.

```bash
ln -s "$(command -v v32cc)" ~/bin/compile      # Linux / macOS: a link is enough, v32cc still finds its own headers
compile game.c -o game.asm                      # exactly as before
assemble game.asm -o game.vbin

v32cc --stock-mode game.c -o game.asm           # the same, by option
```

The mode is the stock compiler's command line, output and dialect, everywhere they differ from C or from v32cc's own
defaults (v32cc(1), STOCK COMPATIBILITY, has the full list):

| | the stock compiler, and v32cc as `compile` | v32cc under its own name |
|---|---|---|
| `Texture* a, b;` | two pointers | `a` a pointer, `b` a `Texture` (C) |
| `struct P {...}; P p;` (a tag used as a type name) | accepted (the stock headers do it: `date_info`, `malloc_block`) | accepted too, and silent in the compiler's own headers; `-Wall` (kind `tag-as-type`) warns in your files: write `struct P` |
| `a == b` on structs | compares them word by word | an error (C) |
| `(B += 17) = x` | assigns `B` | an error (C) |
| `int c = f(1);` at file scope | runs at start-up, before `main` | an error: not a constant (C) |
| `const int N = 100; int x = N;` at file scope | runs at start-up (a `const` object, also a `const` one initialized this way; not an array size) | an error: a `const` object is not a constant expression (C) |
| `-8 >> 1`, `x >> n` on an `int` | logical: 2147483644 | arithmetic: -4 (C, as gcc) |
| `010`, `'\0'` | ten, `'0'` (with a warning) | eight, 0 |
| float constants | rounded to six decimals, as the stock compiler writes them | exact |
| `(int*)0`, `sizeof "abc"` | address 0 (not `NULL`), 1 | `NULL`, 4 |
| `const` globals, unused globals, the first address | in RAM, kept, 0 | in ROM, removed, 1 |
| `-c`, the assembly syntax | ignored, `--standard` | compile only, the v32as syntax |
| `#include "Defines.h"` spelled `"defines.h"`, or with `\` | found, as on Windows | found only as spelled (`\` works) |

Everything else of v32cc stays available in the mode (standard C beyond the stock dialect, `?:`, `static`, `-Wall`,
`--asm-syntax=enhanced`, ...), so a program can grow past the stock dialect without leaving it. Under its own name v32cc is
unchanged: the projects built on its C (v32c++, V32DOS, v32nix) are not affected by the mode.

`make realcheck` (below) checks all of this against the stock compiler.

### What carries over unchanged

* The stock headers (`video.h`, `audio.h`, `input.h`, `time.h`, `math.h`, `string.h`, `memcard.h`, `misc.h`), shipped unmodified in `vircon32/` and on the default path.
* The stock calling convention and start-up code; hand-written `asm { "..." }` blocks, with `{x}` for a variable and `{&x}` for the label of a global or function. A block may define labels, plain (`again:`, which must then be unique in the program) or local to the function (`.again:`).
* `embedded` data files, and the stock declarator syntax (`int[40] table;`).
* `NULL` is **-1**, and a pointer is true when it is not `NULL`, as in the stock compiler. `--null 0` changes it.
* Program behaviour: a stock program's `hello.c` (with `void main`) compiled by `compile` + `assemble` and by `v32cc --standard` + `assemble` drew exactly the same
  GPU commands over 400 frames. The assembly is not byte-identical (996 against 772 bytes): the stock compiler keeps every global, even an unused one, and some header functions nothing calls; `v32cc` links the whole program and drops both.
* The command line: `-o`, `-b`, `-v`, `-w`, `-g` mean what they mean for `compile`. `-s`, `-S` and `--debugmode` are accepted and ignored.

### What can bite

| Stock | v32cc | What to do |
|---|---|---|
| `-c`, `-O1`..`-O3`, `-Wall` are accepted and ignored | `-c` means **compile only, write a `.v32o`** (no `.asm`); `-O1` and up write hints (comments); `-Wall` switches on warnings | remove `-c` from scripts written for `compile`, or run v32cc as `compile` (above); the rest is harmless |
| the stock `assemble` | reads only `--standard` output; `v32as` reads both | pass `--standard` when you keep `assemble` (as `compile` it is the default) |
| `main` must not return a value (`error: in this compiler, function "main" cannot return any value`) | accepts `int main`, so a program that builds with `v32cc` may not build with `compile` | keep `void main` if you still build with both |
| every global is kept, RAM starts at 0 | dead functions and unused globals are removed; globals start at RAM address 1 (`--data-base`), so address 0 stays the null pointer | `--keep-data` keeps the globals; `--data-base 0` gives the stock layout (both are the default as `compile`) |
| a pointer stored in an `int`, or the reverse, without a cast is an error | accepted; `-Wint-conversion` (off by default) warns | add the cast; `--warn-error=int-conversion` makes it an error |
| `char`, `short` and `long` are read as `int`: one word, no wrapping | plain `char` is a whole word that does not wrap, but `short`, `unsigned short`, `signed char`, `unsigned char` and `int8_t`..`uint16_t` wrap at 16 / 8 bits (still one word each) | check code that stores values in `short`; see below |
| uninitialised globals are zero, which is not `NULL` | same | initialise your pointers (`int* p = NULL;`), as stock programs must |
| no `#texture`, `#sound`, `#title`, `#version`; a hand-written XML | the directives (section 4) | optional; stock programs ignore them |
| the stock preprocessor: `#include`, `#define`, `#undef`, conditionals, `#error`, `#warning` | all of those, plus `#pragma`, `#embed`, `__has_include`, ... | nothing to do |

Programs from v32c++ / V32DOS use the convention `NULL == 0`: `--target-compat=v32cxx` (or `--null 0`) selects it. Use `--null 0` only for code that is written for it, and the same
value for every file of a program: the stock headers themselves (`misc.h`'s `malloc`) are written for -1. `--hosted` implies 0 for you.

### Checking v32cc against the stock compiler: `make realcheck`

`make realcheck` (in the source tree) runs the stock compiler's own test programs, `DevelopmentTools/CCompiler/Tests` of
the [ComputerSoftware](https://github.com/vircon32/ComputerSoftware) repository, through both compilers. It uses a
checkout given as `CS=`, or `../ComputerSoftware` / `../ComputerSoftware.git` beside the v32cc tree, and otherwise clones
it (`git clone --depth 1`) into `build/work/realcheck`. It builds the stock `compile` and `assemble` from it with `g++` (no
SDL needed), compiles every test with the stock `compile` and with v32cc run as `compile`, assembles both with the stock
`assemble`, and, when v32sim's `vrun` is found (`VRUN=`, or through `V32SIM_HOME`, `../v32sim`), runs both and compares
their RAM. Each test's outcome is checked against `tests/realcheck_expect.txt`, which gives the reason for every
difference; on the stock repository as of 2026-11-25, 32 of the 36 programs that both compilers build behave the same,
and the other eight are explained there.

```bash
make realcheck                                   # finds or clones ComputerSoftware
make realcheck CS=~/src/ComputerSoftware          # a checkout of your own
make realcheck REALCHECK_FLAGS=--update           # record new outcomes (after checking them)
```

`tests/difftest.py` is the older, lower-level form: your own programs against the stock compiler.

```bash
python3 tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c     # STOCKBIN: the folder with the stock compile and assemble
```

Against the stock compiler's own test suite (`make realcheck`, section 7): 32 of the 36 programs that both compilers build
behave the same; `tests/realcheck_expect.txt` explains the rest.

---

## 8. Known limits

* **Everything is a 32-bit word.** `sizeof(char) == sizeof(short) == sizeof(int) == sizeof(long) == sizeof(long long) == sizeof(double) == 1`, and so is every pointer; `sizeof` counts words,
  a pointer difference is a word difference, `CHAR_BIT` is 32. Strings are arrays of words (hence `int*` in the stock headers). Bytes of a file format or a network packet must be packed and unpacked by hand.
* **`long long` is 32 bits** (warning kind `long-long`) unless every file is built with `--long-long=64` ([LONGLONG.md](LONGLONG.md)); `int64_t`, `uint64_t`, `intmax_t` are then silent 32-bit typedefs. `double` and `long double` are the same 32-bit float as `float`
  (`DBL_DIG` is 6).
* **Narrow types:** plain `char` never wraps; `short`, `signed char`, `unsigned char` and the 8/16-bit fixed-width types wrap (`short s = 70000` gives 4464) but take a whole word. `limits.h` gives
  them their 8/16-bit limits (`UCHAR_MAX` 255, `SHRT_MAX` 32767, ...), while `CHAR_BIT` stays 32 and `CHAR_MIN`/`CHAR_MAX` are the `int` range ([CONFORMANCE.md](CONFORMANCE.md)).
* **Bit-field widths are not enforced** (warning kind `bitfield`). The start code sets the globals to zero, as C says, whatever a BIOS left in RAM (`--no-clear-globals` leaves it out; a loader does it under `--data-after-text` and `--pic-data`). Division by zero traps on the CPU.
* **Not supported:** variable-length arrays, `_Complex`, `_BitInt`, computed `goto`, file-scope `asm`, GNU extended `asm`, `alloca`, `#include_next`, `<threads.h>`. `_Alignas` is parsed and ignored. Unknown `#embed`
  parameters and unknown `__atomic_*` builtins are errors.
* **Dialect:** `__STDC_VERSION__` is `199901L` and there is no `-std=` option; `true`, `false` and `bool` are always defined. v32cc does not claim conformance to any ISO C edition
  ([CONFORMANCE.md](CONFORMANCE.md) says exactly where it deviates).
* **Objects:** tied to the compiler version; an enhanced-syntax object cannot be linked into a `--standard` program; embedded files are read at link time from the
  recorded path.
* **The staged build** (`v32cpp`, `v32cc1`, `v32ld`, `v32cc-driver`; [STAGES.md](STAGES.md)) gives the same objects and assembly, but the driver refuses `--build-scripts`, passes `-O...` options to every stage
  (so `-Os` is rejected by the first stage), and needs a POSIX host. These programs are built by `make stages` and `make driver` and are not part of a release install.
* **Threads** in the library have been checked only against a fake kernel; `strtok`, `localtime`, `rand` and `getenv` keep unprotected static state. The library itself is compiled without `--yield-points`.

More in [`NOTES.md`](../NOTES.md) (status and to-do list), [`CHANGES.md`](../CHANGES.md) (history), and the design notes: [DESIGN.md](DESIGN.md), [OBJECT-FORMAT.md](OBJECT-FORMAT.md), [TOOLS.md](TOOLS.md), [MEMORY.md](MEMORY.md).
