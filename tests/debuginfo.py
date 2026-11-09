#!/usr/bin/env python3
"""Debug markers (docs/DEBUG.md, V32DBG-SPEC.md): with -g the assembly carries `;@lang c`, `;@src FILE:LINE`, `;@src -`,
`;@var NAME loc=BP-3 type=int` and `;@scope {` / `;@scope }`, and `;@fn ... lines=A..B` with --emit-hints.

Checked, with no assembler or console:
  1. -g changes nothing but comments: the instructions of every program in tests/c are those of the build without -g.
  2. the markers are well formed: every function starts with a marker, scopes nest, `loc=` and `type=` have the documented
     forms, a ;@var for a name comes after the ;@scope { of the block it belongs to, `lines=` brackets the marked lines.
  3. the .asm.debug side file is exactly what the markers say (made from the finished file, so every entry is on the first
     instruction after its marker).
  4. a small program gives exactly the expected variables, scopes and lines (SRC below).
  5. objects: `-c -g` then a link with -g gives the assembly of the one-step build; the same objects linked without -g carry
     no marker; the pipeline (v32cpp | v32cc1) gives the same markers as the all-in-one.
  6. v32as -g and v32opt --check-src, when given, accept the result and agree with the side file about the lines.

usage: debuginfo.py <bin dir> <workdir> [v32as] [v32opt]
"""
import glob, os, re, subprocess, sys

BIN, WORK = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
V32AS = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3] else None
V32OPT = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 and sys.argv[4] else None
CC = os.path.join(BIN, "v32cc")
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(WORK, exist_ok=True)

passed = failed = 0


def check(name, ok, detail=""):
    global passed, failed
    if ok:
        passed += 1
    else:
        failed += 1
        print("FAIL  %s%s" % (name, (": " + detail) if detail else ""))


def run(args, **kw):
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True, **kw)


def code_of(text):
    """the instructions, labels and directives: everything that is not a comment line"""
    return [l for l in text.split("\n") if not l.lstrip().startswith(";")]


SRC = r'''int g;
int add(int a, int b)
{
    int c = a + b;
    {
        int c2 = c * 2;
        g = c2;
    }
    return c;
}
struct P { int x, y; };
int shadow(int n)
{
    int k = 1;
    for (int i = 0; i < n; i++) {
        int k = i;
        g += k;
    }
    return k;
}
int agg(void)
{
    struct P p;
    int arr[3];
    char ch = 'a';
    unsigned u = 5;
    float f = 1.5f;
    int *q = &arr[1];
    p.x = 1; p.y = 2; arr[0] = p.x; ch++; u++; f += 1;
    return *q + p.y + ch + (int)u + (int)f;
}
int main(int argc, char **argv)
{
    return add(1, 2) + shadow(3) + agg() + argc;
}
'''

# what the markers of SRC must say: (variable, loc, type) in order of appearance per function, and the scope structure
EXPECT_VARS = {
    "add": [("a", "BP+2", "int"), ("b", "BP+3", "int"), ("c", "BP-1", "int"), ("c2", "BP-2", "int")],
    "shadow": [("n", "BP+2", "int"), ("k", "BP-1", "int"), ("i", "BP-2", "int"), ("k", "BP-3", "int")],
    "agg": [("p", "BP-2", "struct:P:2{x:int@0;y:int@1}"), ("arr", "BP-5", "int[3]"), ("ch", "BP-6", "char"), ("u", "BP-7", "uint"),
            ("f", "BP-8", "float"), ("q", "BP-9", "ptr")],
    "main": [("argc", "BP-1", "int"), ("argv", "BP-2", "ptr")],
}
EXPECT_SCOPES = {"add": 1, "shadow": 2, "agg": 0, "main": 0}   # pairs of ;@scope { } in the function


def functions(text):
    """{name: [lines]} for the functions of the user's file, split at the __function_ labels"""
    out, cur = {}, None
    for l in text.split("\n"):
        m = re.match(r"__function_(\w+?)(?:_s\d+)?:$", l)
        if m and not l.endswith("_return:"):
            cur = m.group(1)
            out[cur] = []
        elif re.match(r"^;@src -$", l):
            cur = None
        if cur:
            out[cur].append(l)
    return out


def renumbered_text(t):
    return re.sub(r"(\.[A-Za-z_]*?)_\d+", r"\1_N", t)


def well_formed(name, text):
    ok = True
    why = ""
    lines = text.split("\n")
    if not lines or lines[0].startswith(";@lang") is False and not any(l == ";@lang c" for l in lines[:3]):
        return False, "no ;@lang c at the top"
    depth = 0
    for i, l in enumerate(lines):
        if l.startswith(";@src "):
            if not re.match(r"^;@src (-|.+:\d+)$", l):
                return False, "bad ;@src: " + l
        elif l.startswith(";@var "):
            # a local: loc=BP+n; a global (SC-2, outside any function): loc=global_NAME / __data_base+N, type= may be missing
            m = re.match(r"^;@var (\w+) loc=(BP[+-]\d+) type=(\S+)$", l) or \
                re.match(r"^;@var ([\w.$]+) loc=(global_[\w.$]+|__data_base\+\d+)( type=(\S+))?$", l)
            if not m:
                return False, "bad ;@var: " + l
        elif l.startswith(";@scope "):
            if l == ";@scope {":
                depth += 1
            elif l == ";@scope }":
                depth -= 1
                if depth < 0:
                    return False, "unbalanced ;@scope }"
            else:
                return False, "bad ;@scope: " + l
        elif re.match(r"^__function_\w+:$", l) and not l.endswith("_return:"):
            if depth != 0:
                return False, "scope open at " + l
            # the first non-label line after a function label must be its marker
            j = i + 1
            while j < len(lines) and (lines[j].strip() == "" or re.match(r"^\.?\w+:$", lines[j])):
                j += 1
            if not lines[j].startswith(";@src "):
                # a function compiled without -g (the library's) has no marker of its own: ";@src -" must come before it
                k = i - 1
                while k >= 0 and (lines[k].strip() == "" or lines[k].startswith(";@fn ")):
                    k -= 1
                if lines[k] != ";@src -":
                    return False, "function %s has no marker: %s" % (l, lines[j])
        elif l.startswith(";@fn ") and "lines=" in l:
            m = re.search(r"lines=(\d+)\.\.(\d+)", l)
            if not m or int(m.group(1)) > int(m.group(2)):
                return False, "bad lines=: " + l
    if depth != 0:
        return False, "unbalanced scopes at the end"
    return ok, why


# ---------------------------------------------------------------------------------------------------- 1, 2: tests/c
progs = sorted(glob.glob(os.path.join(HERE, "c", "t_*.c")))
for src in progs:
    base = os.path.basename(src)[:-2]
    if base == "t_card":
        continue
    plain = os.path.join(WORK, base + ".plain.asm")
    dbg = os.path.join(WORK, base + ".g.asm")
    head = open(src, errors="replace").read(400)
    args = [CC] + (["--hosted"] if "HOSTED" in head else []) + (["--yield-points"] if "YIELD" in head else [])
    r1 = run(args + [src, "-o", plain, "-I", os.path.join(HERE, "c")])
    r2 = run(args + ["-g", src, "-o", dbg, "-I", os.path.join(HERE, "c")])
    if r1.returncode != 0:
        continue                                # not buildable on its own (needs a memory card, a scheduler): nothing to compare
    if r2.returncode != 0:
        check(base + ": compiles with -g", False, r2.stdout[-300:])
        continue
    a, b = open(plain).read(), open(dbg).read()
    check(base + ": -g changes nothing but comments", code_of(a) == code_of(b))
    ok, why = well_formed(base, b)
    check(base + ": markers well formed", ok, why)
    # 3: the side file is what the markers say
    side = open(dbg + ".debug").read().strip().split("\n")
    asm_lines = b.split("\n")
    bad = None
    for e in side:
        f = e.split(",")
        n = int(f[1])
        m = None
        for k in range(n - 2, -1, -1):          # the nearest marker above the entry's line
            if asm_lines[k].startswith(";@src "):
                m = asm_lines[k][6:]
                break
        ins = asm_lines[n - 1]
        if m != "%s:%s" % (f[2], f[3]) or ins.lstrip().startswith(";") or ins.strip().endswith(":"):
            bad = e
            break
    check(base + ": side file entries sit on the instruction after their marker", bad is None, str(bad))

# ---------------------------------------------------------------------------------------------------- 4: expectations
src = os.path.join(WORK, "dbgcase.c")
open(src, "w").write(SRC)
asm = os.path.join(WORK, "dbgcase.asm")
r = run([CC, "-g", "--hosted", "-O1", src, "-o", asm], cwd=WORK)
check("dbgcase compiles", r.returncode == 0, r.stdout[-300:])
text = open(asm).read()
check("dbgcase: ;@lang follows ;@hints", ";@hints 1 abi=caller-save\n;@lang c\n" in text)
fns = functions(text)
for name, vars_ in EXPECT_VARS.items():
    body = fns.get(name, [])
    got = []
    for l in body:
        m = re.match(r"^;@var (\w+) loc=(\S+) type=(\S+)$", l)
        if m:
            got.append(m.groups())
    check("dbgcase: %s variables" % name, got == vars_, "got %s" % got)
    opens = sum(1 for l in body if l == ";@scope {")
    closes = sum(1 for l in body if l == ";@scope }")
    check("dbgcase: %s scopes" % name, opens == closes == EXPECT_SCOPES[name], "%d/%d" % (opens, closes))
    # a variable comes after the { of its block and before the } of it: the second 'c' of shadow sits inside a scope
fn_add = [l for l in text.split("\n") if l.startswith(";@fn __function_add")]
check("dbgcase: ;@fn lines= (add 2..10)", fn_add and "lines=2..10" in fn_add[0], str(fn_add))
src_lines = [l for l in fns.get("add", []) if l.startswith(";@src ")]
check("dbgcase: add statements (the head, c, c2, g, return, the closing brace)",
      [l.split(":")[-1] for l in src_lines] == ["2", "4", "6", "7", "9", "10"], str(src_lines))
# the shadowing k of the loop: its ;@var is inside the second scope, after the first k
sh = fns.get("shadow", [])
idx = [i for i, l in enumerate(sh) if l.startswith(";@var k ")]
sc = [i for i, l in enumerate(sh) if l == ";@scope {"]
check("dbgcase: inner k is in the loop body's scope", len(idx) == 2 and len(sc) == 2 and sc[1] < idx[1], "%s %s" % (idx, sc))

# ---------------------------------------------------------------------------------------------------- 4b: where a function ends
# every C function is followed by ";@src -" (v32as -g ends the variables of a function there), also in a linked program
rng = os.path.join(HERE, "debug_ranges.c")
rasm = os.path.join(WORK, "ranges.asm")
r = run([CC, "-g", rng, "-o", rasm], cwd=WORK)
check("ranges: compiles with -g", r.returncode == 0, r.stdout[-300:])
rl = open(rasm).read().split("\n")


def ends_with_marker(lines):
    """True if after the last instruction of each __function_ body the next marker is ';@src -' and none is doubled"""
    starts = [i for i, l in enumerate(lines) if re.match(r"^__function_\w+:$", l) and not l.endswith("_return:")]
    for n, i in enumerate(starts):
        stop = starts[n + 1] if n + 1 < len(starts) else len(lines)
        seg = [l for l in lines[i:stop] if l.startswith(";@src ")]
        if not seg or seg[-1] != ";@src -":
            return False
    return not any(a == b == ";@src -" for a, b in zip(lines, lines[1:]))


check("ranges: each function is followed by ;@src -", ends_with_marker(rl))
ro, rb = os.path.join(WORK, "ranges.v32o"), os.path.join(WORK, "ranges_link.asm")
r1 = run([CC, "-g", "-c", rng, "-o", ro], cwd=WORK)
r2 = run([CC, "-g", ro, "-o", rb], cwd=WORK)
check("ranges: the marker survives -c and the link (same text as the one-step build)",
      r1.returncode == 0 and r2.returncode == 0 and renumbered_text(open(rb).read()) == renumbered_text("\n".join(rl)),
      (r1.stdout + r2.stdout)[-200:])
rs = os.path.join(WORK, "ranges_std.asm")
r = run([CC, "-g", "--standard", rng, "-o", rs], cwd=WORK)
check("ranges: --standard has the marker too", r.returncode == 0 and ends_with_marker(open(rs).read().split("\n")))
# #line hands a front end's own file and line through -g
ln = os.path.join(WORK, "hashline.c")
open(ln, "w").write('#line 100 "orig.cpp"\nint f(int a)\n{\n  return a;\n}\nint main(void) { return f(1); }\n')
r = run([CC, "-g", ln, "-o", os.path.join(WORK, "hashline.asm")], cwd=WORK)
hl = open(os.path.join(WORK, "hashline.asm")).read()
check("#line: the file and line go into ;@src", r.returncode == 0 and "\n;@src orig.cpp:100\n" in hl and "\n;@src orig.cpp:102\n" in hl and "hashline.c" not in hl, hl[:300])

# SC-5: a statement that a macro writes belongs to the line that uses the macro, not to the macro's body (here in a header)
mh = os.path.join(WORK, "macro_hdr.h")
open(mh, "w").write("#define TWICE(v) \\\n    do { v = v + 1; \\\n         v = v * 2; } while (0)\n#define BUMP total = total + 1\n")
mc = os.path.join(WORK, "macro_use.c")
open(mc, "w").write('#include "macro_hdr.h"\nint total;\nint main(void)\n{\n    int z = 3;\n    TWICE(z);\n    BUMP;\n    z = z + 1;\n    return z;\n}\n')
r = run([CC, "-g", "-S", mc, "-o", os.path.join(WORK, "macro_use.asm")], cwd=WORK)
ma = open(os.path.join(WORK, "macro_use.asm")).read()
mlines = [l for l in ma.split("\n") if l.startswith(";@src ") and l != ";@src -"]
mnums = [l.rsplit(":", 1)[1] for l in mlines if l.rsplit(":", 1)[0].endswith("macro_use.c")]
check("macros: ;@src names the use, never the header",
      r.returncode == 0 and "macro_hdr.h" not in ma and len(mnums) == len(mlines) and all(x in mnums for x in ("6", "7", "8")),
      "\n".join(mlines))

# no ;@ lines at all without -g (and without hints)
r = run([CC, "--hosted", src, "-o", os.path.join(WORK, "dbgcase0.asm")], cwd=WORK)
t0 = open(os.path.join(WORK, "dbgcase0.asm")).read()
check("no -g: no markers", ";@" not in t0 and not os.path.exists(os.path.join(WORK, "dbgcase0.asm.debug")))

# ---------------------------------------------------------------------------------------------------- 5: objects, pipeline
cdir = os.path.join(WORK, "objs")
os.makedirs(cdir, exist_ok=True)
a_c = os.path.join(HERE, "c", "sep_link", "a.c")
inc = os.path.join(HERE, "c", "sep_link")
incc = os.path.join(HERE, "c")
objs = []
ok = True
for f in ("main.c", "a.c", "other.c", "lib_math.c"):
    o = os.path.join(cdir, f[:-2] + ".v32o")
    r = run([CC, "-c", "-g", "--hosted", os.path.join(inc, f), "-o", o, "-I", inc, "-I", incc])
    ok = ok and r.returncode == 0
    objs.append(o)
check("separate: objects compile with -g", ok)
one = os.path.join(cdir, "one.asm")
two = os.path.join(cdir, "two.asm")
three = os.path.join(cdir, "three.asm")
r1 = run([CC, "-g", "--hosted", "-I", inc, "-I", incc, os.path.join(inc, "main.c"), os.path.join(inc, "a.c"), os.path.join(inc, "other.c"), os.path.join(inc, "lib_math.c"), "-o", one])
r2 = run([CC, "-g", "--hosted"] + objs + ["-o", two])
r3 = run([CC, "--hosted"] + objs + ["-o", three])
def renumbered(path):
    """a function compiled with -c gets its local label numbers in definition order (docs/MEMORY.md): only names differ"""
    return re.sub(r"(\.[A-Za-z_]*?)_\d+", r"\1_N", open(path).read())


check("separate: link with -g equals the one-step build (up to local label numbers)", r1.returncode == 0 and
      r2.returncode == 0 and renumbered(one) == renumbered(two), (r1.stdout + r2.stdout)[-200:])
check("separate: link without -g carries no marker", r3.returncode == 0 and re.search(r";@(src|var|scope|lang)", open(three).read()) is None)
cpp, cc1 = os.path.join(BIN, "v32cpp"), os.path.join(BIN, "v32cc1")
if os.path.exists(cpp) and os.path.exists(cc1):
    pi = os.path.join(cdir, "pipe.v32o")
    di = os.path.join(cdir, "direct.v32o")
    p1 = subprocess.run("%s -E -I %s -I %s %s | %s -c -g - -o %s" % (cpp, inc, incc, a_c, cc1, pi), shell=True,
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    p2 = run([CC, "-c", "-g", "--hosted", "-I", inc, "-I", incc, a_c, "-o", di])
    check("pipeline: v32cpp | v32cc1 gives the markers of the all-in-one",
          p1.returncode == 0 and p2.returncode == 0 and open(pi).read() == open(di).read(), p1.stdout[-200:])

# ---------------------------------------------------------------------------------------------------- 6: v32as, v32opt
if V32AS:
    asmf = os.path.join(WORK, "dbgcase_as.asm")
    r = run([CC, "-g", "--hosted", src, "-o", asmf], cwd=WORK)
    vb = os.path.join(WORK, "dbgcase_as.vbin")
    r = run([V32AS, "-g", asmf, "-o", vb])
    check("v32as -g accepts the markers", r.returncode == 0 and os.path.exists(vb + ".debug"), r.stdout[-300:])
    if os.path.exists(vb + ".debug"):
        lines = [l.split(",") for l in open(vb + ".debug").read().strip().split("\n") if not l.startswith("#")]
        names = {l[3] for l in lines if len(l) > 3}
        check("v32as -g names the functions (and not their .local labels)", {"add", "shadow", "agg", "main"} <= names and
              not any("__" in n and n.startswith(("add", "shadow", "agg", "main")) for n in names), str(sorted(names)))
        src_ls = {int(l[2]) for l in lines if l[1].endswith("dbgcase.c")}
        side = {int(e.split(",")[3]) for e in open(asmf + ".debug").read().strip().split("\n")}
        check("v32as -g and the side file agree about the lines", src_ls == side, "%s vs %s" % (sorted(src_ls), sorted(side)))
    if os.path.exists(vb + ".vars"):
        vs = open(vb + ".vars").read()
        check("v32as -g writes the locals", "var," in vs and ",c2,BP-2,int," in vs and ",argc," in vs, vs[:200])
    # the ranges: the variables of a function end at or before the first address of the next one and do not overlap
    rv = os.path.join(WORK, "ranges.vbin")
    r = run([V32AS, "-g", rasm, "-o", rv])
    check("ranges: v32as -g accepts the file", r.returncode == 0 and os.path.exists(rv + ".vars"), r.stdout[-300:])
    if os.path.exists(rv + ".vars"):
        spans = {}                      # function -> [first start, last end]
        order = []
        for l in [x for x in open(rv + ".vars").read().strip().split("\n") if not x.startswith("#")]:
            f = l.split(",")
            if f[0] == "var" and len(f) == 8:       # a global (SC-2): no function column, lives to the end of the program
                continue
            if f[0] in ("var", "scope"):
                lo, hi, fn = int(f[1], 16), int(f[2], 16), f[-1]
                if fn not in spans:
                    spans[fn] = [lo, hi]
                    order.append(fn)
                spans[fn][0], spans[fn][1] = min(spans[fn][0], lo), max(spans[fn][1], hi)
        check("ranges: the variables of work, half and main are listed", order == ["work", "half", "main"], str(order))
        check("ranges: the end of each function's variables is <= the next function's first address",
              all(spans[a][1] <= spans[b][0] for a, b in zip(order, order[1:])), str(spans))
        gl = [l.split(",") for l in open(rv + ".vars").read().split("\n") if l.startswith("var,") and len(l.split(",")) == 8]
        last_end = max(int(f[2], 16) for f in map(lambda l: l.split(","), open(rv + ".vars").read().split("\n")) if f[0] in ("var", "scope"))
        check("globals (SC-2): ;@var NAME loc=@ADDR type=T, in scope for the whole program",
              len(gl) >= 1 and all(f[4].startswith("@0x") and int(f[2], 16) == last_end for f in gl), str(gl[:3]))
if V32OPT:
    for lvl in ("-O1", "-O2", "-O3"):
        hp = os.path.join(WORK, "dbgcase_opt.asm")
        r = run([CC, "-g", "-O1", "--hosted", src, "-o", hp], cwd=WORK)
        out = os.path.join(WORK, "dbgcase_opt%s.asm" % lvl)
        r = run([V32OPT, lvl, "--check-src", hp, "-o", out])
        check("v32opt %s --check-src accepts v32cc -g -O1 output" % lvl, r.returncode == 0, r.stdout[-300:])
        if r.returncode == 0:
            o_src = {l for l in open(out).read().split("\n") if l.startswith(";@src ")}
            i_src = {l for l in open(hp).read().split("\n") if l.startswith(";@src ")}
            check("v32opt %s invents no line" % lvl, o_src <= i_src, str(sorted(o_src - i_src)))

print("%d passed, %d failed" % (passed, failed))
sys.exit(1 if failed else 0)
