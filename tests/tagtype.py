#!/usr/bin/env python3
"""A struct / union / enum tag used alone as a type name (`struct P {...}; P p;`) is not C, but the stock headers (time.h,
misc.h) and the stock compiler do it, so every mode accepts it.  What is checked:

* accepted by default, silently; `-Wtag-as-type` (on with -Wall) warns in user code, once per use, with the way to write it;
* never warned about in the compiler's own headers (the stock ones) nor in the stock dialect (--stock-mode);
* a typedef of the same name, or the `struct` keyword, is not a use of the rule;
* --list-warnings lists the kind (off by default); -Werror=tag-as-type makes it an error.

usage: tagtype.py <v32cc> <workdir>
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

    def run(args):
        return subprocess.run([v32cc, *args], cwd=work, capture_output=True, text=True)

    def check(label, cond, r):
        nonlocal bad
        if cond:
            print(f'ok    {label}')
        else:
            bad += 1
            print(f'FAIL  {label}\n      status {r.returncode}: {r.stderr.strip()}')

    src('p.c', 'struct P{int x;}; int main(void){ P p; p.x=1; return p.x; }\n')
    src('two.c', 'struct P{int x;}; enum E{A,B}; union U{int i;};\n'
                 'int main(void){ P a; E e = B; U u; P *q = &a; a.x = 1; u.i = 2; return q->x + e + u.i; }\n')
    src('ok.c', 'struct P{int x;}; typedef struct P P;\nstruct Q{int y;};\n'
                'int main(void){ P a; struct Q b; a.x = 1; b.y = 2; return a.x + b.y; }\n')
    src('user.h', 'struct H { int v; };\n')
    src('inc.c', '#include "user.h"\nint main(void){ H h; h.v = 1; return h.v; }\n')
    src('sys.c', '#include <time.h>\n#include <misc.h>\nint main(void){ struct date_info d; struct time_info t; d.year = 1; t.hours = 2; return d.year + t.hours; }\n')
    src('sys2.c', '#include <time.h>\nint main(void){ date_info d; d.year = 1; return d.year; }\n')
    src('shadow.c', 'struct P{int x;};\nint main(void){ int P = 3; return P; }\n')

    r = run(['p.c', '-o', 'p.asm'])
    check('default: the tag as a type name is accepted, no warning', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', 'p.c', '-o', 'p.asm'])
    check('-Wall: warns, names the tag and how to write it',
          r.returncode == 0 and "p.c:1:35: warning: 'P' is a struct, union or enum tag, not a type name in C: write 'struct P'" in r.stderr
          and '[-Wtag-as-type]' in r.stderr and r.stderr.count('warning:') == 1, r)
    r = run(['-Wtag-as-type', 'p.c', '-o', 'p.asm'])
    check('-Wtag-as-type alone warns', r.returncode == 0 and '[-Wtag-as-type]' in r.stderr, r)
    r = run(['-Wall', '-Wno-tag-as-type', 'p.c', '-o', 'p.asm'])
    check('-Wall -Wno-tag-as-type is quiet', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', '-w', 'p.c', '-o', 'p.asm'])
    check('-w silences it', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Werror=tag-as-type', 'p.c', '-o', 'p.asm'])
    check('-Werror=tag-as-type: an error', r.returncode != 0 and '[-Werror=tag-as-type]' in r.stderr, r)
    r = run(['-Wall', 'two.c', '-o', 'two.asm'])
    check('-Wall: struct, enum and union tags, each use once',
          r.returncode == 0 and r.stderr.count('[-Wtag-as-type]') == 4 and "'E' is a struct" in r.stderr and "'U' is a struct" in r.stderr, r)
    r = run(['-Wall', 'ok.c', '-o', 'ok.asm'])
    check('-Wall: a typedef of the tag and the struct keyword are not a use', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', 'shadow.c', '-o', 'shadow.asm'])
    check('-Wall: a variable named like a tag is not a use', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', 'inc.c', '-o', 'inc.asm'])
    check('-Wall: a tag of the user\'s own header is a use', r.returncode == 0 and "inc.c:2:" in r.stderr and "'H' is a struct" in r.stderr, r)
    r = run(['-Wall', '-Wextra', 'sys.c', '-o', 'sys.asm'])
    check('-Wall: the stock headers (time.h, misc.h) use tags alone, silently', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', 'sys2.c', '-o', 'sys2.asm'])
    check('-Wall: the same tag written alone in the user\'s file is a use (write struct date_info)',
          r.returncode == 0 and "sys2.c:2:" in r.stderr and "'date_info' is a struct" in r.stderr and r.stderr.count('warning:') == 1, r)
    r = run(['-Wall', '--stock-mode', 'p.c', '-o', 'p.asm'])
    check('-Wall --stock-mode: the stock dialect takes it, no warning', r.returncode == 0 and not r.stderr.strip(), r)
    r = run(['-Wall', '-c', 'p.c', '-o', 'p.v32o'])
    check('-Wall -c warns as well', r.returncode == 0 and '[-Wtag-as-type]' in r.stderr, r)
    r = run(['--list-warnings'])
    check('--list-warnings lists tag-as-type, off by default',
          any(l.split()[:2] == ['tag-as-type', '(off)'] for l in r.stdout.splitlines()), r)

    if bad:
        print(f'{bad} check(s) FAILED')
        sys.exit(1)
    print('tagtype: all checks passed')

main()
