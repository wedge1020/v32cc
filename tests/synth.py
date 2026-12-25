#!/usr/bin/env python3
"""V32SYNTH (docs/SYNTH.md): `#tone NAME "file.tone"` reads a V32SYNTH file, adds one #sound per waveform it uses
(v32synth_<wave>.wav, written next to the .tone), puts the bank in ROM as `const int v32synth_bank_NAME[]`, defines
NAME_<instrument|song|sfx>, includes <v32synth.h>; -MD lists the .tone; the same #tone in two units links once;
an error in the .tone is reported with its file and line; --stock-mode and --hosted take it.

usage: synth.py <bin dir> <workdir>      No assembler or console is needed, except for the last check (the music and
effects volumes, from the SPU channel volumes in v32sim's --spu-trace): V32_AS and V32_SIM, else ../v32as/bin/v32as
and ../v32sim/bin/v32sim beside this project; without them that check is skipped.
"""
import os, re, struct, subprocess, sys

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

# the volume test: one held note of volume 1 (sustain 1) on voices 1, 8, 9 and 12 (SPU channels 4, 11, 12, 15)
VOLTONE = r'''tempo 120
instrument hold wave=square vol=1 adsr=0,0,1,0
song held
1: @hold o4 c1
end
'''

VOLMAIN = r'''#tone vt "music/vol.tone"
#include "time.h"
void wait() { int k; for( k = 0; k < 3; k++ ) { synth_update(); end_frame(); } }
void main()
{
    synth_note( 1, vt_hold, 60, 0, 15 );
    synth_note( 8, vt_hold, 60, 0, 15 );
    synth_note( 9, vt_hold, 60, 0, 15 );
    synth_note( 12, vt_hold, 60, 0, 15 );
    wait();                                    /* 1: nothing set */
    synth_volume_music( 3 );
    wait();                                    /* 2 */
    synth_volume_sfx( 6 );
    wait();                                    /* 3 */
    synth_volume( 5 );
    wait();                                    /* 4 */
    synth_volume( 99 );
    synth_volume_music( -4 );
    wait();                                    /* 5: clamped to 15 and 0 */
    synth_volume_music( 15 );
    synth_volume_sfx( 15 );
    synth_volume_voice( 1, 3 );
    synth_volume_voice( 8, 99 );
    synth_volume_voice( 9, 6 );
    synth_volume_voice( 12, -4 );
    synth_volume_voice( 0, 0 );
    synth_volume_voice( 13, 0 );
    wait();
    synth_volume_voice( 1, 0 );
    synth_volume_voice( 12, 15 );
    wait();
    synth_play( vt_held );
    synth_stop( vt_held );
    synth_play( vt_held );
    wait();                                    /* starting and stopping a cue changes no level */
    while( true ) { synth_update(); end_frame(); }
}
'''

def trace_volumes(text, channels):
    """v32sim --trace-dump text -> [(frame, [volume of each channel])] for each frame in which one changed"""
    vol = {c: None for c in channels}
    sel, frame, shown, out = 0, 0, None, []
    for line in text.splitlines():
        m = re.match(r'W 0x([0-9A-F]+) \w+ = 0x([0-9A-F]+)', line)
        if m:
            port, value = int(m.group(1), 16), int(m.group(2), 16)
            if port == 0x303: sel = value
            elif port == 0x30A and sel in vol: vol[sel] = struct.unpack('<f', struct.pack('<I', value))[0]
        elif line.startswith('F '):
            now = [vol[c] for c in channels]
            if now != shown and None not in now:
                out.append((frame, now)); shown = now
            frame += 1
    return out

def volume_test(v32cc, work, put):
    tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    asm_ = os.environ.get('V32_AS') or os.path.join(tools, 'v32as', 'bin', 'v32as')
    sim = os.environ.get('V32_SIM') or os.path.join(tools, 'v32sim', 'bin', 'v32sim')
    if not (os.path.isfile(asm_) and os.path.isfile(sim)):
        print('skip  music and effects volumes: no v32as / v32sim (set V32_AS and V32_SIM)')
        return
    put('music/vol.tone', VOLTONE); put('vol.c', VOLMAIN)
    rc, out = run([v32cc, 'vol.c', '-o', 'vol.asm'], work)
    check(rc == 0, 'volumes: the program compiles' + ('' if rc == 0 else ': ' + out.strip()))
    if rc: return
    rc, out = run([asm_, 'vol.asm', '-o', 'vol.vbin'], work)
    check(rc == 0, 'volumes: the program assembles' + ('' if rc == 0 else ': ' + out.strip()))
    if rc: return
    vbin = open(os.path.join(work, 'vol.vbin'), 'rb').read()
    wav = open(os.path.join(work, 'music', 'v32synth_square.wav'), 'rb').read()
    n = struct.unpack('<I', wav[40:44])[0] // 2             # 16-bit mono samples
    vsnd = b'V32-VSND' + struct.pack('<I', n) + b''.join(wav[44 + 2 * i:46 + 2 * i] * 2 for i in range(n))
    hdr = b'V32-CART' + struct.pack('<II', 1, 0) + b'synth test'.ljust(64, b'\0') + struct.pack('<IIII', 1, 0, 0, 1)
    hdr += struct.pack('<IIIIII', 128, len(vbin), 128 + len(vbin), 0, 128 + len(vbin), len(vsnd))
    open(os.path.join(work, 'vol.v32'), 'wb').write(hdr.ljust(128, b'\0') + vbin + vsnd)
    rc, out = run([sim, '-r', '-q', '--fast', '--max-frames=40', '--console', '--spu-trace=vol.trace', 'vol.v32'], work)
    rc, dump = run([sim, '--trace-dump=vol.trace'], work)
    got = [tuple('%.3f' % x for x in v) for f, v in trace_volumes(dump, [4, 11, 12, 15])]
    want = [('1.000',) * 4, ('0.200', '0.200', '1.000', '1.000'), ('0.200', '0.200', '0.400', '0.400'),
            ('0.067', '0.067', '0.133', '0.133'), ('0.000', '0.000', '0.400', '0.400'),
            ('0.200', '1.000', '0.400', '0.000'), ('0.000', '1.000', '0.400', '1.000')]
    check(got == want, 'volumes: SPU channels of voices 1, 8, 9, 12 (group and master levels, then independent voice '
                       'levels, clamping, invalid voices, mute and unmute; a song restart changes no level): %s' % got)

# no clicks: a sine note over another and its end, then the same with a square
CLICKTONE = r'''tempo 120
instrument soft wave=sine vol=1 adsr=0,0,1,0
instrument hard wave=square vol=1 adsr=0,0,1,0
'''

CLICKMAIN = r'''#tone ct "music/click.tone"
#include "time.h"
void wait() { synth_update(); end_frame(); }
void main()
{
    synth_note( 1, ct_soft, 57, 0, 15 ); wait(); wait();
    synth_note( 1, ct_soft, 64, 0, 12 ); wait(); wait();
    synth_volume( 5 ); wait(); wait();
    synth_note( 1, ct_soft, 0, 0, 0 ); wait(); wait();
    synth_note( 2, ct_hard, 57, 0, 15 ); wait(); wait();
    synth_note( 2, ct_hard, 0, 0, 0 ); wait();
    while( true ) { synth_update(); end_frame(); }
}
'''

def make_cart(asm_, work, name, waves):
    """NAME.asm in work -> NAME.v32 with these waves of music/ as its sounds"""
    rc, out = run([asm_, name + '.asm', '-o', name + '.vbin'], work)
    if rc: return out
    vbin = open(os.path.join(work, name + '.vbin'), 'rb').read()
    sounds = b''
    for w in waves:
        wav = open(os.path.join(work, 'music', 'v32synth_%s.wav' % w), 'rb').read()
        ch = struct.unpack('<H', wav[22:24])[0]               # mono or stereo
        n = struct.unpack('<I', wav[40:44])[0] // 2 // ch
        sounds += b'V32-VSND' + struct.pack('<I', n) + b''.join(wav[44 + 2 * i * ch:46 + 2 * i * ch] * 2 for i in range(n))
    hdr = b'V32-CART' + struct.pack('<II', 1, 0) + b'synth test'.ljust(64, b'\0') + struct.pack('<IIII', 1, 0, 0, len(waves))
    hdr += struct.pack('<IIIIII', 128, len(vbin), 128 + len(vbin), 0, 128 + len(vbin), len(sounds))
    open(os.path.join(work, name + '.v32'), 'wb').write(hdr.ljust(128, b'\0') + vbin + sounds)
    return ''

def click_test(v32cc, work, put):
    tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    asm_ = os.environ.get('V32_AS') or os.path.join(tools, 'v32as', 'bin', 'v32as')
    sim = os.environ.get('V32_SIM') or os.path.join(tools, 'v32sim', 'bin', 'v32sim')
    if not (os.path.isfile(asm_) and os.path.isfile(sim)):
        print('skip  no clicks: no v32as / v32sim (set V32_AS and V32_SIM)')
        return
    put('music/click.tone', CLICKTONE); put('click.c', CLICKMAIN)
    rc, out = run([v32cc, 'click.c', '-o', 'click.asm'], work)
    if rc == 0: out = make_cart(asm_, work, 'click', ['sine', 'square'])
    check(rc == 0 and out == '', 'no clicks: the program builds' + (': ' + out.strip() if out else ''))
    if rc or out: return
    run([sim, '-r', '-q', '--fast', '--max-frames=30', '--audio=click.wav', 'click.v32'], work)
    wav = open(os.path.join(work, 'click.wav'), 'rb').read()[44:]
    left = [struct.unpack_from('<h', wav, i)[0] for i in range(0, len(wav) - 3, 4)]
    first = next((i for i, x in enumerate(left) if x), 0)
    sine = left[max(first - 1, 0):first + 7 * 735]            # the sine's part: 6 frames and its last period
    jump = max(abs(b - a) for a, b in zip(sine, sine[1:]))
    # a sine of E4 (speed 1.9) moves two stored samples at a time: 392 at most at full volume
    check(len(set(sine)) > 200 and jump < 400, 'no clicks: a note over a note, a volume step and the end of a note do '
          'not jump (largest step %d)' % jump)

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

    volume_test(v32cc, work, put)
    click_test(v32cc, work, put)

    print('--- synth: ' + ('all passed' if FAILS == 0 else '%d failed' % FAILS))

if __name__ == '__main__':
    main()
    sys.exit(1 if FAILS else 0)
