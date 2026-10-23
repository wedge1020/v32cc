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
int selfhost_done;
int selfhost_status;
int selfhost_len;
int selfhost_trap;
int selfhost_out[OUT_WORDS];

char **v32_main_args(int *argc, char **argv)
{
    int i;
    for (i = 0; i < selfhost_nfiles; i++)
        v32_file_add(selfhost_names[i], (const int *)selfhost_data[i], selfhost_lens[i]);
    *argc = selfhost_nargs;
    return selfhost_args;
}

void v32_main_exit(int status)
{
    int len = 0;
    const int *data = v32_file_data(selfhost_outname, &len);
    selfhost_status = status;
    if (data && len <= OUT_WORDS) {
        memcpy(selfhost_out, data, len);
        selfhost_len = len;
    } else {
        selfhost_len = data ? -2 : -1;      /* no output file / too big for the buffer */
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
