#!/bin/sh
# Use only on a disposable upstream export, outside any Git worktree.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:?upstream export}"
test -s devices/a5/config/p105ap.config
if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    echo 'Export outside a Git checkout.' >&2
    exit 2
fi
for pr in 100 115 92 93 106 131 74 119; do
    git apply --whitespace=nowarn --exclude='*.md' "$here/series/$pr.patch"
    echo "Applied #$pr"
done
cat "$here/vela.config" >> devices/a5/config/p105ap.config
