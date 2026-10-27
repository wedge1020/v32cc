/* HOSTED -- what v32as needs from the library to run on v32nix (v32nix D45/step 5): getopt_long, realpath, truncf, roundf, the
 * least/fast integer types; and #line (flex and bison write it) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <getopt.h>
#include <limits.h>
#include "check.h"

static struct option lo[] = {
    { "v32x", no_argument, 0, 1006 }, { "v32x-data", required_argument, 0, 1007 }, { "origin", required_argument, 0, 'O' },
    { "verbose", optional_argument, 0, 'v' }, { 0, 0, 0, 0 }
};

int main(void)
{
    char *av[] = { "p", "--v32x", "--v32x-data=5", "--orig", "0x10", "-O", "7", "-w", "--verbose", "file", "-x", 0 };
    char *bad1[] = { "p", "--nosuch", 0 }, *bad2[] = { "p", "--v32x=1", 0 }, *bad3[] = { "p", "--v32x-data", 0 };
    int c, seen = 0, other = 0, li = -1;
    int_least8_t l8 = 127;
    uint_least16_t u16 = 65535;
    int_fast8_t f8 = 1000;
    char buf[PATH_MAX], *r;

    opterr = 0;
    optind = 1;
    while ((c = getopt_long(11, av, "O:w", lo, &li)) != -1) {
        if (c == 1006) seen |= 1;
        else if (c == 1007 && !strcmp(optarg, "5") && li == 1) seen |= 2;
        else if (c == 'O' && (!strcmp(optarg, "0x10") || !strcmp(optarg, "7"))) seen |= 4;
        else if (c == 'w') seen |= 8;
        else if (c == 'v' && optarg == NULL) seen |= 16;
        else other++;
    }
    CHECK(seen == 31 && other == 0);
    CHECK(optind == 9 && !strcmp(av[optind], "file"));          /* the first operand ends the options (no permutation) */
    optind = 1;
    CHECK(getopt_long(2, bad1, "", lo, NULL) == '?');
    optind = 1;
    CHECK(getopt_long(2, bad2, "", lo, NULL) == '?');
    optind = 1;
    CHECK(getopt_long(2, bad3, ":", lo, NULL) == ':');

    CHECK(truncf(-2.7f) == -2.0f && truncf(2.7f) == 2.0f);
    CHECK(roundf(2.5f) == 3.0f && roundf(-2.5f) == -3.0f && roundf(1.2f) == 1.0f);

    l8++;
    CHECK(l8 == -128);
    u16++;
    CHECK(u16 == 0);
    CHECK(f8 == 1000 && INT_LEAST8_MAX == 127 && UINT_LEAST16_MAX == 65535 && UINT8_C(255) == 255u);

    /* realpath: no kernel here, so no cwd: a relative name stays relative, normalized; the file must exist (a memory file) */
    v32_file_add("dir/f.txt", (const int *)"x", 1);
    r = realpath("dir/./sub/../f.txt", buf);
    CHECK(r == buf && !strcmp(buf, "dir/f.txt"));
    r = realpath("/dir//f.txt", NULL);
    CHECK(r == NULL || !strcmp(r, "/dir/f.txt"));
    CHECK(realpath("nosuch/file", buf) == NULL);

#line 500 "t.y"
    CHECK(__LINE__ == 500 && !strcmp(__FILE__, "t.y"));
#line 600
    CHECK(__LINE__ == 600);
    return 0;
}
