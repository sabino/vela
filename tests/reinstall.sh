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
cat >/etc/xdg/labwc/autostart <<'START'
if [ -f /usr/share/backgrounds/cascadia/stars.png ]; then
    swaybg -i /usr/share/backgrounds/cascadia/stars.png -m fill &
else
    swaybg -c black &
fi
waybar &
/usr/local/bin/kbd-toggle --hidden &
if [ -x /usr/local/bin/cascadia-osd-feed ] && [ -f /etc/xdg/waybar-cascadia/osd.jsonc ]; then
    waybar -c /etc/xdg/waybar-cascadia/osd.jsonc &
    /usr/local/sbin/cascadia-osd-keys &
fi
echo keep-existing-setting
START
cp /etc/xdg/labwc/autostart /expected
cat >/etc/xdg/labwc/rc.xml <<'ENDRULE'
<labwc_config>
  <core><decoration>server</decoration></core>
  <windowRules>
    <windowRule identifier="other" serverDecoration="yes"/>
  </windowRules>
</labwc_config>
ENDRULE
cp /etc/xdg/labwc/rc.xml /expected-rc
cd /fixture
mkdir -p files/usr/local/bin files/usr/local/libexec files/usr/local/share/vela files/usr/local/share/cascadia-mini files/etc/codex/skills
cp /helpers/install /helpers/restore /helpers/AGENTS-template .
cp /arm/vela-app /arm/cascadia-mini /arm/vela-opaline /helpers/cascadia-desktop-settings files/usr/local/bin/
cp /helpers/mini-autostart /helpers/mini-session /arm/vela-gecko /helpers/vela-install-gecko files/usr/local/libexec/
cp -R /helpers/browser files/usr/local/share/vela/
cp /arm/Inter.ttf files/usr/local/share/cascadia-mini/
cp /arm/sketch.pkg files/usr/local/share/cascadia-mini/
if test -x /arm/vela-lite; then
    cp /arm/vela-lite files/usr/local/bin/
    cp -R /arm/lite files/usr/local/share/vela/
fi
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
# A previously installed, matching stock drawing module should remain usable.
mkdir -p /etc/cascadia/mini-apps /usr/local/share/cascadia-mini
printf 'previous module\n' >/old-sketch
cp /old-sketch /usr/local/share/cascadia-mini/sketch.pkg
cp /old-sketch /etc/cascadia/mini-apps/sketch
deploy
first=$backup
cmp /arm/sketch.pkg /etc/cascadia/mini-apps/sketch
if test -x /arm/vela-lite;then
    test -s /usr/local/share/vela/lite/COPYING
    ldd /usr/local/bin/vela-lite
fi
test "$(id -u opaline)" != 0
test "$(stat -c %U:%a /home/opaline)" = opaline:700
test -x /usr/local/libexec/vela-gecko
test "$(wc -l </usr/local/share/vela/browser/packages)" -eq 20
test "$(grep -c /usr/local/bin/mini-start /etc/xdg/labwc/autostart)" -eq 1
test "$(grep -c '/usr/local/sbin/cascadia-osd-keys &' /etc/xdg/labwc/autostart)" -eq 1
grep -q 'keep-existing-setting' /etc/xdg/labwc/autostart
if grep -Eq 'swaybg|waybar|stars.png|kbd-toggle' /etc/xdg/labwc/autostart;then exit 1;fi
sh -n /etc/xdg/labwc/autostart
test ! -e "$legacy"
test ! -e /etc/cascadia/codex-direct
test -s /home/mini/Projects/AGENTS.md
deploy
test ! -e "$legacy"
test ! -s "$backup/files"
test "$(grep -c 'identifier="vela-browser" serverDecoration="no"' /etc/xdg/labwc/rc.xml)" = 1
for app in vela-lite vela-app vela-opaline;do
    test "$(grep -c "identifier=\"$app\" serverDecoration=\"no\"" /etc/xdg/labwc/rc.xml)" = 1
done
test "$(grep -c '<windowRules>' /etc/xdg/labwc/rc.xml)" = 1
grep -q 'identifier="other"' /etc/xdg/labwc/rc.xml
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
cmp /old-sketch /etc/cascadia/mini-apps/sketch
cmp /old-sketch /usr/local/share/cascadia-mini/sketch.pkg
cmp /expected /etc/xdg/labwc/autostart
cmp /expected-rc /etc/xdg/labwc/rc.xml
test -s /home/mini/Projects/AGENTS.md
echo "PASS fresh install, idempotent reinstall, Settings fallback repair and recovery"
GUEST
