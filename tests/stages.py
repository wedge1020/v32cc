#!/usr/bin/env python3
"""The compiler as a pipeline (docs/STAGES.md): `v32cpp -E f.c | v32cc1 -c - -o f.v32o` must give exactly the
object `v32cc -c f.c -o f.v32o` gives, with and without -g, for every program in tests/c; then the objects are
linked by v32ld and by v32cc and the assembly compared, and the diagnostics of a few broken programs must agree.

usage: stages.py <bin dir with v32cc, v32cpp, v32cc1, v32ld> <workdir> [files...]
No assembler or console is needed.
"""
import os, subprocess, sys

def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, **kw)

def main():
    bindir, work = sys.argv[1:3]
    here = os.path.dirname(os.path.abspath(__file__))
    v32cc, cpp, cc1, ld = (os.path.join(bindir, n) for n in ('v32cc', 'v32cpp', 'v32cc1', 'v32ld'))
    os.makedirs(work, exist_ok=True)
    cdir = os.path.join(here, 'c')
    files = sys.argv[3:] or sorted(os.path.join(cdir, f) for f in os.listdir(cdir) if f.endswith('.c'))
    ok = bad = 0
    skipped = []

    def fail(name, why):
        nonlocal bad
        bad += 1
        print(f'FAIL  {name}: {why}')

    objs = []
    for src in files:
        base = os.path.basename(src)[:-2]
        head = open(src, errors='replace').read(400)
        flags = []
        if 'HOSTED' in head:
            flags.append('--hosted')
        if 'YIELD' in head:
            flags.append('--yield-points')
        for g in ([], ['-g']):
            tag = base + ('.g' if g else '')
            d = os.path.join(work, tag + '.direct.v32o')
            p = os.path.join(work, tag + '.pipe.v32o')
            r1 = run([v32cc, '-c', *flags, *g, src, '-o', d])
            r2 = run([cpp, '-E', *[f for f in flags if f == '--hosted'], src])
            if r1.returncode:
                skipped.append(tag)             # not buildable on its own (needs a memory card, say): nothing to compare
                continue
            if r2.returncode:
                fail(tag, 'v32cpp: ' + r2.stderr.decode()[:300]); continue
            r3 = run([cc1, '-c', *flags, *g, '-', '-o', p], input=r2.stdout)
            if r3.returncode:
                fail(tag, 'v32cc1: ' + r3.stderr.decode()[:300]); continue
            if open(d, 'rb').read() != open(p, 'rb').read():
                fail(tag, 'object differs'); continue
            ok += 1
            if not g:
                objs.append((src, d, flags))
        # the pipe through a file too (not just a pipe)
    # link a few: v32ld must equal v32cc
    for src, d, flags in objs[:12]:
        base = os.path.basename(src)[:-2]
        a1 = os.path.join(work, base + '.direct.asm')
        a2 = os.path.join(work, base + '.ld.asm')
        link = ['-b', '--keep-data', '--data-base', '0', *flags]
        r1 = run([v32cc, *link, d, '-o', a1])
        r2 = run([ld, *link, d, '-o', a2])
        if r1.returncode != r2.returncode:
            fail(base + ' link', 'exit codes differ'); continue
        if not r1.returncode and open(a1).read() != open(a2).read():
            fail(base + ' link', 'assembly differs'); continue
        ok += 1

    # diagnostics: the same file:line and message, directly and through the pipe
    dd = os.path.join(work, 'diag')
    os.makedirs(dd, exist_ok=True)
    open(os.path.join(dd, 'bad.h'), 'w').write('#define TWICE(x) ((x) * 2)\nstatic int h(void)\n{\n    return TWICE(1) + nope;\n}\n')
    open(os.path.join(dd, 'bad.c'), 'w').write('#include "bad.h"\n/* a comment\n   over lines */\n#define X 1\n\nint main(void)\n{\n    int a = h();\n    return a + missing(X);\n}\n')
    src = os.path.join(dd, 'bad.c')
    r1 = run([v32cc, '-c', src, '-o', os.path.join(dd, 'x.v32o')])
    r2 = run([cpp, '-E', src])
    r3 = run([cc1, '-c', '-', '-o', os.path.join(dd, 'y.v32o')], input=r2.stdout)
    strip = lambda t: [l.split(':', 3)[0] + ':' + l.split(':', 3)[1] + ':' + l.split(':', 3)[3] for l in t.decode().splitlines() if l.count(':') >= 3 and 'bad.' in l]
    if not strip(r1.stderr) or strip(r1.stderr) != strip(r3.stderr):
        fail('diagnostics', f'direct {strip(r1.stderr)} pipe {strip(r3.stderr)}')
    else:
        ok += 1

    # option ownership
    for exe, opt in ((cpp, '-g'), (cc1, '-D'), (cc1, '-E'), (ld, '-c'), (cpp, '--data-base')):
        r = run([exe, opt, '1', src])
        if r.returncode == 0 or b'is not accepted by' not in r.stderr:
            fail('option ownership', f'{os.path.basename(exe)} {opt}')
        else:
            ok += 1
    # the driver (make driver): same objects, same assembly, same dependency file, as the all-in-one program
    drv = os.path.join(bindir, 'v32cc-driver')
    if os.path.exists(drv):
        dw = os.path.join(work, 'driver')
        os.makedirs(dw, exist_ok=True)
        open(os.path.join(dw, 'h.h'), 'w').write('#define K 7\nstatic int twice(int x) { return 2 * x; }\n')
        open(os.path.join(dw, 'a.c'), 'w').write('#include "h.h"\nint other(int);\nint main(void) { return other(twice(K)); }\n')
        open(os.path.join(dw, 'b.c'), 'w').write('int other(int x) { return x + 1; }\n')
        a, b = os.path.join(dw, 'a.c'), os.path.join(dw, 'b.c')
        for name, args in (('link', ['--keep-data', '--data-base', '0', a, b, '-o']), ('link -g', ['-g', '--keep-data', '--data-base', '0', a, b, '-o']),
                           ('compile', ['-c', a, '-o']), ('preprocess', ['-E', a, '-o'])):
            outs = []
            for exe, tag in ((v32cc, 'one'), (drv, 'drv')):
                out = os.path.join(dw, f'out.{tag}')
                for f in (out, os.path.splitext(out)[0] + '.d'):
                    if os.path.exists(f): os.remove(f)
                r = run([exe, '-MD', *args, out] if name != 'preprocess' else [exe, *args, out])
                outs.append((r.returncode, open(out, 'rb').read() if os.path.exists(out) else None,
                             open(out[:-4] + '.d').read().replace('out.drv', 'X').replace('out.one', 'X') if os.path.exists(out[:-4] + '.d') else None))
            if outs[0] != outs[1]:
                fail('driver ' + name, 'output or dependency file differs')
            else:
                ok += 1
        r = run([drv, '-c', os.path.join(dd, 'bad.c'), '-o', os.path.join(dd, 'z.v32o')])
        if r.returncode == 0 or os.path.exists(os.path.join(dd, 'z.v32o')):
            fail('driver failure', 'a broken program must give a nonzero exit code and no object')
        else:
            ok += 1
    print(f'{ok} passed, {bad} failed' + (f', {len(skipped)} not compared: ' + ' '.join(sorted(set(t.split(".")[0] for t in skipped))) if skipped else ''))
    return 1 if bad else 0

sys.exit(main())
