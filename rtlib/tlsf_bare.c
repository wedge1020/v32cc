/* tlsf_bare.c -- malloc, calloc, realloc and free over <v32tlsf.h> for a bare console program built with --malloc=tlsf.
 *
 * v32cc --malloc=tlsf leaves out the bodies of misc.h's malloc, free, calloc and realloc, and links this archive
 * (libv32tlsf.v32a; -null0 for --null 0, -std for --standard) instead.  The heap is the one misc.h describes: from
 * malloc_start_address to malloc_end_address (both still misc.h's globals, still changeable before the first call).
 * Same contract as misc.h: a size <= 0 gives NULL, free(NULL) does nothing, realloc(p, 0) frees p. */
#define V32TLSF_IMPLEMENTATION
#include <v32tlsf.h>

extern void *malloc_start_address;
extern void *malloc_end_address;

static v32_tlsf heap;
static int ready;

static v32_tlsf *get(void)
{
    if (!ready) {
        ready = 1;
        v32_tlsf_init(&heap, malloc_start_address, (size_t)((int *)malloc_end_address - (int *)malloc_start_address + 1));
    }
    return &heap;
}

v32_tlsf *v32_tlsf_default(void)
{
    return get();
}

void *malloc(int size)
{
    if (size <= 0)
        return NULL;
    return v32_tlsf_alloc(get(), (size_t)size);
}

void free(void *ptr)
{
    if (!ptr)
        return;
    v32_tlsf_free(get(), ptr);
}

void *calloc(int number, int size)
{
    if (number <= 0 || size <= 0)
        return NULL;
    return v32_tlsf_calloc(get(), (size_t)number, (size_t)size);
}

void *realloc(void *ptr, int size)
{
    if (!ptr)
        return malloc(size);
    if (size <= 0) {
        free(ptr);
        return NULL;
    }
    return v32_tlsf_realloc(get(), ptr, (size_t)size);
}
