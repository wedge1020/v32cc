#!/usr/bin/env python3
"""limits.h agrees with how the types behave: plain char is a whole word (CHAR_MIN/CHAR_MAX the int range, CHAR_BIT 32),
signed/unsigned char and short wrap at 8/16 bits and their limits say so, as stdint.h does.  Checked at compile time with
_Static_assert, in the default dialect and with --hosted, so it needs no assembler or console.

usage: limits.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys

SRC = r'''#include <limits.h>
#include <stdint.h>
_Static_assert(CHAR_BIT == 32, "CHAR_BIT");
_Static_assert(CHAR_MIN == INT_MIN && CHAR_MAX == INT_MAX, "plain char is a whole word");
_Static_assert(SCHAR_MIN == -128 && SCHAR_MAX == 127 && SCHAR_MAX == INT8_MAX, "signed char");
_Static_assert(UCHAR_MAX == 255 && UCHAR_MAX == UINT8_MAX, "unsigned char");
_Static_assert(SHRT_MIN == -32768 && SHRT_MAX == 32767 && SHRT_MAX == INT16_MAX, "short");
_Static_assert(USHRT_MAX == 65535 && USHRT_MAX == UINT16_MAX, "unsigned short");
_Static_assert((unsigned char)(UCHAR_MAX + 1) == 0 && (unsigned short)(USHRT_MAX + 1) == 0, "the limits are where they wrap");
_Static_assert((signed char)(SCHAR_MAX + 1) == SCHAR_MIN && (short)(SHRT_MAX + 1) == SHRT_MIN, "signed wrap");
int table[UCHAR_MAX + 1];
_Static_assert(sizeof table == 256, "a table sized from UCHAR_MAX");
int main(void) { return 0; }
'''

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with open(os.path.join(work, 'lim.c'), 'w') as f:
        f.write(SRC)
    bad = 0
    for label, extra in (('default', []), ('hosted', ['--hosted'])):
        r = subprocess.run([v32cc, *extra, 'lim.c', '-o', 'obj/lim.asm', '--no-build-scripts'], cwd=work,
                           capture_output=True, text=True)
        if r.returncode == 0:
            print(f'ok    limits.h agrees with the types ({label})')
        else:
            bad += 1
            print(f'FAIL  limits.h agrees with the types ({label})\n{r.stdout}{r.stderr}')
    print('--- limits: %s' % ('all passed' if not bad else '%d failed' % bad))
    sys.exit(1 if bad else 0)

main()
