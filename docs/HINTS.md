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
;@fn __function_f noinline noreturn leaf escapes=-5..-3,-1 clobbers=R0-R1,R6     before each function's label
                                                   (with -g also `lines=FIRST..LAST`, docs/DEBUG.md)
;@loop hot unroll=4                               before the start label of a loop that has a pragma
  mov R0, [global_flag]  ;@v                      on each volatile access
  call R0  ;@stackargs                            on each call through a pointer, and on push BP
```

* **`abi=caller-save`**: DESIGN.md section 4: no register survives a call, a callee overwrites anything and saves
  nothing. It is true of every function v32cc writes, of `__global_scope_initialization`, of the divide helper and of the library. With `--asm-objects` the program is linked with hand-written modules
  that v32cc cannot vouch for, so the header is only `;@hints 1`.
* **`noinline`, `noreturn`, `naked`**: the function's attributes. **`inline`, `alwaysinline`, `hot`, `cold`**: requests,
  see "What the source can ask for" below. **`leaf`**: no `call` instruction in the body (counted
  from what is emitted, yield-point calls and the `v32_main_args` call of `main` included); never on a `naked` function.
* **`returns=0`**: the function returns `void`, so nothing comes back in R0. With it `v32opt` counts R0 dead at the
  function's `ret`, which is what `loop-unroll-partial` needs to use R0 for its guard in a void function (v32ref's
  v32opt chapter 13: `brighten` at `-O3`, 655 to 514 cycles per call). Not written for a function with an inline-asm
  statement (it may leave a value in R0 on purpose), a `naked` one, or a `main` that gets `argc`/`argv`.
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
* **`clobbers=`**: the registers (R0..R13) a call of the function may leave changed, its callees' included. With
  `abi=caller-save` nothing survives a call anyway, so the list is not about the convention: it lets `v32opt` keep a
  caller's value in a register the callee never touches (promote-loops-calls, cold-call reloads), the gain chapter 12
  of the v32cc1 tutorial measures. Computed when the program is linked (`src/clobbers.c`), from the text of every
  function as it is emitted, library functions included: each instruction's destination register, `movs`/`sets`/`cmps`
  as R11-R13 (CR, SR, DR), `in` as its destination, `call` as the callee's list (nothing for a `noreturn` callee: control
  does not come back to see it, so a check that ends in such a call costs its caller no register). The call graph is closed to a fixed
  point (recursion included). No list is written for a function that
  * makes an indirect call or jump (`call Rn`, `jmp Rn`), except the jump table of a `switch` (`mov Rn, TABLE` /
    `iadd Rn, Rx` / `mov Rn, [Rn]` / `jmp Rn`, every entry a label of the same function),
  * writes `SP` or `BP` other than in the frame's own `push BP` / `mov BP, SP` / `isub SP, n` / `mov SP, BP` / `pop BP`,
    or copies `SP` or `BP` into a register,
  * uses an instruction the scan does not know, calls `setjmp`/`longjmp` (or the `_`/`sig` forms), or calls a label that
    is not a function,
  * or calls (directly or not) a function without a list.
  The divide helper `__v32cc_udivmod` gets its own `;@fn` line (`clobbers=R0-R5`). With `--asm-objects` no list is
  written (the hand-written modules are not scanned). A list is a superset of what the function can change, never a
  subset: `tests/hints.py` checks exact lists for a set of cases and runs an independent checker
  (`check_clobbers`) over every program of `tests/c`; `tests/c/t_clobbers.c` fails if a list leaves a register out.
* **`;@v`**: on the `mov` of every load or store through a volatile lvalue: a volatile variable, a member of a volatile
  struct, a dereference of a pointer to volatile; so on both halves of `x++` and `x += n`. Copies of volatile structs
  mark each instruction (and the `movs`). The address computation of the access is not marked. The yield-point read of the
  deadline (`v32_yield_deadline`, written by the scheduler) is marked too.
* **`;@stackargs`**: on the `push BP` of every function v32cc writes a prologue for, and on the `call Rn` it writes for a
  call through a pointer: arguments are on the stack, and no register that the caller set is read. Without it `v32opt`
  must assume that a call it cannot follow reads them all, which keeps the loops of every caller in memory. A `naked`
  function and a `call` in an `asm` block do not have the mark. Objects always carry it (the library is compiled without
  hints); the link drops it when it writes no hints.

## What the source can ask for

The facts above are things v32cc *knows*. These are things the programmer *asks* of the optimizer. They are as much
comments as the rest: the cartridge is the same with or without them, `v32opt` only uses them to choose how far to go
(a size limit, how much a loop may grow), never to skip a check of whether a transformation is correct, and a compiler
that ignores them is still a correct compiler. Written with `-O1` and up (`--emit-hints`), like everything else here.

| In the source | On the `;@fn` line of the function | What `v32opt` does |
|---|---|---|
| `inline` (keyword) | `inline` | `-finline` allows a body twice as long as `-finline-max` (at most 32 instructions) |
| `__attribute__((always_inline))` | `alwaysinline` | `-finline` takes the body whatever its length (up to 32); `-finline-max=0` does not stop it |
| `__attribute__((hot))` | `hot` | like `inline` for the inliner; its loops are hot (see below) |
| `__attribute__((cold))` | `cold` | not inlined (unless `alwaysinline`); its loops are cold: no unrolling, no inversion |
| `__attribute__((noinline))` | `noinline` | never inlined; beats `inline` and `always_inline` (only `noinline` is written then) |

`hot` and `cold` together mean `cold`. Only the calls `-finline` can make at all are affected: the inliner still
refuses a body with a frame, a loop, or a jump, so these attributes change nothing for such functions.

Loop pragmas apply to the `for`, `while` or `do` that follows them (also when it is the first token of a macro
expansion, `#pragma unroll 4` before `FOREACH(i, 8)`); before anything else they are dropped:

| Pragma | `;@loop` |
|---|---|
| `#pragma unroll N` / `#pragma GCC unroll N` | `unroll=N` (N is at most 1024; 0 and 1 mean `nounroll`) |
| `#pragma unroll` / `#pragma unroll full` | `unroll=full` |
| `#pragma nounroll` | `nounroll` |
| `#pragma v32cc loop hot` / `cold` | `hot` / `cold` |

`#pragma v32cc loop` also takes the unroll words, so `#pragma v32cc loop hot unroll 8` is one pragma. `#pragma GCC unroll N`
is GCC's and `#pragma unroll [N]` / `#pragma nounroll` are clang's, so a program written with them still builds with
those compilers (which skip `v32cc`'s own pragmas, with at most a warning). Pragmas on separate lines before one loop add up, the last word of a kind winning. The `;@loop`
line is written between the loop's initialization and its start label, so the loop shapes `v32opt` looks for are not
disturbed (it skips comments there).

What `v32opt` does (doc/hints.md there): `unroll=N` lets `loop-unroll` unroll a constant-count loop completely when its
count is at most N (the usual limit of 16 iterations / 96 instructions is raised to N / 1024), and makes
`loop-unroll-partial` use N copies (at most 16) for the other loops; `unroll=full` is complete unrolling up to 256
iterations, or 8 copies when the count is not constant; `nounroll` stops both. `hot` / `cold` (on the loop or the
function) give the loop passes the same push a profile does: twice the growth, or none (also no inversion); a measured
`--profile` still decides when it covers the loop, and an explicit `unroll` beats `cold`. All the usual conditions
(no call in the body, no write to the counter, labels used only inside, ...) are still checked, so a loop that cannot
be unrolled is left as it is, whatever the pragma says.

## Not written (yet)

`pure`, `;@loop`
facts the compiler could prove (counter, bound, trip count). A function whose address is taken is not marked `noinline`.

## Checks

`make hintstest` (also part of `make check`; `V32OPT=/path/to/v32opt` adds the optimizer at every level):
no hints at `-O0` or with `--no-emit-hints`, the header, exact `escapes=` and `clobbers=` for a set of cases, `returns=0` on void functions only, every
`clobbers=` list against an independent checker, the `;@v` count, `-O2`
equal to `-O0` once the comments are removed (every program in `tests/c`), every `lea` inside its list, hints surviving
`-c` plus link, the stages and the driver, and `v32opt -O1/-O2/-O3/-Os` keeping every mark. Also the function attributes
and every pragma form (the exact `;@loop` lines, the lines `-E` hands to `v32cc1`, a loop started by a macro, pragmas
that are dropped), and that all of it is only comments.

`make optexec V32OPT=/path/to/v32opt ASSEMBLE=... VRUN=...` is the execution check: every program of `tests/c`, compiled
with hints, runs unoptimized and through `v32opt` at `-O1 -O2 -O3 -Os` and `-O3 -floop-unroll-partial` (set `OPTLEVELS`
for others) and must give the same results. `tests/c/t_hints_opt.c` is made for it: loops under every pragma form with
every remainder of the unroll factors, and functions inlined under every attribute, each checked against a reference.
