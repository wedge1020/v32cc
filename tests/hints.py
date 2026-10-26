#!/usr/bin/env python3
"""Optimizer hints (docs/HINTS.md): `;@hints`, `;@fn ... escapes=` and `;@v` come with -O1 / --emit-hints and only then;
they are comments (the code is the code of -O0); an `escapes=` list covers every frame address the code forms; the
volatile accesses are marked; objects compiled with hints link to the same assembly as the one-step build.

usage: hints.py <bin dir> <workdir> [v32opt]       No assembler or console is needed (v32opt, if given, must keep the marks).
"""
import os, re, subprocess, sys

SRC = r'''
#include <stdarg.h>
volatile int flag;
struct S { int a, b, c; };
volatile struct S vs;
int sink(int *p);
int use(struct S v);
int addr(void) { int x = 1, y = 2, z = 3; sink(&y); return x + z; }
int arr(int i) { int a[4]; a[i] = 1; return a[0]; }
int none(int a, int b) { return a * b + 1; }
__attribute__((noinline)) int ni(int a) { return a + none(a, 2); }
int vol(void) { volatile int t = 5; flag = t; flag++; return flag + vs.b; }
int param(int p, int q) { return sink(&q) + p; }
int sum(int n, ...) { va_list ap; va_start(ap, n); return n; }
struct S ret(int k) { struct S s; s.a = k; s.b = 0; s.c = 0; return s; }
int callret(void) { return use(ret(1)); }
int asmf(int x) { int y = 0; asm { "mov R1, {x}" "mov {y}, R1" "mov R2, {&y}" } return y; }
int asmbp(void) { int y = 0; asm { "mov R1, BP" } return y; }
int jmpf(void) { int k = 0; int *p = &k; return sink(p); }
int main(void) { return addr() + arr(1) + ni(1) + vol() + param(1, 2) + sum(1) + callret() + asmf(1) + asmbp() + jmpf(); }
'''

def parse(lst):
    out = set()
    if lst == 'none':
        return out
    for p in lst.split(','):
        a, _, b = p.partition('..')
        out.update(range(int(a), int(b or a) + 1))
    return out

def fn_hints(asm):
    h = {}
    for m in re.finditer(r'^;@fn (\S+)(.*)$', asm, re.M):
        h[m.group(1)] = m.group(2).split()
    return h

def check_lea(asm, label):
    """every frame address formed in a function with a list is in the list"""
    esc = None
    pend = False
    errs = []
    fn = None
    for ln in asm.split('\n'):
        m = re.match(r';@fn (\S+)(.*)', ln)
        if m:
            fn = m.group(1)
            e = re.search(r'escapes=(\S+)', m.group(2))
            esc = 'all' if not e or e.group(1) == 'all' else parse(e.group(1))
            pend = True
            continue
        if re.match(r'__function_\w+:', ln):
            if not pend:
                esc = None
            pend = False
            continue
        if esc is None or esc == 'all':
            continue
        m = re.search(r'\blea\s+\w+,\s*\[BP([+-]\d+)?\]', ln)
        if m and int(m.group(1) or 0) not in esc:
            errs.append(f'{label}: {fn}: {ln.strip()} is not in escapes=')
        if re.search(r'mov\s+R\d+,\s*BP\b', ln):
            errs.append(f'{label}: {fn}: {ln.strip()} with a list')
    return errs

def main():
    bindir, work = sys.argv[1:3]
    opt = sys.argv[3] if len(sys.argv) > 3 else None
    here = os.path.dirname(os.path.abspath(__file__))
    cc = os.path.join(bindir, 'v32cc')
    os.makedirs(work, exist_ok=True)
    bad = []
    ok = 0

    def check(cond, what):
        nonlocal ok
        if cond:
            ok += 1
        else:
            bad.append(what)
            print('FAIL ', what)

    def run(args):
        p = subprocess.run(args, capture_output=True, text=True)
        if p.returncode:
            bad.append(f'{args}: {p.stderr}')
            print('FAIL ', args, p.stderr)
        return p.returncode == 0

    def asm(name, *flags, src=None):
        out = os.path.join(work, name + '.asm')
        run([cc, *flags, src or os.path.join(work, 't.c'), '-o', out, '--allow-undefined'])
        return open(out).read()

    open(os.path.join(work, 't.c'), 'w').write(SRC)
    a0, a1, a2 = asm('o0', '-O0'), asm('o2', '-O2'), asm('flag', '--emit-hints')
    check(';@' not in a0, '-O0 writes no hints')
    check(';@' not in asm('noh', '-O2', '--no-emit-hints'), '--no-emit-hints overrides -O2')
    check(a2 == asm('o1', '-O1') == asm('o3', '-O3'), '-O1, -O2, -O3 write the same hints')
    check(a2 == a1 and ';@hints 1 abi=caller-save' in a2.split('\n')[0], 'header is the first line')
    stripped = '\n'.join(l for l in a2.split('\n') if not l.lstrip().startswith(';@'))
    stripped = re.sub(r'  ;@v$', '', stripped, flags=re.M)
    check(stripped == a0, 'the hints are the only difference to -O0')
    h = fn_hints(a2)
    want = {
        'addr': 'escapes=-2', 'arr': 'escapes=-4..-1', 'none': 'escapes=none', 'ni': 'noinline',
        'vol': 'escapes=none', 'param': 'escapes=+3', 'sum': 'escapes=all', 'ret': 'escapes=-3..-1',
        'asmf': 'escapes=-1', 'asmbp': 'escapes=all', 'jmpf': 'escapes=-1',
    }
    for f, w in want.items():
        check(w in h.get('__function_' + f, []), f'{f}: {w} (got {h.get("__function_" + f)})')
    check('leaf' in h['__function_none'] and 'leaf' not in h['__function_addr'], 'leaf only without calls')
    check('noinline' not in h['__function_none'], 'noinline only when asked')
    # volatile: t (store, load), flag = t (store), flag++ (load, store), return flag (load), vs.b (load)
    vol = a2.split('__function_vol:')[1].split('__function_param')[0]
    check(vol.count(';@v') == 7, f'vol: {vol.count(";@v")} marked accesses, want 7')
    for sym in ('global_flag', 'global_vs'):
        lines = [l for l in a2.split('\n') if sym in l and l.lstrip().startswith('mov')]
        check(lines and all(';@v' in l for l in lines), f'every access to {sym} is marked')
    check(not check_lea(a2, 'one-step'), 'lea inside lists: ' + str(check_lea(a2, 'one-step')))
    # asm-objects: modules we do not control
    ao = asm('ao', '-O2', '--asm-objects')
    check(ao.split('\n')[0] == ';@hints 1', '--asm-objects does not promise the convention')

    # separate compilation: hints go into the object and the link adds the header
    o = os.path.join(work, 't.v32o')
    run([cc, '-c', '-O2', os.path.join(work, 't.c'), '-o', o])
    ol = os.path.join(work, 'sep.asm')
    run([cc, '-O2', o, '-o', ol, '--allow-undefined'])
    check(open(ol).read() == a2, 'objects compiled with -O2 link to the one-step assembly')
    run([cc, '-c', os.path.join(work, 't.c'), '-o', o])
    run([cc, o, '-o', ol, '--allow-undefined'])
    check(open(ol).read() == a0, 'objects without hints link to the -O0 assembly')

    # the pipeline and the driver agree
    st = {n: os.path.join(bindir, n) for n in ('v32cpp', 'v32cc1', 'v32ld')}
    if all(os.path.exists(p) for p in st.values()):
        pp = subprocess.run([st['v32cpp'], os.path.join(work, 't.c')], capture_output=True)
        e = subprocess.run([st['v32cc1'], '-O2', '-', '-o', o], input=pp.stdout, capture_output=True)
        run([st['v32ld'], '-O2', o, '-o', ol, '--allow-undefined'])
        check(e.returncode == 0 and open(ol).read() == a2, 'v32cpp | v32cc1 -O2, then v32ld -O2, gives the same')
        drv = os.path.join(bindir, 'v32cc-driver')
        if os.path.exists(drv):
            run([drv, '-O2', os.path.join(work, 't.c'), '-o', ol, '--allow-undefined'])
            check(open(ol).read() == a2, 'the driver passes -O2 to the stages')

    # the test programs: -O2 is -O0 plus comments, and no frame address escapes its list
    cdir = os.path.join(here, 'c')
    n = 0
    for f in sorted(os.listdir(cdir)):
        if not f.endswith('.c') or f in ('t_card.c',) or f.startswith(('t_libc', 't_main', 't_yield_n')):
            continue
        src = os.path.join(cdir, f)
        x0, x2 = asm('p0', '-w', src=src), asm('p2', '-w', '-O2', src=src)
        s = '\n'.join(l for l in x2.split('\n') if not l.lstrip().startswith(';@'))
        s = re.sub(r'  ;@v$', '', s, flags=re.M)
        check(s == x0, f'{f}: -O2 differs from -O0 beyond comments')
        e = check_lea(x2, f)
        check(not e, f'{f}: {e[:2]}')
        n += 1

    if opt:
        for lvl in ('-O1', '-O2', '-O3', '-Os'):
            of = os.path.join(work, 'opt.asm')
            p = subprocess.run([opt, os.path.join(work, 'o2.asm'), lvl, '-o', of], capture_output=True, text=True)
            check(p.returncode == 0 and not p.stderr and open(of).read().count(';@v') >= a2.count(';@v'),
                  f'v32opt {lvl} keeps the {a2.count(";@v")} marked accesses ({p.stderr.strip()})')

    print(f'{ok} passed, {len(bad)} failed ({n} programs)')
    return 1 if bad else 0

sys.exit(main())
