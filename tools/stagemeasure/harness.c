/* harness.c -- runs v32cc (built for the console by v32cc itself) on the console, with no operating system.
 *
 * files.c (written by tests/selfhost.py) holds the files the compiler is going to read (the C source and every header it
 * includes) and the command line.  They are put into the C library's memory file system; the compiler's
 * main(argc, argv) gets its arguments from v32_main_args; when main returns, v32_main_exit records where the output file
 * is, for the host to read from RAM (tests/selfhost.py, with vrun). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int selfhost_nfiles;
extern const char *selfhost_names[];
extern const char *selfhost_data[];
extern int selfhost_lens[];
extern int selfhost_nargs;
extern char *selfhost_args[];
extern const char *selfhost_outname;

/* what the host reads: this block of RAM, in this order, ending with the output text */
#ifndef OUT_WORDS
#define OUT_WORDS 400000
#endif
/* what the compiler printed (messages): the host shows it when something went wrong */
#define LOG_WORDS 4000
int selfhost_log_len;
int selfhost_log[LOG_WORDS];

static void log_hook(int c)
{
    if (selfhost_log_len < LOG_WORDS)
        selfhost_log[selfhost_log_len++] = c;
}

int selfhost_done;
int selfhost_status;
int selfhost_len;
int selfhost_trap;
int selfhost_hw;                    /* highest non-zero word of the heap at exit: where the compiler's memory use reached (RAM starts zeroed) */
int selfhost_hs;                    /* heap start */
const int *selfhost_outp;           /* where the output file is (always set; for outputs too big for selfhost_out) */
int selfhost_out[OUT_WORDS];

/* the link's output is about a million words: it is not kept in the heap (growing a buffer to that size would need the old
 * and the new one at once) but streamed into this block of RAM, above the heap */
#define SINK_BASE 0x304000
#define SINK_END  0x3F8000
static int sink_len;
static void sink_put(int c)
{
    if (SINK_BASE + sink_len < SINK_END)
        ((int *)SINK_BASE)[sink_len] = c;
    sink_len++;
}

char **v32_main_args(int *argc, char **argv)
{
    int i;
    v32_set_stdout(log_hook);
#ifdef SINK
#ifdef HEAP_LIMIT
    /* memtest: the stage gets only this many words of heap, as in a process slot; an allocation beyond it fails */
    v32_set_heap((void *)0x0C0000, (void *)(0x0C0000 + HEAP_LIMIT - 1));
#else
    v32_set_heap((void *)0x0C0000, (void *)(SINK_BASE - 1));
#endif
    v32_file_sink(selfhost_outname, sink_put);
#else
    v32_set_heap((void *)0x100000, (void *)(0x3F0000 - 1));      /* all RAM above 1M words but the last 64K, for the stack */
#endif
    for (i = 0; i < selfhost_nfiles; i++)
        v32_file_add(selfhost_names[i], (const int *)selfhost_data[i], selfhost_lens[i]);
    *argc = selfhost_nargs;
    return selfhost_args;
}

void v32_main_exit(int status)
{
    int len = 0;
    {
        int *lo = (int *)0x0C0000, *p = (int *)(SINK_BASE - 1);      /* (everything above the heap is untouched RAM, zero) */
        while (p > lo && *p == 0)
            p--;
        selfhost_hw = (int)(p - lo) + 1;
        selfhost_hs = (int)lo;
    }
    const int *data = v32_file_data(selfhost_outname, &len);
#ifdef SINK
    data = (const int *)SINK_BASE;
    len = sink_len;
#endif
    selfhost_status = status;
    selfhost_outp = data;
    if (data && len <= OUT_WORDS) {
        memcpy(selfhost_out, data, len);
        selfhost_len = len;
    } else {
        selfhost_len = data ? len : -1;     /* no output file / too big for the buffer: the host reads it at selfhost_outp */
    }
    selfhost_done = 1;
    exit(status);
}

void error_handler(void)
{
    selfhost_trap = 1;
    for (;;) {
        asm { "hlt" }
    }
}
