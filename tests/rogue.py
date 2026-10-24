#!/usr/bin/env python3
"""Rogue 5.4.4 (the v32cxx demo, written for Unix) built with v32cc and played on the emulated console.

usage: rogue.py <v32cc> <v32as> <vrun> <workdir> <v32cxx>/demos/c/rogue     with V32_PACKROM and V32_BIOS set

The demo's own sources (src/) are used as they are.  Its port files (v32/) were written against v32cxx's C library and
are adjusted here for the names this one has (v32_card_*, <curses.h> etc. instead of #include <v32libc.c>).  The test
presses A on the title screen (a new game), checks the first level is drawn, opens the inventory (X) and looks for
Rogue's starting equipment in it.  The screen is read back from the terminal's grid in RAM.
"""
import os, re, shutil, subprocess, sys


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def screen(vrun, bios, rom, card, frames, keys, addr):
    r = run([vrun, '--bios', bios, '--cart', rom, '--memc', card, '-f', str(frames), '--keys', keys,
             '-a', str(addr), '-d', '1920'])
    w = [int(x) for x in r.stdout.split()[:1920]]
    return [''.join(chr(c & 255) if 32 <= (c & 255) < 127 else ' ' for c in w[y * 80:(y + 1) * 80]).rstrip() for y in range(24)]


def main():
    v32cc, v32as, vrun, work, demo = [os.path.abspath(a) for a in sys.argv[1:6]]
    packrom, bios = os.environ.get('V32_PACKROM'), os.environ.get('V32_BIOS')
    if not packrom or not bios or not os.path.isdir(demo):
        print('SKIP  rogue: needs V32_PACKROM, V32_BIOS and the demo directory')
        return 0
    d = os.path.join(work, 'rogue')
    shutil.rmtree(d, ignore_errors=True)
    shutil.copytree(demo, d)
    for f in os.listdir(os.path.join(d, 'v32')):
        if f.endswith('.c'):
            p = os.path.join(d, 'v32', f)
            s = open(p).read()
            s = s.replace('v32file_format', 'v32_card_format').replace('v32file_card()', 'v32_card_state()')
            s = s.replace('V32FILE_NO_CARD', 'V32CARD_NONE').replace('V32FILE_', 'V32CARD_')
            s = s.replace('v32file_free_words', 'v32_card_free_words')
            s = s.replace('v32file_signature = "ROGUE 5.4.4";', 'v32_card_use("ROGUE 5.4.4");')
            open(p, 'w').write(s)
    p = os.path.join(d, 'rogue.c')
    s = open(p).read()
    s = s.replace('#include <v32libc.c>', '#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <ctype.h>\n#include <time.h>')
    s = s.replace('#include <v32curses.c>', '#include <curses.h>\n#include <v32card.h>')
    open(p, 'w').write(s)
    asm, xml, vbin, rom, card = [os.path.join(d, 'rogue.' + e) for e in ('asm', 'xml', 'vbin', 'v32', 'mc')]
    for cmd in ([v32cc, '--hosted', '--null', '0', '-w', '-I', os.path.join(d, 'v32'), '-I', os.path.join(d, 'src'),
                 '--rom-xml', xml, os.path.join(d, 'rogue.c'), '-o', asm],
                [v32as, asm, '-o', vbin], [packrom, xml, '-o', rom]):
        r = run(cmd, cwd=d)
        if r.returncode:
            print('FAIL  rogue: ' + os.path.basename(cmd[0]) + '\n' + (r.stdout + r.stderr)[:1200])
            return 1
    addr = None
    for line in open(asm):
        m = re.match(r'\s*%define global_v32term_want\w* (\d+)', line)
        if m:
            addr = int(m.group(1))
    title = screen(vrun, bios, rom, card, 400, '', addr)
    if not any('New game' in l for l in title):
        print('FAIL  rogue: no title screen\n' + '\n'.join(title))
        return 1
    game = screen(vrun, bios, rom, card, 1500, '250:A 256: 600:A 606:', addr)
    if not any('Level: 1' in l and 'Hp: 12(12)' in l for l in game) or not any('@' in l for l in game):
        print('FAIL  rogue: a new game did not start\n' + '\n'.join(game))
        return 1
    inv = screen(vrun, bios, rom, card, 2200, '250:A 256: 600:A 606: 1100:X 1110:', addr)
    if not any('ring mail' in l for l in inv) or not any('mace' in l for l in inv):
        print('FAIL  rogue: no inventory\n' + '\n'.join(inv))
        return 1
    print('PASS  rogue 5.4.4: title screen, new game, inventory')
    return 0


if __name__ == '__main__':
    sys.exit(main())
