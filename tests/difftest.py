#!/usr/bin/env python3
"""Differential test: compile each C file with the stock `compile` and with
v32cc, run both on vrun, compare the first N RAM words and the status.

usage: difftest.py <stock-bin-dir> <vrun> <v32cc> <workdir> files...
"""
import os, subprocess, sys, shutil, re

def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=120, **kw)

def build(compiler_cmd, asm_tool, src, work, tag, vrun, nwords):
    asm = os.path.join(work, tag + '.asm')
    vbin = os.path.join(work, tag + '.vbin')
    r = run(compiler_cmd + ['-b', src, '-o', asm])
    if r.returncode:
        return ('COMPILE_FAIL', (r.stdout + r.stderr).strip()[:400])
    r = run([asm_tool, '-b', asm, '-o', vbin])
    if r.returncode:
        return ('ASM_FAIL', (r.stdout + r.stderr).strip()[:400])
    r = run([vrun, vbin, '-d', str(nwords)])
    return ('OK', r.stdout.strip())

def main():
    stock, vrun, v32cc, work = sys.argv[1:5]
    files = sys.argv[5:]
    nwords = int(os.environ.get('NWORDS', '48'))
    os.makedirs(work, exist_ok=True)
    npass = nfail = nskip = 0
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        text = open(f, errors='replace').read()
        src = os.path.join(work, name + '.c')
        if 'error_handler' not in text:
            text += '\nvoid error_handler(void){}\n'
        open(src, 'w').write(text)
        s = build([os.path.join(stock, 'compile')], os.path.join(stock, 'assemble'), src, work, name + '.stock', vrun, nwords)
        if s[0] != 'OK':
            print(f'SKIP  {name}: stock {s[0]}')
            nskip += 1
            continue
        m = build([v32cc, '--standard', '--keep-data', '--data-base', '0'], os.path.join(stock, 'assemble'), src, work, name + '.v32cc', vrun, nwords)
        if m == s:
            print(f'PASS  {name}')
            npass += 1
        else:
            print(f'FAIL  {name}: ' + (m[0] if m[0] != 'OK' else 'output differs'))
            if m[0] != 'OK':
                print('      ' + m[1].replace('\n', '\n      '))
            nfail += 1
    print(f'--- {npass} passed, {nfail} failed, {nskip} skipped')
    sys.exit(1 if nfail else 0)

main()
