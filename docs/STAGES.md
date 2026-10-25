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

Not carried over: **columns** (a diagnostic through the pipe has the column of the expanded text), and `#title` / `#version` (they were
never in objects). `#texture` / `#sound` file lists follow the text as `#pragma v32cc texture "file"` lines, which `v32cc1` (and the
preprocessor) read; the ids were already substituted.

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
| all | `-o -v --stats -w -W* --warn-error* --list-warnings --hosted --freestanding --null --target-compat= --standard --asm-syntax=` |
| cpp | `-D -U -E` |
| cpp, cc1 | `-I -MD -MMD -MF -MT --nostdinc` |
| cc1 | `-c` |
| cc1, ld | `-g -b -e --yield-* --embed-paths=` |
| ld | `-k --data-base --keep-data --allow-undefined --print-kept --rom-xml* --build-scripts* --assembler= --pic-data --asm-objects --archive` |

## Driver (VS-4) and dependency files (VS-5)

`v32cc-driver` takes `v32cc`'s command line. Stages are found in `$V32CC_STAGE_DIR`, else the driver's own directory, else `PATH`;
temporary objects (link mode) go to `$TMPDIR` or `/tmp` and are removed. `-v` prints every stage command line. The exit code is the
first failing stage's (a `v32cpp` killed by SIGPIPE because `v32cc1` stopped reading is not blamed). It uses `fork`, `pipe`,
`execvp`, `waitpid` (the console's POSIX layer has them, docs/POSIX.md).

With `-MD` the driver gives each of `v32cpp` and `v32cc1` its own temporary dependency file and merges them (and the objects named
on the command line) into the one rule `v32cc` would write; `v32cc1` writes a file only when it read something itself (`#embed`).
`--build-scripts` is refused by the driver (the scripts would name `v32ld`); `--rom-xml` adds `--no-build-scripts` for the link.

## `--stats` (VS-6)

Every stage (and the all-in-one) prints at exit: input bytes read, output bytes written (`?` for a pipe), the sum of all allocation
requests, and how far `sbrk` moved. Units are bytes on a host and words on the console, **so only a run on the console gives the
number to size a process with**; host figures are about 4-8 times larger (8-byte pointers, 4-byte ints, against one word each).

## What the pieces cost (measured 2026-10-25)

v32cc compiling its own sources for the console (`--hosted`, `-DV32CC_STAGE=n src/*.c`), assembly lines, and words scaled with the
all-in-one's ratio (~1.94 words per line, from the proposal's 126 000 words for ~65 000 lines):

| | asm lines | ~words | proposal's estimate |
|---|---|---|---|
| `v32cc` | 66 670 | ~129 000 | 126 000 |
| `v32cpp` | 21 365 | ~41 000 | ~30 000 |
| `v32cc1` | 48 732 | ~95 000 | ~70 000-78 000 |
| `v32ld` | 32 742 | ~64 000 | ~15 000-20 000 |
| driver | 9 599 | ~19 000 | |

(`v32ld` is bigger than estimated: it holds the object reader, the linker, the assembly writer and the `--rom-xml` / build-script
code, and `--hosted` pulls the C library's `printf` into every stage.)

**The image is not the problem, the heap is.** `--stats` on the host for the largest v32nix sources:

| source | input (with headers) | `v32cpp` allocated | `v32cc1` allocated |
|---|---|---|---|
| `src/fs.c` | 49 892 B | 1.57 MB | 3.43 MB |
| `src/proc.c` | 42 858 B | 1.13 MB | 1.56 MB |
| `src/v32dev.c` | 35 070 B | 1.08 MB | 1.61 MB |
| `user/sh.c` | 25 363 B | 0.81 MB | 1.26 MB |

At 4-8 host bytes per word that is roughly 200-400 K words for `v32cpp` and 400-800 K words for `v32cc1` on `fs.c`, against the
~48 K (`v32cc1`) or ~100 K (`v32cpp`) words left in a 159 744-word slot after the image and the 16 384-word stack. A `Token`
is 17 words and a source line has about 10 of them; the whole token list of a file and its headers is alive at once, and nothing is
freed. So splitting the program shrinks the image but does not make a kernel file fit; that needs a streaming preprocessor (tokens
of one line at a time, output as it goes) and a front end that frees a function's tokens once it is generated, or bigger slots for
the compiler. The measurement should be repeated on the console (`--stats` there reports words).

## Checks (`make stagetest`)

1. `v32cpp -E f.c | v32cc1 -c - -o f.v32o` equals `v32cc -c f.c -o f.v32o` byte for byte, with and without `-g`, for every
   program in `tests/c` (all but `t_card`, which needs a memory card).
2. `v32ld` output equals `v32cc`'s for the linked programs.
3. A broken program with the error in a header and one after a macro and multi-line comment gives the same `file:line: message` directly
   and through the pipe (columns differ).
4. Each stage rejects another stage's options by name.
5. The driver's objects, assembly (with and without `-g`), `-E` text and `.d` file equal the all-in-one's; a failing program gives a
   nonzero exit code and no object.

`tests/selfhost.py` and `tests/run.py` need `v32as` and `vrun` and have not been run against the stage builds here.
