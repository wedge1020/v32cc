#!/usr/bin/env python3
"""Optimizer hints (docs/HINTS.md): `;@hints`, `;@fn ... escapes=` and `;@v` come with -O1 / --emit-hints and only then;
they are comments (the code is the code of -O0); an `escapes=` list covers every frame address the code forms; the
volatile accesses are marked; objects compiled with hints link to the same assembly as the one-step build.  The
optimizer requests (`inline`, `alwaysinline`, `hot`, `cold` on `;@fn`; `;@loop` from `#pragma unroll` / `nounroll` /
`v32cc loop hot|cold`) are checked by SRC2 below; the `clobbers=` lists by SRC3 (exact lists) and check_clobbers (every
list of every test program covers what its function's code writes and calls).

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

SRC4 = r"""
int g;
void v_plain(int *p) { for (int i = 0; i < 8; i++) p[i] = 0; }
void v_calls(void) { v_plain(&g); }
int i_value(void) { return g; }
void v_asm(void) { asm { "mov R0, 1" } }
__attribute__((naked)) void v_naked(void) { asm { "ret" } }
void main(void) { v_calls(); g = i_value(); v_asm(); v_naked(); }
"""
SRC5 = r"""
int g;
__attribute__((noreturn)) void stop(void) { asm { "mov R9, 1" } for (;;) g++; }
int checked(int i, int n) { if (i >= n) stop(); return i; }
int (*fp)(int, int) = checked;
int through(int x) { return fp(x, 9) + 1; }
void wild(void) { asm { "mov R3, 5" "call R3" } }
__attribute__((naked)) void bare(void) { asm { "ret" } }
void main(void) { g = through(3); wild(); bare(); }
"""
SRC3 = r"""
struct P { int a, b, c, d, e, f, g, h; };
struct P gp;
int g[8];
int leaf(int x) { return x + 1; }
int writes_r6(int x) { asm { "mov R6, 1" } return x; }
int chain(int x) { return writes_r6(x) + leaf(x); }
int copy(void) { struct P p = gp; p.a++; gp = p; return p.b; }
unsigned div(unsigned a, unsigned b) { return a / b; }
int sw(int x) { switch (x) { case 0: return 5; case 1: return 6; case 2: return 7; case 3: return 8; case 4: return x; default: return 0; } }
int (*fp)(int) = leaf;
int indirect(int x) { return fp(x); }
int calls_indirect(int x) { return indirect(x) + 1; }
int rec(int n) { return n ? rec(n - 1) + g[n] : 0; }
int spsave(void) { int r; asm { "mov R1, SP" "mov {r}, R1" } return r; }
int nothing(void) { return 0; }
int main(void) { return chain(1) + copy() + (int)div(7u, 2u) + sw(1) + calls_indirect(2) + rec(3) + spsave() + nothing(); }
"""
# None: no list (a call through a pointer, SP copied into a register)
CLOBBERS = {'leaf': 'R0', 'writes_r6': 'R0,R6', 'chain': 'R0-R1,R6', 'copy': 'R0-R1,R11-R13',
            'div': 'R0-R5', 'sw': 'R0-R1', 'indirect': None, 'calls_indirect': None, 'rec': 'R0-R2',
            'spsave': None, 'nothing': 'R0', 'main': None}

W1 = set(('mov lea in pop ieq ine igt ige ilt ile feq fne fgt fge flt fle and or xor shl iadd isub imul idiv imod imin '
          'imax fadd fsub fmul fdiv fmod fmin fmax atan2 pow isgn iabs fsgn fabs flr ceil round sin acos log cif cfi cib '
          'cfb not bnot cmps').split())
ALIAS = {'CR': 11, 'SR': 12, 'DR': 13}

def regset(lst):
    out = set()
    if lst == 'none':
        return out
    for p in lst.split(','):
        a, _, b = p.partition('-')
        out.update(range(int(a[1:]), int((b or a)[1:]) + 1))
    return out

def check_clobbers(asm, label):
    """Independently of src/clobbers.c: each `clobbers=` list contains every register its function's code writes,
    and the list of every function it calls; a function with a list calls none without one, nor through a register."""
    lists, bodies, cur = {}, {}, None
    for ln in asm.split('\n'):
        m = re.match(r';@fn (\S+)(.*)', ln)
        if m:
            c = re.search(r'clobbers=(\S+)', m.group(2))
            if c:
                lists[m.group(1)] = regset(c.group(1))
            cur = None
            continue
        m = re.match(r'(__\w+):\s*$', ln)
        if m and (m.group(1) in lists or m.group(1).startswith('__function_')):
            cur = m.group(1)
            bodies.setdefault(cur, [])
            continue
        if ln.startswith('; read-only data'):
            cur = None
        if cur:
            bodies[cur].append(ln.split(';')[0].strip())
    errs = []
    for f, lst in lists.items():
        need = set()
        for ln in bodies.get(f, []):
            p = ln.split(None, 1)
            if not p:
                continue
            op, ops = p[0].lower(), [x.strip() for x in (p[1].split(',') if len(p) > 1 else [])]
            if op in ('movs', 'sets', 'cmps'):
                need |= {11, 12, 13}
            if op in W1 and ops:
                r = ops[0].upper()
                if re.fullmatch(r'R\d+', r) and int(r[1:]) <= 13:
                    need.add(int(r[1:]))
                elif r in ALIAS:
                    need.add(ALIAS[r])
            if op == 'call' and ops:
                t = ops[0]
                if re.fullmatch(r'R\d+', t.upper()):
                    errs.append(f'{label}: {f} has a list but calls through {t}')
                elif t not in lists:
                    errs.append(f'{label}: {f} has a list but calls {t}, which has none')
                else:
                    need |= lists[t]
        if not need <= lst:
            errs.append(f'{label}: {f}: clobbers= misses {sorted(need - lst)}')
    return errs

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
    stripped = re.sub(r'  ;@(v|stackargs)$', '', stripped, flags=re.M)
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
    st2 = st2.replace('  ;@stackargs', '')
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
    # returns=0: on a void function, not on one with a value, an asm statement or naked, and not without -O
    open(os.path.join(work, 't4.c'), 'w').write(SRC4)
    r4 = fn_hints(asm('r4', '-O1', src=os.path.join(work, 't4.c')))
    for f, w in (('v_plain', True), ('v_calls', True), ('i_value', False), ('v_asm', False), ('v_naked', False)):
        check(('returns=0' in r4.get('__function_' + f, [])) == w, f'{f}: returns=0 {"" if w else "not "}written')
    check('returns=0' not in asm('r4o0', '-O0', src=os.path.join(work, 't4.c')), '-O0: no returns=0')
    # ;@stackargs: the compiler's own prologues and calls through a register, not a naked function, not an asm
    # block's call, and nowhere without hints; a noreturn callee adds nothing to its caller's list
    open(os.path.join(work, 't5.c'), 'w').write(SRC5)
    t5 = asm('t5', '-O2', src=os.path.join(work, 't5.c'))
    for f, w in (('through', True), ('wild', True), ('bare', False)):
        body = t5.split(f'__function_{f}:')[1].split('__function_')[0]
        check(('push BP  ;@stackargs' in body) == w, f'{f}: stackargs on the prologue {"" if w else "not "}written')
    check(re.search(r'^  call R\d+  ;@stackargs$', t5, re.M) is not None, 'through: its call is marked')
    check(re.search(r'^  call R3$', t5, re.M) is not None, "wild: the asm block's call is not marked")
    check(';@stackargs' not in asm('t5o0', '-O0', src=os.path.join(work, 't5.c')), '-O0: no marks, the library included')
    h5 = fn_hints(t5)
    check('noreturn' in h5.get('__function_stop', []) and 'clobbers=R0-R1' in h5.get('__function_checked', []),
          f'checked: a noreturn callee is not in its list ({h5.get("__function_checked")})')
    # clobbers= (SRC3): exact lists, the divide helper's own line, objects and the one-step build agree
    open(os.path.join(work, 't3.c'), 'w').write(SRC3)
    c2 = asm('c2', '-O2', src=os.path.join(work, 't3.c'))
    hc = fn_hints(c2)
    for f, w in CLOBBERS.items():
        got = [t[9:] for t in hc.get('__function_' + f, []) if t.startswith('clobbers=')]
        check(got == ([w] if w else []), f'{f}: clobbers={w} (got {got})')
    check(re.search(r'^;@fn __v32cc_udivmod .*clobbers=R0-R5$', c2, re.M) is not None, 'the divide helper has its list')
    check(not check_clobbers(c2, 'SRC3'), 'SRC3 lists cover their code: ' + str(check_clobbers(c2, 'SRC3')))
    check('clobbers=' not in asm('c2ao', '-O2', '--asm-objects', src=os.path.join(work, 't3.c')),
          '--asm-objects: no lists (modules we do not see)')
    o3 = os.path.join(work, 't3.v32o')
    run([cc, '-c', '-O2', os.path.join(work, 't3.c'), '-o', o3])
    run([cc, '-O2', o3, '-o', ol, '--allow-undefined'])
    check(open(ol).read() == c2, 'objects compiled with -O2 link to the same lists')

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
        head = open(src).read(200)
        if 'HOSTED' in head:        # the library tests, like t_libc*: left to tests/run.py
            continue
        mflags = []                 # the options tests/run.py gives for these markers
        if 'LONG-LONG=64' in head:
            mflags.append('--long-long=64')
        if 'MALLOC=TLSF' in head:
            mflags.append('--malloc=tlsf')
        m = re.search(r'NULL=(-?\w+)', head)
        if m:
            mflags += ['--null', m.group(1)]
        x0, x2 = asm('p0', '-w', *mflags, src=src), asm('p2', '-w', '-O2', *mflags, src=src)
        s = '\n'.join(l for l in x2.split('\n') if not l.lstrip().startswith(';@'))
        s = re.sub(r'  ;@(v|stackargs)$', '', s, flags=re.M)
        check(s == x0, f'{f}: -O2 differs from -O0 beyond comments')
        e = check_lea(x2, f)
        check(not e, f'{f}: {e[:2]}')
        e = check_clobbers(x2, f)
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
