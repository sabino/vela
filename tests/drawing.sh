#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/host"
m="$PWD/devices/a5/tools/desktop/mini"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cc -Os -Wall -Wextra -Werror -Wno-unused-parameter -I"$b" -I"$m" tests/drawing.c "$b"/{layer-shell,xdg-shell,foreign}.c \
  -Wl,--wrap=g_file_set_contents_full -o "$work/drawing" \
  $(pkg-config --cflags --libs pangocairo fontconfig wayland-client xkbcommon json-c gio-2.0 libcurl) -lm
(cd "$work"; ./drawing)
