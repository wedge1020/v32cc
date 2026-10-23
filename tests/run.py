#!/usr/bin/env python3
"""Run the self-checking tests: v32cc -> assemble -> vrun.

usage: run.py <assemble> <vrun> <v32cc> <workdir> [tests/c/*.c]
"""
import os, subprocess, sys

def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300)

def main():
    assemble, vrun, v32cc, work = sys.argv[1:5]
    here = os.path.dirname(os.path.abspath(__file__))
    args = sys.argv[5:]
    if not args:
        cdir = os.path.join(here, 'c')
        for f in sorted(os.listdir(cdir)):
            p = os.path.join(cdir, f)
            if f.endswith('.c'):
                args.append(p)
            elif os.path.isdir(p):
                args.append(p)
    files = args
    os.makedirs(work, exist_ok=True)
    npass = nfail = 0
    for f in files:
        if os.path.isdir(f):
            name = os.path.basename(f.rstrip('/'))
            srcs = sorted(os.path.join(f, x) for x in os.listdir(f) if x.endswith('.c'))
        else:
            name = os.path.splitext(os.path.basename(f))[0]
            srcs = [f]
        asm = os.path.join(work, name + '.asm')
        vbin = os.path.join(work, name + '.vbin')
        r = run([v32cc, '-b', '--keep-data', '--data-base', '0', '-I', os.path.join(here, 'c'), *srcs, '-o', asm])
        if r.returncode:
            print(f'FAIL  {name}: compile\n      ' + (r.stdout + r.stderr).strip().replace('\n', '\n      '))
            nfail += 1
            continue
        r = run([assemble, '-b', asm, '-o', vbin])
        if r.returncode:
            print(f'FAIL  {name}: assemble\n      ' + (r.stdout + r.stderr).strip()[:600].replace('\n', '\n      '))
            nfail += 1
            continue
        r = run([vrun, vbin, '-d', '18'])
        lines = r.stdout.split()
        if r.returncode or len(lines) < 19:
            print(f'FAIL  {name}: run\n      ' + (r.stdout + r.stderr).strip()[:300])
            nfail += 1
            continue
        vals = [int(x) for x in lines[:18]]
        status = lines[18] + ' ' + (lines[19] if len(lines) > 19 else '')
        if 'halted' in status and vals[0] == 0 and vals[1] > 0:
            print(f'PASS  {name} ({vals[1]} checks)')
            npass += 1
        else:
            fl = vals[2:2 + min(vals[0], 16)] if vals[0] > 0 else []
            print(f'FAIL  {name}: fails={vals[0]} checks={vals[1]} {status} failing lines={fl}')
            nfail += 1
    print(f'--- {npass} passed, {nfail} failed')
    sys.exit(1 if nfail else 0)

main()
