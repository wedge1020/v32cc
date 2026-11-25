#!/bin/sh
# ----------------------------------------------------------------------------
#   Release smoke test for a built v32cc binary
#
#   usage: scripts/smoke_test.sh <v32cc binary> <inc dir> <lib dir> [<version>]
#
#   Lays the binary out the way the release zips do -- the layout of the
#   Vircon32 `v32tools` folder:
#
#       v32cc[.exe]
#       include/v32cc/...        a copy of inc/ (without v32cc.h)
#       library/v32cc/libc*.v32a
#
#   in a scratch directory, then, from an unrelated directory:
#     1. `v32cc --version` must run (and print <version>, when given);
#     2. a bare program with the stock Vircon32 headers compiles;
#     3. --hosted programs compile against each of the four C libraries,
#        so the hosted headers and every libc*.v32a are found next to the
#        compiler, not through a path compiled into it;
#     4. separate compilation: -c, --archive, then a link of the objects
#        and the archive (on Windows this catches text-mode I/O, which
#        breaks the byte offsets of an archive);
#     5. #title / #texture with --rom-xml writes a packrom definition.
#
#   SMOKE_OUT=dir  keeps every output file there (default: thrown away).
#   SMOKE_REF=dir  compares every output with the file of the same name in
#                  dir (byte for byte): the release workflow passes the
#                  Linux x86_64 build's outputs, so every platform must
#                  write exactly the same assembly.
#
#   Plain POSIX sh: runs on Linux, macOS, MSYS2, OpenBSD (ksh) and Haiku.
#   Used by .github/workflows/release-builds.yml; harmless to run by hand:
#       scripts/smoke_test.sh bin/v32cc inc bin/lib
# ----------------------------------------------------------------------------
set -eu

if [ $# -lt 3 ]; then
    echo "usage: $0 <v32cc binary> <inc dir> <lib dir> [<version>]" >&2
    exit 2
fi
bin=$1
inc=$2
lib=$3
want=${4:-}

fail() {
    echo "smoke test FAILED: $*" >&2
    exit 1
}

[ -f "$bin" ] || fail "no binary at $bin"
[ -f "$inc/vircon32/video.h" ] || fail "no stock headers in $inc/vircon32"
[ -f "$inc/hosted/stdio.h" ] || fail "no hosted headers in $inc/hosted"
for a in libc libc-std libc-v32nix libc-v32nix-std; do
    [ -f "$lib/$a.v32a" ] || fail "no $a.v32a in $lib"
done

# SMOKE_OUT / SMOKE_REF may be relative to where the script was started: the tests run in a scratch directory
abspath() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *)  printf '%s/%s\n' "$(pwd)" "$1" ;;
    esac
}
[ -n "${SMOKE_OUT:-}" ] && SMOKE_OUT=$(abspath "$SMOKE_OUT")
[ -n "${SMOKE_REF:-}" ] && SMOKE_REF=$(abspath "$SMOKE_REF")
case "$bin" in /*) ;; *) bin=$(abspath "$bin") ;; esac
case "$inc" in /*) ;; *) inc=$(abspath "$inc") ;; esac
case "$lib" in /*) ;; *) lib=$(abspath "$lib") ;; esac

tmp=$(mktemp -d 2>/dev/null || mktemp -d -t v32cc-smoke)
trap 'rm -rf "$tmp"' EXIT INT TERM

case "$bin" in
    *.exe) exe=v32cc.exe ;;
    *)     exe=v32cc ;;
esac
pkg=$tmp/pkg
mkdir -p "$pkg/include/v32cc" "$pkg/library/v32cc" "$tmp/work"
cp "$bin" "$pkg/$exe"
cp -R "$inc/." "$pkg/include/v32cc/"
rm -f "$pkg/include/v32cc/v32cc.h"
cp "$lib"/libc*.v32a "$pkg/library/v32cc/"
cc="$pkg/$exe"

# 1. The binary runs and reports the expected version.
out=$("$cc" --version) || fail "'$exe --version' did not run"
echo "$out"
if [ -n "$want" ]; then
    case "$out" in
        *"$want"*) ;;
        *) fail "--version printed '$out', expected '$want'" ;;
    esac
fi

cd "$tmp/work"

run() {                                 # run <description> <command...>
    what=$1
    shift
    "$@" > log.txt 2>&1 || { cat log.txt >&2; fail "$what: '$*' failed"; }
    echo "ok    $what"
}

nonempty() {
    [ -s "$1" ] || fail "$1 was not written or is empty"
}

# 2. A bare cartridge with the stock headers, in both assembly syntaxes.
cat > bare.c <<'EOF'
#include "video.h"
#include "string.h"
struct point { int x, y; };
static struct point move(struct point p, int d) { p.x += d; p.y -= d; return p; }
void main(void)
{
    int text[20];
    struct point p = { 10, 20 };
    p = move(p, 5);
    itoa(p.x > p.y ? p.x : p.y, text, 10);
    clear_screen(color_black);
    print_at(p.x, p.y, text);
}
EOF
run "bare program (enhanced syntax)"  "$cc" bare.c -o bare.asm
run "bare program (--standard)"       "$cc" --standard bare.c -o bare-std.asm
nonempty bare.asm
nonempty bare-std.asm

# 3. --hosted with each library.
cat > hosted.c <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
    char *s = malloc(32);
    snprintf(s, 32, "%d %s %.2f", argc, "words", 1.5);
    printf("%s (%u)\n", s, (unsigned)strlen(s));
    free(s);
    return 0;
}
EOF
run "--hosted (libc.v32a)"                       "$cc" --hosted hosted.c -o hosted.asm
run "--hosted --standard (libc-std.v32a)"        "$cc" --hosted --standard hosted.c -o hosted-std.asm
run "--hosted-libc=v32nix (libc-v32nix.v32a)"    "$cc" --hosted-libc=v32nix hosted.c -o hosted-nix.asm
run "--hosted-libc=v32nix --standard"            "$cc" --hosted-libc=v32nix --standard hosted.c -o hosted-nix-std.asm
for f in hosted.asm hosted-std.asm hosted-nix.asm hosted-nix-std.asm; do nonempty "$f"; done

# 4. Separate compilation and an archive.
cat > a.c <<'EOF'
int twice(int x);
extern int counter;
int main(void) { counter = twice(21); return counter == 42 ? 0 : 1; }
EOF
cat > b.c <<'EOF'
int counter;
float ratio = 0.1, tiny = 1.0e-30, big = 3.4e38, third = 1.0 / 3.0;   /* float constants in the object: printed with %a */
int twice(int x) { return x * 2 + (int)(ratio * tiny * big * third); }
EOF
run "-c a.c"                 "$cc" -c a.c -o a.v32o
run "-c b.c"                 "$cc" -c b.c -o b.v32o
run "--archive"              "$cc" --archive -o libb.v32a b.v32o
run "link objects"           "$cc" a.v32o b.v32o -o sep.asm
run "link with an archive"   "$cc" a.v32o libb.v32a -o sep-ar.asm
run "whole program"          "$cc" a.c b.c -o whole.asm
nonempty sep.asm
nonempty sep-ar.asm
cmp -s sep.asm sep-ar.asm || fail "linking b.v32o and linking libb.v32a gave different programs"

# 5. Cartridge hints and the ROM definition.
cat > cart.c <<'EOF'
#title "Smoke Test"
#version 1.0
#texture "sprites.png"
#include "video.h"
void main(void) { select_texture(0); clear_screen(color_black); }
EOF
run "#title / #texture with --rom-xml" "$cc" cart.c -o cart.asm --rom-xml cart.xml --no-build-scripts
nonempty cart.xml
grep -q "Smoke Test" cart.xml || fail "cart.xml does not carry the #title"
grep -q "sprites" cart.xml || fail "cart.xml does not name the #texture"

outputs="bare.asm bare-std.asm hosted.asm hosted-std.asm hosted-nix.asm hosted-nix-std.asm a.v32o b.v32o libb.v32a sep.asm whole.asm cart.asm cart.xml"

if [ -n "${SMOKE_REF:-}" ]; then
    for f in $outputs; do
        [ -f "$SMOKE_REF/$f" ] || fail "no reference $f in $SMOKE_REF"
        cmp -s "$f" "$SMOKE_REF/$f" || fail "$f differs from the reference build's"
    done
    echo "ok    every output is identical to the reference build's"
fi
if [ -n "${SMOKE_OUT:-}" ]; then
    mkdir -p "$SMOKE_OUT"
    cp $outputs "$SMOKE_OUT/"
fi
echo "smoke test passed"
