# Debug information (`-g`): V32DBG markers

Implements the `v32cc` part of V32DBG-SPEC.md (a document of the `v32as` / `v32opt` side; it is not in this tree: the copy is in the v32sim project). With `-g` the assembly carries the source locations and the variables as comment
lines; nothing is keyed by assembly line number any more, so `v32opt` can rewrite the file and `v32as -g` and `v32sim` read the
result. The instructions are those of a build without `-g` (a test checks it); `--no-emit-hints`/`-O` do not matter for the markers.

```
;@lang c                                   once, after ;@hints (or first): the language of the source
;@src -                                    the instructions that follow have no source (startup, the divide helper,
                                           __global_scope_initialization, a function from an object compiled without -g)
                                           and written after the last instruction of every C function (see below)
;@src FILE:LINE                            the instructions that follow come from FILE line LINE
;@fn __function_f lines=7..15 ...          with --emit-hints too: the function's first and last line (the '}' )
;@var NAME loc=BP-3 type=int               NAME lives at BP-3 (words) from the next instruction on
;@scope {   ...   ;@scope }                a block that declares variables of its own
```

## Where they are written

* **`;@src`** before the first instruction of every statement whose line differs from the last marker of the function; at a
  function's first instruction (the line of its name); and before the epilogue (`.return:` / `_return:`), with the line of the
  closing brace, so a `step` from `return` lands on `}`. The instructions of `for` conditions and increments, and of the
  statement-expression parts of a statement, keep the line of the statement before them (statement granularity, as the spec
  says). `FILE` is the file of the statement's first token.
* **`;@src -`** after every C function (after its last instruction, `ret`), so that what comes next, whether another function, the
  divide helper or the read-only data, has no source and `v32as -g` ends the `;@var` and `;@scope` ranges of the function there.
  Without it every variable's range in `NAME.vbin.vars` would run to the end of the program: `v32as` ends a function's ranges only at
  a later `;@fn`, at a `;@src -` or at the end of the program. Two of them are never written in a row. A function from an object
  gets it when it is written by the link, so a linked program ends its functions exactly as the one-step build does; it is a comment
  in `--standard` assembly too.
* **`#line N "file"`** is how a front end that generates C (a translator, a preprocessor of its own) hands its own file and line
  through `-g`: the file and line in force at a token are the ones `;@src` carries, so after `#line 100 "orig.cpp"` the next
  source line is `orig.cpp:100` (the line after it `orig.cpp:101`), and the `.debug` side file and `.sym` name `orig.cpp` as well.
* **`;@var`** for every parameter after the prologue (`BP+2`, `BP+3`, ..., the first instruction of the body is the first one that
  sees them); for a local where it is declared, before its initializer; for `main`'s `argc` and `argv` (locals here, filled in
  by `v32_main_args`) after the prologue. No compiler temporaries, no `static` locals (they are globals), no unnamed parameters.
  Frame slots are shared by variables of sibling blocks, which is why the scopes are written.
* **`;@scope {` / `}`** around a compound statement that declares something directly, and around a `for` whose first clause
  declares (the variable is visible in the whole loop). The function's own block has no pair (its variables live to the end).
* **`type=`**: `int`, `uint`, `float`, `bool`, `ptr` (pointers and functions); `T[N]` for an array (`int[3]`, `ptr[2]`, `int[]` when
  the length is unknown); `struct:TAG:WORDS{NAME:TYPE@OFFSET;NAME:TYPE@OFFSET}` / `union:TAG:WORDS{...}` (`-` for no tag; **SC-3**: the
  members in declaration order, each with its type and its offset in words from the start of the struct; the members of an anonymous
  struct or union are listed as the enclosing type's own; a nested aggregate is spelled out to a depth of 6, then only
  `TAG:WORDS`; `;` separates members because the `.vars` file is comma separated). `char` (plain, `signed`, `unsigned`, and `__int8`/`int8_t`/`uint8_t`) is
  `char` (V32DBG-SPEC `type=char`: v32sim shows `65 'A'`); `short`, `__int16` and enums are `int` / `uint`. All are words, and the value is kept wrapped. A `type=` the debugger does not know is shown as raw words, but the *size*
  of an aggregate is also in this string (the `:WORDS`).
* **Globals (SC-2)**: one `;@var NAME loc=global_NAME type=T` per global variable, written once, at the top of the program (after
  `;@lang c` and `;@src -`), outside any function: v32as keeps such a variable in scope to the end of the program (it shows in
  `NAME.vbin.vars` without a function column). `loc=` is the assembly symbol whose `%define` the link writes, which v32as resolves
  (`@0x...`) and which follows `v32as -D global_NAME=ADDR`; under `--data-after-text` it is `__data_base+N`; with `--pic-data` no
  `;@var` is written for globals (an address is a data relocation there). Only globals the program keeps (the unused ones are
  dropped by the link) are listed. A static local is a global named `name.N`. A global of an object compiled without `-g` has no
  `type=` (raw word). Separately compiled objects carry the type in an optional `dbgtype` line (docs/OBJECT-FORMAT.md).

## The side file

`FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`) is still written, now made from the finished assembly: an entry for
each `;@src FILE:LINE` at the first *instruction* after it (labels, comments and blank lines do not count), the function name
(`fn->name`, not the label) on the first entry after its label. The numbers are those of the file as written. It no longer has
one entry per statement of the old kind when two statements in a row have the same line (a marker is written when the line
changes). `v32as -g` reads the markers directly and needs neither this file nor `--map`.

`FILE.asm.sym` is written too (`# v32cc symbols v1: kind,name,address,words,cfile,cline`; kinds F, V, R; an address is `@label` or
`@rodata+OFF` until `tools/v32sym.py` resolves it through `v32as`, `--nm` for an `nm`-like listing; docs/TOOLS.md, VC-8). **SC-4:**
`v32as -g` now writes the resolved version itself, `NAME.vbin.sym` in the same format (final addresses for functions and ROM data,
function sizes), so `tools/v32sym.py` is only needed for an older v32as.

## Separate compilation

`-c -g` stores the lines in the object (they are part of each function's text); a link with `-g` writes them, a link without `-g`
removes every `;@src`, `;@var` and `;@scope` line (`relocate_text`). `;@fn ... lines=` stays (it is a hint like the rest).
A function from an object that has no markers gets a `;@src -` in front of it, so it never inherits the line of the function
before it. The `;@src -` after a function is not stored in the object: the link writes it after each function's text, from objects and
archives alike (`docs/OBJECT-FORMAT.md` is unchanged). The stages (`v32cpp | v32cc1`, `v32ld`) give the same markers as the all-in-one (stagetest).

## Known limits

* A statement that comes from a macro body takes the file and line of the macro *use* (`gen.c` follows each token's `origin` chain
  to the outermost token), so stepping through `TWICE(z);` stops at the use, not in the header. A macro that spans several lines
  maps to the line where its name appears.
* No register homes (v32cc keeps every variable in the frame; `v32opt` rewrites `loc=` when it promotes).
* `v32as` before the accompanying fix mistook the `.local` labels of v32cc's default syntax (`__function_main__for_1_start`)
  for new functions in the 4th column of its debug file (the standard syntax was fine). See the v32as note in the delivery.

## Checks

`make debugtest [V32AS=... V32OPT=...]` (part of `make check`; `tests/debuginfo.py`): `-g` changes only comments for every program of
`tests/c`; markers are well formed; the side file sits on the instruction after its marker; a small program gives exactly the
expected `;@var`/`;@scope`/`lines=`; objects linked with and without `-g`; the pipeline equals the all-in-one; every function is followed by `;@src -` (also linked, also `--standard`); `#line` reaches `;@src`; with `V32AS` the
function names and lines agree with the side file, and the variables of each function end at or before the first address of the next; with `V32OPT` `--check-src` accepts `-O1`..`-O3` and no line is invented.
