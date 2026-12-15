#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p dist
m=devices/a5/tools/desktop/mini
b=devices/a5/build/mini/arm
for name in codex vela-app p105-keys vela-browser vela-lite vela-gecko vela-voice-peer vela-codex-ram vela-dictate vela-opaline cascadia-mini cascadia-lockscreen autorotate; do
    test -x "$b/$name"
done
python3 scripts/catalog.py
for pkg in docs/apps/*.pkg; do cmp "$pkg" "$b/share/${pkg##*/}"; done
bundle=$("$m/bundle.sh")
(cd "$bundle"; sha256sum --quiet -c SHA256SUMS)
pack(){
    local name=$1; shift
    tar --owner=0 --group=0 --sort=name --mtime='2026-12-15 00:00Z' \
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
# Same ARM executable in a page-on-demand read-only image. Keep the classic
# archive for systems without loop and SquashFS support.
if [ -n "${VELA_CLI_IMAGE:-}" ]; then
    cp --reflink=auto "$VELA_CLI_IMAGE" "$bundle/codex-armv7.sqfs"
else
    mksquashfs "$b/codex" "$bundle/codex-armv7.sqfs" -noappend -all-root \
        -no-xattrs -comp gzip -b 65536 -processors 1 -mkfs-time 0 -all-time 0
fi
(
    cd "$bundle"
    expected=$(cut -c1-64 required-cli)
    test "$(unsquashfs -processors 1 -cat codex-armv7.sqfs codex | sha256sum | cut -c1-64)" = "$expected"
    sha256sum codex-armv7.sqfs >>SHA256SUMS
    sha256sum --quiet -c SHA256SUMS
)
pack vela-compact-armv7.tar.gz --exclude='./files/usr/local/bin/codex' --exclude='./full-manifest'
rm "$bundle/codex-armv7.sqfs"
mv "$bundle/full-manifest" "$bundle/SHA256SUMS"
rm "$bundle/required-cli"
(cd dist; sha256sum vela-armv7.tar.gz vela-upgrade-armv7.tar.gz vela-compact-armv7.tar.gz > SHA256SUMS)
hash=$(awk 'NR==1 {print $1}' dist/SHA256SUMS)
upgrade=$(awk 'NR==2 {print $1}' dist/SHA256SUMS)
compact=$(awk 'NR==3 {print $1}' dist/SHA256SUMS)
for suffix in sh py; do
    sed -e "s/RELEASE_HASH/$hash/g" -e "s/UPGRADE_HASH/$upgrade/g" -e "s/COMPACT_HASH/$compact/g" \
        "site/install.$suffix.in" >"docs/install.$suffix"
done
cp dist/SHA256SUMS docs/
python3 scripts/staging-check.py dist docs/install.sh docs/install.py
echo "Staged $bundle"
cat dist/SHA256SUMS
