# The compiler as a pipeline: `v32cpp | v32cc1`, then `v32ld`

Implements the proposal VS-1 .. VS-6 (v32nix, 2026-10-25). The all-in-one `v32cc` is unchanged; the same sources also build as
separate programs, one per stage, and a driver that runs them as processes.

```
make stages     bin/v32cpp  bin/v32cc1  bin/v32ld   (next to bin/v32cc)
make driver     bin/v32cc-driver                    (v32cc's command line; runs the three as processes)
make stagetest  the checks below (also part of `make check`; no assembler or console needed)
```

| program | `-DV32CC_STAGE=` | does | reads | writes |
|---|---|---|---|---|
| `v32cc` | 0 (default) | everything in one process | C, `.v32o`, `.v32a` | `.asm` / `.v32o` / `-E` text |
| `v32cpp` | 1 | tokenize + preprocess (`-E` is implied) | C source | expanded text |
| `v32cc1` | 2 | parse + code generation (`-c` is implied; no preprocessor) | expanded text | `.v32o` |
| `v32ld` | 3 | link, write assembly | `.v32o`, `.v32a` | assembly |
| `v32cc-driver` | 4 | runs `v32cpp \| v32cc1` per source, then `v32ld` | as `v32cc` | as `v32cc` |

`main.c` leaves the other stages' code out with `#if`, so the linker's dead-code removal (`--gc-sections` on a host; v32cc's own
reachability when the stages are compiled for the console) drops what the stage cannot reach. The host `make` builds with
`-ffunction-sections -fdata-sections` for that.

## Line markers (VS-1)

`-E` writes GNU-style markers: `# 12 "inc/types.h" 1` means the next line is line 12 of that file; the trailing `1` marks a header
(the object records it for the duplicate-definition rule). A marker is written when the file changes or a token is not within 8 lines
of the output line; smaller gaps are blank lines. The tokenizer reads the same markers in any input (`"` and `\` in names are
backslash-escaped), so diagnostics, `-g` lines, `static` linkage and `embedded`/`#embed` lookups name the original file and line.
Tokens that came from a macro body keep the body's file and line, as they do when compiling directly.

`-E` also puts a space between two tokens that would read back differently (`-` `-x`), which it did not before.

Not carried over: **columns** (a diagnostic through the pipe has the column of the expanded text). `#title` / `#version` follow the
text as `#pragma v32cc title "text"` / `version "text"` lines (since 2026-11-25; they are kept in objects as `title` / `version`
lines), and `#texture` / `#sound` file lists as `#pragma v32cc texture "file" ["path"]` lines (the optional second string is where the
file is, or where the including file's folder would have it; objects keep it as a `from` line), which `v32cc1` (and the
preprocessor) read; the ids were already substituted. `#tilemap` needs no such line: `v32cpp` writes its array into the text. Loop pragmas (`#pragma unroll`, docs/HINTS.md) become one
`#pragma v32cc loop hot unroll 4` line before the loop, followed by a line marker; `v32cc1` attaches it to the next
token.

## Standard input and output (VS-2)

`-` as an input is standard input (named `<stdin>` until a marker says otherwise); `-o -` is standard output, for `-E`, `-c`, linking
and `--archive`. `-E` and `-c` write to standard output by default when the input is `-`. `-o -` cannot be combined with `-g`,
`--rom-xml`, `--build-scripts`, `--print-kept` (they need a file name), and `-MD` needs `-MF` when a stream is involved.

```
v32cpp -E x.c | v32cc1 -c - -o x.v32o
v32ld -o x.asm x.v32o libc.v32a            # objects are files: the linker needs random access to archives
```

## Options (VS-3)

Each option belongs to the stages that use it; the driver sends it there, a stage given another stage's option stops with
`option '-g' is not accepted by v32cpp (it belongs to v32cc1 or v32ld)`.

| stages | options |
|---|---|
| all | `-o -v --stats -w -W* --warn-error* --list-warnings --hosted --freestanding --null --target-compat= --standard --asm-syntax= -O* -s -S --debugmode` |
| cpp | `-D -U -E` |
| cpp, cc1 | `-I -MD -MMD -MF -MT --nostdinc` |
| cc1 | `-c` |
| cc1, ld | `-g -b -e --yield-* --embed-paths= --emit-hints --no-emit-hints` (and `-O1`.. : docs/HINTS.md) |
| ld | `-k --data-base --keep-data --allow-undefined --print-kept --rom-xml* --build-scripts* --assembler= --pic-data --data-after-text --no-clear-globals --asm-objects --archive` |

`--hosted-libc=NAME` is accepted by the three stage programs (it is not in this table) but not by the driver, which reports it as an
unrecognized option (`option_stages` in `src/stages.c` is the table behind all of this).

## Driver (VS-4) and dependency files (VS-5)

`v32cc-driver` takes `v32cc`'s command line. Stages are found in `$V32CC_STAGE_DIR`, else the driver's own directory, else `PATH`;
temporary objects (link mode) go to `$TMPDIR` or `/tmp` and are removed. `-v` prints every stage command line. The exit code is the
first failing stage's (a `v32cpp` killed by SIGPIPE because `v32cc1` stopped reading is not blamed). It uses `fork`, `pipe`,
`execvp`, `waitpid` (the console's POSIX layer has them, docs/POSIX.md).

With `-MD` the driver gives each of `v32cpp` and `v32cc1` its own temporary dependency file and merges them (and the objects named
on the command line) into the one rule `v32cc` would write; `v32cc1` writes a file only when it read something itself (`#embed`).
`--build-scripts` is refused by the driver (the scripts would name `v32ld`); `--rom-xml` adds `--no-build-scripts` for the link.

## `--stats` (VS-6, VM-7)

Every stage (and the all-in-one) prints at exit: input and output size (`?` for a pipe), the sum of all allocation requests, the
peak and final live words, what each arena holds and how far `sbrk` moved; on the console also the allocator's own view
(`v32_heap_info`). Units are bytes on a host and words on the console, **so only a run on the console gives the number to size a
process with**. The fields are explained in docs/MEMORY.md.

## What the pieces cost

Image size (measured 2026-10-25 and not repeated since, so the sources have grown a little; `--hosted`, `-DV32CC_STAGE=n src/*.c`, ~1.94 words per assembly line):

| | asm lines | ~words |
|---|---|---|
| `v32cc` | 66 670 | ~129 000 |
| `v32cpp` | 21 365 | ~41 000 |
| `v32cc1` | 48 732 | ~95 000 |
| `v32ld` | 32 742 | ~64 000 |
| driver | 9 599 | ~19 000 |

The heap was the problem, not the image: the first console measurement had `v32cc1` at 829 K words and `v32cpp` at 312 K on `src/fs.c`.
The stages are now streaming and region-based (VM-1 .. VM-7); on the console `fs.c` needs 77 K (`v32cpp`) and 171 K (`v32cc1`), hello
world 19 K (`v32cpp`) and 28 K (`v32cc1`; re-measured 2026-11-04). The per-program table, what is still large and `make memtest` are in **docs/MEMORY.md**.

## Checks (`make stagetest`)

1. `v32cpp -E f.c | v32cc1 -c - -o f.v32o` equals `v32cc -c f.c -o f.v32o` byte for byte, with and without `-g`, for every
   program in `tests/c` (all but `t_card`, which needs a memory card).
2. `v32ld` output equals `v32cc`'s for the linked programs.
3. A broken program with the error in a header and one after a macro and multi-line comment gives the same `file:line: message` directly
   and through the pipe (columns differ).
4. Each stage rejects another stage's options by name.
5. The driver's objects, assembly (with and without `-g`), `-E` text and `.d` file equal the all-in-one's; a failing program gives a
   nonzero exit code and no object.

`tests/selfhost.py` (17 programs) and `tests/run.py` need `v32as` and `vrun`; `make selfhost` passes with the stage builds.

With `-c` a function is generated as soon as it is parsed (docs/MEMORY.md), so local label numbers (`.skip_N`) follow definition
order; stagetest compares like with like, and objects equal the earlier compiler's after renumbering labels. `make memtest` runs the
stages on the console with a restricted heap.
