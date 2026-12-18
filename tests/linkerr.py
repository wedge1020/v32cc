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
    # #title / #version reach the ROM definition through objects and archives; a later, different #title wins, with a warning
    def wrt(n, t):
        q = os.path.join(work, n); open(q, 'w').write(t); return q
    ta = wrt('rt_a.c', '#title "Rom Hint Game"\n#version 3.2\nint f(void);\nvoid main(void){ f(); }\n')
    tb = wrt('rt_b.c', '#title "Another"\nint f(void){ return 1; }\n')
    ok = True
    for args in (['-c', ta, '-o', os.path.join(work, 'rt_a.v32o')], ['-c', tb, '-o', os.path.join(work, 'rt_b.v32o')],
                 ['--archive', '-o', os.path.join(work, 'rt_b.v32a'), os.path.join(work, 'rt_b.v32o')]):
        ok = ok and subprocess.run([v32cc, *args], capture_output=True).returncode == 0
    rx = os.path.join(work, 'rt.xml')
    r = subprocess.run([v32cc, '--no-build-scripts', '--rom-xml', rx, os.path.join(work, 'rt_a.v32o'),
                        os.path.join(work, 'rt_b.v32a'), '-o', os.path.join(work, 'rt.asm')], capture_output=True, text=True)
    text = open(rx).read() if ok and r.returncode == 0 else ''
    if 'title="Another" version="3.2"' in text and '-Wrom-hint' in r.stderr:     # the last #title wins
        print('PASS  rom xml: #title / #version through objects')
    else:
        print('FAIL  rom xml: #title / #version through objects\n      ' + r.stderr + text)
        bad += 1
    # VH-2: __v32_data_end is the word after the last global, archive members' included; a program's own definition wins
    def wr(n, t):
        p = os.path.join(work, n); open(p, 'w').write(t); return p
    de_main = wr('de_main.c', 'extern int __v32_data_end[];\nint f(void);\nint g1[3];\n'
                              'int main(void){ g1[0] = f(); return (int)__v32_data_end; }\n')
    de_lib = wr('de_lib.c', 'int g2[5] = {1};\nint f(void){ return g2[0]; }\n')
    de_own = wr('de_own.c', 'int __v32_data_end[2];\n')
    ar = os.path.join(work, 'de_lib.v32a')
    steps = [[v32cc, '-c', de_main, '-o', os.path.join(work, 'de_main.v32o')],
             [v32cc, '-c', de_lib, '-o', os.path.join(work, 'de_lib.v32o')],
             [v32cc, '--archive', '-o', ar, os.path.join(work, 'de_lib.v32o')]]
    ok = all(subprocess.run(s, capture_output=True).returncode == 0 for s in steps)
    def kept(*args):
        r = subprocess.run([v32cc, *args, '--print-kept', '-o', os.path.join(work, 'de.asm')], capture_output=True, text=True)
        v = {}
        for line in r.stdout.splitlines():
            f = line.split(',')
            if f[0] == 'V':
                v[f[1]] = int(f[2])
        return r.returncode, v, open(os.path.join(work, 'de.asm')).read() if r.returncode == 0 else r.stderr
    rc, v, asm = kept(os.path.join(work, 'de_main.v32o'), ar)
    ok = ok and rc == 0 and v.get('__v32_data_end') == 9 and v.get('g2') == 4
    rc, v, asm2 = kept('--data-after-text', os.path.join(work, 'de_main.v32o'), ar)
    ok = ok and rc == 0 and '%define global___v32_data_end __data_base+8' in asm2 and '%define __V32X_DATAWORDS 8' in asm2
    rc, v, asm3 = kept('-k', '__v32_data_end', '-e', 'f', de_lib)
    ok = ok and rc == 0 and v.get('__v32_data_end') == 6
    rc, v, asm4 = kept(de_main, de_lib, de_own)
    ok = ok and rc == 0 and v.get('__v32_data_end') == 9 and asm4.count('%define global___v32_data_end') == 1
    print('PASS  __v32_data_end' if ok else 'FAIL  __v32_data_end\n      ' + repr(v) + '\n' + asm[:400])
    bad += not ok

    # the start code zeroes the program's globals (words 1 to 8 here), but not when told not to, when a loader places
    # the data, or for C called from v32lua
    m = os.path.join(work, 'de_main.v32o')
    clear = 'mov CR, 8\n  mov DR, 1\n  mov SR, 0\n  sets\n'
    rc, v, asmc = kept(m, ar)
    ok = rc == 0 and clear in asmc and asmc.index(clear) < asmc.index('call __function_main')
    for flag in ('--no-clear-globals', '--data-after-text', '--pic-data', '--ffi-c-heap=64'):
        rc, v, asmn = kept(flag, m, ar)
        ok = ok and rc == 0 and 'mov SR, 0\n  sets' not in asmn.split('location of global')[0]
    print('PASS  the start code zeroes the globals' if ok else 'FAIL  the start code zeroes the globals\n      ' + asmc[:300])
    bad += not ok

    # --ffi-c-heap=WORDS (v32lua's FFI): the first two lines of the link are ;;FFI_MAX_MEM <__v32_data_end> and ;;FFI_C_HEAP
    rc, v, asm5 = kept('--ffi-c-heap=4096', os.path.join(work, 'de_main.v32o'), ar)
    ok = rc == 0 and asm5.splitlines()[:2] == [';;FFI_MAX_MEM %d' % v.get('__v32_data_end', -1), ';;FFI_C_HEAP 4096']
    rc, v, asm6 = kept(os.path.join(work, 'de_main.v32o'), ar)
    ok = ok and rc == 0 and ';;FFI_' not in asm6
    for flags, msg in [(['-c', de_main], 'is a link option'), (['--data-after-text', de_main, de_lib], 'fixed addresses'),
                       (['--ffi-c-heap=-1', de_main, de_lib], '0 or more')]:
        if flags[0] != '--ffi-c-heap=-1':
            flags = ['--ffi-c-heap=1'] + flags
        r = subprocess.run([v32cc, *flags, '-o', os.path.join(work, 'ffi.out')], capture_output=True, text=True)
        ok = ok and r.returncode != 0 and msg in r.stderr
    print('PASS  --ffi-c-heap' if ok else 'FAIL  --ffi-c-heap\n      ' + asm5[:200])
    bad += not ok
    # warning kinds: (flags, exit status, text that must be in the messages, text that must not be)
    warn_cases = [
        ('default', [], 0, '[-Wlong-long]', 'unused-argument'),
        ('kind on', ['-Wunused-argument'], 0, 'argument "b" is not used [-Wunused-argument]', None),
        ('kind off', ['-Wno-long-long'], 0, None, 'long-long'),
        ('all errors', ['--warn-error'], 1, '[-Werror=long-long]', None),
        ('one error', ['--warn-error=long-long'], 1, '[-Werror=long-long]', None),
        ('error list', ['-Wunused-argument', '--warn-error=all,-long-long'], 1, '[-Werror=unused-argument]', '[-Werror=long-long]'),
        ('-Werror=kind', ['-Werror=unused-argument'], 1, 'error: argument "b" is not used', 'Werror=long-long'),
        ('no warnings', ['-w', '--warn-error'], 0, None, 'warning'),
    ]
    for name, flags, rc_want, has, hasnt in warn_cases:
        r = subprocess.run([v32cc, '--standard', *flags, '-c', 'warn.c', '-o', os.path.join(work, 'le_warn.v32o')],
                           cwd=here, capture_output=True, text=True)
        ok = (r.returncode != 0) == bool(rc_want) and (has is None or has in r.stderr) and (hasnt is None or hasnt not in r.stderr)
        print(('PASS  ' if ok else 'FAIL  ') + 'warning kinds: ' + name + ('' if ok else '\n      rc=%d %s' % (r.returncode, r.stderr)))
        bad += not ok
    return 1 if bad else 0

sys.exit(main())
