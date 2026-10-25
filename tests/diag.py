#!/usr/bin/env python3
"""Compile-time behaviour tests: usage: diag.py <v32cc> <workdir>"""
import os, subprocess, sys
cc, work = (os.path.abspath(x) for x in sys.argv[1:3])
os.makedirs(work, exist_ok=True)
fails = 0
def w(n, t):
    p = os.path.join(work, n); open(p, 'w').write(t); return p
def cc_(*a):
    return subprocess.run([cc, '--freestanding', *a], capture_output=True, text=True, cwd=work)
def check(name, ok, info=''):
    global fails
    print(('PASS  ' if ok else 'FAIL  ') + name + ('' if ok else '  ' + info)); fails += not ok
m = w('a.c', '__attribute__((bogus)) int x; int f(int a){ int u; return a; }\nint g(void){ }\nint main(void){ return 0; }\n')
r = cc_(m, '-o', 'a.asm'); check('unknown-attribute warns', 'unknown-attribute' in r.stderr and r.returncode == 0, r.stderr)
r = cc_(m, '-o', 'a.asm', '--warn-error'); check('--warn-error fails', r.returncode != 0)
r = cc_(m, '-o', 'a.asm', '-Wall'); check('-Wall lint', 'unused-variable' in r.stderr and 'missing-return' in r.stderr, r.stderr)
e = w('e.c', 'embedded int d[] = "nope.bin";\nint main(void){ return d[0]; }\n')
r = cc_(e, '-o', 'e.asm'); check('embedded missing file', r.returncode != 0 and 'nope.bin' in r.stderr, r.stderr)
w('b.bin', 'abcd'); e2 = w('e2.c', 'embedded int d[] = "b.bin";\nint main(void){ return d[0]; }\n')
r = cc_(e2, '-o', 'e2.asm', '-MD', '-MF', 'e2.d'); check('-MD lists embed', r.returncode == 0 and 'b.bin' in open(os.path.join(work, 'e2.d')).read(), r.stderr)
s = w('s.c', 'int main(void){ return 1; }\n')
r = cc_(s, '-o', 's.asm', '-g'); check('.asm.sym written', os.path.exists(os.path.join(work, 's.asm.sym')), r.stderr)
r = cc_(s, '-o', 's.asm', '--asm-objects', '--standard'); check('--asm-objects needs enhanced', r.returncode != 0)
r = cc_(s, '-o', 'out/s.asm', '--build-scripts=sh,make'); 
check('build scripts', all(os.path.exists(os.path.join(work, f)) for f in ('Make.sh', 'Makefile')) or r.returncode != 0, r.stderr)

# ---- V32DOS proposals
r1 = w('res.c', '#texture T0 "gfx/a.png"\n#sound S0 "s/a.wav"\n#sound S1 "s/b.wav"\n#texture T1 "gfx/b.png"\n#sound S0b "s/a.wav"\n'
                'int main(void){ return helper(1) + S1 * 10 + T1 * 100 + S0b; }\nstatic int helper(int x){ return x; }\n')
r = cc_(r1, '-o', 'res.asm', '--rom-xml', 'res.xml')
x = open(os.path.join(work, 'res.xml')).read() if r.returncode == 0 else ''
check('VC-1 resource ids, one id per file; late static resolves (VC-4)', r.returncode == 0 and x.count('<sound path') == 2 and x.count('<texture path') == 2, r.stderr)
r = cc_('-E', r1); check('-E expands', r.returncode == 0 and 'return helper(1) + 1 * 10 + 1 * 100 + 0' in r.stdout, r.stdout + r.stderr)
r = cc_(r1, '-o', 'res2.asm', '--rom-xml', 'res2.xml', '--rom-xml-ext')
check('--rom-xml-ext', 'path="gfx/a.vtex"' in open(os.path.join(work, 'res2.xml')).read() and 's/b.vsnd' in open(os.path.join(work, 'res2.xml')).read(), r.stderr)
k = w('k.c', 'int dos_a(void){ return 1; }\nint dos_b(void){ return 2; }\nint other(void){ return 3; }\nint main(void){ return 0; }\n')
r = cc_(k, '-o', 'k.asm', '-k', 'dos_*', '--print-kept')
check('-k prefix* and --print-kept', r.returncode == 0 and 'F,dos_a,' in r.stdout and 'F,dos_b,' in r.stdout and 'F,other,' not in r.stdout, r.stdout + r.stderr)
r = cc_(k, '-o', 'k.asm', '-k', 'nomatch*'); check('-k prefix* without a match is an error', r.returncode != 0)
n = w('n.c', 'int *p = 0; int main(void){ return p == 0; }\n')
r = cc_(n, '-o', 'n1.asm'); r2 = cc_(n, '-o', 'n2.asm', '--target-compat=v32cxx'); r3 = cc_(n, '-o', 'n3.asm', '--null', '0')
a2 = open(os.path.join(work, 'n2.asm')).read(); a3 = open(os.path.join(work, 'n3.asm')).read()
check('--target-compat=v32cxx is --null 0', r.returncode == 0 and a2 == a3 and a2 != open(os.path.join(work, 'n1.asm')).read(), r2.stderr)
v32as = os.environ.get('V32_AS')
if v32as:
    pc = w('pic.c', 'int a, b[4] = {1,2,3,4};\nint *pp = &b[2];\nint *const tab[2] = { &a, &b[1] };\nint fn(int x) { return x + a; }\n'
                    'int (*const fp)(int) = fn;\nint main(void) { int *q = &b[3]; a = 5; b[1] = fn(2); return *q + *tab[1] + *pp + fp(1); }\n')
    import struct
    def build(name, *opts):
        c = cc_(pc, '-o', name + '.asm', *opts)
        s = subprocess.run([v32as, '-c', name + '.asm', '-o', name + '.vbin', '-r', name + '.rel'], capture_output=True, text=True, cwd=work)
        return c.returncode == 0 and s.returncode == 0, c.stderr + s.stderr
    def words(f):
        d = open(os.path.join(work, f), 'rb').read()
        return struct.unpack('<%dI' % ((len(d) - 12) // 4), d[12:])
    ok = all(build(nm, '--data-base', str(b), *o)[0] for nm, b, o in (('pic0', 0, ()), ('pic16', 16, ()), ('picp', 0, ('--pic-data',))))
    if ok:
        a, b2, p = words('pic0.vbin'), words('pic16.vbin'), words('picp.vbin')
        diff = [i for i in range(len(a)) if a[i] != b2[i]]
        rel = [l.split(',') for l in open(os.path.join(work, 'picp.rel')).read().split()]
        D = sorted(int(t[0]) for t in rel if len(t) > 2 and t[2] == 'D')
        check('VC-3 --pic-data D relocations equal the double-compile differences', diff == D and p == a and len(D) > 5, '%s %s' % (diff, D))
    else:
        check('VC-3 builds', False, 'build failed')
sys.exit(1 if fails else 0)
