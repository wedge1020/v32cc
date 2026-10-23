#!/usr/bin/env python3
"""Build a cartridge with v32cc and run it headless on the emulator core.

usage: cartrun.py [-w workdir] [-g GLOBAL[:COUNT]] [-F frames] [--cc-opt OPT]... files...

Environment (tool locations): V32CC, V32_ASSEMBLE, V32_PACKROM, V32_VRUN, V32_BIOS.
Prints the requested words of GLOBAL after the run (default: test_errors).
"""
import os, subprocess, sys, argparse

def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    return r

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('-w', default='cartwork')
    ap.add_argument('-g', default='test_errors')
    ap.add_argument('-F', type=int, default=600)
    ap.add_argument('--cc-opt', action='append', default=[])
    ap.add_argument('files', nargs='+')
    a = ap.parse_args()
    env = os.environ
    cc, asm, pack, vrun, bios = (env['V32CC'], env['V32_ASSEMBLE'], env['V32_PACKROM'], env['V32_VRUN'], env['V32_BIOS'])
    os.makedirs(a.w, exist_ok=True)
    name = os.path.splitext(os.path.basename(a.files[0]))[0]
    asmf = os.path.join(a.w, name + '.asm')
    vbin = os.path.join(a.w, name + '.vbin')
    xml = os.path.join(a.w, name + '.xml')
    rom = os.path.join(a.w, name + '.v32')
    sym, _, cnt = a.g.partition(':')
    cnt = int(cnt or 1)
    r = run([cc, '--keep-data'] + a.cc_opt + a.files + ['-o', asmf])
    sys.stderr.write(r.stdout + r.stderr)
    if r.returncode:
        print('COMPILE_FAIL'); return 1
    r = run([asm, asmf, '-o', vbin])
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr); print('ASSEMBLE_FAIL'); return 1
    open(xml, 'w').write('<?xml version="1.0" encoding="UTF-8" standalone="no" ?>\n<rom-definition version="1.0">\n'
                         '<rom type="cartridge" title="%s" version="1.0" />\n<binary path="%s" />\n<textures />\n<sounds />\n'
                         '</rom-definition>\n' % (name, os.path.basename(vbin)))
    r = run([pack, xml, '-o', rom])
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr); print('PACK_FAIL'); return 1
    addr = None
    for line in open(asmf):
        p = line.split()
        if len(p) == 3 and p[0] == '%define' and p[1] == 'global_' + sym:
            addr = int(p[2]); break
    if addr is None:
        print('NO_SYMBOL ' + sym); return 1
    r = run([vrun, '--bios', bios, '--cart', rom, '-f', str(a.F), '-a', str(addr), '-d', str(cnt)])
    sys.stderr.write(r.stderr)
    print(' '.join(r.stdout.split()))
    return 0

sys.exit(main())
