#!/usr/bin/env python3
"""`#tilemap NAME "level.tmx" ["Layer"]`: a layer of a Tiled map as `static const int NAME[h][w]` in ROM with the macros
NAME_WIDTH ...  Also `#tilemap NAME "ground.vmap" WIDTH [HEIGHT]`, the converted map.  The values on the console are checked by tests/c/t_tilemap.c (make test); this checks the rest and needs
no assembler or console.

usage: tilemap.py <v32cc> <workdir>
"""
import os, re, shutil, struct, subprocess, sys

FAILS = 0
def check(ok, what):
    global FAILS
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: FAILS += 1

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), sys.argv[2]
    here = os.path.dirname(os.path.abspath(__file__))
    os.makedirs(os.path.join(work, 'maps'), exist_ok=True)
    shutil.copy(os.path.join(here, 'c', 'tilemap.tmx'), os.path.join(work, 'maps', 'level.tmx'))
    def put(name, text):
        with open(os.path.join(work, name), 'w') as f: f.write(text)
    def get(name):
        with open(os.path.join(work, name)) as f: return f.read()
    def cc(*args):
        p = subprocess.run([v32cc] + list(args), cwd=work, capture_output=True, text=True)
        return p.returncode, p.stdout + p.stderr

    put('map.h', '#tilemap LVL "maps/level.tmx"\n')
    put('main.c', '#include "map.h"\n#include "map.h"\nint get(int y);\nint r;\nvoid main() { r = LVL[1][r] + get(r) + LVL_WIDTH; }\n')
    put('other.c', '#include "map.h"\nint get(int y) { return LVL[y][0]; }\n')
    rc, out = cc('-Wall', '-Wextra', 'main.c', 'other.c', '-o', 'whole.asm', '-MD')
    check(rc == 0 and 'warning' not in out, 'two units with the hint in a header without a guard: ' + out.strip())
    if rc: return
    check(get('whole.asm').count('0x00000009, 0x0000000A, 0x00000000') == 2, 'each unit has its static array in ROM')
    check('level.tmx' in get('whole.d'), '-MD lists the .tmx')
    rc1, o1 = cc('-c', 'main.c'); rc2, o2 = cc('-c', 'other.c')
    rc3, o3 = cc('main.v32o', 'other.v32o', '-o', 'link.asm')
    check(rc1 == 0 and rc2 == 0 and rc3 == 0, '-c, objects and link ' + (o1 + o2 + o3).strip())

    put('unused.c', '#tilemap LVL "maps/level.tmx"\nvoid main() { }\n')
    rc, out = cc('-Wall', '-Wextra', 'unused.c', '-o', 'unused.asm')
    check(rc == 0 and 'warning' not in out and '__const_LVL' not in get('unused.asm'), 'an unused map: no warning, not stored')

    put('lines.c', '#tilemap LVL "maps/level.tmx"\nint line = __LINE__;\nint r;\nvoid main() { r = LVL[0][0] + line; }\n')
    rc, out = cc('-E', 'lines.c', '-o', 'lines.i')
    os.makedirs(os.path.join(work, 'away'), exist_ok=True)
    shutil.copy(os.path.join(work, 'lines.i'), os.path.join(work, 'away', 'lines.c'))
    rc2, out2 = cc('away/lines.c', '-o', 'away.asm')
    rc3, out3 = cc('lines.c', '-o', 'lines.asm')
    check(rc == 0 and 'int line = 2;' in get('lines.i'), 'line numbers after the hint')
    check(rc2 == 0 and rc3 == 0 and '__const_LVL' in get('away.asm'), '-E output compiles on its own ' + out2.strip())
    rc, out = cc('-g', 'lines.c', '-o', 'g.asm')
    check(rc == 0 and re.search(r'^R,LVL,@rodata\+\d+,12,[^,]*lines\.c,1$', get('g.asm.sym'), re.M) is not None,
          '-g: the array is at the line of the hint')

    for flag in ('--stock-mode', '--hosted'):
        rc, out = cc(flag, 'lines.c', '-o', 'mode.asm')
        check(rc == 0 and '__const_LVL' in get('mode.asm'), '%s: in ROM ' % flag + out.strip())
    put('local.c', 'int r;\nvoid main() {\n#tilemap LVL "maps/level.tmx"\n  r = LVL[r][0];\n}\n')
    rc, out = cc('--stock-mode', 'local.c', '-o', 'local.asm')
    check(rc == 0 and '__const_LVL' in get('local.asm') and '__init_global_LVL' not in get('local.asm'),
          '--stock-mode, inside a function: in ROM ' + out.strip())

    put('abs.c', '#tilemap LVL "%s"\nvoid main() { }\n' % os.path.abspath(os.path.join(work, 'maps', 'level.tmx')).replace('\\', '/'))
    rc, out = cc('abs.c', '-o', 'abs.asm')
    check(rc == 0, 'a full path ' + out.strip())

    put('maps/flip.tmx', '<map width="2" height="1" tilewidth="8" tileheight="8"><tileset firstgid="1"/>'
                         '<layer name="a"><data encoding="csv">2147483650,3</data></layer></map>\n')
    put('flip.c', '#tilemap F "maps/flip.tmx"\nint r;\nvoid main() { r = F[0][r]; }\n')
    rc, out = cc('flip.c', '-o', 'flip.asm')
    check(rc == 0 and 'flip marks dropped; 1 tiles' in out and '0x00000001, 0x00000002' in get('flip.asm'), 'flipped tiles: a warning')

    def error(text, want, what):
        put('e.c', text + 'void main() { }\n')
        rc, out = cc('e.c', '-o', 'e.asm')
        check(rc != 0 and re.search(want, out) is not None, what + ': ' + (out.strip().splitlines() or ['(no message)'])[0][:200])
    error('\n#tilemap A "maps/none.tmx"\n', r'e\.c:2:\d+: error: .*none\.tmx.*not found', 'a missing file')
    error('#tilemap A "maps/level.tmx" "sky"\n', r'e\.c:1:\d+: error: .*no layer "sky".*"ground", "walls & doors"', 'a missing layer')
    put('maps/inf.tmx', '<map width="2" height="2" infinite="1"></map>\n')
    error('#tilemap A "maps/inf.tmx"\n', r'e\.c:1:.*infinite', 'an infinite map')
    put('maps/bad.tmx', 'not a map\n')
    error('#tilemap A "maps/bad.tmx"\n', r'e\.c:1:.*not a Tiled map', 'not a map')
    error('#tilemap A "maps/level.tmx"\n#tilemap A "maps/flip.tmx"\n', r'e\.c:2:\d+: error: .*already', 'one name, two files')
    error('#tilemap A "maps/level.tmx"\n#tilemap A "maps/level.tmx" "walls & doors"\n', r'e\.c:2:.*already', 'one name, two layers')
    error('#tilemap "maps/level.tmx"\n', r'e\.c:1:.*needs a name', 'no name')

    # .vmap: little-endian words, no size.  -1 stays; 0x40000000 is a flip mark and goes
    def vmap(name, data):
        with open(os.path.join(work, 'maps', name), 'wb') as f: f.write(data)
    words = struct.pack('<8i', 1, 0, -1, 0x40000005, 7, 8, 9, 10)
    vmap('g.vmap', words)
    vmap('h.VMap', words)
    put('vmap.c', '#tilemap G "maps/g.vmap" 4\n#tilemap G "maps/g.vmap" 4 2\n#tilemap H "maps/h.VMap" 2 4\n'
                  '#if G_WIDTH != 4 || G_HEIGHT != 2 || H_WIDTH != 2 || H_HEIGHT != 4\n#error size\n#endif\n'
                  '#if defined G_TILE_WIDTH || defined G_TILE_HEIGHT\n#error tile size\n#endif\n'
                  'int r;\nvoid main() { r = G[r][r] + H[r][r]; }\n')
    rc, out = cc('-Wall', '-Wextra', 'vmap.c', '-o', 'vmap.asm', '-MD')
    check(rc == 0, '.vmap, height omitted and given, the size macros ' + out.strip())
    if rc == 0:
        words = '0x00000001, 0x00000000, 0xFFFFFFFF, 0x00000005, 0x00000007, 0x00000008, 0x00000009, 0x0000000A'
        check(get('vmap.asm').count(words) == 2, '.vmap: the words, -1 kept, the flip mark dropped')
        check('flip marks dropped; 1 tiles' in out, '.vmap: a warning for the flip mark')
        check('g.vmap' in get('vmap.d') and 'h.VMap' in get('vmap.d'), '-MD lists the .vmap')

    error('#tilemap A "maps/g.vmap"\n', r'e\.c:1:\d+: error: .*how wide.*has 8 tiles', '.vmap without a width')
    error('#tilemap A "maps/g.vmap" 3\n', r'e\.c:1:.*has 8 tiles, not rows of 3', 'a width the tiles do not fill')
    error('#tilemap A "maps/g.vmap" 4 3\n', r'e\.c:1:.*has 8 tiles, not 4 x 3', 'a wrong height')
    error('#tilemap A "maps/g.vmap" 4\n#tilemap A "maps/g.vmap" 4 3\n', r'e\.c:2:.*not 4 x 3', 'the hint again, wrong height')
    error('#tilemap A "maps/g.vmap" 4\n#tilemap A "maps/g.vmap" 2\n', r'e\.c:2:.*already', 'one name, two widths')
    error('#tilemap A "maps/g.vmap" "ground"\n', r'e\.c:1:.*size of the map in tiles', 'a layer name for a .vmap')
    error('#define W 4\n#tilemap A "maps/g.vmap" W\n', r'e\.c:2:.*whole numbers', 'a macro as the width')
    vmap('empty.vmap', b'')
    error('#tilemap A "maps/empty.vmap" 4\n', r'e\.c:1:.*not a \.vmap', 'an empty .vmap')
    vmap('odd.vmap', b'12345')
    error('#tilemap A "maps/odd.vmap" 1\n', r'e\.c:1:.*not a \.vmap', 'not 4 bytes per tile')
    error('#tilemap A "maps/none.vmap" 4\n', r'e\.c:1:.*none\.vmap.*not found', 'a missing .vmap')

if __name__ == '__main__':
    main()
    print('--- tilemap: %s' % ('%d failed' % FAILS if FAILS else 'all passed'))
    sys.exit(1 if FAILS else 0)
