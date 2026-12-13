# A constant-time heap: `<v32tlsf.h>` and `--malloc=tlsf` (experimental)

Status: **experimental**, since `20261213-dev`. Off by default: without `--malloc=tlsf` programs keep the allocator they had.

## Where `free()` stood before

`free()` already gives memory back with both allocators v32cc had:

| | bare console (`misc.h`, the stock header) | `--hosted` (`libc/malloc.c`) | `<v32arena.h>` |
|---|---|---|---|
| `free` returns the block | yes, merged with free neighbours | yes, merged with free neighbours | only the newest block (and freed ones under it); others wait for a release |
| finding a block | first fit over **every** block, used or free | best fit over the free blocks | bump pointer |
| overhead per block | 4 words | 3 words | 0 or 2 words |
| bad `free` (twice, wrong pointer) | corrupts the heap silently | corrupts the heap silently | checked with `V32_ARENA_CHECK` |

So the new allocator is not about making `free` work: it is about making `malloc` and `free` cost the same however full and
fragmented the heap is, using less memory per block, and catching the mistakes that corrupt a heap.

## `<v32tlsf.h>`

TLSF ("two-level segregated fit", Masmano et al., 2004) keeps the free blocks in size classes: one level per power of two,
each split into 16 classes. Two bitmaps say which classes have blocks, so finding a block that is certain to be big enough
is two bit lookups, whatever the number of blocks. Each block has a one-word header (its size and two flags); a free block
also stores its size in its last word, so `free` finds both neighbours in constant time and merges with them.

```c
#include <v32tlsf.h>

static int memory[100000];
static v32_tlsf heap;

v32_tlsf_init(&heap, memory, 100000);
int *p = v32_tlsf_alloc(&heap, 250);           /* sizes in words */
p = v32_tlsf_realloc(&heap, p, 500);
v32_tlsf_free(&heap, p);
```

| function | |
|---|---|
| `v32_tlsf_init(h, mem, words)` | a heap over a region you give it; 0, or -1 if fewer than 5 words |
| `v32_tlsf_add(h, mem, words)` | more memory; a region that starts where the last one ends extends it (up to 16 separate regions) |
| `v32_tlsf_alloc(h, n)` | `n` words (at least 3; 0 gives a 3-word block, as `malloc(0)`), 1 word of overhead; NULL when it does not fit |
| `v32_tlsf_free(h, p)` | NULL is ignored; merges with free neighbours |
| `v32_tlsf_realloc(h, p, n)` | shrinks in place; grows in place into a free block after it; else allocates, copies, frees. `n` 0 frees |
| `v32_tlsf_calloc(h, count, size)` | zeroed; `count * size` overflow gives NULL |
| `v32_tlsf_usable(p)` | the payload words of a block (at least what was asked) |
| `v32_tlsf_owns(h, p)` | `p` is inside one of `h`'s regions |
| `v32_tlsf_check(h)` | walks everything and returns the number of problems (0: consistent) |
| `v32_tlsf_stats(h, &s)` | `struct v32_tlsf_stats`: `total used free largest peak blocks free_blocks failures errors` |
| `v32_tlsf_set_flags(h, V32_TLSF_CHECK)` | range-check pointers given to `free`/`realloc`; poison freed blocks so `check` sees writes after free |
| `v32_tlsf_set_grow(h, fn)` | called when a request does not fit: add memory with `v32_tlsf_add` and return nonzero to retry once |
| `v32_tlsf_set_error(h, fn)` | called on a bad free (already free, not a block, not ours) |
| `v32_tlsf_default()` | the heap behind `malloc` under `--malloc=tlsf` |

**Costs.** A request may get a block up to about 1/16 bigger than the smallest that would fit (that is what makes the search
constant-time); the rest of a split block goes back to the heap as soon as it is 4 words or more.

**Mistakes.** Freeing a block twice (also after it merged with a neighbour) or freeing a pointer that is not the start of a
block changes nothing: `h->errors` counts it and the error hook is called. With `V32_TLSF_CHECK` a pointer outside the
heap's regions is caught the same way. A pointer freed twice after its memory was handed out again frees the new owner's
block: no allocator can tell those apart.

**Several heaps.** A heap owns only the regions given to it, so a program can have one per subsystem, or one per level
that it throws away by calling `v32_tlsf_init` again.

**Threads.** A heap is not locked. The hosted `malloc` under `--malloc=tlsf` takes the C library's heap lock, as its own
`malloc` does; a heap of your own shared between threads needs a lock around each call.

### Using it

* `--hosted`: the implementation is in the C library (`libc/tlsf.c`): include the header and call.
* Bare console: in one source file, `#define V32TLSF_IMPLEMENTATION` before `#include <v32tlsf.h>`.
* Whole program: `--malloc=tlsf` (below).

## `--malloc=tlsf`

```
v32cc --malloc=tlsf game.c -o game.asm                  # bare: misc.h's malloc family
v32cc --hosted --malloc=tlsf prog.c -o prog.asm         # hosted: the C library's malloc family
```

makes `malloc`, `calloc`, `realloc` and `free` the TLSF heap, with nothing to change in the source.

* **Bare console.** The bodies of `malloc`, `free`, `calloc` and `realloc` in the stock `misc.h` are left out (the header
  itself is not changed: the compiler skips those four definitions) and `libv32tlsf.v32a` provides them. The heap is
  misc.h's: `malloc_start_address` to `malloc_end_address`, which can still be changed before the first call. The
  contract is misc.h's: a size of 0 or less gives NULL, `free(NULL)` does nothing, `realloc(p, 0)` frees.
* **Hosted.** `libv32tlsf-hosted.v32a` is linked ahead of the C library and defines everything `libc/malloc.c` defines
  (`malloc calloc realloc free v32_set_heap v32_heap_info __v32_heap_lock`), so that member is not used. `malloc(0)` gives
  a block, failures set `errno` to `ENOMEM`, `v32_set_heap` and `v32_heap_info` keep their meaning (`v32-heap(3)`).
  Under a kernel (v32nix) with no region set, the heap starts with 4096 words from `sbrk` and grows with `sbrk` (at least
  4096 words at a time); unlike `malloc.c` it never gives break space back.
* `v32_tlsf_default()` returns the heap, to set `V32_TLSF_CHECK`, hooks, or read the statistics.
* Give the option when compiling with `-c` (that is when misc.h's bodies are left out) and when linking.
* Archives: `libv32tlsf.v32a` (NULL -1, the default), `libv32tlsf-null0.v32a` (`--null 0`, `--target-compat=v32cxx`),
  `libv32tlsf-hosted.v32a`, each with a `-std` twin for `--standard`. Other `--null` values are refused, and so is
  `--stock-mode`. The predefined macro `__V32CC_MALLOC_TLSF__` is 1.

### For v32c++ (`new`/`delete`)

v32c++ output compiled by v32cc with `--target-compat=v32cxx --malloc=tlsf` gets the TLSF `malloc` with NULL 0
(`libv32tlsf-null0.v32a`). A `new`/`delete` backend can either call `malloc`/`free` (and so follow whatever `--malloc=`
selects), or keep a heap of its own:

```c
#include <v32tlsf.h>                 /* and, in one file of a bare program, #define V32TLSF_IMPLEMENTATION first */
static v32_tlsf cxx_heap;            /* v32_tlsf_init(&cxx_heap, region, words) once at start-up */
void *__cxx_new(unsigned words)  { void *p = v32_tlsf_alloc(&cxx_heap, words); /* NULL: out of memory */ return p; }
void  __cxx_delete(void *p)      { v32_tlsf_free(&cxx_heap, p); }          /* NULL is ignored, as delete requires */
```

Sizes are words, which is what `sizeof` gives on Vircon32. `v32_tlsf_usable(p)` gives an array's capacity;
`v32_tlsf_check` and `V32_TLSF_CHECK` find a `delete` of something that was not `new`ed, or deleted twice.

## Measured

100,000 random `malloc`/`free` operations of 1 to 200 words, cycles per operation on the console (v32orun), the loop's
own cost subtracted:

| blocks alive (about) | misc.h `malloc` | `--malloc=tlsf` |
|---|---|---|
| 300 | 739 | 475 |
| 1,500 | 3,364 | 454 |

The stock allocator's cost grows with the number of blocks; TLSF's does not.

## Tests

* `tests/c/t_tlsf.c` (37 checks) and `t_tlsf_null0.c` (the same with `--null 0`): 700 random operations against a shadow
  model with `v32_tlsf_check` along the way, merging back to one block, the one-word overhead, double free, a bad pointer,
  write-after-free poison, in-place `realloc` both ways, `calloc` and its overflow, out of memory, the grow hook, extending
  a region.
* `tests/c/t_malloc_tlsf.c` (11 checks): a bare program's misc.h `malloc` family under `--malloc=tlsf`.
* `tests/c/t_malloc_tlsf_hosted.c` (12 checks): the hosted `malloc` family, `strdup`, `realloc`, `aligned_alloc`,
  `v32_heap_info`, `ENOMEM`.

The test runner builds a test with `--malloc=tlsf` when its first lines contain `MALLOC=TLSF`, and with `--null N` for
`NULL=N`. The `sbrk` growth under v32nix has not been run on v32nix yet.
