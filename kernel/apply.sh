#!/bin/sh
# Apply to an exported upstream tree. No in-place changes on the iPad.
set -eu
base=c277add24f9b5e5606a116595e59d653fa18f8a0
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:?supply an upstream Git checkout}")
dst=${2:?supply a new export directory}
git -C "$src" cat-file -e "$base^{commit}"
mkdir "$dst"
dst=$(realpath "$dst")
git -C "$src" archive -o "$dst/base.tar" "$base"
tar -C "$dst" -xf "$dst/base.tar"
rm "$dst/base.tar"
"$here/series.sh" "$dst"
printf 'Cascadia build sources prepared in %s\n' "$dst"
