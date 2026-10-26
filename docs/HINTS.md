# Optimizer hints for v32opt (`-O1`, `--emit-hints`)

v32cc does not optimize. It can tell `v32opt` what it knows about its own output, as assembler comments that begin with
`;@`. The format is `v32opt`'s (`doc/hints.md` there); this file says what v32cc writes and why each hint is true.
A hint is a promise: a wrong one is a bug here. The cartridge is the same with or without them (comments), and
`tests/hints.py` checks that the assembly differs from `-O0` only by the comments.

## Options

| | |
|---|---|
| `-O1` `-O2` `-O3` | imply `--emit-hints`; the code generated is the same at every level |
| `--emit-hints` / `--no-emit-hints` | switch it on or off whatever `-O` says (default off, as `-O0`) |

The function lines are written when a function is compiled, the header when the program is linked, so give the option to
both steps of a separate build (`-c -O2 a.c`, then `-O2 a.o -o prog.asm`; the stages `v32cc1` and `v32ld` both take it).
An object compiled without it simply has no hint lines, and a link without it has no header (v32opt then assumes the
stock callee-save convention, which only costs it some speed). The library archives are built without hints.

## What is written

```
;@hints 1 abi=caller-save                         first line of the file
;@fn __function_f noinline noreturn leaf escapes=-5..-3,-1     before each function's label
  mov R0, [global_flag]  ;@v                      on each volatile access
```

* **`abi=caller-save`**: DESIGN.md section 4: no register survives a call, a callee overwrites anything and saves
  nothing. It is true of every function v32cc writes, of `__global_scope_initialization`, of the divide helper and of the library. With `--asm-objects` the program is linked with hand-written modules
  that v32cc cannot vouch for, so the header is only `;@hints 1`.
* **`noinline`, `noreturn`, `naked`**: the function's attributes. **`leaf`**: no `call` instruction in the body (counted
  from what is emitted, yield-point calls and the `v32_main_args` call of `main` included); never on a `naked` function.
* **`escapes=`**: the frame words that something could reach through a pointer. Computed from the instructions
  actually emitted (`note_insn` in `gen.c`): every `lea R, [BP..]` marks the whole object (parameter, local or
  temporary) that contains the word, which covers `&x`, array indexing and decay, structs passed, returned or copied by
  address, `gen_zero_obj`, inline-asm `{&x}`. Slots are shared between variables of disjoint scopes, so every variable
  covering the word is listed. Temporaries announce their size where they are made (`esc_range`).
  `escapes=none` when there is no such word; `escapes=all` when
  * the function is `naked` or variadic (`va_list` walks the argument words), or calls `setjmp`/`_setjmp`/`sigsetjmp`
    (it returns twice, so nothing may live in a register),
  * `mov Rn, BP` is emitted (`__builtin_frame_address`),
  * inline asm uses `BP` or `SP` other than as a `[BP+n]` memory operand,
  * an address cannot be attributed to a known object, or there are more than 64 separate ranges.
  `main`'s `argc` and `argv` are listed when the program defines `v32_main_args` (the link passes their addresses).
* **`;@v`**: on the `mov` of every load or store through a volatile lvalue: a volatile variable, a member of a volatile
  struct, a dereference of a pointer to volatile; so on both halves of `x++` and `x += n`. Copies of volatile structs
  mark each instruction (and the `movs`). The address computation of the access is not marked. The yield-point read of the
  deadline (`v32_yield_deadline`, written by the scheduler) is marked too.

## Not written (yet)

`clobbers=` (needs a call-graph pass), `;@loop`, `pure`. A function whose address is taken is not marked `noinline`.

## Checks

`make hintstest` (also part of `make check`; `V32OPT=/path/to/v32opt` adds the optimizer at every level):
no hints at `-O0` or with `--no-emit-hints`, the header, exact `escapes=` for a set of cases, the `;@v` count, `-O2`
equal to `-O0` once the comments are removed (every program in `tests/c`), every `lea` inside its list, hints surviving
`-c` plus link, the stages and the driver, and `v32opt -O1/-O2/-O3/-Os` keeping every mark.
