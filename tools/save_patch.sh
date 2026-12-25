#!/bin/bash
# Writes engine/activeshell/webshell.patch again after changes to the files in engine/activeshell/src.
#
#   tools/save_patch.sh [path to ActiveShells]        (default ../ActiveShells; the commit is the one in VERSION)

set -euo pipefail
cd "$(dirname "$0")/.."
from="${1:-../ActiveShells}"
commit=$(grep -oE '[0-9a-f]{40}' engine/activeshell/VERSION | head -1)
work=$(mktemp -d "${TMPDIR:-/tmp}/webshell.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/a/src" "$work/b"
cp -R engine/activeshell/src "$work/b/src"
for f in "$work"/b/src/*; do git -C "$from" show "$commit:src/$(basename "$f")" > "$work/a/src/$(basename "$f")"; done
(cd "$work" && diff -ru -x ".*" a b > new.patch) || true
sed -E -i.bak 's/^(---|\+\+\+) (a|b)\/([^	]*).*/\1 \2\/\3/' "$work/new.patch"
cp "$work/new.patch" engine/activeshell/webshell.patch
echo "$(grep -c '^diff' engine/activeshell/webshell.patch) files differ"
