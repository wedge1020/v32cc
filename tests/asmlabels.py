#!/usr/bin/env python3
"""Labels in asm blocks: a plain label ("again:") in an asm block starts a new scope for v32as's .local labels, so the
function's own labels must then be global ones; with a .local label in the block, or none, they stay local.

usage: asmlabels.py <v32cc> <workdir>
"""
import os, re, shutil, subprocess, sys

SOURCE = '''
int wide(int n) { int i, t = 0, r = 0;
    for (i = 0; i < n; i++) { asm { "mov R0, 3" "_again:" "isub R0, 1" "jt R0, _again" "mov {r}, R0" } if (r) break; t++; }
    return t; }
int local(int n) { int t = 0;
    while (n--) { asm { "mov R0, 3" ".again:" "isub R0, 1" "jt R0, .again" } t++; }
    return t; }
int main(void) { return wide(3) + local(3); }
'''

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with open(os.path.join(work, 'a.c'), 'w') as f:
        f.write(SOURCE)
    r = subprocess.run([v32cc, 'a.c', '-o', 'a.asm'], cwd=work, capture_output=True, text=True)
    if r.returncode:
        sys.exit('FAIL  compile: ' + r.stderr)
    bad, scope, defined, used, locals_of = 0, None, set(), [], {}
    for line in open(os.path.join(work, 'a.asm')):
        line = line.split(';')[0]
        m = re.match(r'\s*(\.?[A-Za-z_]\w*):', line)
        if m and not m.group(1).startswith('.'):
            scope = m.group(1)
        elif m:
            defined.add((scope, m.group(1)))
            locals_of[scope] = locals_of.get(scope, 0) + 1
        else:
            used += [(scope, x) for x in re.findall(r'(?<![\w.])\.[A-Za-z_]\w*', line)]
    for what, ok in (('every .local label is defined in the scope that uses it', all(u in defined for u in used)),
                     ('a .local label in the block leaves the function its local labels',
                      any(k and 'local' in k and n > 1 for k, n in locals_of.items()))):
        print(('ok    ' if ok else 'FAIL  ') + what)
        bad += not ok
    sys.exit(1 if bad else 0)

main()
