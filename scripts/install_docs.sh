#!/bin/sh
# ----------------------------------------------------------------------------
#   Install the v32cc documents in one language
#
#   usage: scripts/install_docs.sh <en|es|fr> <destination directory>
#
#   Installs README.md, CHANGES.md and docs/*.md (flat) into the directory. For
#   es and fr each document is installed from its translation
#   (README.es.md, docs/USAGE.es.md, ...) under the plain name; a document
#   with no translation (CHANGES.md, the design notes, or a translation that
#   is not there yet) is installed in English. The "language links" line (the
#   one ending in <!-- langlinks -->) is dropped, since the other versions are
#   not installed, and a link to X.es.md / X.fr.md becomes a link to X.md.
#
#   Plain POSIX sh, run from the top of the source tree (make sysinstall does).
# ----------------------------------------------------------------------------
set -eu

[ $# -eq 2 ] || { echo "usage: $0 <en|es|fr> <destination directory>" >&2; exit 2; }
lang=$1
dest=$2
case "$lang" in en|es|fr) ;; *) echo "install_docs: DEST_LANG must be en, es or fr (not '$lang')" >&2; exit 2 ;; esac
[ -f README.md ] && [ -d docs ] || { echo "install_docs: run this from the top of the v32cc source tree" >&2; exit 1; }

umask 022
install -d "$dest"

for src in README.md CHANGES.md docs/*.md; do
    [ -f "$src" ] || continue
    base=${src##*/}
    case "$base" in *.es.md|*.fr.md) continue ;; esac
    stem=${base%.md}
    dir=${src%"$base"}
    from=$src
    if [ "$lang" != en ] && [ -f "$dir$stem.$lang.md" ]; then from=$dir$stem.$lang.md; fi
    sed -e '/<!-- langlinks -->/d' -e 's/\.es\.md/.md/g' -e 's/\.fr\.md/.md/g' "$from" > "$dest/$base.tmp"
    chmod 644 "$dest/$base.tmp"
    mv "$dest/$base.tmp" "$dest/$base"
done
