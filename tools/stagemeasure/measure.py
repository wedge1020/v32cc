#!/usr/bin/env python3
"""Run v32cpp and v32cc1 on the console (in vrun, with no OS) and report their heap use in WORDS (docs/HOSTED.md, "Measured on the console").
usage: measure.py <v32cc tree, built, with bin/v32cpp bin/v32cc1> <v32nix tree, or - for none> <v32as> <vrun> <workdir> [case ...]
needs: make stages in the v32cc tree; vrun = v32cc tools/build-vrun.sh; harness.c (next to this file) records the heap high-water at exit.

environment:
  LIMIT1, LIMIT2   the heap, in words, that v32cpp / v32cc1 get (memtest.py; default: all of it)
  EXPECT=1         exit 1 unless every run finished (done, status 0, no trap) and v32cpp's output equals the host's
  JOBS             runs in parallel (default 4)"""
import os, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
CC, NIX, V32AS, VRUN, WORK = [os.path.abspath(a) if a != '-' else None for a in sys.argv[1:6]]
HERE = os.path.dirname(os.path.abspath(__file__))
V32CC = os.path.join(CC, 'bin/v32cc')

def run(cmd, **kw): return subprocess.run(cmd, capture_output=True, text=True, **kw)

def cstr(data):
    out = []
    for ch in data:
        if ch == '\n': out.append('\\n')
        elif ch == '\t': out.append('\\t')
        elif ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '?': out.append('\\?')
        elif 32 <= ord(ch) < 127: out.append(ch)
        else: out.append('\\x%02x' % ord(ch)); out.append('""')
    return '"' + ''.join(out) + '"'

def collect(root, sub, exts, prefix):
    t = {}
    d = os.path.join(root, sub)
    if not os.path.isdir(d): return t
    for f in os.listdir(d):
        if f.endswith(exts) and os.path.isfile(os.path.join(d, f)):
            t[prefix + sub + '/' + f] = open(os.path.join(d, f), errors='replace').read()
    return t

def build_stage(n):
    objs = []
    limit = os.environ.get(f'LIMIT{n}')
    d = os.path.join(WORK, f'stage{n}'); os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(os.path.join(CC, 'src'))):
        if not f.endswith('.c'): continue
        o = os.path.join(d, f[:-2] + '.v32o')
        extra = [f'-DV32CC_STAGE={n}'] if f == 'main.c' else []
        srcs = [os.path.join(CC, 'src', f)] + [os.path.join(CC, 'inc', h) for h in os.listdir(os.path.join(CC, 'inc')) if h.endswith('.h')]
        if os.path.isfile(o) and os.path.getmtime(o) > max(os.path.getmtime(x) for x in srcs) and os.path.getmtime(o) > os.path.getmtime(V32CC):
            objs.append(o)
            continue
        r = run([V32CC, '--hosted', '-c', '-w', *extra, '-I', os.path.join(CC, 'inc'), '-I', os.path.join(CC, 'inc/hosted'),
                 os.path.join(CC, 'src', f), '-o', o])
        if r.returncode: sys.exit(f'compile {f}: {r.stdout}{r.stderr}')
        objs.append(o)
    h = os.path.join(d, 'harness.v32o')
    r = run([V32CC, '--hosted', '-c', '-w', '-DSINK', '-DOUT_WORDS=1', *([f'-DHEAP_LIMIT={limit}'] if limit else []),
             os.path.join(HERE, 'harness.c'), '-o', h])
    if r.returncode: sys.exit(r.stderr)
    return objs, h

def job(a):
    stagen, objs, h, case, tree, args, infile, outname = a
    d = os.path.join(WORK, f'stage{stagen}', case); os.makedirs(d, exist_ok=True)
    keys = sorted(tree)
    fc = []
    for i, k in enumerate(keys): fc.append(f'static const char data{i}[] = {cstr(tree[k])};')
    fc.append(f'int selfhost_nfiles = {len(keys)};')
    fc.append('const char *selfhost_names[] = { ' + ', '.join(cstr(k) for k in keys) + ' };')
    fc.append('const char *selfhost_data[] = { ' + ', '.join(f'data{i}' for i in range(len(keys))) + ' };')
    fc.append('int selfhost_lens[] = { ' + ', '.join(str(len(tree[k])) for k in keys) + ' };')
    fc.append(f'int selfhost_nargs = {len(args)};')
    fc.append('char *selfhost_args[] = { ' + ', '.join(cstr(x) for x in args) + ', 0 };')
    fc.append(f'const char *selfhost_outname = {cstr(outname)};')
    fp = os.path.join(d, 'files.c'); open(fp, 'w').write('\n'.join(fc) + '\n')
    fo = os.path.join(d, 'files.v32o')
    r = run([V32CC, '--hosted', '-c', '-w', fp, '-o', fo])
    if r.returncode: return case, stagen, 'files.c: ' + r.stderr[:300]
    asm = os.path.join(d, 'p.asm'); vbin = os.path.join(d, 'p.vbin')
    r = run([V32CC, '--hosted', '-b', '-w', *objs, h, fo, '-o', asm])
    if r.returncode: return case, stagen, 'link: ' + r.stderr[:300]
    r = run([V32AS, '-b', asm, '-o', vbin])
    if r.returncode: return case, stagen, 'as: ' + r.stderr[:300]
    addr = {}
    for line in open(asm):
        m = re.match(r'\s*%define global_selfhost_(\w+) (\d+)', line)
        if m: addr[m.group(1)] = int(m.group(2))
    base = min(addr[k] for k in ('done', 'status', 'len', 'trap', 'hw', 'hs', 'outp'))
    top = max(addr[k] for k in ('done', 'status', 'len', 'trap', 'hw', 'hs', 'outp'))
    r = run([VRUN, vbin, '-f', '400000000', '-a', str(base), '-d', str(top - base + 1)])
    w = [int(x) for x in r.stdout.split()[:top - base + 1]]
    g = lambda k: w[addr[k] - base]
    r2 = run([VRUN, vbin, '-f', '400000000', '-a', str(addr['log']), '-d', '600'])
    log = ''.join(chr(int(x)) for x in r2.stdout.split()[:600] if 0 < int(x) < 128).strip()
    n = g('len')
    out = ''
    if n > 0:
        r3 = run([VRUN, vbin, '-f', '400000000', '-a', str(g('outp')), '-d', str(n)])
        out = ''.join(chr(int(x)) for x in r3.stdout.split()[:n])
    open(os.path.join(d, 'out.txt'), 'w').write(out)
    return case, stagen, dict(done=g('done'), status=g('status'), trap=g('trap'), outlen=n, hw=g('hw'), log=log, out=out)

def main():
    os.makedirs(WORK, exist_ok=True)
    base = {}
    base.update(collect(CC, 'inc', '.h', ''))
    base.update(collect(CC, 'inc/hosted', '.h', ''))
    base.update(collect(CC, 'inc/hosted/sys', '.h', ''))
    nix = {}
    for sub in ('inc', 'src', 'user'):
        if NIX:
            nix.update(collect(NIX, sub, ('.h', '.c'), 'nix/'))
    cases = {
      'hello':   ('inc/hosted', '/tmp/c/hello.c', {'hello.c': '#include <stdio.h>\nint main(void) { printf("hello\\n"); return 0; }\n'}, ['--hosted', '--nostdinc', '-I', 'inc', '-I', 'inc/hosted']),
    }
    cases['empty'] = (None, '/tmp/c/hello.c', {'hello.c': '\n'}, ['--nostdinc', '-I', 'inc'])      # the fixed cost of a stage
    for name in ('src/fs.c', 'src/proc.c', 'src/v32dev.c', 'user/sh.c', 'src/kernel.c'):
        if 'nix/' + name in nix:
            cases[name.replace('/', '_')] = (None, 'nix/' + name, {}, ['--nostdinc', '-I', 'inc', '-I', 'nix/inc', '-I', 'nix/src'])
    for f in ('who1.c', 'cp1.c', 'ls2.c', 'smsh.c', 'bounce.c'):
        fp = os.path.join(CC, 'examples/molay', f)
        if os.path.isfile(fp):
            nix['ex/' + f] = open(fp).read()
            cases['molay_' + f[:-2]] = (None, 'ex/' + f, {}, ['--hosted', '--nostdinc', '-I', 'inc', '-I', 'inc/hosted'])
    sel = sys.argv[6:] 
    stages = {n: build_stage(n) for n in (1, 2)}
    # host: the expanded text for stage 2, and the byte-for-byte check of stage 1
    jobs1, host_i = [], {}
    for case, (_, src, extra, flags) in cases.items():
        if sel and case not in sel: continue
        tree = dict(base); tree.update(nix)
        if extra:
            tree.update({'hello.c': extra['hello.c']}); src = 'hello.c'
        stg = os.path.join(WORK, 'host_' + case); os.makedirs(stg, exist_ok=True)
        for k, v in tree.items():
            p = os.path.join(stg, k); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'w').write(v)
        hi = os.path.join(stg, 'out.i')
        r = run([os.path.join(CC, 'bin/v32cpp'), '--null', '0', '-w', *flags, '-E', '-o', 'out.i', src], cwd=stg)
        if r.returncode: print(case, 'host v32cpp failed', r.stderr[:300]); continue
        host_i[case] = open(hi).read()
        jobs1.append((1, *stages[1], case, tree, ['v32cpp', '--stats', '--null', '0', '-w', *flags, '-E', '-o', 'out.i', src], src, 'out.i'))
    jobs2 = []
    for case, text in host_i.items():
        jobs2.append((2, *stages[2], case, {'in.i': text}, ['v32cc1', '--stats', '--null', '0', '-w', '-c', '-o', 'out.v32o', 'in.i'], 'in.i', 'out.v32o'))
    failed = 0
    with ProcessPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as pool:
        for case, stagen, res in pool.map(job, jobs1 + jobs2):
            if isinstance(res, str): print(f'{case:12} stage{stagen}: {res}'); failed += 1; continue
            same = ''
            if stagen == 1: same = ' (output == host)' if res['out'] == host_i[case] else ' (OUTPUT DIFFERS from host)'
            if not (res['done'] == 1 and res['status'] == 0 and res['trap'] == 0) or 'DIFFERS' in same: failed += 1
            print(f'{case:12} stage{stagen}: done={res["done"]} status={res["status"]} trap={res["trap"]} out={res["outlen"]} words, heap high-water {res["hw"]} words{same}')
            print('             ' + res['log'].replace('\n', '\n             '))
    return 1 if failed and os.environ.get('EXPECT') == '1' else 0


if __name__ == '__main__':
    sys.exit(main() or 0)
