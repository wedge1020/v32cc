#!/usr/bin/env python3
"""Link-time diagnostics: each case compiles with -c, links, and must fail with the expected message.

usage: linkerr.py <v32cc> <workdir>
"""
import os, subprocess, sys

CASES = [
    ('undefined', ['u.c'], 'u.c:3: error: undefined reference to \'missing\' (in \'main\')'),
    ('duplicate', ['d1.c', 'd2.c'], 'd2.c:2: error: duplicate definition of \'dup\' (first defined in'),
    ('const mismatch', ['const_use.c', 'const_def.c'], 'const_use.c:2: error: \'table\' is read-only data but \'main\''),
]

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'link_errors')
    os.makedirs(work, exist_ok=True)
    bad = 0
    for name, srcs, want in CASES:
        objs = []
        for s in srcs:
            o = os.path.join(work, 'le_' + s[:-2] + '.v32o')
            r = subprocess.run([v32cc, '-c', '--standard', s, '-o', o], cwd=here, capture_output=True, text=True)
            if r.returncode:
                print(f'FAIL  {name}: compile\n      {r.stderr}')
                bad += 1
                break
            objs.append(o)
        else:
            r = subprocess.run([v32cc, '--standard', *objs, '-o', os.path.join(work, 'le.asm')], capture_output=True, text=True)
            if r.returncode and want in r.stderr:
                print(f'PASS  link error: {name}')
            else:
                print(f'FAIL  link error: {name}: rc={r.returncode}\n      {r.stderr.strip()}')
                bad += 1
    # #texture / #sound end up in the ROM definition, also through an object
    o = os.path.join(work, 'le_assets.v32o')
    xml = os.path.join(work, 'le_assets.xml')
    r = subprocess.run([v32cc, '-c', '--standard', 'assets.c', '-o', o], cwd=here, capture_output=True, text=True)
    r2 = subprocess.run([v32cc, '--standard', '--rom-xml', xml, o, '-o', os.path.join(work, 'le_assets.asm')],
                        capture_output=True, text=True)
    text = open(xml).read() if not (r.returncode or r2.returncode) else ''
    if ('<texture path="tex one.vtex" />' in text and '<texture path="second.vtex" />' in text and
            '<sound path="snd.vsnd" />' in text and '<binary path="le_assets.vbin" />' in text and 'type="cartridge"' in text):
        print('PASS  rom xml')
    else:
        print('FAIL  rom xml\n      ' + r.stderr + r2.stderr + text)
        bad += 1
    return 1 if bad else 0

sys.exit(main())
