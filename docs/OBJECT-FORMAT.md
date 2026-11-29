# Separate compilation: `.v32o` objects and `.v32a` archives

```
v32cc -c a.c            # -> a.v32o        compile only, no link
v32cc -c b.c -o out/b.v32o
v32cc --archive -o libm.v32a m1.v32o m2.v32o
v32cc main.v32o a.v32o libm.v32a -o prog.asm      # link: objects, archives and C sources mix freely
v32as prog.asm                                      # the assembler sees one ordinary program
```

Linking is done by `v32cc` itself and its result is an ordinary `.asm` file, so no assembler support
is needed (see `TOOLS.md` for what native assembler objects would need). Every option that only
affects the link (`-b`, `-e`, `-k`, `--data-base`, `--keep-data`, `--allow-undefined`) is given
when linking, not to `-c`. Options that affect parsing (`-I`, `-D`, `-U`, `--freestanding`,
`--null`) belong to `-c`. `-g` and `--emit-hints` are given to both (see "Limits and notes" below and docs/HINTS.md).

Linking an object gives the same `.asm` as compiling its sources together (`tests/run.py` builds every
test both ways and runs them).

## Why code can be generated before linking

The code generator never writes a final label or RAM address. It writes a *marker*:
`\x01 KIND KEY [+OFF] \x02`.

| kind | meaning at link time |
|---|---|
| `F` | label of a function |
| `R` | label of read-only data (`const` with initializer, string literal, `embedded` file) |
| `M` | RAM operand: the `%define`d name of the variable, or its address `+OFF` |
| `U` | `""` for the first unit, `_uN` for the others; ends every local label (`__for_3_start`), so labels from different objects never collide. Only in `--standard` output: the default (enhanced) syntax uses v32as `.local` labels (`.for_3_start`), which need no suffix |

`KEY` is the symbol's name, or `~name` for something local to the unit: a `static` function or
variable, a static local (`name.12`), a compound literal or a string literal.

In `--standard` output the code generator picks different instruction sequences for ROM and RAM data (`mov R0, [name]`
against loading the label and indexing it, because the stock assembler has no `label+offset`; the default enhanced syntax has it
and does not care). An
`extern` declaration says nothing about where the definition lives, so **the declaration decides**: a
`const`-qualified extern is read-only data, anything else is RAM. The link checks every reference
against the definition and fails with a message such as
`'table' is read-only data but 'main' treats it as writable (declare it const there too)`.
Declare shared tables `extern const` in the header and give the definition its initializer. A
`const` object without an initializer is writable RAM, so an `extern const` declaration of it is
reported by the link as a mismatch.

## `.v32o`

Text, line oriented, UTF-8/ASCII plus the two marker bytes. The first line is `V32O 1`.

```
title TEXT | version TEXT                     the unit's #title / #version (the rest of the line), before the first record
texture FILE | sound FILE                     the #texture / #sound files of the unit, one line each, before the first record
from PATH                                     optional, right after a texture / sound line: the absolute path of that file, where it was found or
                                              (not found) where the including file's folder would have it; the link converts the image from there
func KEY FLAGS LINE NREFS NBYTES SRCFILE      then NREFS "ref KEY" lines, then NBYTES of code, "\n"
var  KEY FLAGS WORDS LINE NREFS HASINIT NCELLS SRCFILE
                                              then NREFS "ref KEY" lines; if HASINIT: "size N" and
                                              NCELLS cells:  "i OFF INT" | "f OFF %a-double" | "r OFF ADDEND KEY";
                                              for embedded files: "emb WORDS", "path P", "resolved P"
str  KEY LEN                                  then one line of LEN decimal character values
end
```

FLAGS is `-` or letters: `s` static, `h` defined in a header (the same header definition in several
objects is linked once), `u` the code uses the unsigned divide helper, `k` `__attribute__((used))`, `a` the entry function takes parameters (filled in by `v32_main_args`), `e` the code is in the enhanced syntax (`.local` labels, needs v32as; an object without `e` links into either),
`t` tentative definition, `c` const data (ROM), `m` embedded file, `g` (only with `-g`, on a `var`) a line `dbgtype TEXT` follows the
record (after `at`): the debugger type of the variable (`int`, `float[4]`, `struct:pt:2{x:int@0;y:int@1}`; docs/DEBUG.md), which the link
writes into the program's `;@var` line for the global. An object without `g` links as before (the global has no type). `ref` lines list what a
definition refers to; the link keeps only what is reachable from `main` (and `-k` names and `used`
functions), exactly as in a one-step build. Embedded files are read at link time from the path
recorded when the object was compiled (`resolved`), so keep the working directory or use
absolute paths.

## `.v32a`

`--archive` writes `V32A 2` (2026-10-27, for linking on v32nix, where a process cannot hold a whole C library):

```
V32A 2
members M
m OFFSET LENGTH NAME          M lines: where member NAME's text starts in the file (10 digits) and how long it is
symbols S
s MEMBER NAME                 S lines: member MEMBER (0-based) defines NAME (what the linker counts as a definition)
member LENGTH NAME            then the members, exactly as in V32A 1
...
end
```

Every object given to `--archive` is first **cut into the pieces that can be linked alone**: records that refer to each other's
file-local symbols (`~key`) stay together, string literals are copied into every piece that uses them (the link merges equal strings),
and an object with a `k` (used) record stays whole. A piece is named `NAME:K`. The linker reads only the index of a `V32A 2` archive and
`fseek`s to the pieces it takes, so a link holds the pieces it needs, not the library (a hello world: 20 pieces, 110 K characters, of
libc's 469 and 543 K). `V32A 1` (no index; the whole file is read) is still accepted.

`V32A 1`, then `member LEN NAME` followed by LEN bytes (one `.v32o`) and a newline, then `end`.
At link time a member is used only if it defines a symbol that something already linked needs and
nothing defines yet; using a member can make more members necessary. Members that are not needed
cost nothing, and may even define the same names as the program (that is how a library
supplies replaceable defaults: put the program's own definition on the command line).
Order only matters for RAM layout.

## Limits and notes

- Objects are tied to this version of the code generator (`V32O 1`); there is no compatibility promise yet.
- Debug info: `-c -g` records the line information in the object; it is written to the `.debug` file when the link also gets `-g`, and dropped otherwise.
- Link errors that concern a definition from an object (a const mismatch, a duplicate definition) name the recorded source file; there is no column or token.
