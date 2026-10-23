#!/usr/bin/env python3
"""Build v32nix with v32cc and run its self-checking tests.

usage: nixcheck.py --nix DIR --sdk DIR --v32cc BIN --assemble BIN --v32as BIN
                   --packrom BIN --vrun BIN --bios StandardBios.v32 [--work DIR] [tests...]

v32nix (github.com/wedge1020/v32nix) is built with v32c++ -> compile -> assemble.  This script replaces
that chain with v32cc alone (with `--null 0`: v32nix's own convention is 0 for the null pointer; v32c++ turns its
pointer tests into comparisons with 0, while the stock default of -1 is what the stock headers expect) and mirrors the Makefile and tools/cart.sh, tools/mkuser.sh:

  * user programs (user/*.c, utests/*.c) become V32X executables: v32cc --data-base replaces the pad
    array, `-k` keeps _exit0 and __v32x_end, v32as --origin places them in the user window;
  * tests/fsroot + the programs are packed into out/romfs.img by the project's tools/mkfs.c;
  * every tests/t_*.c becomes a cartridge, runs for N frames on vrun, and passes when the C global
    test_errors is 0.  The kernel (src/main.c) is built the same way; it is only checked to
    assemble and pack.

SDK is the directory with the Vircon32 C headers (video.h, ...), e.g. ComputerSoftware/DevelopmentTools/Data/include.
"""
import argparse, os, re, shutil, subprocess, sys

WINDOW_BASE = 0x100000


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


class Ctx:
    pass


def xml_text(title, binary, rom_type='cartridge', textures=(), sounds=()):
    t = ''.join(f'<texture path="{p}" />' for p in textures)
    s = ''.join(f'<sound path="{p}" />' for p in sounds)
    return ('<?xml version="1.0" encoding="UTF-8" standalone="no" ?>\n<rom-definition version="1.0">\n'
            f'<rom type="{rom_type}" title="{title[:30]}" version="1.0" />\n<binary path="{binary}" />\n'
            f'<textures>{t}</textures>\n<sounds>{s}</sounds>\n</rom-definition>\n')


def cart(c, src, out, extra=(), bios=False, std=True):
    """src -> out/NAME.{asm,vbin,v32}; returns (name, error text or None)"""
    name = os.path.splitext(os.path.basename(src))[0]
    os.makedirs(out, exist_ok=True)
    asm = os.path.join(out, name + '.asm')
    cc = [c.v32cc] + (['--standard'] if std else []) + (['-b'] if bios else []) + ['--null', '0', '--rom-xml', os.path.join(out, name + '.pack.xml'),
                                                                     '-I', c.sdk, '-I', c.inc, '-I', c.srcdir, *extra, src, '-o', asm]
    r = run(cc)
    if r.returncode:
        return name, 'compile: ' + (r.stdout + r.stderr).strip()[:500]
    # the stock assembler for classic output, v32as for the enhanced syntax; romfs.img is found in out/
    if std:
        r = run([c.assemble] + (['-b'] if bios else []) + [name + '.asm', '-o', name + '.vbin'], cwd=out)
    else:
        r = run([c.v32as] + (['--bios'] if bios else ['--cart']) + ['-o', name + '.vbin', name + '.asm'], cwd=out)
    if r.returncode:
        return name, 'assemble: ' + (r.stdout + r.stderr).strip()[:500]
    if bios:
        # the stub BIOS names a 1x1 texture and a 1-sample sound (tools/bios.sh writes them, no PNG/WAV converters needed)
        import struct
        open(os.path.join(out, 'tex.vtex'), 'wb').write(b'V32-VTEX' + struct.pack('<II', 1, 1) + struct.pack('<I', 0))
        open(os.path.join(out, 'snd.vsnd'), 'wb').write(b'V32-VSND' + struct.pack('<I', 1) + struct.pack('<I', 0))
    r = run([c.packrom, name + '.pack.xml', '-o', name + '.v32'], cwd=out)
    if r.returncode:
        return name, 'packrom: ' + (r.stdout + r.stderr).strip()[:500]
    return name, None


def peek(c, rom, asm, sym, frames, bios, count=1):
    """run the cart for `frames` frames with its memory card (tools/peek.sh: CART.memc, kept between runs)
    and return `count` words of the C global `sym`"""
    addr = None
    for line in open(asm):
        w = line.split()
        if len(w) == 3 and w[0] == '%define' and w[1] == 'global_' + sym:
            addr = w[2]
            break
    if addr is None:
        return None, f'no global {sym}'
    r = run([c.vrun, '--bios', bios, '--cart', rom, '--memc', rom[:-4] + '.memc', '-f', str(frames), '-a', addr,
             '-d', str(count)], cwd=os.path.dirname(rom))
    nums = [int(x) for x in r.stdout.split() if x.lstrip('-').isdigit()]
    if r.returncode or not nums:
        return None, (r.stdout + r.stderr).strip()[:300]
    return nums, None


def build_user(c, name, srcs, outdir):
    """tools/mkuser.sh: a V32X executable outdir/NAME.x"""
    w = os.path.join(outdir, name + '.d')
    os.makedirs(w, exist_ok=True)
    lib = [os.path.join(c.nix, 'user', x) for x in ('ulib.c', 'printf.c', 'umalloc.c', 'usys.c')]
    uend = os.path.join(c.nix, 'user', 'uend.c')

    def build(base):
        asm = os.path.join(w, name + '.asm')
        r = run([c.v32cc, '--standard', '--null', '0', '--data-base', str(base), '-k', '_exit0', '-k', '__v32x_end', '-I', c.sdk,
                 '-I', c.inc, '-I', os.path.join(c.nix, 'user'), *srcs, *lib, uend, '-o', asm])
        if r.returncode:
            return None, 'compile: ' + (r.stdout + r.stderr).strip()[:500]
        text = open(asm).read()
        text = re.sub(r'^  hlt$', '  call __function__exit0', text, count=1, flags=re.M)
        start = os.path.join(w, name + '.start.asm')
        open(start, 'w').write(text)
        vbin = os.path.join(w, name + '.vbin')
        r = run([c.v32as, '-O', str(WINDOW_BASE), '-o', vbin, start])
        if r.returncode:
            return None, 'assemble: ' + (r.stdout + r.stderr).strip()[:500]
        return (vbin, text), None

    res, err = build(WINDOW_BASE)
    if err:
        return err
    t = (os.path.getsize(res[0]) - 12) // 4
    res, err = build(WINDOW_BASE + t)
    if err:
        return err
    t2 = (os.path.getsize(res[0]) - 12) // 4
    if t != t2:
        return f'text size changed between passes ({t}, {t2})'
    m = re.search(r'%define global___v32x_end (\d+)', res[1])
    if not m:
        return 'no __v32x_end'
    data = int(m.group(1)) + 1 - (WINDOW_BASE + t)
    r = run([sys.executable, '-I', os.path.join(c.nix, 'tools', 'v32x.py'), res[0], os.path.join(outdir, name + '.x'),
             '--data', str(data), '--origin', str(WINDOW_BASE)])
    if r.returncode:
        return 'v32x: ' + (r.stdout + r.stderr).strip()[:300]
    return None


def main():
    ap = argparse.ArgumentParser()
    for a in ('nix', 'sdk', 'v32cc', 'assemble', 'v32as', 'packrom', 'vrun', 'bios'):
        ap.add_argument('--' + a, required=True)
    ap.add_argument('--work', default='nixwork')
    ap.add_argument('--enhanced', action='store_true', help='also build the tests with the enhanced syntax (v32as)')
    ap.add_argument('tests', nargs='*')
    a = ap.parse_args()
    c = Ctx()
    c.__dict__.update({k: os.path.abspath(v) for k, v in vars(a).items() if k not in ('tests', 'enhanced')})
    c.inc = os.path.join(c.nix, 'inc')
    c.srcdir = os.path.join(c.nix, 'src')
    out = os.path.join(c.work, 'out')
    os.makedirs(out, exist_ok=True)
    fails = 0

    # user programs, file system image
    ulib = {'ulib.c', 'printf.c', 'umalloc.c', 'usys.c', 'uend.c'}
    progs = [(f[:-2], 'user', os.path.join(c.nix, 'user', f)) for f in sorted(os.listdir(os.path.join(c.nix, 'user')))
             if f.endswith('.c') and f not in ulib and not f.startswith('._')]
    progs += [(f[:-2], 'utest', os.path.join(c.nix, 'utests', f)) for f in sorted(os.listdir(os.path.join(c.nix, 'utests')))
              if f.endswith('.c') and not f.startswith('._')]
    for name, kind, src in progs:
        od = os.path.join(out, kind)
        os.makedirs(od, exist_ok=True)
        err = build_user(c, name, [src], od)
        if err:
            print(f'FAIL  {kind}/{name}: {err}')
            fails += 1
        else:
            print(f'ok    {kind}/{name}.x')
    fsroot = os.path.join(out, 'fsroot')
    shutil.rmtree(fsroot, ignore_errors=True)
    shutil.copytree(os.path.join(c.nix, 'tests', 'fsroot'), fsroot, symlinks=True)
    for kind, sub in (('user', 'bin'), ('utest', 'utest')):
        os.makedirs(os.path.join(fsroot, sub), exist_ok=True)
        names = []
        for name, k, _ in progs:
            x = os.path.join(out, k, name + '.x')
            if k == kind and os.path.exists(x):
                shutil.copy(x, os.path.join(fsroot, sub, name))
                names.append(name)
        with open(os.path.join(fsroot, sub, '.words'), 'a') as fh:
            fh.write(''.join(n + '\n' for n in names))
    mkfs = os.path.join(out, 'mkfs')
    r = run(['cc', '-O2', '-o', mkfs, os.path.join(c.nix, 'tools', 'mkfs.c')])
    if r.returncode:
        print('FAIL  mkfs build\n' + r.stderr)
        return 1
    r = run([mkfs, '-t', '0', os.path.join(out, 'romfs.img'), fsroot])
    print('ok    romfs.img' if not r.returncode else 'FAIL  mkfs\n' + r.stderr)

    # tests
    tests = a.tests or [os.path.join(c.nix, 'tests', f) for f in sorted(os.listdir(os.path.join(c.nix, 'tests')))
                        if f.startswith('t_') and f.endswith('.c')]
    for variant, std in (('', True),) + ((('.enh', False),) if a.enhanced else ()):
        for t in tests:
            vout = out if std else os.path.join(c.work, 'out_enh')
            if not std:
                os.makedirs(vout, exist_ok=True)
                shutil.copy(os.path.join(out, 'romfs.img'), vout)
            name, err = cart(c, t, vout, std=std)
            if err:
                print(f'FAIL  {name}{variant}: {err}')
                fails += 1
                continue
            frames = 2400 if name in ('t_v32dev', 't_u_proc') else 600
            rom = os.path.join(vout, name + '.v32')
            asm = os.path.join(vout, name + '.asm')
            if os.path.exists(rom[:-4] + '.memc'):
                os.remove(rom[:-4] + '.memc')           # every test starts with a blank card
            # test_errors and results[8] are adjacent globals: read both in the same run
            val, err = peek(c, rom, asm, 'test_errors', frames, c.bios, 9)
            if not err and val[0] == 0 and name == 't_memcard':
                # the volume survives a power cycle: the run counter results[0] goes 1, 2 (Makefile, "persistence")
                val2, err = peek(c, rom, asm, 'test_errors', frames, c.bios, 9)
                if not err and (val[1], val2[0], val2[1]) != (1, 0, 2):
                    err = f'persistence: run counters {val[1]}, {val2[1]} (wanted 1, 2), test_errors {val2[0]}'
            if err:
                print(f'FAIL  {name}{variant}: {err}')
                fails += 1
            elif val[0] == 0:
                print(f'pass  {name}{variant}')
            else:
                print(f'FAIL  {name}{variant}: test_errors={val[0]}')
                fails += 1

    # tests/bios: run under the stub BIOS built from src/bios/nixbios.c
    bout = os.path.join(out, 'bios')
    os.makedirs(bout, exist_ok=True)
    name, err = cart(c, os.path.join(c.nix, 'src', 'bios', 'nixbios.c'), bout, bios=True)
    if err:
        print(f'FAIL  nixbios: {err}')
        fails += 1
    else:
        print('ok    nixbios.v32')
        for f in sorted(os.listdir(os.path.join(c.nix, 'tests', 'bios'))):
            if not f.endswith('.c') or f.startswith('._'):
                continue
            name, err = cart(c, os.path.join(c.nix, 'tests', 'bios', f), bout)
            if not err:
                val, err = peek(c, os.path.join(bout, name + '.v32'), os.path.join(bout, name + '.asm'), 'test_errors', 600,
                                os.path.join(bout, 'nixbios.v32'))
            if err:
                print(f'FAIL  bios/{name}: {err}')
                fails += 1
            elif val[0] == 0:
                print(f'pass  bios/{name}')
            else:
                print(f'FAIL  bios/{name}: test_errors={val[0]}')
                fails += 1

    # the kernel: build only
    os.makedirs(os.path.join(out, 'kernel'), exist_ok=True)
    shutil.copy(os.path.join(out, 'romfs.img'), os.path.join(out, 'kernel'))
    name, err = cart(c, os.path.join(c.nix, 'src', 'main.c'), os.path.join(out, 'kernel'))
    print(f'ok    kernel (main.v32)' if not err else f'FAIL  kernel: {err}')
    fails += bool(err)
    print(f'--- {fails} failed')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
