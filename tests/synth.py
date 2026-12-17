#!/usr/bin/env python3
"""V32SYNTH (docs/SYNTH.md): `#tone NAME "file.tone"` reads a V32SYNTH file, adds one #sound per waveform it uses
(v32synth_<wave>.wav, written next to the .tone), puts the bank in ROM as `const int v32synth_bank_NAME[]`, defines
NAME_<instrument|song|sfx>, includes <v32synth.h>; -MD lists the .tone; the same #tone in two units links once;
an error in the .tone is reported with its file and line; --stock-mode and --hosted take it.

usage: synth.py <bin dir> <workdir>      No assembler or console is needed.
"""
import os, re, subprocess, sys

TONE = r'''tempo 120
instrument lead wave=pulse25 vol=0.6 adsr=1,8,0.6,10 vibrato=0.15,6,12
instrument bass wave=nestri vol=0.8 adsr=0,4,0.8,3
instrument hat  wave=noise vol=0.3 adsr=0,2,0,0 pitch=c8
song theme loop
1: @lead o4 l8 c e g >c<
2: @bass o2 l4 c g
3: @hat l8 [r c]2
end
instrument blip wave=square vol=0.6 adsr=0,4,0.7,4 slide=0.8
sfx coin
1: @blip o6 l32 b >e8
end
'''

MAIN = r'''#tone tunes "music/demo.tone"
#title "synth test"
#include "time.h"
void main()
{
    synth_play( tunes_theme );
    synth_sfx( tunes_coin );
    synth_note( 12, tunes_lead, 72, 30, 12 );
    while( true ) { synth_update(); end_frame(); }
}
'''

OTHER = r'''#tone tunes "music/demo.tone"
void jingle() { synth_sfx( tunes_coin ); if( synth_playing( tunes_coin ) ) synth_volume( 10 ); }
'''

FAILS = 0
def check(ok, what):
    global FAILS
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: FAILS += 1

def run(args, cwd):
    p = subprocess.run(args, cwd=cwd, capture_output=True, text=True)
    return p.returncode, p.stdout + p.stderr

def main():
    bindir, work = sys.argv[1], sys.argv[2]
    v32cc = os.path.join(os.path.abspath(bindir), 'v32cc') if os.path.isdir(bindir) else os.path.abspath(bindir)
    os.makedirs(os.path.join(work, 'music'), exist_ok=True)
    def put(name, text):
        with open(os.path.join(work, name), 'w') as f: f.write(text)
    put('music/demo.tone', TONE); put('main.c', MAIN); put('other.c', OTHER)

    rc, out = run([v32cc, 'main.c', '-o', 'main.asm', '--rom-xml', 'main.xml', '-MD'], work)
    check(rc == 0, '#tone: the program compiles' + ('' if rc == 0 else ': ' + out.strip()))
    if rc != 0: return
    asm = open(os.path.join(work, 'main.asm')).read()
    xml = open(os.path.join(work, 'main.xml')).read()
    check('v32synth_bank_tunes' in asm, 'the bank is in the program')
    waves = sorted(re.findall(r'v32synth_(\w+)\.vsnd', xml))
    check(waves == ['nestri', 'noise', 'pulse25', 'square'], 'one sound per waveform used, in the ROM XML: %s' % waves)
    check(all(os.path.isfile(os.path.join(work, 'music', 'v32synth_%s.wav' % w)) for w in waves),
          'the waveform WAVs are written next to the .tone')
    dep = open(os.path.join(work, 'main.d')).read() if os.path.isfile(os.path.join(work, 'main.d')) else ''
    check('demo.tone' in dep, '-MD lists the .tone')
    st = os.stat(os.path.join(work, 'music', 'v32synth_square.wav')).st_mtime_ns
    rc, out = run([v32cc, 'main.c', '-o', 'main2.asm'], work)
    check(rc == 0 and open(os.path.join(work, 'main2.asm')).read() == asm, 'a second compile gives the same assembly')
    check(os.stat(os.path.join(work, 'music', 'v32synth_square.wav')).st_mtime_ns == st, 'an unchanged WAV is not rewritten')

    # names: NAME_member macros
    rc, out = run([v32cc, '-E', 'main.c'], work)
    check(rc == 0 and re.search(r'v32synth_bank_tunes\s*\+', out) is not None, '-E: tunes_theme is an address in the bank')

    rc1, o1 = run([v32cc, '-c', 'main.c', '-o', 'main.v32o'], work)
    rc2, o2 = run([v32cc, '-c', 'other.c', '-o', 'other.v32o'], work)
    rc3, o3 = run([v32cc, 'main.v32o', 'other.v32o', '-o', 'link.asm', '--rom-xml', 'link.xml'], work)
    check(rc1 == 0 and rc2 == 0 and rc3 == 0, 'the same #tone in two units links once' + ('' if rc3 == 0 else ': ' + (o1 + o2 + o3).strip()))
    rc, out = run([v32cc, 'main.c', 'other.c', '-o', 'whole.asm'], work)
    check(rc == 0, 'and in one whole-program build')

    for flag in ('--stock-mode', '--hosted'):
        rc, out = run([v32cc, flag, 'main.c', '-o', 'mode.asm'], work)
        check(rc == 0, '%s takes #tone' % flag + ('' if rc == 0 else ': ' + out.strip()))

    put('music/bad.tone', 'tempo 120\ninstrument x wave=sine\nsong s\n1: @x o4 c j\nend\n')
    put('bad.c', '#tone bad "music/bad.tone"\nvoid main() { }\n')
    rc, out = run([v32cc, 'bad.c', '-o', 'bad.asm'], work)
    check(rc != 0 and 'bad.tone:4' in out, 'an error in the .tone names its file and line: ' + out.strip().splitlines()[0] if out.strip() else '(no message)')
    put('nofile.c', '#tone x "music/none.tone"\nvoid main() { }\n')
    rc, out = run([v32cc, 'nofile.c', '-o', 'nofile.asm'], work)
    check(rc != 0 and 'none.tone' in out, 'a missing .tone is an error')
    put('noname.c', '#tone "music/demo.tone"\nvoid main() { }\n')
    rc, out = run([v32cc, 'noname.c', '-o', 'noname.asm'], work)
    check(rc != 0, '#tone without a name is an error')

    print('--- synth: ' + ('all passed' if FAILS == 0 else '%d failed' % FAILS))

if __name__ == '__main__':
    main()
    sys.exit(1 if FAILS else 0)
