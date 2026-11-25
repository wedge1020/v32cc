#!/usr/bin/env python3
"""realcheck: v32cc against the stock Vircon32 C compiler, on the stock compiler's own test programs.

usage: realcheck.py [--cs DIR] [--no-clone] [--vrun PATH] [--expect FILE] [--update] V32CC WORKDIR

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
    ../v32sim, ../v32sim-project), both programs are run as BIOSes and the first NWORDS (default 48) RAM words and
    the final status are compared.

Each test gets one outcome:
  same          both compile, and (with a runner) the runs agree
  differs       both compile, the runs disagree
  both-reject   neither compiles it (the diagnostics may differ)
  v32cc-rejects only the stock compiler takes it
  stock-rejects only v32cc takes it
  asm-fail      a compiler's output was refused by the stock assembler (always a failure)
Without a runner `same` and `differs` cannot be told apart: both count as `same`.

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
    homes = [os.environ.get('V32SIM_HOME'), os.path.join(os.path.dirname(TREE), 'v32sim'),
             os.path.join(os.path.dirname(TREE), 'v32sim-project')]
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


def main():
    ap = argparse.ArgumentParser(description='v32cc against the stock compiler, on its own tests')
    ap.add_argument('v32cc')
    ap.add_argument('work')
    ap.add_argument('--cs')
    ap.add_argument('--no-clone', action='store_true')
    ap.add_argument('--vrun')
    ap.add_argument('--expect', default=os.path.join(HERE, 'realcheck_expect.txt'))
    ap.add_argument('--update', action='store_true', help='rewrite the expectations with this run\'s outcomes')
    args = ap.parse_args()

    work = os.path.abspath(args.work)
    os.makedirs(work, exist_ok=True)
    cs = find_cs(args, work)
    stock = build_stock(cs, work)
    vrun = find_vrun(args)
    vrun = os.path.abspath(vrun) if vrun else None
    nwords = int(os.environ.get('NWORDS', '48'))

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
