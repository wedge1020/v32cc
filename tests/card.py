#!/usr/bin/env python3
"""Memory-card test: tests/c/t_card.c is built as a cartridge and run twice on the same (emulated) card with vrun; the
first run writes files to a blank card, the second finds them (and the signature) again.

usage: card.py <v32cc> <v32as> <vrun> <workdir>      with V32_PACKROM and V32_BIOS in the environment
"""
import os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def main():
    v32cc, v32as, vrun, work = [os.path.abspath(a) for a in sys.argv[1:5]]
    packrom, bios = os.environ.get('V32_PACKROM'), os.environ.get('V32_BIOS')
    if not packrom or not bios:
        print('SKIP  card: V32_PACKROM and V32_BIOS must be set')
        return 0
    os.makedirs(work, exist_ok=True)
    asm, xml, vbin, rom, card = [os.path.join(work, 'card.' + e) for e in ('asm', 'xml', 'vbin', 'v32', 'mc')]
    if os.path.exists(card):
        os.remove(card)
    src = os.path.join(HERE, 'c', 't_card.c')
    for cmd in ([v32cc, '--hosted', '-w', '-I', os.path.join(HERE, 'c'), '--rom-xml', xml, src, '-o', asm],
                [v32as, asm, '-o', vbin], [packrom, xml, '-o', rom]):
        r = run(cmd)
        if r.returncode:
            print('FAIL  card: ' + cmd[0] + '\n' + (r.stdout + r.stderr)[:800])
            return 1
    addr = {}
    for line in open(asm):
        m = re.match(r'\s*%define global_(__fails|__checks|__lines|phase) (\d+)', line)
        if m:
            addr[m.group(1)] = int(m.group(2))
    base = min(addr.values())
    span = max(addr.values()) + 16 - base
    bad = 0
    for n in (1, 2):
        r = run([vrun, '--bios', bios, '--cart', rom, '--memc', card, '-f', '3000', '-a', str(base), '-d', str(span)])
        words = [int(x) for x in r.stdout.split()[:-2]]
        get = lambda k, i=0: words[addr[k] - base + i]
        fails, checks, phase = get('__fails'), get('__checks'), get('phase')
        lines = [get('__lines', i) for i in range(min(fails, 16))]
        if fails or checks <= 0 or phase != n or 'halted' not in r.stdout:
            print(f'FAIL  card run {n}: fails={fails} checks={checks} phase={phase} failing lines={lines} {r.stdout.split()[-2:]}')
            bad += 1
        else:
            print(f'PASS  card run {n} ({checks} checks)')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
