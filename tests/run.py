#!/usr/bin/env python3
"""Run the self-checking tests: v32cc -> assemble -> vrun.

usage: run.py <assemble> <vrun> <v32cc> <workdir> [tests/c/*.c | tests/c/dir]

Every test is built twice: all sources in one v32cc run ("whole program"), and
with each source compiled to a .v32o object (-c) and the objects linked
("name.sep").  In a directory, sources named lib_*.c are packed into a .v32a
archive in the separate build and are left out of the whole-program one.
"""
import os, subprocess, sys

def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300)

def indent(text, n=600):
    return text.strip()[:n].replace('\n', '\n      ')

def main():
    assemble, vrun, v32cc, work = sys.argv[1:5]
    here = os.path.dirname(os.path.abspath(__file__))
    args = sys.argv[5:]
    if not args:
        cdir = os.path.join(here, 'c')
        for f in sorted(os.listdir(cdir)):
            p = os.path.join(cdir, f)
            if f.endswith('.c') or os.path.isdir(p):
                args.append(p)
    os.makedirs(work, exist_ok=True)
    link = ['-b', '--keep-data', '--data-base', '0']
    npass = nfail = 0

    def check(vname, r, asm):
        nonlocal npass, nfail
        vbin = os.path.join(work, vname + '.vbin')
        if r.returncode:
            print(f'FAIL  {vname}: compile\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        r = run([assemble, '-b', asm, '-o', vbin])
        if r.returncode:
            print(f'FAIL  {vname}: assemble\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        r = run([vrun, vbin, '-d', '18'])
        lines = r.stdout.split()
        if r.returncode or len(lines) < 19:
            print(f'FAIL  {vname}: run\n      ' + indent(r.stdout + r.stderr, 300))
            nfail += 1
            return
        vals = [int(x) for x in lines[:18]]
        status = lines[18] + ' ' + (lines[19] if len(lines) > 19 else '')
        if 'halted' in status and vals[0] == 0 and vals[1] > 0:
            print(f'PASS  {vname} ({vals[1]} checks)')
            npass += 1
        else:
            fl = vals[2:2 + min(vals[0], 16)] if vals[0] > 0 else []
            print(f'FAIL  {vname}: fails={vals[0]} checks={vals[1]} {status} failing lines={fl}')
            nfail += 1

    for f in args:
        if os.path.isdir(f):
            name = os.path.basename(f.rstrip('/'))
            allsrc = sorted(os.path.join(f, x) for x in os.listdir(f) if x.endswith('.c'))
            srcs = [x for x in allsrc if not os.path.basename(x).startswith('lib_')]
            libs = [x for x in allsrc if os.path.basename(x).startswith('lib_')]
        else:
            name = os.path.splitext(os.path.basename(f))[0]
            srcs, libs = [f], []
        inc = ['-I', os.path.join(here, 'c')]

        if not libs:
            asm = os.path.join(work, name + '.asm')
            check(name, run([v32cc, *link, *inc, *srcs, '-o', asm]), asm)

        # separate compilation
        vname = name + '.sep'
        asm = os.path.join(work, vname + '.asm')
        objs, lobjs, r = [], [], None
        for x in srcs + libs:
            o = os.path.join(work, vname + '_' + os.path.basename(x)[:-2] + '.v32o')
            r = run([v32cc, '-c', *inc, '-I', os.path.dirname(x), x, '-o', o])
            if r.returncode:
                break
            (lobjs if x in libs else objs).append(o)
        else:
            r = None
        if r is None and lobjs:
            arc = os.path.join(work, vname + '.v32a')
            r = run([v32cc, '--archive', *lobjs, '-o', arc])
            if not r.returncode:
                objs.append(arc)
                r = None
        if r is None:
            r = run([v32cc, *link, *objs, '-o', asm])
        check(vname, r, asm)
    print(f'--- {npass} passed, {nfail} failed')
    return 1 if nfail else 0

if __name__ == '__main__':
    sys.exit(main())
