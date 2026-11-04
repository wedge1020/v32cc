# Debug information (`-g`): V32DBG markers

Implements the `v32cc` part of V32DBG-SPEC.md (a document of the `v32as` / `v32opt` side; it is not in this tree). With `-g` the assembly carries the source locations and the variables as comment
lines; nothing is keyed by assembly line number any more, so `v32opt` can rewrite the file and `v32as -g` and `v32sim` read the
result. The instructions are those of a build without `-g` (a test checks it); `--no-emit-hints`/`-O` do not matter for the markers.

```
;@lang c                                   once, after ;@hints (or first): the language of the source
;@src -                                    the instructions that follow have no source (startup, the divide helper,
                                           __global_scope_initialization, a function from an object compiled without -g)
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
* **`;@var`** for every parameter after the prologue (`BP+2`, `BP+3`, ..., the first instruction of the body is the first one that
  sees them); for a local where it is declared, before its initializer; for `main`'s `argc` and `argv` (locals here, filled in
  by `v32_main_args`) after the prologue. No compiler temporaries, no `static` locals (they are globals), no unnamed parameters.
  Frame slots are shared by variables of sibling blocks, which is why the scopes are written.
* **`;@scope {` / `}`** around a compound statement that declares something directly, and around a `for` whose first clause
  declares (the variable is visible in the whole loop). The function's own block has no pair (its variables live to the end).
* **`type=`**: `int`, `uint`, `float`, `bool`, `ptr` (pointers and functions); `T[N]` for an array (`int[3]`, `ptr[2]`, `int[]` when
  the length is unknown); `struct:TAG:WORDS` / `union:TAG:WORDS` (`-` for no tag). `char`, `short`, `__int8` and enums are `int` / `uint`:
  they are words, and the value is kept wrapped. A `type=` the debugger does not know is shown as raw words, but the *size* of
  an aggregate is only in this string, hence the `:WORDS`.
* Globals are not described yet (`loc=@ADDR` needs the link's layout).

## The side file

`FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`) is still written, now made from the finished assembly: an entry for
each `;@src FILE:LINE` at the first *instruction* after it (labels, comments and blank lines do not count), the function name
(`fn->name`, not the label) on the first entry after its label. The numbers are those of the file as written. It no longer has
one entry per statement of the old kind when two statements in a row have the same line (a marker is written when the line
changes). `v32as -g` reads the markers directly and needs neither this file nor `--map`.

`FILE.asm.sym` is written too (`# v32cc symbols v1: kind,name,address,words,cfile,cline`; kinds F, V, R; an address is `@label` or
`@rodata+OFF` until `tools/v32sym.py` resolves it through `v32as`, `--nm` for an `nm`-like listing; docs/TOOLS.md, VC-8).

## Separate compilation

`-c -g` stores the lines in the object (they are part of each function's text); a link with `-g` writes them, a link without `-g`
removes every `;@src`, `;@var` and `;@scope` line (`relocate_text`). `;@fn ... lines=` stays (it is a hint like the rest).
A function from an object that has no markers gets a `;@src -` in front of it, so it never inherits the line of the function
before it. The stages (`v32cpp | v32cc1`, `v32ld`) give the same markers as the all-in-one (stagetest).

## Known limits

* A statement that comes from a macro body keeps the body's file and line (the tokens do; the pipeline has no macro origins), so
  stepping through `TWICE(z);` stops at the macro's line in its header, not at the use. Nothing is lost: the use is the line before.
* No `;@var` for globals, no register homes (v32cc keeps every variable in the frame; `v32opt` rewrites `loc=` when it promotes).
* `v32as` before the accompanying fix mistook the `.local` labels of v32cc's default syntax (`__function_main__for_1_start`)
  for new functions in the 4th column of its debug file (the standard syntax was fine). See the v32as note in the delivery.

## Checks

`make debugtest [V32AS=... V32OPT=...]` (part of `make check`; `tests/debuginfo.py`): `-g` changes only comments for every program of
`tests/c`; markers are well formed; the side file sits on the instruction after its marker; a small program gives exactly the
expected `;@var`/`;@scope`/`lines=`; objects linked with and without `-g`; the pipeline equals the all-in-one; with `V32AS` the
function names and lines agree with the side file; with `V32OPT` `--check-src` accepts `-O1`..`-O3` and no line is invented.
