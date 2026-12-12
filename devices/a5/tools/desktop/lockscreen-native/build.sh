#!/bin/sh
# Build with the local compiler, or run from an armv7 Alpine build container.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-"$here/../../../build/lockscreen-native"}
mkdir -p "$out"
protocols=$(pkg-config --variable=pkgdatadir wayland-protocols)
cd "$out"
wayland-scanner client-header "$here/wlr-layer-shell-unstable-v1.xml" layer-shell.h
wayland-scanner private-code "$here/wlr-layer-shell-unstable-v1.xml" layer-shell.c
wayland-scanner private-code "$protocols/stable/xdg-shell/xdg-shell.xml" xdg-shell.c
${CC:-cc} -O2 -Wall -Wextra -Werror -I. $(pkg-config --cflags wayland-client cairo pangocairo fontconfig) \
    "$here/lockscreen.c" layer-shell.c xdg-shell.c \
    -o cascadia-lockscreen $(pkg-config --libs wayland-client cairo pangocairo fontconfig) -lm
