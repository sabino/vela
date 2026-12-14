#!/bin/bash
# Exercise the installer only inside a disposable Alpine ARM image. Nothing
# mounted from the build host is writable by this test.
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
docker run --rm --network none --memory=600m --memory-swap=768m --cpus=1 --platform linux/arm/v7 \
    -v "$b":/arm:ro -v "$m/integration":/helpers:ro -v "$PWD/skills":/skills:ro \
    -v "$PWD/sdk/touch":/sdk:ro -i vela-arm-test:local /bin/sh -eu <<'GUEST'
mkdir -p /etc/xdg/labwc /etc/xdg/waybar-cascadia /fixture
echo 'waybar &' >/etc/xdg/labwc/autostart
cp /etc/xdg/labwc/autostart /expected
cd /fixture
mkdir -p files/usr/local/bin files/usr/local/share/vela files/usr/local/share/cascadia-mini files/etc/codex/skills
cp /helpers/install /helpers/restore /helpers/AGENTS-template .
cp /arm/vela-app /arm/cascadia-mini /helpers/cascadia-desktop-settings files/usr/local/bin/
cp /arm/Inter.ttf files/usr/local/share/cascadia-mini/
cp /sdk/counter.lua files/usr/local/share/vela/
cp -R /skills/vela-* files/etc/codex/skills/
chmod 755 files/usr/local/bin/*
find files -type f | xargs sha256sum >SHA256SUMS
sha256sum install restore AGENTS-template >>SHA256SUMS
legacy=/usr/local/libexec/cascadia-settings-legacy
settings=/usr/local/bin/cascadia-desktop-settings
deploy(){
    sh ./install >log 2>&1 || { cat log;exit 1; }
    backup=$(awk '/^Recovery directory/ {print $3}' log)
    test -n "$backup" && test -d "$backup"
}
deploy
first=$backup
test ! -e "$legacy"
test ! -e /etc/cascadia/codex-direct
test -s /home/mini/Projects/AGENTS.md
deploy
test ! -e "$legacy"
test ! -s "$backup/files"
# Repair the identical forwarder left by an older repeated installation.
mkdir -p /usr/local/libexec
cp "$settings" "$legacy"
deploy
test ! -e "$legacy"
cmp "$backup/old$legacy" "$settings"
# A real earlier executable must be preserved through every upgrade.
printf '#!/bin/sh\necho stock\n' >"$settings"
deploy
prior=$backup
test "$("$legacy")" = stock
deploy
test "$("$legacy")" = stock
test ! -s "$backup/files"
sh "$prior/restore"
test "$("$settings")" = stock
test ! -e "$legacy"
sh "$first/restore"
cmp /expected /etc/xdg/labwc/autostart
test -s /home/mini/Projects/AGENTS.md
echo "PASS fresh install, idempotent reinstall, Settings fallback repair and recovery"
GUEST
