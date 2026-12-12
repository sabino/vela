#!/bin/sh
set -eu
cd "$(dirname "$0")"
B=$(realpath ../../../build/mini)
D=$(mktemp -d "$B/package.XXXXXX")
dst=$D/files/usr/local
mkdir -p "$dst/bin" "$dst/libexec/cascadia-osd" "$dst/share/cascadia-mini" "$dst/share/applications" "$D/files/etc/xdg/waybar-cascadia"
cp integration/install integration/restore integration/AGENTS-template "$D"
cp integration/mini-check integration/mini-start integration/mini-hide-keyboard integration/mini-codex integration/cascadia-desktop-settings "$dst/bin/"
cp integration/mini-session "$dst/libexec/"
cp integration/foot.ini "$B/arm/share/"* "$dst/share/cascadia-mini/"
cp "$B/arm/cascadia-mini" "$B/arm/cascadia-lockscreen" "$dst/bin/"
mkdir -p "$dst/share/cascadia-lockscreen" "$dst/sbin"
cp "$B"/../lockscreen-native/*.rgb "$dst/share/cascadia-lockscreen/"
cp ../osd-keys.sh "$dst/sbin/cascadia-osd-keys"
cp ../idle-lock.sh "$dst/sbin/cascadia-idle-lock"
cp ../digitizer-power.sh "$dst/sbin/cascadia-digitizer-power"
cp "$B/arm/p105-keys" "$dst/libexec/cascadia-osd/"
if [ -f "$B/arm/codex" ]; then
    cp "$B/arm/codex" "$dst/bin/"
    cp -r "$B/licenses" "$dst/share/cascadia-mini/"
    cp port/armv7.patch port/PORT-NOTICE "$dst/share/cascadia-mini/licenses/"
fi
cp integration/waybar.jsonc "$D/files/etc/xdg/waybar-cascadia/config.jsonc"
cp integration/waybar.css "$D/files/etc/xdg/waybar-cascadia/style.css"
for s in 'home|Home|user-home' 'controls|Control Center|preferences-system' 'notes|Notes|accessories-text-editor' 'calculator|Calculator|accessories-calculator' 'clock|Clock|preferences-system-time' 'calendar|Calendar|x-office-calendar' 'store|App Store|system-software-install' 'codex|Codex|utilities-terminal' 'library|App Library|view-grid'; do
    id=${s%%|*}; line=${s#*|}; name=${line%|*}
    printf '[Desktop Entry]\nType=Application\nName=%s\nExec=/usr/local/bin/cascadia-mini %s\nIcon=%s\nTerminal=false\nCategories=Utility;\n' "$name" "$id" "${line##*|}" >"$dst/share/applications/mini-$id.desktop"
done
chmod 755 "$D/install" "$D/restore"
chmod 755 "$dst/bin/"* "$dst/libexec/mini-session" "$dst/libexec/cascadia-osd/p105-keys"
(cd "$D"; find files -type f | sort | xargs sha256sum >SHA256SUMS; sha256sum install restore AGENTS-template >>SHA256SUMS)
echo "$D"
