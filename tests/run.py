#!/usr/bin/env python3
"""Run the self-checking tests: v32cc -> assemble -> vrun.

usage: run.py <assemble> <vrun> <v32cc> <workdir> [tests/c/*.c | tests/c/dir]

The stock `assemble` gets `--standard` output; with V32_AS set to a v32as binary every test
is built again with the default (enhanced) syntax and assembled by v32as ("name.enh",
"name.sep.enh").

A test whose first lines contain WHOLE-ONLY is not built separately.
A test whose first lines contain STOCK-MODE is built with --stock-mode (the `compile` drop-in dialect, which ignores -c: whole program only).
A test whose first lines contain HOSTED is built with --hosted (the ISO C library), one with YIELD with --yield-points,
one with LONG-LONG=64 with --long-long=64,
one with MALLOC=TLSF with --malloc=tlsf, one with NULL=<n> with --null <n>.

With V32_SIM, V32_PACKROM and V32_BIOS set in the environment, each test is also
built as a cartridge (no -b; assemble, packrom) and run in v32sim under the
standard BIOS ("name.cart").

Every test is built twice: all sources in one v32cc run ("whole program"), and
with each source compiled to a .v32o object (-c) and the objects linked
("name.sep").  In a directory, sources named lib_*.c are packed into a .v32a
archive in the separate build and are left out of the whole-program one.
"""
import os, re, subprocess, sys

def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300)

def indent(text, n=600):
    return text.strip()[:n].replace('\n', '\n      ')

def main():
    assemble, vrun, v32cc, work = sys.argv[1:5]
    here = os.path.dirname(os.path.abspath(__file__))
    args = sys.argv[5:]
    if not args:
        for sub in ('c', 'stockc'):             # stockc: programs of the `compile` drop-in dialect (STOCK-MODE)
            cdir = os.path.join(here, sub)
            for f in sorted(os.listdir(cdir)):
                p = os.path.join(cdir, f)
                if f.endswith('.c') and 'CARD --' in open(p).read(60):
                    continue                    # needs a memory card: tests/card.py
                if f.endswith('.c') or os.path.isdir(p):
                    args.append(p)
    os.makedirs(work, exist_ok=True)
    link = ['-b', '--keep-data', '--data-base', '0']
    v32as = os.environ.get('V32_AS')
    npass = nfail = 0

    def check(vname, r, asm, assembler=None):
        nonlocal npass, nfail
        vbin = os.path.join(work, vname + '.vbin')
        if r.returncode:
            print(f'FAIL  {vname}: compile\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        r = run([assembler or assemble, '-b', asm, '-o', vbin])
        if r.returncode:
            print(f'FAIL  {vname}: assemble\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        r = run([vrun, vbin, '-d', '18'])
        lines = r.stdout.split()
        if r.returncode or len(lines) < 19:
            print(f'FAIL  {vname}: run\n      ' + indent(r.stdout + r.stderr, 300))
            nfail += 1
            return
        vals = [int(x) for x in lines[:18]]
        status = lines[18] + ' ' + (lines[19] if len(lines) > 19 else '')
        if 'halted' in status and vals[0] == 0 and vals[1] > 0:
            print(f'PASS  {vname} ({vals[1]} checks)')
            npass += 1
        else:
            fl = vals[2:2 + min(vals[0], 16)] if vals[0] > 0 else []
            print(f'FAIL  {vname}: fails={vals[0]} checks={vals[1]} {status} failing lines={fl}')
            nfail += 1

    sim = os.environ.get('V32_SIM')
    packrom = os.environ.get('V32_PACKROM')
    bios = os.environ.get('V32_BIOS')

    def check_cart(vname, srcs, inc):
        """Cartridge run: v32sim stops on the final HLT of the start-up code and prints the result words."""
        nonlocal npass, nfail
        asm = os.path.join(work, vname + '.asm')
        vbin = os.path.join(work, vname + '.vbin')
        xml = os.path.join(work, vname + '.xml')
        rom = os.path.join(work, vname + '.v32')
        r = run([v32cc, '--standard', '--keep-data', '--data-base', '0', *inc, *srcs, '-o', asm])
        if r.returncode:
            print(f'FAIL  {vname}: compile\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        r = run([assemble, asm, '-o', vbin])
        if r.returncode:
            print(f'FAIL  {vname}: assemble\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        with open(xml, 'w') as fh:
            fh.write('<?xml version="1.0" encoding="UTF-8" standalone="no" ?>\n<rom-definition version="1.0">\n'
                     f'<rom type="cartridge" title="{vname[:30]}" version="1.0" />\n'
                     f'<binary path="{os.path.basename(vbin)}" />\n<textures />\n<sounds />\n</rom-definition>\n')
        r = run([packrom, xml, '-o', rom])
        if r.returncode:
            print(f'FAIL  {vname}: packrom\n      ' + indent(r.stdout + r.stderr))
            nfail += 1
            return
        # the start-up code is `call` (two words) and `push` (one) instructions up to the first HLT
        hlt = 0x20000000
        started = False
        for line in open(asm):
            w = line.split()
            if line.startswith('; program start'):
                started = True
            elif started and w and w[0] == 'call':
                hlt += 2
            elif started and w and w[0] == 'push':
                hlt += 1
            elif started and w and w[0] == 'hlt':
                break
        cmds = f'break 0x{hlt:08X}\ncontinue\n' + ''.join(f'print/d 0x{a:08X}\n' for a in range(18)) + 'quit\n'
        r = subprocess.run([sim, '--fast', '--max-frames=1200', '--biosfile', bios, rom], input=cmds,
                           capture_output=True, text=True, timeout=300)
        vals = [int(m.group(1)) for m in re.finditer(r'^0x[0-9A-Fa-f]{8}/d:\s*(-?\d+)', r.stdout, re.M)]
        if len(vals) < 18:
            print(f'FAIL  {vname}: v32sim\n      ' + indent(r.stdout + r.stderr, 400))
            nfail += 1
        elif vals[0] == 0 and vals[1] > 0:
            print(f'PASS  {vname} ({vals[1]} checks)')
            npass += 1
        else:
            fl = vals[2:2 + min(vals[0], 16)] if vals[0] > 0 else []
            print(f'FAIL  {vname}: fails={vals[0]} checks={vals[1]} failing lines={fl}')
            nfail += 1

    for f in args:
        if os.path.isdir(f):
            name = os.path.basename(f.rstrip('/'))
            allsrc = sorted(os.path.join(f, x) for x in os.listdir(f) if x.endswith('.c'))
            srcs = [x for x in allsrc if not os.path.basename(x).startswith('lib_')]
            libs = [x for x in allsrc if os.path.basename(x).startswith('lib_')]
        else:
            name = os.path.splitext(os.path.basename(f))[0]
            srcs, libs = [f], []
        inc = ['-I', os.path.join(here, 'c')]

        def build(tag, syntax, assembler):
            """whole-program and separate builds of this test, in one assembly syntax"""
            if not libs:
                asm = os.path.join(work, name + tag + '.asm')
                check(name + tag, run([v32cc, *syntax, *link, *inc, *srcs, '-o', asm]), asm, assembler)
            if stock_mode or any('WHOLE-ONLY' in open(x).read(300) for x in srcs):     # (stock mode ignores -c)
                return                          # counts that depend on seeing the whole program
            vname = name + '.sep' + tag
            asm = os.path.join(work, vname + '.asm')
            objs, lobjs, r = [], [], None
            for x in srcs + libs:
                o = os.path.join(work, vname + '_' + os.path.basename(x)[:-2] + '.v32o')
                r = run([v32cc, '-c', *syntax, *inc, '-I', os.path.dirname(x), x, '-o', o])
                if r.returncode:
                    break
                (lobjs if x in libs else objs).append(o)
            else:
                r = None
            if r is None and lobjs:
                arc = os.path.join(work, vname + '.v32a')
                r = run([v32cc, '--archive', *lobjs, '-o', arc])
                if not r.returncode:
                    objs.append(arc)
                    r = None
            if r is None:
                r = run([v32cc, *syntax, *link, *objs, '-o', asm])
            check(vname, r, asm, assembler)

        enhanced_only = any('ENHANCED-ONLY' in open(x).read(300) for x in srcs)
        stock_mode = any('STOCK-MODE' in open(x).read(300) for x in srcs)
        hosted = ['--hosted'] if any('HOSTED' in open(x).read(200) for x in srcs) else []
        fm = re.search(r'HOSTED-LIBC=(\w+)', ''.join(open(x).read(200) for x in srcs))
        if fm:
            hosted = ['--hosted-libc=' + fm.group(1)]       # a flavour of the library (libc-NAME.v32a)
        ym = re.search(r'YIELD(=\w+)?', ''.join(open(x).read(120) for x in srcs))
        hosted = hosted + (['--yield-points' + (ym.group(1) or '')] if ym else [])
        if stock_mode:
            hosted = hosted + ['--stock-mode']
        if any('LONG-LONG=64' in open(x).read(200) for x in srcs):
            hosted = hosted + ['--long-long=64']       # a 64-bit long long (docs/LONGLONG.md)
        if any('MALLOC=TLSF' in open(x).read(200) for x in srcs):
            hosted = hosted + ['--malloc=tlsf']        # malloc is the <v32tlsf.h> heap (docs/TLSF.md)
        nm = re.search(r'NULL=(-?\d+)', ''.join(open(x).read(200) for x in srcs))
        if nm:
            hosted = hosted + ['--null', nm.group(1)]
        if not enhanced_only:
            build('', ['--standard', *hosted], None)
        if v32as or enhanced_only:
            build('.enh', hosted, v32as or assemble)
        if sim and packrom and bios and not libs and not enhanced_only and not hosted:      # archives are not built into cartridges yet
            check_cart(name + '.cart', srcs, inc)
    print(f'--- {npass} passed, {nfail} failed')
    return 1 if nfail else 0

if __name__ == '__main__':
    sys.exit(main())
