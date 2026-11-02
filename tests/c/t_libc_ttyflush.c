/* HOSTED -- a blocking read from a terminal flushes what was written before it, whichever descriptor it is (Molay's more01
 * prompts on stdout and reads the answer from /dev/tty); a read from a file does not. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

static int out_len;                     /* words written to descriptor 1 so far */
static int out_at_read[8];              /* ... when a read from descriptor N began */

static int kernel(int n, int a, int b, int c)
{
    int *p = (int *)b;

    switch (n) {
    case SYS_open:
        if (strcmp((char *)a, "/dev/tty") == 0)
            return 3;
        if (strcmp((char *)a, "/data") == 0)
            return 4;
        return -ENOENT;
    case SYS_write:
        if (a == 1)
            out_len += c;
        return c;
    case SYS_read:
        if (a < 0 || a > 7)
            return -EBADF;
        out_at_read[a] = out_len;
        p[0] = 'k';
        return 1;
    case SYS_ioctl:
        return (a >= 0 && a <= 3 && b == TCGETS) ? 0 : -ENOTTY;
    case SYS_close:
        return 0;
    case SYS_exit:
        return 0;
    }
    return -ENOSYS;
}

int main(void)
{
    FILE *tty, *file;

    v32_set_syscall(kernel);
    tty = fopen("/dev/tty", "r");
    file = fopen("/data", "r");
    CHECK(tty != NULL && file != NULL);

    /* a prompt without a newline: stdout is a terminal, so line buffered, so still in the buffer */
    fputs("--More--", stdout);
    CHECK(out_len == 0);
    CHECK(getc(tty) == 'k');
    CHECK(out_at_read[3] == 8);                 /* it was written before the read waited */

    /* a file is not waited for: nothing is flushed on its account */
    fputs("abc", stdout);
    CHECK(getc(file) == 'k');
    CHECK(out_at_read[4] == 8);

    /* stdin has always flushed stdout */
    fputs("xy", stdout);
    CHECK(getchar() == 'k');
    CHECK(out_at_read[0] == 13);

    v32_set_syscall(NULL);
    return 0;
}
