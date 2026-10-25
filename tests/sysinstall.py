#!/usr/bin/env python3
"""VC-11: a program compiled against the installed headers links with a libc.v32a built against the source tree's.
usage: sysinstall.py <workdir>   (run from the source tree after `make`; installs into <workdir>/prefix)"""
import os, subprocess, sys
work = os.path.abspath(sys.argv[1]); prefix = os.path.join(work, 'prefix')
os.makedirs(work, exist_ok=True)
tree = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
r = subprocess.run(['make', '-C', tree, 'sysinstall', 'PREFIX=' + prefix], capture_output=True, text=True)
if r.returncode: print('FAIL  make sysinstall', r.stderr); sys.exit(1)
src = os.path.join(work, 's.c')
open(src, 'w').write('#include <video.h>\n#include <input.h>\nint v32term_changed(int y, int x);\n'
                     'int main(void){ select_gamepad(0); return v32term_changed(0,0) + make_gray(3); }\n')
r = subprocess.run([os.path.join(prefix, 'bin', 'v32cc'), '--null', '0', '--hosted', src, '-o', os.path.join(work, 's.asm')],
                   capture_output=True, text=True, cwd=work)
ok = r.returncode == 0 and 'duplicate' not in r.stderr
print(('PASS  ' if ok else 'FAIL  ') + 'installed compiler, installed headers, tree-built libc' + ('' if ok else '\n' + r.stderr))
sys.exit(not ok)
