#!/usr/bin/env python3
"""Run self-checking C programs through the optimizer and check that they still pass:
v32cc (with hints, -O1) -> v32opt <level> -> assemble -> vrun.  The same programs `run.py` builds, plus the optimizer,
so a hint that made v32opt change the meaning of a program shows up as a failing check.

usage: optexec.py <v32cc> <v32opt> <assemble> <vrun> <workdir> <levels> <source.c>...

  <levels>  comma-separated v32opt option strings, e.g. "-O1,-O3,-O3 -floop-unroll-partial".  The program is also run
            unoptimized ("none"), which must pass too.
Needs the stock assembler and vrun (`make vrun CS=...`), as `make test` does; no console or simulator.
"""
import os, re, shlex, subprocess, sys


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=600)


def main():
    cc, opt, asm, vrun, work, levels = sys.argv[1:7]
    srcs = sys.argv[7:]
    os.makedirs(work, exist_ok=True)
    total = bad = 0
    for src in srcs:
        name = os.path.basename(src)[:-2]
        inc = ['-I', os.path.dirname(os.path.abspath(src))]
        first = open(src).read(300)
        extra = []                              # the flags run.py gives a test with HOSTED / YIELD[=mode] in its first lines
        if 'HOSTED' in first[:200]:
            fm = re.search(r'HOSTED-LIBC=(\w+)', first[:200])
            extra.append('--hosted-libc=' + fm.group(1) if fm else '--hosted')   # a flavour of the library, as run.py
        ym = re.search(r'YIELD(=\w+)?', first[:120])
        if ym:
            extra.append('--yield-points' + (ym.group(1) or ''))
        base = os.path.join(work, name + '.asm')
        r = run([cc, '-O1', '--standard', '-b', '--keep-data', '--data-base', '0', *extra, *inc, src, '-o', base])
        if r.returncode:
            print(f'SKIP  {name}: does not compile standalone ({r.stderr.strip()[:80]})')
            continue
        for lv in ['none'] + levels.split(','):
            tag = lv.replace(' ', '_').replace('-', '')
            out = base if lv == 'none' else os.path.join(work, f'{name}.{tag}.asm')
            total += 1
            if lv != 'none':
                r = run([opt, base, *shlex.split(lv), '-o', out])
                if r.returncode or r.stderr.strip():
                    print(f'FAIL  {name} [{lv}]: v32opt rc={r.returncode} {r.stderr.strip()[:100]}')
                    bad += 1
                    continue
            vb = out[:-4] + '.vbin'
            r = run([asm, '-b', out, '-o', vb])
            if r.returncode:
                print(f'FAIL  {name} [{lv}]: assemble {(r.stdout + r.stderr).strip()[:100]}')
                bad += 1
                continue
            r = run([vrun, vb, '-d', '18'])
            w = r.stdout.split()
            if r.returncode or len(w) < 19:
                print(f'FAIL  {name} [{lv}]: run {r.stdout.strip()[:100]}')
                bad += 1
                continue
            v = [int(x) for x in w[:18]]
            st = w[18] + ' ' + (w[19] if len(w) > 19 else '')
            if 'halted' in st and v[0] == 0 and v[1] > 0:
                if lv == 'none':
                    print(f'ok    {name} ({v[1]} checks)')
            else:
                fl = v[2:2 + min(v[0], 16)] if v[0] > 0 else []
                print(f'FAIL  {name} [{lv}]: fails={v[0]} checks={v[1]} {st} failing lines={fl}')
                bad += 1
    print(f'{total - bad} passed, {bad} failed')
    sys.exit(1 if bad else 0)


main()
