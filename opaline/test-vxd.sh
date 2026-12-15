#!/usr/bin/env bash
# Exercise the asynchronous NV12 path on a host without a decoder device.
# The test software plugin is never used by the installed ARM player.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(realpath "$1")
test -s "$root/host/libavcodec/libavcodec.a"
test -s "$root/fixtures/av.mp4" || { echo "Run test-decoder.sh first." >&2; exit 2; }
export OP_VXD=yes
export OPALINE_TEST_PLUGINS=${OPALINE_TEST_PLUGINS:-$(pkg-config --variable=pluginsdir gstreamer-1.0)}
for name in app coreelements libav videoparsersbad videoconvertscale; do
    test -s "$OPALINE_TEST_PLUGINS/libgst$name.so" || { echo "Missing GStreamer plugin $name" >&2; exit 2; }
done
cd "$root/fixtures"
for mode in playback recovery; do
    options=()
    if [[ "$mode" = recovery ]]; then options+=(-DOPALINE_VXD_ERROR); fi
    "$here/ffmpeg/cc" host "$root" -DOPALINE_TEST -DOPALINE_VXD_FIXTURE \
        -Wall -Wextra -Werror -s "${options[@]}" "$here/decoder.c" \
        "$here/test-decoder.c" -o "$root/test-nv12-$mode"
    timeout 25 "$root/test-nv12-$mode" source
    timeout 45 "$root/test-nv12-$mode"
done
