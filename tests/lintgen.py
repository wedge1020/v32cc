#!/usr/bin/env python3
"""Two fixes of 20261203-dev.
* -Wall (also with --stock-mode) does not report the compiler's own __v32_dyninit as an unused function, while a user's unused static
  function is still reported;
* `--archive` takes an object that carries a `#texture` / `#sound` hint (its `from PATH` line was an "unknown record in object"),
  and the link of that archive still lists the texture in the ROM definition;
* the generated Make.sh (v32cc -g --rom-xml) assembles the optimized twin with plain `-g` (v32opt writes no .asm.debug side file) and
  keeps `--map FILE.asm.debug` for the regular build only.

usage: lintgen.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, 'obj'))
    bad = 0

    def src(name, text):
        with open(os.path.join(work, name), 'w') as f:
            f.write(text)

    def run(args):
        return subprocess.run([v32cc, *args], cwd=work, capture_output=True, text=True)

    def check(label, cond, r=None):
        nonlocal bad
        if cond:
            print(f'ok    {label}')
        else:
            bad += 1
            print(f'FAIL  {label}' + (f'\n      status {r.returncode}: {r.stderr.strip()}' if r else ''))

    src('dyn.c', 'int a = 5;\nint b = a * 2;\nint main(void){ return b; }\n')
    src('unused.c', 'static int f(void){ return 1; }\nint main(void){ return 0; }\n')
    # a global set from a non-constant expression is the stock dialect's (ISO C wants a constant), so --stock-mode
    r = run(['dyn.c', '--stock-mode', '-Wall', '-o', 'dyn.asm'])
    check('-Wall --stock-mode: no warning for __v32_dyninit',
          r.returncode == 0 and '__v32_dyninit' not in r.stderr and 'unused-function' not in r.stderr, r)
    r = run(['unused.c', '-Wall', '-o', 'unused.asm'])
    check('-Wall: a user static function that is not used still warns', 'unused-function' in r.stderr and "'f'" in r.stderr, r)

    r = run(['dyn.c', '--stock-mode', '-g', '-o', 'obj/dyn.asm', '--rom-xml', 'obj/dyn.xml'])
    sh = open(os.path.join(work, 'Make.sh')).read() if os.path.exists(os.path.join(work, 'Make.sh')) else ''
    twin = [l for l in sh.splitlines() if 'dynOpt.asm' in l and 'v32as' in l]
    reg = [l for l in sh.splitlines() if 'obj/dyn.asm' in l and 'v32as' in l and 'dynOpt' not in l]
    check('Make.sh: the regular build keeps -g --map', len(reg) == 1 and '--map obj/dyn.asm.debug' in reg[0], r)
    check('Make.sh: the optimized twin has -g and no --map', len(twin) == 1 and ' -g ' in twin[0] and '--map' not in twin[0], r)

    src('sheet.png', 'not really a png: only the path is used\n')
    src('lh.c', '#texture "sheet.png" SHEET\nint libhint_sheet(void){ return 7; }\n')
    src('lm.c', '#include "video.h"\nint libhint_sheet(void);\nint main(void){ return libhint_sheet(); }\n')
    r = run(['-c', 'lh.c', '-o', 'lh.v32o'])
    r2 = run(['--archive', '-o', 'lh.v32a', 'lh.v32o'])
    check('--archive: an object with a #texture hint', r.returncode == 0 and r2.returncode == 0 and os.path.exists(os.path.join(work, 'lh.v32a')), r2)
    r = run(['lm.c', 'lh.v32a', '-o', 'lm.asm', '--rom-xml', 'lm.xml'])
    xml = open(os.path.join(work, 'lm.xml')).read() if os.path.exists(os.path.join(work, 'lm.xml')) else ''
    check('the link of that archive lists the texture', r.returncode == 0 and 'sheet.vtex' in xml, r)
    return 1 if bad else 0

sys.exit(main())
