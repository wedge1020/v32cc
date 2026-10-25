#!/usr/bin/env python3
"""VC-10: a header reached through a symlinked directory is the same file as the directory itself.

Two sources include one header (with a function definition, as the stock headers have) through two spellings of its directory:
compiled to objects separately and linked, and compiled in one run; neither may report a duplicate definition.

usage: symlinks.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys

HEADER = 'int twice(int v)\n{\n    return v + v;\n}\n'

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, 'real'))
    os.symlink(os.path.join(work, 'real'), os.path.join(work, 'link'))
    with open(os.path.join(work, 'real', 'twice.h'), 'w') as f:
        f.write('#ifndef TWICE_H\n#define TWICE_H\n' + HEADER + '#endif\n')
    for name, body in (('a.c', 'int main(void) { return twice(2); }\n'), ('b.c', 'int other(void) { return twice(3); }\n')):
        with open(os.path.join(work, name), 'w') as f:
            f.write('#include <twice.h>\n' + body)
    bad = 0

    def run(label, cmd):
        nonlocal bad
        r = subprocess.run(cmd, cwd=work, capture_output=True, text=True)
        if r.returncode or 'duplicate' in r.stderr:
            print(f'FAIL  {label}\n      {r.stderr.strip()}')
            bad += 1
        else:
            print(f'ok    {label}')

    run('a.c via the link', [v32cc, '-c', '--standard', '-I', 'link', 'a.c', '-o', 'a.v32o'])
    run('b.c via the directory', [v32cc, '-c', '--standard', '-I', 'real', 'b.c', '-o', 'b.v32o'])
    run('link the two objects', [v32cc, '--standard', 'a.v32o', 'b.v32o', '-o', 'x.asm'])
    run('one run, one -I each', [v32cc, '--standard', '-I', 'link', 'a.c', '-o', 'y.asm'])
    run('quoted include through both spellings',
        [v32cc, '--standard', '-I', 'link', '-I', 'real', 'a.c', 'b.c', '-o', 'z.asm'])
    sys.exit(1 if bad else 0)

main()
