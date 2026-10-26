#!/usr/bin/env python3
"""Optimizer hints (docs/HINTS.md): `;@hints`, `;@fn ... escapes=` and `;@v` come with -O1 / --emit-hints and only then;
they are comments (the code is the code of -O0); an `escapes=` list covers every frame address the code forms; the
volatile accesses are marked; objects compiled with hints link to the same assembly as the one-step build.  The
optimizer requests (`inline`, `alwaysinline`, `hot`, `cold` on `;@fn`; `;@loop` from `#pragma unroll` / `nounroll` /
`v32cc loop hot|cold`) are checked by SRC2 below.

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

SRC2 = r'''
#define REPEAT(i, n) for (int i = 0; i < (n); i++)
static inline int kw(int a) { return a + 1; }
__attribute__((always_inline)) static int ai(int a) { return a + 2; }
__attribute__((noinline, always_inline)) static int ni_ai(int a) { return a + 3; }
__attribute__((cold)) int cold_f(int a) { return a + 4; }
__attribute__((hot)) int hot_f(int a) { return a + 5; }
__attribute__((cold, hot)) int cold_hot(int a) { return a + 6; }
__attribute__((cold, always_inline)) static int cold_ai(int a) { return a + 7; }
int plain(int a) { return a + 8; }
int loops(int n) {
    int s = 0;
#pragma unroll 4
    for (int i = 0; i < n; i++) s += i;
#pragma nounroll
    while (s > 100) s -= 3;
#pragma unroll
    do { s++; } while (s < 10);
#pragma GCC unroll 2
    for (int i = 0; i < n; i++) s += i;
#pragma v32cc loop hot unroll 8
    for (int i = 0; i < n; i++) s += i;
#pragma v32cc loop cold
    for (int i = 0; i < n; i++) s += i;
#pragma unroll 1
    for (int i = 0; i < n; i++) s += i;
#pragma unroll 5000
    for (int i = 0; i < n; i++) s += i;
#pragma unroll 3
    s++;
    for (int i = 0; i < n; i++) s += i;
#pragma v32cc loop cold
#pragma unroll 7
    REPEAT(k, 3) s += k;
    return s + kw(1) + ai(2) + ni_ai(3) + cold_ai(4);
}
int main(void) { return loops(3) + cold_f(1) + hot_f(1) + cold_hot(1) + plain(1); }
'''
LOOPS = ['unroll=4', 'nounroll', 'unroll=full', 'unroll=2', 'hot unroll=8', 'cold', 'nounroll', 'unroll=1024',
         'cold unroll=7']
FNS = {'kw_s0': ['inline'], 'ai_s0': ['alwaysinline'], 'ni_ai_s0': ['noinline'], 'cold_f': ['cold'], 'hot_f': ['hot'],
       'cold_hot': ['cold'], 'cold_ai_s0': ['alwaysinline', 'cold'], 'plain': []}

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

    # optimizer requests: function attributes and loop pragmas (SRC2)
    open(os.path.join(work, 't2.c'), 'w').write(SRC2)
    s0, s2 = asm('s0', '-O0', src=os.path.join(work, 't2.c')), asm('s2', '-O2', src=os.path.join(work, 't2.c'))
    check(';@' not in s0, 'pragmas and attributes write no hints at -O0')
    st2 = '\n'.join(l for l in s2.split('\n') if not l.lstrip().startswith(';@'))
    check(st2 == s0, 'pragmas and attributes change nothing but comments')
    check(re.findall(r'^;@loop (.*)$', s2, re.M) == LOOPS, 'loop hints: ' + str(re.findall(r'^;@loop (.*)$', s2, re.M)))
    lines2 = s2.split('\n')
    after = [lines2[i + 1] for i, l in enumerate(lines2) if l.startswith(';@loop')]
    check(after and all(re.match(r'\.?_?_?(for|do)_\d+_start', x) for x in after), f'a hint comes right before the loop label: {after}')
    h2 = fn_hints(s2)
    for f, w in FNS.items():
        got = [t for t in h2.get('__function_' + f, []) if t in ('inline', 'alwaysinline', 'noinline', 'hot', 'cold')]
        check(got == w, f'{f}: {w} (got {got})')
    check(sum(1 for l in lines2 if l.startswith(';@loop')) == len(LOOPS), 'no hint for a loop without a pragma, none for a pragma before a statement')
    # the preprocessor hands the loop pragmas to the front end in its output, and the stages give the same assembly
    e = subprocess.run([cc, '-E', os.path.join(work, 't2.c')], capture_output=True, text=True).stdout
    check(len(re.findall(r'^#pragma v32cc loop ', e, re.M)) == len(LOOPS), 'v32cc -E writes one pragma line per hinted loop')
    check('#pragma unroll' not in e and '#pragma GCC' not in e and '#pragma nounroll' not in e, '-E leaves no source-level loop pragma')
    o2 = os.path.join(work, 't2.v32o')
    run([cc, '-c', '-O2', os.path.join(work, 't2.c'), '-o', o2])
    run([cc, '-O2', o2, '-o', ol, '--allow-undefined'])
    check(open(ol).read() == s2, 'objects with loop and function hints link to the one-step assembly')
    if all(os.path.exists(p) for p in st.values()):
        pp = subprocess.run([st['v32cpp'], os.path.join(work, 't2.c')], capture_output=True)
        e1 = subprocess.run([st['v32cc1'], '-O2', '-', '-o', o2], input=pp.stdout, capture_output=True)
        run([st['v32ld'], '-O2', o2, '-o', ol, '--allow-undefined'])
        check(e1.returncode == 0 and open(ol).read() == s2, 'v32cpp | v32cc1 | v32ld gives the same loop hints')
    if opt:
        for lvl in ('-O1', '-O2', '-O3', '-Os', '-O3 -floop-unroll-partial'):
            of = os.path.join(work, 'opt2.asm')
            p = subprocess.run([opt, os.path.join(work, 's2.asm'), *lvl.split(), '-o', of], capture_output=True, text=True)
            check(p.returncode == 0 and not p.stderr, f'v32opt {lvl} accepts the loop and function hints ({p.stderr.strip()})')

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
