#!/usr/bin/env python3
"""realcheck: v32cc against the stock Vircon32 C compiler, on the stock compiler's own test programs.

usage: realcheck.py [--cs DIR] [--no-clone] [--vrun PATH] [--expect FILE] [--update] [--corpus] V32CC WORKDIR

Finds a ComputerSoftware checkout (https://github.com/vircon32/ComputerSoftware):
  --cs DIR, else $CS, else ../ComputerSoftware or ../ComputerSoftware.git beside the v32cc tree, else
  WORKDIR/ComputerSoftware (cloned there with `git clone --depth 1` unless --no-clone).
Builds its `compile` and `assemble` into WORKDIR/stock-bin with g++ (C++17; tests/shim/SDL.h stands in for SDL, so
no SDL is needed; Linux and macOS). Then, for every DevelopmentTools/CCompiler/Tests/*.c (compiled where they are,
in a copy of the directory, so their includes and embedded files resolve):

  * the stock `compile` and v32cc run as the stock compiler: v32cc through a link named `compile`, which is
    v32cc's drop-in mode (stock assembly syntax, the stock data layout, stock -c), with the stock command line
    `compile -b FILE.c -o FILE.asm`; both outputs are assembled by the stock `assemble`;
  * when a runner is given (--vrun, $VRUN, or v32sim's tools/oracle/bin/vrun found through $V32SIM_HOME,
    ../v32sim, ../v32sim-project), both programs are run as BIOSes and the first NWORDS (default 80) RAM words and
    the final status are compared.

Each test gets one outcome:
  same          both compile, and (with a runner) the runs agree
  differs       both compile, the runs disagree
  both-reject   neither compiles it (the diagnostics may differ)
  v32cc-rejects only the stock compiler takes it
  stock-rejects only v32cc takes it
  asm-fail      a compiler's output was refused by the stock assembler (always a failure)
Without a runner `same` and `differs` cannot be told apart: both count as `same`.

The programs in tests/stockdialect/ (probes of the drop-in mode's semantics: division, shifts, float constants, escapes,
NULL, ...) are run the same way, after the stock tests; they must all be `same`.

--corpus (make realcheck CORPUS=1) also replays real projects built with the stock compiler: it clones (or reuses, in
WORKDIR/corpus) vircon32/ConsoleSoftware and vircon32/CommunityContent, builds the stock tiled2vircon, and for every
`compile ...` line of their Make.sh / Make.bat runs the script's tiled2vircon lines, then compiles with the stock compiler
and with v32cc as `compile`, assembles both with the stock assembler and, with the runner (v32orun beside vrun), runs
both cartridge programs for FRAMES (default 240) frames and compares the GPU and SPU commands they issue. It fails when
the stock compiler accepts a program that v32cc refuses, or when the two programs' commands differ.

tests/realcheck_expect.txt holds the expected outcome of every test, with the reason for each one that is not
`same`. The check fails when a test's outcome is not the expected one (a regression, or an improvement to record
with --update); a test the file does not know (a newer checkout) is reported, not failed.
"""
import argparse, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
TREE = os.path.dirname(HERE)
STOCK_FILES = ['CNodes', 'CTokens', 'CheckBinaryOperations', 'CheckNodes', 'CheckUnaryOperations',
               'CompilerInfrastructure', 'DataTypes', 'DebugInfo', 'EmitBinaryOperationNodes', 'EmitExpressionNodes',
               'EmitNonExpressionNodes', 'EmitUnaryOperationNodes', 'Globals', 'Main', 'MemoryPlacement', 'Operators',
               'RegisterAllocation', 'SourceLocation', 'StaticValue', 'VirconCAnalyzer', 'VirconCEmitter',
               'VirconCLexer', 'VirconCParser', 'VirconCPreprocessor']    # as DevelopmentTools/CMakeLists.txt


def run(cmd, timeout=120, **kw):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, **kw)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(cmd, 124, '', 'timed out')


def find_cs(args, work):
    cands = [args.cs, os.environ.get('CS')]
    parent = os.path.dirname(TREE)
    cands += [os.path.join(parent, 'ComputerSoftware'), os.path.join(parent, 'ComputerSoftware.git')]
    for c in cands:
        if c and os.path.isdir(os.path.join(c, 'DevelopmentTools', 'CCompiler')):
            return os.path.abspath(c)
    dest = os.path.join(work, 'ComputerSoftware')
    if os.path.isdir(os.path.join(dest, 'DevelopmentTools', 'CCompiler')):
        return dest
    if args.no_clone:
        sys.exit('realcheck: no ComputerSoftware checkout found (give --cs DIR, set CS=, or allow the clone)')
    print('realcheck: cloning https://github.com/vircon32/ComputerSoftware ...', flush=True)
    r = run(['git', 'clone', '--depth', '1', 'https://github.com/vircon32/ComputerSoftware', dest], timeout=900)
    if r.returncode:
        sys.exit('realcheck: git clone failed:\n' + r.stderr)
    return dest


def build_stock(cs, work):
    out = os.path.join(work, 'stock-bin')
    os.makedirs(out, exist_ok=True)
    dt = os.path.join(cs, 'DevelopmentTools')
    stamp = os.path.join(out, '.built-from')
    if os.path.exists(stamp) and open(stamp).read() == cs and all(
            os.path.exists(os.path.join(out, t)) for t in ('compile', 'assemble')):
        return out
    cxx = os.environ.get('CXX', 'g++')
    flags = ['-O2', '-std=c++17', '-w', '-I' + os.path.join(HERE, 'shim'), '-I' + dt, '-I' + cs,
             '-I' + os.path.join(dt, 'DevToolsInfrastructure'), '-I' + os.path.join(cs, 'VirconDefinitions')]
    infra = sorted(os.path.join(dt, 'DevToolsInfrastructure', f)
                   for f in os.listdir(os.path.join(dt, 'DevToolsInfrastructure')) if f.endswith('.cpp'))
    ccomp = [os.path.join(dt, 'CCompiler', f + '.cpp') for f in STOCK_FILES]
    asm = sorted(os.path.join(dt, 'Assembler', f) for f in os.listdir(os.path.join(dt, 'Assembler')) if f.endswith('.cpp'))
    for name, srcs, inc in (('compile', ccomp, 'CCompiler'), ('assemble', asm, 'Assembler')):
        print(f'realcheck: building the stock {name} ...', flush=True)
        r = run([cxx] + flags + ['-I' + os.path.join(dt, inc)] + srcs + infra + ['-o', os.path.join(out, name)], timeout=900)
        if r.returncode:
            sys.exit(f'realcheck: building the stock {name} failed:\n' + r.stderr[-3000:])
    inc = os.path.join(dt, 'Data', 'include')
    if os.path.isdir(inc):                  # the stock compiler looks for include/ beside itself
        shutil.rmtree(os.path.join(out, 'include'), ignore_errors=True)
        shutil.copytree(inc, os.path.join(out, 'include'))
    open(stamp, 'w').write(cs)
    return out


def find_vrun(args):
    if args.vrun:
        return args.vrun
    c = os.environ.get('VRUN')
    if c and (os.access(c, os.X_OK) or shutil.which(c)):
        return shutil.which(c) or c
    homes = [os.environ.get('V32SIM_HOME')] + [os.path.join(os.path.dirname(TREE), d)
                                               for d in ('v32sim', 'v32sim.git', 'v32sim-project')]
    for h in homes:
        if h and os.access(os.path.join(h, 'tools', 'oracle', 'bin', 'vrun'), os.X_OK):
            return os.path.join(h, 'tools', 'oracle', 'bin', 'vrun')
    return None


def build_one(compiler, assemble, src, tag, vrun, nwords, cwd):
    asm, vbin = tag + '.asm', tag + '.vbin'
    r = run([compiler, '-b', src, '-o', asm], cwd=cwd)
    if r.returncode:
        return 'reject', (r.stdout + r.stderr).strip()
    r = run([assemble, '-b', asm, '-o', vbin], cwd=cwd)
    if r.returncode:
        return 'asm-fail', (r.stdout + r.stderr).strip()
    if not vrun:
        return 'ok', ''
    r = run([vrun, vbin, '-d', str(nwords)], cwd=cwd)
    return 'ok', r.stdout.strip()


def load_expect(path):
    exp = {}
    if os.path.exists(path):
        for line in open(path):
            line = line.split('#', 1)
            reason = line[1].strip() if len(line) > 1 else ''
            f = line[0].split()
            if len(f) >= 2:
                exp[f[0]] = (f[1], reason)
    return exp


CORPUS_REPOS = ('vircon32/ConsoleSoftware', 'vircon32/CommunityContent')


def corpus_check(work, cs, stock, dropin, vrun):
    """Replay the corpus' build scripts (see the module comment).  Returns the number of failures."""
    import re
    root_dir = os.path.join(work, 'corpus')
    os.makedirs(root_dir, exist_ok=True)
    for repo in CORPUS_REPOS:
        dest = os.path.join(root_dir, repo.split('/')[1])
        if not os.path.isdir(dest):
            print(f'realcheck: cloning https://github.com/{repo} ...', flush=True)
            r = run(['git', 'clone', '--depth', '1', f'https://github.com/{repo}', dest], timeout=1800)
            if r.returncode:
                print(f'realcheck: cloning {repo} failed (skipped):\n' + r.stderr[-500:])
    t2v = os.path.join(stock, 'tiled2vircon')
    if not os.path.exists(t2v):
        dt = os.path.join(cs, 'DevelopmentTools')
        srcs = [os.path.join(dt, 'Tiled2Vircon', f) for f in os.listdir(os.path.join(dt, 'Tiled2Vircon')) if f.endswith('.cpp')]
        srcs += [os.path.join(dt, 'DevToolsInfrastructure', f) for f in os.listdir(os.path.join(dt, 'DevToolsInfrastructure'))
                 if f.endswith('.cpp')]
        srcs += [os.path.join(dt, 'ExternalLibraries', 'tinyxml2', 'tinyxml2.cpp')]
        print('realcheck: building the stock tiled2vircon ...', flush=True)
        r = run([os.environ.get('CXX', 'g++'), '-O2', '-std=c++17', '-w', '-I' + os.path.join(HERE, 'shim'), '-I' + dt,
                 '-I' + cs, '-I' + os.path.join(dt, 'DevToolsInfrastructure'),
                 '-I' + os.path.join(dt, 'ExternalLibraries', 'tinyxml2')] + srcs + ['-o', t2v], timeout=900)
        if r.returncode:
            print('realcheck: building tiled2vircon failed (projects with tile maps will not compile):\n' + r.stderr[-800:])
    orun = os.path.join(os.path.dirname(vrun), 'v32orun') if vrun else None
    if orun and not os.access(orun, os.X_OK):
        orun = None
    frames = os.environ.get('FRAMES', '240')
    out = os.path.join(work, 'corpus-out')
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    cmd_re = lambda tool: re.compile(r'^(?:@?call\s+)?"?(?:[^"\s]*[\\/])?' + tool +
                                     r'(?:\.exe)?"?\s+(.*?)(\s*\|\|.*|\s*if\s+%?errorlevel.*|\s*>.*)?$', re.I)
    compile_re, t2v_re = cmd_re('compile'), cmd_re('tiled2vircon')
    seen, counts, bad = set(), {}, 0
    for root, dirs, files in sorted(os.walk(root_dir, followlinks=True)):
        dirs[:] = sorted(d for d in dirs if d != '.git')
        for f in sorted(files):
            if f.lower() not in ('make.sh', 'make.bat'):
                continue
            lines = [l.strip() for l in open(os.path.join(root, f), errors='replace')]
            lines = [l for l in lines if not l.startswith(('#', 'rem ', 'REM ', '::'))]
            for line in lines:
                m = t2v_re.match(line)
                if m and os.path.exists(t2v):
                    targs = [a.strip('"') for a in m.group(1).replace('\\', '/').split()]
                    for k, a in enumerate(targs):
                        if a == '-o' and k + 1 < len(targs):
                            os.makedirs(os.path.join(root, os.path.dirname(targs[k + 1]) or '.'), exist_ok=True)
                    run([t2v] + targs, cwd=root)
            for line in lines:
                m = compile_re.match(line)
                if not m:
                    continue
                args = [a.strip('"') for a in m.group(1).replace('\\', '/').split()]
                if not any(a.endswith('.c') for a in args) or (root, ' '.join(args)) in seen:
                    continue
                seen.add((root, ' '.join(args)))
                oargs, k = [], 0
                while k < len(args):
                    if args[k] == '-o':
                        k += 2
                        continue
                    oargs.append(args[k])
                    k += 1
                rel = os.path.relpath(root, root_dir)
                tag = re.sub(r'[^A-Za-z0-9]+', '_', rel + '_' + next(a for a in args if a.endswith('.c')))
                bios = '-b' in args
                res = {}
                for who, comp in (('stock', os.path.join(stock, 'compile')), ('v32cc', dropin)):
                    asm = os.path.join(out, tag + '.' + who + '.asm')
                    r = run([comp] + oargs + ['-o', asm], cwd=root)
                    if r.returncode:
                        res[who] = ('reject', (r.stdout + r.stderr).strip())
                        continue
                    a = run([os.path.join(stock, 'assemble')] + (['-b'] if bios else []) + [asm, '-o', asm[:-4] + '.vbin'],
                            cwd=root)
                    if a.returncode:
                        res[who] = ('asm-fail', (a.stdout + a.stderr).strip())
                        continue
                    trace = None
                    if orun and not bios:
                        g = run([orun, '-f', frames, '-g', '-s', '-q', '--fixed-time', '--no-memcard', asm[:-4] + '.vbin'],
                                cwd=root, timeout=600)
                        # the commands drawn and played, in order: not the frame they fall in (the two compilers'
                        # code takes different times) nor the final STATUS / REGS lines
                        trace = [re.sub(r'^F\d+ ', '', l) for l in g.stdout.split('\n') if re.match(r'^F\d+ (GPU|SPU) ', l)]
                    res[who] = ('ok', trace)
                s_, v_ = res['stock'], res['v32cc']
                if s_[0] != 'ok':
                    outcome = 'stock-rejects' if v_[0] == 'ok' else 'both-reject'
                    tag_ = 'ok  '
                elif v_[0] != 'ok':
                    outcome, tag_ = 'v32cc-' + v_[0], 'FAIL'
                elif s_[1] is None:
                    outcome, tag_ = 'same', 'ok  '
                else:
                    n = min(len(s_[1]), len(v_[1]))
                    outcome = 'same' if s_[1][:n] == v_[1][:n] else 'differs'
                    tag_ = 'ok  ' if outcome == 'same' else 'FAIL'
                counts[outcome] = counts.get(outcome, 0) + 1
                if tag_ == 'FAIL':
                    bad += 1
                    print(f'FAIL  {rel}: compile {" ".join(args)}  -> {outcome}')
                    if v_[0] != 'ok':
                        print('      ' + v_[1][-600:].replace('\n', '\n      '))
                    else:
                        k = next(i for i in range(n) if s_[1][i] != v_[1][i])
                        print(f'      first difference, command {k}:\n      stock: {s_[1][k][:200]}\n      v32cc: {v_[1][k][:200]}')
    print('--- corpus: ' + ', '.join(f'{n} {o}' for o, n in sorted(counts.items())) +
          f'; {bad} failures' + ('' if orun else ' (no runner: compile and assemble only)'))
    return bad


def main():
    ap = argparse.ArgumentParser(description='v32cc against the stock compiler, on its own tests')
    ap.add_argument('v32cc')
    ap.add_argument('work')
    ap.add_argument('--cs')
    ap.add_argument('--no-clone', action='store_true')
    ap.add_argument('--vrun')
    ap.add_argument('--expect', default=os.path.join(HERE, 'realcheck_expect.txt'))
    ap.add_argument('--update', action='store_true', help='rewrite the expectations with this run\'s outcomes')
    ap.add_argument('--corpus', action='store_true', help='also replay ConsoleSoftware and CommunityContent (cloned)')
    args = ap.parse_args()

    work = os.path.abspath(args.work)
    os.makedirs(work, exist_ok=True)
    cs = find_cs(args, work)
    stock = build_stock(cs, work)
    vrun = find_vrun(args)
    vrun = os.path.abspath(vrun) if vrun else None
    nwords = int(os.environ.get('NWORDS', '80'))

    # v32cc in its drop-in mode: a link (or copy) named `compile`, beside its own headers and libraries
    v32cc = os.path.abspath(args.v32cc)
    dropin_dir = os.path.join(work, 'dropin')
    os.makedirs(dropin_dir, exist_ok=True)
    dropin = os.path.join(dropin_dir, 'compile')
    if os.path.lexists(dropin):
        os.remove(dropin)
    os.symlink(v32cc, dropin)

    tests = os.path.join(work, 'Tests')
    shutil.rmtree(tests, ignore_errors=True)
    shutil.copytree(os.path.join(cs, 'DevelopmentTools', 'CCompiler', 'Tests'), tests)
    probes = sorted(f for f in os.listdir(os.path.join(HERE, 'stockdialect')) if f.endswith('.c'))
    for f in probes:                        # the drop-in mode's semantics probes, run like the stock tests
        shutil.copy(os.path.join(HERE, 'stockdialect', f), os.path.join(tests, 'probe_' + f))
    rev = run(['git', '-C', cs, 'rev-parse', '--short', 'HEAD'])
    print(f'realcheck: ComputerSoftware {cs}' + (f' ({rev.stdout.strip()})' if rev.returncode == 0 else ''))
    print(f'realcheck: runner: {vrun or "none (compile and assemble only)"}')

    exp = load_expect(args.expect)
    results = {}
    nbad = nnew = 0
    for f in sorted(os.listdir(tests)):
        if not f.endswith('.c'):
            continue
        name = f[:-2]
        src = os.path.join(tests, f)
        text = open(src, errors='replace').read()
        if 'error_handler' not in text:     # both are built as BIOSes (-b), which need one
            open(src, 'a').write('\nvoid error_handler(void){}\n')
        s = build_one(os.path.join(stock, 'compile'), os.path.join(stock, 'assemble'), f, name + '.stock', vrun, nwords, tests)
        m = build_one(dropin, os.path.join(stock, 'assemble'), f, name + '.v32cc', vrun, nwords, tests)
        if 'asm-fail' in (s[0], m[0]):
            out, detail = 'asm-fail', (s[1] if s[0] == 'asm-fail' else m[1])
        elif s[0] == 'reject' and m[0] == 'reject':
            out, detail = 'both-reject', ''
        elif s[0] == 'reject':
            out, detail = 'stock-rejects', s[1]
        elif m[0] == 'reject':
            out, detail = 'v32cc-rejects', m[1]
        else:
            out, detail = ('same', '') if s[1] == m[1] else ('differs', '')
        results[name] = out
        want = exp.get(name)
        if not vrun and want and want[0] == 'differs':
            want = ('same', want[1])        # cannot be seen without a runner
        if want is None:
            tag, nnew = 'NEW ', nnew + 1
        elif want[0] == out and out != 'asm-fail':
            tag = 'ok  '
        else:
            tag, nbad = 'FAIL', nbad + 1
        line = f'{tag}  {name:24} {out}'
        if want and want[0] != out:
            line += f'  (expected {want[0]})'
        elif want and want[1] and out != 'same':
            line += f'  # {want[1]}'
        print(line)
        if tag != 'ok  ' and detail:
            print('      ' + detail[:400].replace('\n', '\n      '))

    counts = {}
    for o in results.values():
        counts[o] = counts.get(o, 0) + 1
    print('--- ' + ', '.join(f'{n} {o}' for o, n in sorted(counts.items())) +
          f'; {nbad} unexpected, {nnew} not in {os.path.basename(args.expect)}')
    if args.corpus:
        nbad += corpus_check(work, cs, stock, dropin, vrun)
    if args.update:
        with open(args.expect, 'w') as fp:
            fp.write('# realcheck expectations: TEST OUTCOME  # reason (tests/realcheck.py; --update rewrites it)\n')
            for name in sorted(results):
                reason = exp.get(name, ('', ''))[1]
                fp.write(f'{name:24} {results[name]:14}' + (f'# {reason}' if reason else '') + '\n')
        print(f'realcheck: wrote {args.expect}')
        return 0
    return 1 if nbad else 0


sys.exit(main())
