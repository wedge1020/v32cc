#!/usr/bin/env python3
"""Constant expressions in global initializers: what C accepts, what the stock compiler's dialect accepts more.

* `sizeof(arr) / sizeof(arr[0])` is an integer constant expression: accepted in every mode (also with -c).
* A const-qualified integer object is not a constant expression in C: rejected by default, with a diagnostic that
  names the object and the way out; accepted with --stock-mode (and as `compile`), where the initializer runs at
  start-up, as in the stock compiler.  As an array size it stays an error in both.
(The values the programs compute are checked on the console by tests/c/t_constinit.c and tests/stockc/t_stock_constinit.c.)

usage: constinit.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    bad = 0

    def src(name, text):
        with open(os.path.join(work, name), 'w') as f:
            f.write(text)

    def run(args, exe=None):
        return subprocess.run([exe or v32cc, *args], cwd=work, capture_output=True, text=True)

    def check(label, cond, r):
        nonlocal bad
        if cond:
            print(f'ok    {label}')
        else:
            bad += 1
            print(f'FAIL  {label}\n      status {r.returncode}: {r.stderr.strip()}')

    src('sz.c', 'int arr[] = {1,2,3};\nint n = sizeof(arr)/sizeof(arr[0]);\nstruct S { int n; int *p; } s = { sizeof(arr)/sizeof(arr[0]), arr };\n'
                'int tab[sizeof(arr)/sizeof(arr[0])];\nint main(void) { return n + s.n + tab[0]; }\n')
    src('cst.c', 'const int terrainCols = 100;\nstruct L { char *name; int a; int cols; };\nstruct L b = {"x", 0, terrainCols};\n'
                 'int main(void) { return b.cols; }\n')
    src('cscalar.c', 'const int N = 100;\nint x = N;\nint y = N * 2 + 1;\nconst int M = N / 4;\nint main(void) { return x + y + M; }\n')
    src('cstock.c', 'const int terrainCols = 100;\nstruct L { char* name; int a; int cols; };\nL b = {"x", 0, terrainCols};\n'
                    'void main(void) { }\n')
    src('csize.c', 'const int N = 10;\nint tab[N];\nint main(void) { return tab[0]; }\n')

    for mode in ([], ['--stock-mode'], ['-O1']):
        tag = ' '.join(mode) or 'default'
        r = run([*mode, 'sz.c', '-o', 'sz.asm'])
        check(f'sizeof(a)/sizeof(a[0]) constant ({tag})', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-c', 'sz.c', '-o', 'sz.v32o'])
    check('sizeof(a)/sizeof(a[0]) constant (-c)', r.returncode == 0, r)

    r = run(['cst.c', '-o', 'cst.asm'])
    check('const object in an initializer: an error in C', r.returncode != 0 and "'terrainCols' is a const object" in r.stderr
          and 'not a compile-time constant' in r.stderr and '--stock-mode' in r.stderr, r)
    r = run(['cscalar.c', '-o', 'cscalar.asm'])
    check('const object in a scalar initializer: an error in C', r.returncode != 0 and "'N' is a const object" in r.stderr, r)
    r = run(['--stock-mode', 'cst.c', '-o', 'cst.asm'])
    check('const object in an initializer: accepted by --stock-mode', r.returncode == 0, r)
    r = run(['--stock-mode', 'cscalar.c', '-o', 'cscalar.asm'])
    check('const object, scalars and a const initialized from one: --stock-mode', r.returncode == 0, r)
    r = run(['--stock-mode', 'cstock.c', '-o', 'cstock.asm'])
    check('stock syntax (L b = {...}): --stock-mode', r.returncode == 0, r)
    if hasattr(os, 'symlink'):
        try:
            os.symlink(v32cc, os.path.join(work, 'compile'))
            r = run(['cstock.c', '-o', 'cstock2.asm'], os.path.join(work, 'compile'))
            check('the same, v32cc run as `compile`', r.returncode == 0, r)
        except OSError:
            pass
    for mode in ([], ['--stock-mode']):
        r = run([*mode, 'csize.c', '-o', 'csize.asm'])
        check(f'const object as an array size is an error ({" ".join(mode) or "default"})',
              r.returncode != 0 and "'N' is a const object" in r.stderr, r)
    print('--- all passed' if not bad else f'--- {bad} failed')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
