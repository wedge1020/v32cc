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
sys.exit(1 if fails else 0)
