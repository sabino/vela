#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
b=devices/a5/build/mini/host
if [ ! -s "$b/hashes.inc" ]; then env -u CROSS devices/a5/tools/desktop/mini/build.sh; fi
cc -O2 -Isdk -shared -fPIC sdk/template.c -o "$out/counter.so"
cc -O2 -I"$b" tests/player-events.c "$b"/{layer-shell,foreign,xdg-shell}.c -o "$out/player" \
  $(pkg-config --libs --cflags pangocairo fontconfig wayland-client xkbcommon json-c gio-2.0 libcurl sdl2) -lm -ldl
SDL_VIDEODRIVER=dummy MINI_ART="$PWD/assets" timeout 15 "$out/player" "$out/counter.so" "$out" counter
python3 - "$out" <<'PY'
from pathlib import Path
import sys,struct
for name,dims in [('preview',(1024,728)),('portrait',(768,984))]:
    p = Path(sys.argv[1],name+'.png')
    assert struct.unpack_from('>II',p.read_bytes(),16)==dims
print('PASS live player rotate, save, exit')
PY
