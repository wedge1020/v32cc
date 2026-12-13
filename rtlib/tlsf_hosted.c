/* tlsf_hosted.c -- the C library's allocator entry points over <v32tlsf.h>, for --hosted programs built with
 * --malloc=tlsf (libv32tlsf-hosted.v32a, linked ahead of the C library so that libc's malloc.c member is not used).
 *
 * It defines everything malloc.c does: malloc, calloc, realloc, free, v32_set_heap, v32_heap_info and __v32_heap_lock
 * (taken once there is a second thread, as by malloc.c).  aligned_alloc (stdlib.c) goes through malloc.
 * The heap is the region v32_set_heap gave, else all RAM from 1 M words to the stack (as malloc.c); under a kernel
 * (v32nix) with no region set it starts empty at the break and grows with sbrk, at least GROW_WORDS at a time; break
 * space it took is never given back (malloc.c trims a free end of the heap; this does not). */
#include <stdlib.h>
#include <errno.h>
#include <v32tlsf.h>
#include "../libc/v32lock.h"

#define GROW_WORDS 4096

int __v32_have_kernel(void);
void *sbrk(int increment);

static int *heap_start = (int *)(1 * 1024 * 1024);
static int *heap_end = (int *)(4 * 1024 * 1024 - 256 * 1024 - 1);        /* the last 256K words are the stack */
static int heap_fixed;
static int ready;
static v32_tlsf heap;

int __v32_heap_lock;

static int grow(v32_tlsf *h, size_t words)
{
    int want = (int)words + 8;
    void *r;
    if (want < GROW_WORDS)
        want = GROW_WORDS;
    r = sbrk(want);
    if (r == (void *)-1)
        return 0;
    return v32_tlsf_add(h, r, (size_t)want) == 0;
}

static v32_tlsf *get(void)
{
    if (!ready) {
        ready = 1;
        if (!heap_fixed && __v32_have_kernel()) {
            void *r = sbrk(GROW_WORDS);
            if (r != (void *)-1 && v32_tlsf_init(&heap, r, GROW_WORDS) == 0) {
                v32_tlsf_set_grow(&heap, grow);
                return &heap;
            }
        }
        v32_tlsf_init(&heap, heap_start, (size_t)(heap_end - heap_start + 1));
    }
    return &heap;
}

v32_tlsf *v32_tlsf_default(void)
{
    return get();
}

void v32_set_heap(void *start, void *end)
{
    heap_start = (int *)start;
    heap_end = (int *)end;
    heap_fixed = 1;
    ready = 0;
}

void *malloc(size_t n)
{
    void *p;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    p = v32_tlsf_alloc(get(), n);
    if (took) __v32_unlock(&__v32_heap_lock);
    if (!p)
        errno = ENOMEM;
    return p;
}

void free(void *p)
{
    int took;
    if (!p)
        return;
    took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    v32_tlsf_free(get(), p);
    if (took) __v32_unlock(&__v32_heap_lock);
}

void *realloc(void *p, size_t n)
{
    void *q;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    q = v32_tlsf_realloc(get(), p, n);
    if (took) __v32_unlock(&__v32_heap_lock);
    if (!q && n)
        errno = ENOMEM;
    return q;
}

void *calloc(size_t count, size_t size)
{
    void *p;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    p = v32_tlsf_calloc(get(), count, size);
    if (took) __v32_unlock(&__v32_heap_lock);
    if (!p)
        errno = ENOMEM;
    return p;
}

/* as malloc.c's (VC-9): the heap's first and last word, payload in used and free blocks, the largest free payload.
 * With more than one region (sbrk growth) start and end are the first region's start and the last one's end. */
void v32_heap_info(int *start, int *end, int *used, int *free_words, int *largest)
{
    struct v32_tlsf_stats s;
    v32_tlsf *h;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    h = get();
    v32_tlsf_stats(h, &s);
    if (start)
        *start = h->pools ? (int)h->lo[0] : 0;
    if (end)
        *end = h->pools ? (int)(h->hi[h->pools - 1] - 1) : 0;
    if (used)
        *used = (int)s.used;
    if (free_words)
        *free_words = (int)s.free;
    if (largest)
        *largest = (int)s.largest;
    if (took) __v32_unlock(&__v32_heap_lock);
}
