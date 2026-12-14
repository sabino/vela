#!/bin/sh
set -eu
cd "$(dirname "$0")"
here=$PWD
out=${1:-../../../build/mini/host}
mkdir -p "$out"
cd "$out"
proto=$(pkg-config --variable=pkgdatadir wayland-protocols)
for i in layer-shell foreign xdg-shell; do
  case $i in
    layer-shell) xml=$here/../lockscreen-native/wlr-layer-shell-unstable-v1.xml;;
    foreign) xml=$here/foreign.xml;;
    xdg-shell) xml=$proto/stable/xdg-shell/xdg-shell.xml;;
  esac
  wayland-scanner client-header "$xml" "$i.h"
  wayland-scanner private-code "$xml" "$i.c"
done
libs=""
if [ -z "${CROSS:-}" ]; then
    libs=$(pkg-config --cflags --libs wayland-client pangocairo xkbcommon fontconfig libcurl json-c gio-2.0)
    libs="$libs -lm"
fi
cc=${CROSS:-cc}
set -- -std=gnu11 -Os -Wall -Wextra -Werror -Wno-unused-parameter -I. -I"$here"
id=0
for name in convert sketch focus; do
    "$cc" "$@" -fPIC -shared -DAPP=$id "$here/extras.c" -o "$name.pkg" $libs
    id=$((id+1))
done

for app in pairs glow trio; do
    "$cc" "$@" -fPIC -shared "$here/../../../../../apps/$app.c" -o "$app.pkg" $libs
done
for name in convert sketch focus pairs glow trio; do
    sha256sum "$name.pkg" | awk '{print "\"" $1 "\","}'
done > hashes.inc
"$cc" "$@" "$here/mini.c" layer-shell.c xdg-shell.c foreign.c -o cascadia-mini $libs
"$cc" "$@" "$here/../lockscreen-native/lockscreen.c" layer-shell.c xdg-shell.c -o cascadia-lockscreen $libs
# Use the same face for text geometry on the runner as on the tablet.
# The qemu test root may not contain any system font configuration.
cp "$here/../../../../../assets/Inter.ttf" .
# Only a native compiler can run the artwork generator. It uses the same
# labels, key layout and Cairo paint functions as the ARM launcher.
if [ -z "${CROSS:-}" ]; then
    "$cc" "$@" "$here/ui-art.c" layer-shell.c xdg-shell.c foreign.c -o ui-art $libs
    MINI_ART="$PWD" ./ui-art
fi
