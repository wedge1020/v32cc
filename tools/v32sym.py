#!/usr/bin/env python3
"""v32sym.py -- turn the symbol file `v32cc -g` writes into one with final addresses (and an `nm`-style listing).

usage: v32sym.py FILE.asm [-o FILE.sym] [--nm] [--as v32as] [--cart|--bios|--origin ADDR] [-- v32as options...]

`v32cc -g prog.c -o FILE.asm` writes FILE.asm.debug and FILE.asm.sym.  RAM variables (kind V) already have their
final address there; functions (F) and read-only data (R) only have the assembly label or an offset in the read-only data,
because their address depends on the assembled code.  This script runs `v32as -g` on FILE.asm (same origin and -D options
as your real build), reads the label addresses from its .debug file, and writes

    kind,name,address,words,cfile,cline         address as 0xHHHHHHHH for F and R, decimal for V

with each function's size in words (up to the next function, or to the end of the code).  With --nm the output is
`ADDRESS KIND NAME` sorted by address instead (T = function, R = read-only data, B = RAM variable), like nm(1).
Everything in this file depends on the layout v32cc produces: code first, read-only data last, no padding.
"""
import os, re, struct, subprocess, sys, tempfile


def main():
    args = sys.argv[1:]
    if not args or args[0] in ('-h', '--help'):
        print(__doc__)
        return 0
    asm = args.pop(0)
    out = None
    nm = False
    assembler = os.environ.get('V32AS', 'v32as')
    origin = 0x20000000
    mode = ['-c']
    extra = []
    while args:
        a = args.pop(0)
        if a == '-o':
            out = args.pop(0)
        elif a == '--nm':
            nm = True
        elif a == '--as':
            assembler = args.pop(0)
        elif a == '--cart':
            mode, origin = ['-c'], 0x20000000
        elif a == '--bios':
            mode, origin = ['-b'], 0x10000000
        elif a == '--origin':
            origin = int(args.pop(0), 0)
            mode = ['-O', hex(origin)]
        elif a == '--':
            extra = args
            break
        else:
            sys.exit(f'v32sym: unknown option {a}')
    symfile = asm + '.sym'
    if not os.path.exists(symfile):
        sys.exit(f'v32sym: {symfile} not found (compile with v32cc -g)')

    syms, rodata_words = [], 0
    for line in open(symfile):
        line = line.rstrip('\n')
        if line.startswith('# rodata-words'):
            rodata_words = int(line.split()[2])
        if not line or line.startswith('#'):
            continue
        k, name, addr, words, cfile, cline = line.split(',', 5)
        syms.append([k, name, addr, int(words), cfile, cline])

    with tempfile.TemporaryDirectory() as tmp:
        vbin = os.path.join(tmp, 'p.vbin')
        r = subprocess.run([assembler, *mode, '-g', *extra, asm, '-o', vbin], capture_output=True, text=True)
        if r.returncode:
            sys.exit('v32sym: assembling failed:\n' + r.stderr)
        labels = {}
        for line in open(vbin + '.debug'):
            f = line.rstrip('\n').split(',')
            if len(f) >= 4 and f[3]:
                labels[f[3]] = int(f[0], 16)
        data = open(vbin, 'rb').read()
        total = struct.unpack_from('<I', data, 8)[0]       # words after the 12-byte header

    rom_start = origin + total - rodata_words
    funcs = []
    for s in syms:
        if s[0] == 'F':
            lbl = s[2][1:]
            if lbl not in labels:
                continue                    # not in the code (a function dropped by the assembler's own rules)
            s[2] = labels[lbl]
            funcs.append(s)
        elif s[0] == 'R':
            m = re.match(r'@rodata\+(\d+)$', s[2])
            s[2] = rom_start + int(m.group(1))
        else:
            s[2] = int(s[2])
    funcs.sort(key=lambda s: s[2])
    for i, s in enumerate(funcs):
        end = funcs[i + 1][2] if i + 1 < len(funcs) else rom_start
        s[3] = end - s[2]
    syms = [s for s in syms if s[0] != 'F' or isinstance(s[2], int)]

    if nm:
        lines = [(s[2], {'F': 'T', 'R': 'R', 'V': 'B'}[s[0]], s[1]) for s in syms]
        lines.sort()
        text = ''.join(f'{a:08x} {k} {n}\n' for a, k, n in lines)
    else:
        text = '# v32cc symbols v1: kind,name,address,words,cfile,cline\n'
        for s in sorted(syms, key=lambda s: (s[0] != 'F', s[0] != 'R', s[2])):
            addr = f'0x{s[2]:08X}' if s[0] in 'FR' else str(s[2])
            text += f'{s[0]},{s[1]},{addr},{s[3]},{s[4]},{s[5]}\n'
    if out:
        open(out, 'w').write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())
