#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
b=devices/a5/build/mini/host
m=devices/a5/tools/desktop/mini
cc -Os -I"$b" -I"$m" tests/local-media.c "$b"/{layer-shell,foreign,xdg-shell}.c -o "$out/media" \
  $(pkg-config --cflags --libs pangocairo fontconfig wayland-client xkbcommon json-c gio-2.0 libcurl) -lm
(cd "$out" && ./media)
