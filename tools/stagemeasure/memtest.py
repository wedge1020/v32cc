#!/usr/bin/env python3
"""memtest.py -- the stages must fit the memory a v32nix process slot gives them (docs/MEMORY.md).

usage: memtest.py <v32cc tree, built (make stages)> <v32nix tree, or - for none> <v32as> <vrun> <workdir>

Each case is run on the console (in vrun, no OS) with the heap cut to a budget, in words, with `v32_set_heap`: an
allocation beyond it fails and the stage stops, so passing means the stage really worked inside the budget.  v32cpp's
output must still equal the host's.  The budgets are the targets of the memory proposal where they are met, and where they
are not yet, the figure measured at the time with a little room (listed as "goal" so that they are not forgotten).

                                    v32cpp   v32cc1     proposal's target
  hello world                        32 K      32 K      cc1 20 K  (goal)
  a Molay program (user/sh.c)        70 K      90 K      cc1 60 K  (goal)
  src/fs.c (the kernel's, 50 KB)     90 K     200 K      cpp 100 K, cc1 200-250 K
Cases that need the v32nix tree (sh.c, fs.c) are skipped without it."""
import os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CC, NIX, V32AS, VRUN, WORK = sys.argv[1:6]

# (cases, v32cpp budget, v32cc1 budget)
BUDGETS = [
    (['hello'],      32000,  32000),
    (['user_sh.c'],  70000,  90000),
    (['src_fs.c'],   90000, 200000),
]

def main():
    failed = 0
    for cases, l1, l2 in BUDGETS:
        if NIX == '-' and cases != ['hello']:
            print('memtest: skipped %s (needs the v32nix tree)' % ', '.join(cases))
            continue
        env = dict(os.environ, EXPECT='1', LIMIT1=str(l1), LIMIT2=str(l2))
        print('memtest: %s with %d words for v32cpp, %d for v32cc1' % (', '.join(cases), l1, l2))
        sys.stdout.flush()
        r = subprocess.run([sys.executable, os.path.join(HERE, 'measure.py'), CC, NIX, V32AS, VRUN, WORK, *cases], env=env)
        print('memtest: %s %s' % (', '.join(cases), 'ok' if r.returncode == 0 else 'FAILED'))
        failed += r.returncode != 0
    print('memtest: %s' % ('FAILED' if failed else 'passed'))
    return 1 if failed else 0

sys.exit(main())
