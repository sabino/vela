#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p dist
m=devices/a5/tools/desktop/mini
b=devices/a5/build/mini/arm
for name in codex vela-app p105-keys vela-browser vela-gecko vela-voice-peer vela-dictate cascadia-mini cascadia-lockscreen autorotate; do
    test -x "$b/$name"
done
python3 scripts/catalog.py
for pkg in docs/apps/*.pkg; do cmp "$pkg" "$b/share/${pkg##*/}"; done
bundle=$("$m/bundle.sh")
(cd "$bundle"; sha256sum --quiet -c SHA256SUMS)
pack(){
    local name=$1; shift
    tar --owner=0 --group=0 --sort=name --mtime='2026-12-14 00:00Z' \
        --mode='u+rwX,go+rX,go-w' "$@" -C "$bundle" -czf "dist/$name" .
}
pack vela-armv7.tar.gz
# The same desktop update fits in RAM on a mini with the pinned CLI installed.
# Verify the installed executable before touching any settings or system files.
(
    cd "$bundle"
    mv SHA256SUMS full-manifest
    sed -n 's|  files/usr/local/bin/codex$|  /usr/local/bin/codex|p' full-manifest >required-cli
    test "$(wc -l <required-cli)" = 1
    sed '\|  files/usr/local/bin/codex$|d' full-manifest >SHA256SUMS
    sha256sum required-cli >>SHA256SUMS
    sha256sum --quiet -c SHA256SUMS
)
pack vela-upgrade-armv7.tar.gz --exclude='./files/usr/local/bin/codex' --exclude='./full-manifest'
mv "$bundle/full-manifest" "$bundle/SHA256SUMS"
rm "$bundle/required-cli"
(cd dist; sha256sum vela-armv7.tar.gz vela-upgrade-armv7.tar.gz > SHA256SUMS)
hash=$(awk 'NR==1 {print $1}' dist/SHA256SUMS)
upgrade=$(awk 'NR==2 {print $1}' dist/SHA256SUMS)
for suffix in sh py; do
    sed -e "s/RELEASE_HASH/$hash/g" -e "s/UPGRADE_HASH/$upgrade/g" \
        "site/install.$suffix.in" >"docs/install.$suffix"
done
cp dist/SHA256SUMS docs/
echo "Staged $bundle"
cat dist/SHA256SUMS
