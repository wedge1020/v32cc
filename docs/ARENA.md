# Arena allocation: `<v32arena.h>` (experimental)

Status: **exploration**, 20261124-dev. The header, its copy in the hosted C library (`libc/arena.c`) and `v32-arena(3)` exist;
nothing else in v32cc uses them, and the API may change before a release. Nothing here has been run on the console yet (no
`vrun` was at hand); the allocator was checked on the host (gcc, ASan/UBSan, a random stress against a shadow model) and compiles
warning-free with v32cc both bare and `--hosted`.

## Why

v32cc programs have two allocators today: the stock `misc.h` `malloc` (a list of blocks over 1 M .. 3 M-1) and the hosted
library's best-fit heap (`v32-heap(3)`, 1 M .. 3.75 M-1, or `sbrk` under v32nix). Both cost 3 words a block, a search per
`malloc`, and both own a fixed stretch of RAM. Neither fits two cases well:

* **Programs with phases** (a level, a frame, a compile of one function): everything made in the phase dies with it. The
  compiler itself already works this way (`docs/MEMORY.md`, VM-2); this makes the same scheme available to programs.
* **C code called from v32lua through the planned FFI.** v32lua's heap is a bump pointer that its `--gc arena` mode rewinds.
  C must not allocate from it, and the hosted heap's default region (1 M upward) lies inside v32lua's heap (0x10000 upward).

## Design

An arena is a region **the caller gives it** (a static array, a block from `malloc`, the FFI's low-memory reserve, the words
after `__v32_data_end`). It never reads or writes a global heap pointer, so any number of arenas can sit beside any other
allocator.

| call | cost | notes |
|---|---|---|
| `v32_arena_alloc(a, n)` | compare + add, **0 words** overhead | raw block; can't be freed alone |
| `v32_arena_malloc(a, n)` | **2 words** (header `n`, footer `n|TAG`) | `free` / `realloc` work on it |
| `v32_arena_mark_top(a)` / `v32_arena_release(a, m)` | O(1) | release closes `m` and every later mark (as v32lua's `arena.release`) |
| `v32_arena_free(a, p)` | O(blocks reclaimed) | newest block: top drops, then through every freed block under it; others are flagged and wait |
| `v32_arena_realloc(a, p, n)` | in place for the newest block | else copy and free |

`free` never lowers the top below `a->floor`: the top at the newest mark or raw block. Below the floor there may be words with no
footer, and a mark must stay valid. Freeing every malloc-style block in any order, with no mark or raw block in between, brings the
arena back to empty (checked on the host).

**Out of memory is recoverable**: NULL, the arena unchanged, `a->failures` counted, and an optional hook (`v32_arena_set_oom`)
called first. That hook is where a program puts a red screen if it wants v32lua's behaviour.

**`V32_ARENA_CHECK`** (a flag per arena, so the one copy in `libc.v32a` serves both) poisons released and freed words with
`0xDEADBEEF`, detects a double free or a foreign pointer (`V32_ARENA_BADPTR`), and rejects a bad mark. A closed mark can still pass
the depth test once as many marks have been opened again; then the poison is what shows the dangling use.

**Drop-in**: `#define V32ARENA_MALLOC` before the include turns `malloc calloc realloc free` in that file into calls on
`v32_arena_current` (`v32_arena_use`). They are function-like macros, so `(malloc)(n)` is still the library's, for example to get
the arena's region from the hosted heap. Nothing is replaced at link time: the library's `malloc` stays what `stdio`, `strdup`,
`pthread` and the rest use.

**Bare and hosted**: the implementation sits in the header behind `V32ARENA_IMPLEMENTATION` (one file defines it on a bare
cartridge); `libc/arena.c` is that file for `--hosted`, so `libc.v32a` and its three siblings carry `arena.v32o`.

## v32lua FFI: the constraints, and what this gives each

| v32lua constraint | here |
|---|---|
| 1. separate heaps; `arena.release` rewinds `HEAP_POINTER` | C's arena owns its own region (the FFI's low-memory reserve, below `__lua_heap_pointer`'s start). Nothing in it reads `HEAP_POINTER` |
| 2. Lua values held by C dangle after an `arena.release` | not solved here; the FFI needs the rule (e.g. only values made outside any Lua arena) and a check like `--gc-check`. `v32_arena_owns` and the poison are the C-side half: for C memory the Lua side holds |
| 3. v32lua's `__malloc` never returns NULL | `v32_arena_malloc` does; recoverable OOM for C needs no new v32lua entry point if C never calls `__malloc` |
| 4. function values (NaN boxing, closure bit 21, 2 M-word ROM limit) | outside the allocator; for the FFI's call-back path |

**Settled by v32lua (2026-11-24, its `doc/V32FFI.md` section 5; docs/TOOLS.md has the table):** v32lua moves its RAM above
the reserve and C keeps word 0; v32cc's `--ffi-c-heap=WORDS` writes `;;FFI_MAX_MEM` (= `__v32_data_end`) and `;;FFI_C_HEAP`
for v32lua to read; the C heap is in the reserve and v32lua calls `v32_set_heap` before any Lua runs; the rule for Lua values
held by C is v32lua's; v32lua installs its OOM screen with `v32_arena_set_oom`; marks do not cross the boundary (an `int` if they
ever do). The two collisions below are kept as they were found:

* **RAM words 0..2 are v32lua's** (`HEAP_POINTER`, `FTOA_SCRATCH_PTR_A/B`, `src/emit.c`), and v32cc places globals from word 0
  by default. The FFI doc's map ("C globals from 0") misses this. C linked into a v32lua cartridge needs its data moved past them,
  e.g. with v32cc's `__data_base` / `--data-after-text` (`v32cc(1)` "Memory model"), or v32lua's three words moved.
* **The hosted heap's default region (1 M .. 3.75 M-1) overlaps v32lua's heap.** A `--hosted` C library in an FFI cartridge must
  call `v32_set_heap` on the reserve before its first `malloc` (stdio allocates), or the FFI must forbid `--hosted`.

## Open questions

1. **Growth.** An arena is one fixed region. Chained chunks (as the compiler's own `Arena`) would let an arena start small under
   v32nix and grow with `malloc`/`sbrk`; it costs a pointer per chunk and makes `owns` a walk. Wanted?
2. **Marks as plain numbers.** A mark is a 3-word struct passed by value. An `int` mark (the top, as v32lua's) is cheaper to keep
   but loses the depth check and the floor. v32lua: marks do not cross the FFI, so the struct stays; an `int` if that changes.
3. **Replacing `malloc` at link time** (an option, or a `libarena.v32a` that defines `malloc`) so the whole hosted library
   allocates from an arena. Today a duplicate definition is a link error, and `realloc`'s in-place growth at the end of an `sbrk`
   heap and `v32_heap_info` would need arena counterparts.
4. **Compatibility with the stock compiler.** Not tried; the header uses typedef'd structs returned by value and a function
   pointer in a struct.
5. **Console tests.** `tests/c/t_libc_arena.c` still has to be run with `tests/run.py` under `vrun`, both syntaxes, whole and separate builds.
