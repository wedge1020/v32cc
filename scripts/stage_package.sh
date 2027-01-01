#!/bin/sh
# scripts/stage_package.sh FOLDER: lay out the release zip of v32cc in FOLDER (a new one), from what is built in bin/. Run it from the top of the
# sources. The release workflow and scripts/release-build.sh use it. The layout is that of the v32tools folder (/usr/local/Vircon32/v32tools, or
# C:\Program Files\Vircon32\v32tools), which the tools share:
#     v32cc[.exe], LICENSE
#     include/v32cc/           the headers: freestanding, hosted/ and the stock vircon32/ ones; v32cc finds them here, next to itself
#     library/v32cc/*.v32a     the C libraries, and libv32ll and libv32tlsf (--long-long=64, --malloc=tlsf)
#     docs/v32cc/              README*.md, CHANGES.md, NOTES.md, docs/*.md, man/man{1,3}, and the Spanish and French man1 pages
set -eu
[ $# = 1 ] && [ -f inc/v32cc.h ] || { echo "usage: scripts/stage_package.sh FOLDER (from the top of the sources)" >&2; exit 2; }
[ ! -e "$1" ] || { echo "stage_package: $1 exists already" >&2; exit 1; }
fail() { echo "stage_package: $*" >&2; exit 1; }
PKG=$1
DOCS=$PKG/docs/v32cc
mkdir -p "$PKG/include/v32cc" "$PKG/library/v32cc" "$DOCS/docs" "$DOCS/man/man1" "$DOCS/man/man3" "$DOCS/man/es/man1" "$DOCS/man/fr/man1"
for f in bin/v32cc bin/v32cc.exe; do [ ! -f "$f" ] || cp "$f" "$PKG/"; done
ls "$PKG"/v32cc* >/dev/null 2>&1 || fail "no compiler in bin/"
(cd inc && tar cf - --exclude=./v32cc.h .) | (cd "$PKG/include/v32cc" && tar xf -)
cp bin/lib/*.v32a "$PKG/library/v32cc/"
cp README*.md CHANGES.md NOTES.md "$DOCS/"
cp docs/*.md "$DOCS/docs/"
cp man/man1/*.1 "$DOCS/man/man1/"
cp man/man3/*.3 "$DOCS/man/man3/"
for l in es fr; do cp man/$l/man1/*.1 "$DOCS/man/$l/man1/"; done
cp LICENSE "$PKG/"
for l in libc libc-v32nix libc-ll64 libc-v32nix-ll64 libv32ll libv32tlsf libv32tlsf-null0 libv32tlsf-hosted; do
    [ -f "$PKG/library/v32cc/$l.v32a" ] && [ -f "$PKG/library/v32cc/$l-std.v32a" ] || fail "$l.v32a or $l-std.v32a is missing (bin/lib/)"
done
