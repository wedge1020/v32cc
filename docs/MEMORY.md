# Memory: making the stages fit a process slot

A v32nix process slot is 159 744 words. `v32cc1`'s image is 94.6 K and the stack 16.4 K, which leaves about 49 K words of heap.
Before this work the heap grew with the text that is read, about 16 words for every character of header, and almost nothing
was freed. This document says what changed, what it bought, where the rest goes, and how to check it.

All figures are **words of heap on the console**, the highest word touched (`tools/stagemeasure/measure.py`, which runs the
stages in `vrun` with no OS). Input and output files are not counted. "Before" is the figure the memory proposal measured.

| source | `v32cpp` before | now | `v32cc1` before | now |
|---|---|---|---|---|
| empty file | 9.5 K | 10.5 K | 1.9 K | 4.1 K |
| hello world (`<stdio.h>`) | 79 K | **28 K** | 58 K | **28 K** |
| Molay `who1` | 195 K | 55 K | 170 K | 75 K |
| Molay `ls2` | | 47 K | | 84 K |
| Molay `smsh` | | 53 K | | 86 K |
| Molay `bounce` (curses) | 307 K | 73 K | 246 K | 105 K |
| `user/sh.c` | 173 K | 56 K | 298 K | **74 K** |
| `src/proc.c` | | 74 K | | 101 K |
| `src/v32dev.c` | | 66 K | | 124 K |
| `src/fs.c` (kernel, 50 KB with headers) | 312 K | **77 K** | 829 K | **171 K** |

(The empty-file figures rose by 1 K and 2 K: the stages now carry the streaming machinery and the first chunks of their arenas.)

These figures were taken when the work was done and were not all repeated for the 2026-11-04 documentation review. What was
repeated, with `make memtest` (hello world only, without the v32nix tree): the heap high-water mark of hello world is 18.9 K words for
`v32cpp` (the table says 28 K) and 28.3 K for `v32cc1`. The sizes of the structures below were measured the same day with `sizeof`
(compiled by v32cc): `Token` 16 words, `Node` 38, `Type` 23, `Obj` 81.

Against the targets of the proposal:

| target | now |
|---|---|
| `v32cpp` on `fs.c` under 100 K | **77 K, met** |
| `v32cc1` on `fs.c` at 200-250 K | **171 K, met** (and below) |
| `v32cc1` on a Molay program under 60 K | 75-105 K, **not met** |
| `v32cc1` on hello world under 20 K | 28 K, **not met** |

`fs.c` (kernel file) now fits a `0x5C000`-word slot with room to spare, and every student program fits `0x4E000`, but `v32cc1`
on a program with curses still wants more than the current slot's 49 K of heap. See "What is left".

## What was done (VM-1 .. VM-9)

| id | state | what |
|---|---|---|
| VM-1 | done | `buf_take` hands out `len + 1` words (in place when the buffer is the newest block, else a copy); every `# 12 "file"` marker shares one `File` per name; `read_file` sizes its buffer from the file; each C source is read once (`open_source` / `tokenize_contents`) |
| VM-2 | done | arena allocator (`arena_alloc`, `arena_mark`, `arena_release`): bump pointer, no 3-word headers, blocks of more than 1024 words are their own `malloc` block and are freed when outgrown |
| VM-3 | done (with `-c`) | each function is generated as soon as it is parsed; its AST, local `Obj`s and the generator's temporaries are released; what stays is the global `Obj` with its code (kept four characters to a word), references and flags |
| VM-4 | done | `v32cc1` tokenizes and parses one external declaration at a time (`lex_decl`, `parse_program_stream`) and releases its tokens; `Obj`/`Type` keep a copy of the token a diagnostic needs (`keep_token`) |
| VM-5 | done | `v32cpp` is a streaming preprocessor: it reads a line, expands it, writes it, releases it (`preprocess_stream`); the macro table, the include chain and the include-guard table are what stay |
| VM-6 | partly | prototypes cost less (below), but a declaration still makes an `Obj` of 81 words and `Type`s; no lazy declarations |
| VM-7 | done | `--stats` reports the peak of live words (`xfree` and releases count), the live words at exit, what each arena holds, and on the console the allocator's `used` / `free` / `largest` (`v32_heap_info`); a failed allocation says how much was in use |
| VM-8 | not done | `Token` is still 16 words and `Node` 38; see "What is left" for what it would buy |
| VM-9 | not started | binary `.v32o`; nothing was measured for a kernel link on the console |

The host builds produce what they did: `make stagetest`, `make check` and `tests/selfhost.py` pass, `v32cpp` output equals the
all-in-one's `-E` byte for byte, and 440 compilations (`-c`, `-g`, `--yield-points`, `--yield-points=loops`, `--asm-syntax=standard`,
over v32nix's sources, its tests and v32cc's own) give the same objects as the compiler before, as do the `-Wall -Wextra` diagnostics.
**One thing differs:** with `-c` the code of a function is generated when the function is parsed, not when the object is written,
so the numbers inside local labels (`.skip_N`, `.for_N_start`) follow the order of definition instead of the order of first
declaration. They are only names (the objects are equal after renumbering them); a whole-program link, which releases nothing,
is byte for byte the same as before.

### VM-6: what a prototype costs now

| | before | now |
|---|---|---|
| name of a parameter of a prototype | a `Token` kept for the run (19 words) | none (kept only when the list can belong to a definition: the token after `)` is not `;` `,` `=`) |
| `T *` | a `Type` (24 words) for every `*` written | one per `T` (`Type.ptr`) |
| `const T` | a copy of `T` for each `const` | one per `T` (`Type.cq`) |
| parameter list | a `Type` per parameter per prototype | nodes shared by (parameter type, rest of the list) (`intern_param`) |
| function type | a `Type` per prototype | shared by (return type, parameters, flags) (`intern_func`) |
| scope's name table | 64 slots to start with | 8 |

These apply between declarations only (`cur_arena` is the permanent arena); inside a function body types go with the function.
Hello world went from 40 K to 28 K with these and the smaller arenas below.

## How it works

Four arenas, each with `Arena` / `ArenaMark` (`inc/v32cc.h`, `src/util.c`):

| arena | holds | released |
|---|---|---|
| permanent (`arena_permanent()`) | everything that outlives its declaration: global `Obj`s, `Type`s, the kept tokens, maps of names, file contents | never |
| `fn_arena` | a function's AST, local `Obj`s, generator temporaries (`fn_alloc`; `cur_arena` is switched to it while generating) | after each function (with `-c`) |
| `tok_arena` | the tokens of the declaration being parsed (`tok_arena_on`) | after each declaration |
| the stream's arena | the tokens of the preprocessor line being worked on | at each line (`stream_next_line`) |

`fn_arena` and `tok_arena` start with chunks of 2048 words, the others with 4096; a released arena keeps two spare chunks and gives
the rest back to `malloc`, so the permanent arena can grow into the room a big function needed a moment ago.

**Rules for code that runs while a region is open** (the ASan build, below, finds the places that break them):

* Anything that must outlive the region is made with `perm_enter()` / `perm_leave()` (`cur_arena` is the permanent arena inside).
  A `Vec` or `Map` that lives in the permanent arena has `perm = 1`, otherwise its growth would come from the region.
* A `Token` that an `Obj`, `Type` or `Member` points to is `keep_token(tok)`: a permanent copy.
* A `File` made by `new_temp_file` lives in the current arena. The output printer therefore copies the name of the `File`
  it is writing (`Printer.cur_copy`), because the `File` of the previous line may be gone.
* Nothing may hold a pointer to the stream's sentinel token across `stream_next_line`; the caller that holds the output list is
  `preprocess_run`, which flushes it first.
* Text that is kept a long time without being looked at is packed four characters to a word with `text_pack`
  (plain shifts and masks; no byte addressing, so no ABI change). Only the code of a released function uses it so far.

Nothing is released when linking (`v32ld`, or the all-in-one without `-c`): the link-time passes (`--yield-points=loops`, the call
graph walk with `scc_idx`, `makes_indirect_call`) look at all the functions, and an inlined function would need its body. `-c`
releases because everything those passes need is computed while the function is generated, before the release, and kept as flags
in the `Obj`. `inline` is a linkage keyword here (the body is never copied into a caller), so no AST is needed for it either.

## Checks

1. `make stagetest`, `make check`, `make selfhost` (needs `V32AS`, `VRUN`): the host builds and the console build give the same.
2. `make memtest NIX=/path/to/v32nix V32AS=... VRUN=...` runs `v32cpp` and `v32cc1` on the console with `v32_set_heap` cut to a
   budget (`tools/stagemeasure/memtest.py`, the budgets are in the file) and fails if a stage runs out. Without `NIX` only
   hello world is run. The budgets are the proposal's targets where they are met and the measured figure with some room
   where they are not.
3. `tools/stagemeasure/measure.py CC NIX V32AS VRUN WORK [case ...]` prints the table at the top of this file.
4. The release of regions is checked with AddressSanitizer: a released region is *poisoned*, so a pointer into it that is used
   later is reported at the use. Copy the tree and build it with
   `make CFLAGS="-O1 -g -fsanitize=address -fno-omit-frame-pointer" LIBS="-fsanitize=address" stages driver`, then compile
   v32nix's sources and the tests with it. (The copy is needed because the Makefile has one build directory.)

## What is left

Where the words of `v32cc1` are, on the console, for `user/sh.c` (74 K) and hello world (28 K):

| | hello world | `sh.c` |
|---|---|---|
| permanent arena (`Obj` 81 words each, `Type` 23, kept tokens 16, maps, strings, the input text, the code) | 24 K | 57 K |
| biggest function: its AST (`Node` is 38 words) | | 20 K |
| biggest declaration: its tokens (`Token` is 16 words) | | 8 K |
| the library's own memory | 4 K | 4 K |

The permanent part is mostly `Obj`s and `Type`s of declarations (a hello world's 67 prototypes are 5 K words of `Obj` and 6 K of
`Type`), then the text of the file itself (10 K for `sh.c`, 31 K for `fs.c`: the lexer works on the whole text and tokens point
into it) and the code of the functions (5 K for `sh.c`, 15 K for `fs.c`, packed). What would move the numbers further, largest
first, with what each is expected to return:

* **A cheaper declaration** (VM-6, the rest): no `Obj` for a prototype until it is used. A header is mostly prototypes that are
  never called; 67 `Obj`s are 5 K words of the 28 K of hello world. This needs a design for diagnostics (a conflict between two
  declarations is reported when the second is read) and is the way to the 20 K target.
* **A smaller `Type`** (23 words, of which a given type uses at most 12): overlay the array / struct / function members
  (`members`, `tag`; `return_ty`, `params`, `is_variadic`..; `array_len`, `is_flexible`) in an anonymous union. About 100 places
  read these fields; most are guarded by `kind`, a few (`is_incomplete`, `is_knr`) are read on any type. Expected: 4-7 K
  words on a Molay program.
* **VM-8, a smaller `Token` and `Node`.** `Token` 16 → 12 by moving the number / string fields into a block that only
  those tokens have (about 15 places); `Node` 38 → ~14 as a union by kind, which needs every tree walker to be checked.
  Expected: the transient 28 K of `sh.c` roughly halved.
* **Reading the input in pieces** instead of whole (10-31 K words), which tokens' `loc` pointers into the text make a larger
  change than it looks.
* **VM-9, a binary object**: `fs.c`'s object is 61 K words of text; a kernel link reads all of them and the library archive. Not
  measured here; it matters for `v32ld`, which was not changed.

## `--stats`

```
v32cc1: stats: input 10438, output 0, allocated 290177, peak live 62514, live at exit 27402, heap break +0
v32cc1: arenas: permanent holds 59591 (56154 used); chunks at most: functions 11, declarations' tokens 4, permanent 12
v32cc1: heap: 90000 words, in use 67851, free 22077, largest free block 15902
```

`allocated` is the sum of all requests; `peak live` the most in use at once (a release gives its words back, so this is the
figure that tells what an arena scheme saves); `live at exit` is what was never released (it undercounts by what was freed from
a block that was then released with its arena). `arenas` is what each arena holds from the C library; the chunk counts are in
units of the arena's chunk. `heap` (console only) is the allocator's own view, the one to size a process with, and
`tools/stagemeasure/measure.py` reports the highest word touched, which adds the allocator's slack.
