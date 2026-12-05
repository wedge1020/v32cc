#!/usr/bin/env python3
"""Output folders: every file v32cc writes has its missing parent folders created (-o, --rom-xml, -MF, the .sym
and .debug files), and a plain file where a folder should be still fails with the usual message and status.

usage: outdirs.py <v32cc> <workdir>
"""
import os, shutil, subprocess, sys
import time

def exists_in(base, *p):
    return all(os.path.isfile(os.path.join(base, x)) for x in p)

def main():
    v32cc, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with open(os.path.join(work, 'a.c'), 'w') as f:
        f.write('int main(void) { return 0; }\n')
    bad = 0

    def run(args):
        return subprocess.run([v32cc, *args], cwd=work, capture_output=True, text=True)

    def check(label, cond, r):
        nonlocal bad
        if cond:
            print(f'ok    {label}')
        else:
            bad += 1
            print(f'FAIL  {label}\n      status {r.returncode}: {r.stderr.strip()}')

    def exists(*p):
        return all(os.path.isfile(os.path.join(work, x)) for x in p)

    r = run(['-c', 'a.c', '-o', 'obj/x/y/a.v32o'])
    check('-c -o into new nested folders', r.returncode == 0 and exists('obj/x/y/a.v32o'), r)
    r = run(['obj/x/y/a.v32o', '-o', 'out/b/game.asm'])
    check('link -o into new nested folders', r.returncode == 0 and exists('out/b/game.asm'), r)
    r = run(['a.c', '-g', '-o', 'g/n/game.asm', '--rom-xml', 'rx/n/game.xml', '--no-build-scripts', '-MD', '-MF', 'dep/n/game.d'])
    check('-g, --rom-xml and -MF into new folders',
          r.returncode == 0 and exists('g/n/game.asm', 'rx/n/game.xml', 'dep/n/game.d'), r)
    r = run(['--archive', '-o', 'lib/n/x.v32a', 'obj/x/y/a.v32o'])
    check('--archive -o into new folders', r.returncode == 0 and exists('lib/n/x.v32a'), r)
    r = run(['-E', 'a.c', '-o', 'pp/n/a.i'])
    check('-E -o into new folders', r.returncode == 0 and exists('pp/n/a.i'), r)

    # the stages, when they are built next to v32cc
    bindir = os.path.dirname(v32cc)
    cc1, ld = os.path.join(bindir, 'v32cc1'), os.path.join(bindir, 'v32ld')
    if os.path.exists(cc1) and os.path.exists(ld):
        r = subprocess.run([cc1, 'a.c', '-c', '-o', 'st/n/a.v32o'], cwd=work, capture_output=True, text=True)
        check('v32cc1 -o into new folders', r.returncode == 0 and exists('st/n/a.v32o'), r)
        r = subprocess.run([ld, 'st/n/a.v32o', '-o', 'st/m/a.asm'], cwd=work, capture_output=True, text=True)
        check('v32ld -o into new folders', r.returncode == 0 and exists('st/m/a.asm'), r)

    # a plain file where a folder should be: the usual failure
    with open(os.path.join(work, 'blocker'), 'w') as f:
        f.write('x')
    r = run(['-c', 'a.c', '-o', 'blocker/a.v32o'])
    check('plain file in the way (-c): cannot open output file, status 1',
          r.returncode != 0 and 'cannot open output file "blocker/a.v32o"' in r.stderr and not os.path.isdir(os.path.join(work, 'blocker')), r)
    r = run(['a.c', '-o', 'blocker/a.asm'])
    check('plain file in the way (link): cannot open output file, status 1',
          r.returncode != 0 and 'cannot open output file "blocker/a.asm"' in r.stderr, r)

    # ---- the ROM definition and the build scripts: paths relative to the XML, the Opt twin, bin/, the scripts' own run
    import re, stat
    lay = os.path.join(work, 'lay')
    for d in ('src', 'gfx', 'demos'):
        os.makedirs(os.path.join(lay, d))
    with open(os.path.join(lay, 'src', 'main.c'), 'w') as f:
        f.write('#include "hints.h"\nint main(void) { return 0; }\n')
    with open(os.path.join(lay, 'src', 'hints.h'), 'w') as f:
        f.write('#title "T"\n#version 1.0\n#texture TEX "../gfx/a.png"\n')
    with open(os.path.join(lay, 'src', 'player.c'), 'w') as f:
        f.write('int player(void) { return 1; }\n')
    with open(os.path.join(lay, 'gfx', 'a.png'), 'w') as f:
        f.write('png')
    fake = os.path.join(work, 'fake')                       # stand-ins for the stock tools: they check what they are given
    os.makedirs(fake)
    stub = {
        'v32as': 'out=; in=; while [ $# -gt 0 ]; do case $1 in -o) out=$2; shift;; -*) ;; *) in=$1;; esac; shift; done\n'
                 '[ -f "$in" ] || { echo "v32as: cannot open input file \\"$in\\"" >&2; exit 1; }\n: > "$out"\n',
        'v32opt': 'out=; in=; while [ $# -gt 0 ]; do case $1 in -o) out=$2; shift;; -*) ;; *) in=$1;; esac; shift; done\n'
                  '[ -z "$OPTFAIL" ] || exit 1\n'
                  '[ -f "$in" ] || { echo "v32opt: cannot open input file \\"$in\\"" >&2; exit 1; }\n: > "$out"\n',
        'png2vircon': '[ -f "$1" ] || { echo "png2vircon: cannot open input file \\"$1\\"" >&2; exit 1; }\n: > "$3"\n',
        'wav2vircon': '[ -f "$1" ] || { echo "wav2vircon: cannot open input file \\"$1\\"" >&2; exit 1; }\n: > "$3"\n',
        'packrom': 'xml=$1; out=$3\n[ -f "$xml" ] || { echo "packrom: cannot open input file \\"$xml\\"" >&2; exit 1; }\n'
                   'd=$(dirname "$xml")\nfor p in $(sed -n \'s/.*path="\\([^"]*\\)".*/\\1/p\' "$xml"); do\n'
                   '  [ -f "$d/$p" ] || { echo "packrom: cannot open input file \\"$d/$p\\"" >&2; exit 1; }; done\n'
                   ': > "$out" || { echo "packrom: cannot open output file \\"$out\\"" >&2; exit 1; }\n',
    }
    stub['MEDIAtoVIRCON'] = ('echo "MEDIAtoVIRCON $*"\n[ -f "$1" ] || { echo "MEDIAtoVIRCON: cannot open \\"$1\\"" >&2; exit 1; }\n'
                             ': > "$3"\n')
    for name, body in stub.items():
        fp = os.path.join(fake, name)
        with open(fp, 'w') as f:
            f.write('#!/bin/sh\n' + body)
        os.chmod(fp, 0o755)
    env = dict(os.environ, PATH=os.path.dirname(v32cc) + os.pathsep + fake + os.pathsep + os.environ['PATH'])
    for v in ('NO_OPT', 'OPTFAIL', 'V32OPT', 'V32OPT_FLAGS', 'V32CC', 'PACKROM', 'PNG2VIRCON', 'WAV2VIRCON', 'MEDIACONV',
              'FORCE_MEDIACONV', 'V32CC_ASSEMBLER', 'MAKEFLAGS', 'MFLAGS', 'MAKELEVEL'):
        env.pop(v, None)

    def sh(cmd, cwd=lay):
        return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, env=env)

    def xml_of(*p):
        with open(os.path.join(lay, *p)) as f:
            return f.read()

    r = sh([v32cc, 'src/main.c', '-o', 'build/g.asm', '--rom-xml', 'obj/g.xml', '--no-build-scripts'])
    check('--rom-xml in another folder than the output: <binary> is relative to the XML',
          r.returncode == 0 and '<binary path="../build/g.vbin" />' in xml_of('obj', 'g.xml')
          and '<binary path="../build/gOpt.vbin" />' in xml_of('obj', 'gOpt.xml'), r)
    check('--rom-xml with --no-build-scripts also writes the Opt definition (the script runs v32cc this way)',
          exists_in(lay, 'obj/gOpt.xml') and '<texture path="a.vtex" />' in xml_of('obj', 'gOpt.xml'), r)
    r = sh([v32cc, 'src/main.c', '-o', 'g2.asm', '--rom-xml', 'x/y/g2.xml', '--no-build-scripts'])
    check('--rom-xml deeper than the output: <binary> climbs out of the XML folder',
          r.returncode == 0 and '<binary path="../../g2.vbin" />' in xml_of('x', 'y', 'g2.xml'), r)
    r = sh([v32cc, 'src/main.c', '-o', 'g3.asm', '--rom-xml', 'g3.xml', '--no-build-scripts'])
    check('--rom-xml next to the output: <binary> is the bare name', r.returncode == 0 and '<binary path="g3.vbin" />' in xml_of('g3.xml'), r)

    # the issue's own sequence: compile, rm -rf obj bin, run the generated script (and the Makefile)
    shutil.rmtree(os.path.join(lay, 'build'), ignore_errors=True)
    r = sh([v32cc, 'src/main.c', 'src/player.c', '-o', 'obj/game.asm', '--rom-xml', 'obj/game.xml', '--build-scripts=sh,bat,make'])
    check('--build-scripts=sh,bat,make writes the scripts', r.returncode == 0 and exists_in(lay, 'Make.sh', 'Make.bat', 'Makefile'), r)
    shutil.rmtree(os.path.join(lay, 'obj'))
    r = sh(['./Make.sh'])
    check('Make.sh after rm -rf obj bin (with v32opt): both cartridges are packed',
          r.returncode == 0 and exists_in(lay, 'obj/gameOpt.xml', 'bin/game.v32', 'bin/gameOpt.v32'), r)
    r = sh(['./Make.sh'])
    check('Make.sh run again', r.returncode == 0, r)
    if shutil.which('make'):
        shutil.rmtree(os.path.join(lay, 'obj'))
        shutil.rmtree(os.path.join(lay, 'bin'))
        r = sh(['make'])
        check('Makefile after rm -rf obj bin: one v32cc run, both cartridges packed',
              r.returncode == 0 and r.stdout.count('v32cc src/main.c') == 1 and exists_in(lay, 'bin/game.v32', 'bin/gameOpt.v32'), r)
        shutil.rmtree(os.path.join(lay, 'bin'))
        r = sh(['make'])
        check('Makefile with obj/ but no bin/: the pack rules create bin/',
              r.returncode == 0 and exists_in(lay, 'bin/game.v32', 'bin/gameOpt.v32') and 'v32cc src/main.c' not in r.stdout, r)
        sh(['make', 'clean'])
        r = sh(['make', '-j4'])
        check('make -j: still one v32cc run', r.returncode == 0 and r.stdout.count('v32cc src/main.c') == 1, r)
        # without the twin, an optimized cartridge from an earlier build is removed by make (not by make -n)
        r = sh(['make', '-n', 'NO_OPT=1'])
        check('make -n NO_OPT=1 leaves an old bin/gameOpt.v32 alone', r.returncode == 0 and exists_in(lay, 'bin/gameOpt.v32'), r)
        r = sh(['make', 'NO_OPT=1'])
        check('make NO_OPT=1 removes an old bin/gameOpt.v32 and keeps bin/game.v32',
              r.returncode == 0 and exists_in(lay, 'bin/game.v32') and not os.path.exists(os.path.join(lay, 'bin', 'gameOpt.v32')), r)
        r = sh(['make'])
        check('make with v32opt again: the twin is packed again', r.returncode == 0 and exists_in(lay, 'bin/gameOpt.v32'), r)

    # a #texture / #sound file that is not there: named as written, resolved from the including file's folder
    with open(os.path.join(lay, 'demos', 'missing.c'), 'w') as f:
        f.write('#texture T "nothere.png"\n#sound S "gone/snd.wav"\nint main(void) { return T + S; }\n')
    r = sh([v32cc, 'demos/missing.c', '-o', 'obj2/m.asm', '--rom-xml', 'obj2/m.xml', '-Iinc'])
    script = open(os.path.join(lay, 'demos', 'Make.sh')).read()
    check('missing #texture: warning names the path as written and where it looked',
          r.returncode == 0 and '#texture file "nothere.png" not found (looked in \'demos\', \'inc\', \'.\') [-Wrom-hint]' in r.stderr
          and '#sound file "gone/snd.wav" not found' in r.stderr, r)
    check('missing #texture / #sound: the script converts from the including file\'s folder, not the current one',
          '"$TEXCONV" nothere.png -o ../obj2/nothere.vtex' in script and '"$SNDCONV" gone/snd.wav -o ../obj2/snd.vsnd' in script, r)
    r = sh([v32cc, 'demos/missing.c', '-o', 'obj2/m.asm', '--no-build-scripts', '-Wno-rom-hint'])
    check('-Wno-rom-hint silences the missing file warning', r.returncode == 0 and 'not found' not in r.stderr, r)

    # the same with -c, and through -E: the object / the preprocessed text carry where the including file's folder has the file,
    # so a later link from another folder converts that file, not one in the current folder
    r = sh([v32cc, '-c', 'demos/missing.c', '-o', 'obj4/m.v32o', '-Wno-rom-hint'])
    obj = open(os.path.join(lay, 'obj4', 'm.v32o'), errors='replace').read() if r.returncode == 0 else ''
    check('-c: the object records the folder of the including file for a missing #texture / #sound',
          'texture nothere.png\nfrom ' in obj and '/demos/nothere.png\n' in obj and '/demos/gone/snd.wav\n' in obj, r)
    r = sh([v32cc, '-E', 'demos/missing.c', '-o', 'obj4/m.i', '-Wno-rom-hint'])
    pre = open(os.path.join(lay, 'obj4', 'm.i')).read() if r.returncode == 0 else ''
    check('-E: the #pragma v32cc texture / sound lines carry the place as a second string',
          '#pragma v32cc texture "nothere.png" "' in pre and '/demos/nothere.png"' in pre, r)
    r = sh([v32cc, '-c', 'obj4/m.i', '-o', 'obj4/m2.v32o'])
    obj = open(os.path.join(lay, 'obj4', 'm2.v32o'), errors='replace').read() if r.returncode == 0 else ''
    check('-E then -c: the object has the same place', 'texture nothere.png\nfrom ' in obj and '/demos/gone/snd.wav\n' in obj, r)
    os.makedirs(os.path.join(lay, 'other'), exist_ok=True)
    scripts = {}
    for label, args, cwd in (('whole', ['demos/missing.c', '-o', 'obj4/w.asm', '--rom-xml', 'obj4/w.xml', '--build-script-dir=obj4'], lay),
                             ('linked', ['../obj4/m.v32o', '-o', '../obj5/l.asm', '--rom-xml', '../obj5/l.xml', '--build-script-dir=../obj5'],
                              os.path.join(lay, 'other'))):
        r = subprocess.run([v32cc, *args, '-Wno-rom-hint'], cwd=cwd, capture_output=True, text=True)
        d = 'obj4' if label == 'whole' else 'obj5'
        scripts[label] = open(os.path.join(lay, d, 'Make.sh')).read() if r.returncode == 0 else ''
    check('-c, then the link from another folder: the script converts from the including file\'s folder, as the whole-program build does',
          '"$TEXCONV" ../demos/nothere.png' in scripts['whole'] and '"$SNDCONV" ../demos/gone/snd.wav' in scripts['whole']
          and '"$TEXCONV" ../demos/nothere.png' in scripts['linked'] and '"$SNDCONV" ../demos/gone/snd.wav' in scripts['linked'], r)

    # --assembler=assemble without --standard
    r = sh([v32cc, 'src/main.c', '-o', 'obj3/a.asm', '--rom-xml', 'obj3/a.xml', '--assembler=assemble', '--build-script-dir=demos'])
    check('--assembler=assemble without --standard warns (build-script)',
          r.returncode == 0 and 'stock assembler' in r.stderr and 'add --standard' in r.stderr and '[-Wbuild-script]' in r.stderr, r)
    env2 = dict(env, V32CC_ASSEMBLER='/opt/tools/assemble.exe')
    r = subprocess.run([v32cc, 'src/main.c', '-o', 'obj3/a.asm', '--rom-xml', 'obj3/a.xml', '--build-script-dir=demos'],
                       cwd=lay, capture_output=True, text=True, env=env2)
    check('V32CC_ASSEMBLER=.../assemble.exe without --standard warns', r.returncode == 0 and 'stock assembler' in r.stderr, r)
    r = sh([v32cc, 'src/main.c', '--standard', '-o', 'obj3/a.asm', '--rom-xml', 'obj3/a.xml', '--assembler=assemble', '--build-script-dir=demos'])
    check('--assembler=assemble with --standard: no warning', r.returncode == 0 and 'stock assembler' not in r.stderr, r)
    r = sh([v32cc, 'src/main.c', '-o', 'obj3/a.asm', '--rom-xml', 'obj3/a.xml', '--build-script-dir=demos'])
    check('the default assembler: no warning', r.returncode == 0 and 'stock assembler' not in r.stderr, r)

    # #version without a dot
    for ver, warns in (('3', True), ('3.1', False)):
        with open(os.path.join(lay, 'ver.c'), 'w') as f:
            f.write('#version %s\nint main(void) { return 0; }\n' % ver)
        r = sh([v32cc, 'ver.c', '-o', 'ver.asm'])
        check('#version %s: %s' % (ver, 'warns (rom-hint)' if warns else 'no warning'),
              r.returncode == 0 and (('#version "3" has no \'.\'' in r.stderr and '[-Wrom-hint]' in r.stderr) == warns), r)

    # ---- other media through MEDIAtoVIRCON, the messages shared by the community tools, --title-opt
    med = os.path.join(work, 'med')
    os.makedirs(med)
    for name in ('a.png', 'a.jpg', 's.wav', 's.mp3'):
        with open(os.path.join(med, name), 'w') as f:
            f.write('x')
    with open(os.path.join(med, 'm.c'), 'w') as f:
        f.write('#texture A "a.png"\n#texture J "a.jpg"\n#sound W "s.wav"\n#sound M "s.mp3"\nint main(void) { return 0; }\n')
    r = sh([v32cc, 'm.c', '-o', 'm.asm', '--rom-xml', 'm.xml', '--build-scripts=sh,bat,make', '--build-script-dir', '.',
            '--title-opt=My Opt'], med)
    x = open(os.path.join(med, 'm.xml')).read() if r.returncode == 0 else ''
    check('a.png and a.jpg get different names in the definition',
          '"a.vtex"' in x and '"a_2.vtex"' in x and '"s.vsnd"' in x and '"s_2.vsnd"' in x, r)
    check('--title-opt: the title of the Opt definition', 'title="My Opt"' in open(os.path.join(med, 'mOpt.xml')).read(), r)
    r = sh([v32cc, 'm.c', '-o', 'm.asm', '--rom-xml', 'm.xml', '--build-scripts=zsh'], med)
    check('--build-scripts=zsh is refused', r.returncode != 0 and "unknown build script format 'zsh' (use sh, bat and/or make)" in r.stderr, r)
    note = 'note: v32opt not used -- skipping the optimized (Opt) build'
    failed = 'warning: v32opt failed -- skipping the optimized (Opt) build'
    missing = 'ERROR: nosuchconv is needed to convert media other than PNG and WAV, but was not found in PATH'
    bat = open(os.path.join(med, 'Make.bat'), newline='').read()
    check('Make.bat: the note, MEDIAtoVIRCON for the .jpg',
          'echo note: v32opt not used -- skipping the optimized ^(Opt^) build\r\n' in bat and '"%MEDIACONV%" a.jpg -o a_2.vtex' in bat, r)

    def build(cmd, **extra):
        return subprocess.run(cmd, cwd=med, capture_output=True, text=True, env=dict(env, **extra))

    tools = [['./Make.sh']] + ([['make']] if shutil.which('make') else [])
    for tool in tools:
        name = 'Make.sh' if tool[0] != 'make' else 'make'
        if name == 'make':
            build(['make', 'clean'])
        r = build(tool)
        check(name + ': .jpg and .mp3 are converted by MEDIAtoVIRCON, .png and .wav are not',
              r.returncode == 0 and 'MEDIAtoVIRCON a.jpg -o a_2.vtex' in r.stdout and 'MEDIAtoVIRCON s.mp3 -o s_2.vsnd' in r.stdout
              and 'MEDIAtoVIRCON a.png' not in r.stdout and exists_in(med, 'bin/m.v32', 'bin/mOpt.v32'), r)
        r = build(tool, NO_OPT='1')
        check(name + ' NO_OPT=1: the note, no Opt cartridge', r.returncode == 0 and note in r.stdout.splitlines()
              and not os.path.exists(os.path.join(med, 'bin', 'mOpt.v32')), r)
        if name == 'make':
            build(['make', 'clean'])
        r = build(tool, OPTFAIL='1')
        check(name + ': a failing v32opt is a warning', r.returncode == 0 and failed in r.stdout.splitlines()
              and exists_in(med, 'bin/m.v32') and not os.path.exists(os.path.join(med, 'bin', 'mOpt.v32')), r)
        if name == 'make':
            build(['make', 'clean'])
        r = build(tool, MEDIACONV='nosuchconv')
        check(name + ': a missing MEDIAtoVIRCON is reported', r.returncode != 0 and missing in r.stdout + r.stderr, r)
    # the run that writes the Makefile writes no dependency file: the first make must still learn the headers
    if shutil.which('make'):
        dm = os.path.join(work, 'depmk')
        os.makedirs(dm)

        def put(name, text):
            with open(os.path.join(dm, name), 'w') as f:
                f.write(text)

        def mk(cmd=('make',)):
            return subprocess.run(list(cmd), cwd=dm, capture_output=True, text=True, env=dict(env, NO_OPT='1'))

        put('d.h', '#define D 1\n')
        put('d.c', '#include "d.h"\nint main(void) { return D - 1; }\n')
        r = sh([v32cc, 'd.c', '-o', 'd.asm', '--rom-xml', 'd.xml', '--build-scripts=sh,make'], dm)
        r = mk()
        check('the first make after generating compiles', r.returncode == 0 and '-MF d.d' in r.stdout, r)
        r = mk()
        check('a second make does not compile', r.returncode == 0 and '-MF d.d' not in r.stdout, r)
        time.sleep(1)
        os.utime(os.path.join(dm, 'd.h'))
        r = mk()
        check('make: a header touched after the first make', r.returncode == 0 and '-MF d.d' in r.stdout, r)
        time.sleep(1)
        put('e.h', '#define E 0\n')
        put('d.c', '#include "d.h"\n#include "e.h"\nint main(void) { return D - 1 + E; }\n')
        mk(['./Make.sh'])
        mk()
        time.sleep(1)
        os.utime(os.path.join(dm, 'e.h'))
        r = mk()
        check('make after Make.sh: a new header', r.returncode == 0 and '-MF d.d' in r.stdout, r)
        mk(['make', 'clean'])
        check('make clean removes the dependency file and its stamp',
              not os.path.exists(os.path.join(dm, 'd.d')) and not os.path.exists(os.path.join(dm, 'd.d.made')), r)
    sys.exit(1 if bad else 0)

main()
