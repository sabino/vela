#!/usr/bin/env bash
# Build one independent executable against the minimal FFmpeg libraries.
set -euo pipefail
cd "$(dirname "$0")"
mode=${1:?host or arm}
work=$(realpath "$2")
out=${3:?Output path}
entry=${4:-main.c}
lib=()
extra=()
if [[ "$mode" = arm ]]; then
 s="$ARM_SYSROOT/usr"
 a="$CASCADIA_ROOT/usr/lib"
 for dir in "$s/lib/glib-2.0/include" "$s"/include/{glib-2.0,cairo,pango-1.0,harfbuzz,freetype2}; do extra+=(-isystem "$dir"); done
 if test -n "${VELA_JPEG_INCLUDE:-}"; then extra+=(-idirafter "$VELA_JPEG_INCLUDE");fi
 for f in cairo:2 pango-1.0:0 pangocairo-1.0:0 glib-2.0:0 gobject-2.0:0 json-c:5 jpeg:8 crypto:3; do lib+=("$a/lib${f%:*}.so.${f#*:}");done
else
 extra+=($(pkg-config --cflags pangocairo json-c openssl libjpeg))
 lib+=($(pkg-config --libs pangocairo json-c libcrypto libjpeg))
fi
sources=(decoder.c client.c)
if [[ "$entry" = main.c || "$entry" = test-ui.c ]];then sources+=(jobs.c library.c);fi
ffmpeg/cc "$mode" "$work" -Wall -Wextra -Werror -fstack-protector-strong \
  -Wl,-z,relro,-z,now -s "${extra[@]}" "${sources[@]}" "$entry" "${lib[@]}" -o "$out"
