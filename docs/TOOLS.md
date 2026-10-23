# Requests to the other tools

`v32cc` writes assembly text and relies on **`v32as`** for everything after that. This file lists
what `v32cc` needs or would like from `v32as`, `v32sim`, `v32dos` and `v32io`, and what it does
meanwhile. Items are marked **needed** (blocks a feature), **wanted** (a clear gain) or **idea**.

Assembly dialect: `v32cc` writes the enhanced syntax by default (labels inside functions are v32as `.local`
labels) and only what the stock `assemble` reads with `--standard` (`--asm-syntax=standard|enhanced`). The two assemble to
identical VBINs (`tests/run.py` with `V32_AS` set checks it for every test). Anything new that is only worth having
with `v32as` (such as `label + constant`, below) will be enhanced-only.

Verified so far: the output of `v32cc` (all tests, plus separately compiled and archived builds) assembles to
byte-identical VBINs with the stock `assemble -b` and `v32as --standard -b`.

## `v32as`

### 1. `label + constant` in operands and data (**wanted**)
Neither the stock `assemble` nor `v32as` accepts `[_lbl+3]`, `mov R0, _lbl+3` or `pointer _lbl+2`
(`parser error: memory addresses with offset must be in the form [register +/- integer]`).
Effects on v32cc:
- Every access to `const` data at a constant offset (`table[2]`, `cfg.field`) loads the label into a
  register first and indexes it. One instruction more per access, and a register used.
- A `const` initializer containing `&other_table[1]` or `"text" + 2` is rejected
  (`address plus offset in read-only data is not supported`); in RAM it costs init code.
- Separately compiled objects would not need the "declaration decides ROM or RAM" rule for offsets
  (see `OBJECT-FORMAT.md`): `[M+off]` could be written for ROM too.
Proposal: accept `label +/- integer` (a single label, one constant) wherever a label is accepted, including
`[label+3]` and `pointer label+3`. `--standard` can keep refusing it.

### 2. Native relocatable objects and a linker (**idea**, only if wanted)
`v32cc` links objects itself (text level), so this is not needed for separate compilation. It would be
the way to mix hand-written assembly modules into a link without `%include`, and it would give
v32dos real module relocation (below). A minimal design:
- directives `global _name` / `extern _name` (plain names, accepted without `%`);
- `v32as -c x.asm -o x.v32ob`: code and data words with a relocation list `(word index, symbol, addend)`
  and a symbol table; `v32ld a.v32ob b.v32ob -o prog.vbin [-b|-c|-O ADDR]`;
- `-g` debug info that survives linking.
Until then, hand-written assembly goes in `asm { "..." }` blocks, or in a file that is assembled
together with v32cc's output by `%include` (v32as supports it).

### 3. Relocation output for position independent modules (**wanted** by v32dos)
`v32dos/tools/v32mod.c` finds relocations by assembling a module twice at different bases and
comparing words (`MODULES.md`, "A word is a code relocation if B has it larger by exactly 7 ..."). That
is fragile: a data word equal to an address by accident is mistaken for a pointer. `v32as -r FILE`
could write the list of words that hold an address resolved from a label (code and data), which makes the
guess unnecessary. With `v32cc -c`/`--origin` that gives a clean "C -> relocatable module" path.

### 4. Things v32cc already works around
- Labels must start with `_` in `--standard`; v32cc emits `__function_x`, `global_x`, `__for_3_start`.
- `%define NAME value` is how RAM variables get names (stock behaviour, works in both assemblers).
- No sections: v32cc emits code first and read-only data last by itself.
- **`--origin ADDR`** (assembler `-O`): a planned v32cc option should pass the origin for
  `__BASE__`-relative code; nothing needed from `v32as`.

### 5. Debug files (**wanted**: one format)
`v32cc -g` writes the stock `asmfile,asmline,cfile,cline[,function]` file; `v32as -g` writes
`address,file,line[,label]`; v32sim reads `OFFSET,FILE,LINE[,LABEL]`. v32sim's C overlay (`-L C`)
needs the C file and line per instruction: that is `asm line -> C line` composed with
`address -> asm line`. A small tool (or `v32as -g --map FILE.asm.debug`, merging the compiler's file when
present) could produce v32sim's C debug file directly.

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
  The first two parameters only.
- `void v32_main_exit(int status)`: if defined, the start-up code calls it with `main`'s value instead of halting
  (V32CXX-GAPS G13). `user/ulib.c`'s `_exit0` and the `sed` that patches the start-up `hlt` in `mkuser.sh` are then unnecessary.
- `--data-base N` replaces the `int __v32x_pad[N]` array, `-k NAME` keeps `_exit0` and `__v32x_end`.
- Not covered: `tests/bios/*` (`-b` builds need `#texture`/`#sound` and the packrom XML that `compile` writes; v32cc
  ignores those directives so far), `make simtest` (needs `v32dev.py`), and a run of the kernel itself.
- `vrun --memc FILE` (new) keeps a memory card between runs, like `tools/peek.sh` does with `CART.memc`.
