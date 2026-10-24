#!/usr/bin/env python3
"""The programs in examples/molay (in the style of Molay's "Understanding UNIX/Linux Programming") must compile and link
against the C library: every system-programming call they use has to exist, with the right types.  They are not run (most
need a kernel); a few can be tried under a fake one in tests/c/t_libc_posix.c.

usage: molay.py <v32cc> <v32as> <workdir>
"""
import glob, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    v32cc, v32as, work = [os.path.abspath(a) for a in sys.argv[1:4]]
    os.makedirs(work, exist_ok=True)
    bad = n = 0
    for src in sorted(glob.glob(os.path.join(HERE, '..', 'examples', 'molay', '*.c'))):
        name = os.path.basename(src)[:-2]
        asm, vbin = os.path.join(work, name + '.asm'), os.path.join(work, name + '.vbin')
        r = subprocess.run([v32cc, '--hosted', '--null', '0', '-w', src, '-o', asm], capture_output=True, text=True)
        if r.returncode == 0:
            r = subprocess.run([v32as, asm, '-o', vbin], capture_output=True, text=True)
        n += 1
        if r.returncode:
            bad += 1
            print(f'FAIL  {name}: ' + (r.stdout + r.stderr)[:400].replace('\n', '\n      '))
        else:
            print(f'PASS  {name}')
    print(f'--- {n - bad} passed, {bad} failed')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
