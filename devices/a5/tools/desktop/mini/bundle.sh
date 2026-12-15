#!/bin/sh
set -eu
cd "$(dirname "$0")"
root=$(realpath ../../../../..)
B=$(realpath ../../../build/mini)
D=$(mktemp -d "$B/package.XXXXXX")
dst=$D/files/usr/local
mkdir -p "$dst/bin" "$dst/libexec/cascadia-osd" "$dst/share/cascadia-mini" "$dst/share/applications"
cp integration/install integration/restore integration/AGENTS-template "$D"
mkdir -p "$D/files/etc/codex/skills" "$dst/share/vela"
cp -R "$root"/skills/vela-* "$D/files/etc/codex/skills/"
cp "$root/sdk/touch/counter.lua" "$root/sdk/touch/week.lua" "$root/sdk/touch/vitals.lua" "$root/sdk/touch/fingertips.lua" "$root/sdk/touch/components.lua" "$dst/share/vela/"
cp "$B/arm/vela-app" integration/vela-open integration/vela-control "$dst/bin/"
cp "$B/arm/vela-codex-ram" "$dst/libexec/"
if [ -x "$B/arm/vela-opaline" ]; then
    cp "$B/arm/vela-opaline" "$dst/bin/"
    mkdir -p "$D/files/etc/udev/rules.d"
    cp "$root/opaline/78-vela-vxd.rules" "$D/files/etc/udev/rules.d/"
    mkdir -p "$dst/share/vela/opaline"
    cp "$root"/opaline/COPYING "$root"/opaline/NOTICE.md \
       "$root"/opaline/ffmpeg/COPYING.LGPLv2.1 "$root"/opaline/ffmpeg/UPSTREAM-LICENSE.md "$dst/share/vela/opaline/"
fi
cp integration/mini-check integration/mini-start integration/mini-hide-keyboard integration/mini-codex integration/cascadia-desktop-settings "$dst/bin/"
cp ../rotation-lock.sh "$dst/bin/rotation-lock"
cp "$root/LICENSE" "$dst/share/cascadia-mini/COPYING"
cp integration/mini-session integration/mini-autostart integration/vela-install-gecko integration/vela-mount-codex integration/vela-install-voice "$B/arm/vela-voice-peer" "$B/arm/vela-gecko" "$B/arm/vela-browser" "$B/arm/vela-dictate" "$dst/libexec/"
cp integration/vela-web integration/vela-install-web "$B/arm/autorotate" "$root/platform/bin/"* "$dst/bin/"
for phase in post-bound post-renew; do
    mkdir -p "$D/files/etc/udhcpc/$phase"
    cp "$root/platform/lease/90-vela-clock" "$D/files/etc/udhcpc/$phase/"
done
cat > "$dst/share/applications/vela-web.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Vela Web
Exec=/usr/local/bin/vela-web
Icon=web-browser
Categories=Network;WebBrowser;
EOF
cp integration/foot.ini "$B/arm/share/"* "$dst/share/cascadia-mini/"
cp "$B"/host/ui1-*.argbz "$dst/share/cascadia-mini/"
for f in "$B"/host/wall-*.jpg; do [ ! -s "$f" ] || cp "$f" "$dst/share/cascadia-mini/"; done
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
cp -R integration/browser "$dst/share/vela/"
if [ -x "$B/arm/vela-lite" ]; then
    for item in COPYING SearchEngines start.html night.html light.css night.css;do
        test -s "$B/arm/lite/$item"
    done
    cp "$B/arm/vela-lite" "$dst/bin/"
    cp -R "$B/arm/lite" "$dst/share/vela/"
    cp "$root/lite/vela-lite.desktop" "$dst/share/applications/"
fi
for s in 'home|Home|user-home' 'controls|Control Center|preferences-system' 'notes|Notes|accessories-text-editor' 'calculator|Calculator|accessories-calculator' 'clock|Clock|preferences-system-time' 'calendar|Calendar|x-office-calendar' 'store|App Store|system-software-install' 'codex|Codex|utilities-terminal' 'library|App Library|view-grid' \
    'camera|Camera|camera-photo' 'photos|Photos|folder-pictures' 'magnifier|Magnifier|zoom-in' \
    'contacts|Contacts|address-book-new' 'reminders|Reminders|view-list' 'journal|Journal|accessories-text-editor' \
    'music|Music|folder-music' 'memos|Voice Memos|audio-input-microphone' 'books|Books|accessories-dictionary' \
    'weather|Weather|weather-clear' 'freeform|Freeform|applications-graphics' 'games|Games|applications-games' \
    'shortcuts|Shortcuts|preferences-system' 'tips|Tips|help-browser' 'maps|Maps|mark-location' 'tasks|Task Manager|utilities-system-monitor'; do
    id=${s%%|*}; line=${s#*|}; name=${line%|*}
    printf '[Desktop Entry]\nType=Application\nName=%s\nExec=/usr/local/bin/cascadia-mini %s\nIcon=%s\nTerminal=false\nCategories=Utility;\n' "$name" "$id" "${line##*|}" >"$dst/share/applications/mini-$id.desktop"
done
chmod 755 "$D/install" "$D/restore"
chmod 755 "$dst/bin/"* "$dst/libexec/mini-session" "$dst/libexec/mini-autostart" "$dst/libexec/vela-"* "$dst/libexec/cascadia-osd/p105-keys"
(cd "$D"; find files -type f | sort | xargs sha256sum >SHA256SUMS; sha256sum install restore AGENTS-template >>SHA256SUMS)
echo "$D"
