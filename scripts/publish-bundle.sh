#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p dist
m=devices/a5/tools/desktop/mini
b=devices/a5/build/mini/arm
for name in codex vela-app p105-keys vela-browser vela-dictate cascadia-mini cascadia-lockscreen autorotate; do
  test -x "$b/$name"
done
python3 scripts/catalog.py
for pkg in docs/apps/*.pkg; do cmp "$pkg" "$b/share/${pkg##*/}"; done
bundle=$("$m/bundle.sh")
(cd "$bundle"; sha256sum --quiet -c SHA256SUMS)
tar --owner=0 --group=0 --sort=name --mtime='2026-12-12 00:00Z' --mode='u+rwX,go+rX,go-w' -C "$bundle" -czf dist/vela-armv7.tar.gz .
(cd dist; sha256sum vela-armv7.tar.gz > SHA256SUMS)
hash=$(cut -d' ' -f1 dist/SHA256SUMS)
for suffix in sh py; do
    sed "s/RELEASE_HASH/$hash/g" "site/install.$suffix.in" >"docs/install.$suffix"
done
cp dist/SHA256SUMS docs/
echo "Staged $bundle"
cat dist/SHA256SUMS
