#!/usr/bin/env python3
"""Output folders: every file v32cc writes has its missing parent folders created (-o, --rom-xml, -MF, the .sym
and .debug files), and a plain file where a folder should be still fails with the usual message and status.

usage: outdirs.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with open(os.path.join(work, 'a.c'), 'w') as f:
        f.write('int main(void) { return 0; }\n')
    bad = 0

    def run(args):
        return subprocess.run([v32cc, *args], cwd=work, capture_output=True, text=True)

    def check(label, cond, r):
        nonlocal bad
        if cond:
            print(f'ok    {label}')
        else:
            bad += 1
            print(f'FAIL  {label}\n      status {r.returncode}: {r.stderr.strip()}')

    def exists(*p):
        return all(os.path.isfile(os.path.join(work, x)) for x in p)

    r = run(['-c', 'a.c', '-o', 'obj/x/y/a.v32o'])
    check('-c -o into new nested folders', r.returncode == 0 and exists('obj/x/y/a.v32o'), r)
    r = run(['obj/x/y/a.v32o', '-o', 'out/b/game.asm'])
    check('link -o into new nested folders', r.returncode == 0 and exists('out/b/game.asm'), r)
    r = run(['a.c', '-g', '-o', 'g/n/game.asm', '--rom-xml', 'rx/n/game.xml', '--no-build-scripts', '-MD', '-MF', 'dep/n/game.d'])
    check('-g, --rom-xml and -MF into new folders',
          r.returncode == 0 and exists('g/n/game.asm', 'rx/n/game.xml', 'dep/n/game.d'), r)
    r = run(['--archive', '-o', 'lib/n/x.v32a', 'obj/x/y/a.v32o'])
    check('--archive -o into new folders', r.returncode == 0 and exists('lib/n/x.v32a'), r)
    r = run(['-E', 'a.c', '-o', 'pp/n/a.i'])
    check('-E -o into new folders', r.returncode == 0 and exists('pp/n/a.i'), r)

    # the stages, when they are built next to v32cc
    bindir = os.path.dirname(v32cc)
    cc1, ld = os.path.join(bindir, 'v32cc1'), os.path.join(bindir, 'v32ld')
    if os.path.exists(cc1) and os.path.exists(ld):
        r = subprocess.run([cc1, 'a.c', '-c', '-o', 'st/n/a.v32o'], cwd=work, capture_output=True, text=True)
        check('v32cc1 -o into new folders', r.returncode == 0 and exists('st/n/a.v32o'), r)
        r = subprocess.run([ld, 'st/n/a.v32o', '-o', 'st/m/a.asm'], cwd=work, capture_output=True, text=True)
        check('v32ld -o into new folders', r.returncode == 0 and exists('st/m/a.asm'), r)

    # a plain file where a folder should be: the usual failure
    with open(os.path.join(work, 'blocker'), 'w') as f:
        f.write('x')
    r = run(['-c', 'a.c', '-o', 'blocker/a.v32o'])
    check('plain file in the way (-c): cannot open output file, status 1',
          r.returncode != 0 and 'cannot open output file "blocker/a.v32o"' in r.stderr and not os.path.isdir(os.path.join(work, 'blocker')), r)
    r = run(['a.c', '-o', 'blocker/a.asm'])
    check('plain file in the way (link): cannot open output file, status 1',
          r.returncode != 0 and 'cannot open output file "blocker/a.asm"' in r.stderr, r)
    sys.exit(1 if bad else 0)

main()
