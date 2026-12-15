#!/bin/bash
# Disposable GitHub runner. Build a complete ARM sysroot from public packages.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ARM_SYSROOT:?}" "${CASCADIA_ROOT:?}" "${CROSS:?}" "${ARM_RUN:?}"
test "$ARM_SYSROOT" = "$CASCADIA_ROOT"
mkdir -p "$(dirname "$ARM_SYSROOT")"
mkdir "$ARM_SYSROOT"
docker build --platform linux/arm/v7 --build-arg WEBKIT=no -t vela-arm-test:local - <scripts/Dockerfile
container=$(docker create --platform linux/arm/v7 vela-arm-test:local)
trap 'docker rm "$container" >/dev/null' EXIT
docker export "$container" | tar -x -C "$ARM_SYSROOT" --no-same-owner lib usr
# Absolute libc symlinks refer to the guest loader, never the runner's libc.
cp -L --remove-destination "$ARM_SYSROOT/lib/ld-musl-armhf.so.1" "$ARM_SYSROOT/usr/lib/libc.so"
if [[ ! -s "$ARM_SYSROOT/usr/lib/libatomic.a" ]]; then
  cp "$(find "$ARM_SYSROOT/usr/lib/gcc" -name libatomic.a -print -quit)" "$ARM_SYSROOT/usr/lib/"
fi
m=devices/a5/tools/desktop/mini
b="$PWD/devices/a5/build/mini"
PATH="/usr/bin:$PATH" "$m/build-assets.sh"
env -u CROSS "$m/build.sh" "$b/host"
cp "$b/host/"*.pkg "$b/assets/"
"$m/check.sh"
"$m/build.sh" "$b/arm"
cp "$b/arm/"*.pkg "$b/arm/share/"
"$m/arm-test.sh"
tests/apps.sh
node tests/browser-ui.cjs
tests/local-media.sh
tests/film.sh
tests/camera-stream.sh
tests/drawing.sh
tests/connections.sh
# Host-side protocol adapter. No Objective-C runtime is shipped to the tablet.
clang -Wall -Wextra -Werror -O1 tests/components.m -o "$b/host/delegates" \
  $(pkg-config --cflags --libs pangocairo) -l:libobjc.so.4 -lm
"$b/host/delegates"
scripts/companion-build.sh
lite/arm-build.sh "$b/arm"
(cd "$(mktemp -d)" && QEMU_CPU=cortex-a9 "$ARM_RUN" "$b/arm/runtime-test")
QEMU_CPU=cortex-a9 python3 tests/peer-audio.py "$ARM_RUN" "$b/arm/voice-test"
scripts/touch-build.sh
# Build the independent player with public, pinned sources only. Playback
# fixtures and parser tests below require neither YouTube nor a user account.
video="$PWD/devices/a5/build/opaline"
export OP_VXD=yes
opaline/ffmpeg/build.sh arm "$video"
opaline/build.sh arm "$video" "$b/arm/vela-opaline"
opaline/build.sh arm "$video" "$video/test-client" test-client.c
opaline/build.sh arm "$video" "$video/test-ui" test-ui.c
QEMU_CPU=cortex-a9 "$ARM_RUN" "$video/test-client"
QEMU_CPU=cortex-a9 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$ARM_RUN" "$video/test-ui"
opaline/test-decoder.sh "$video" arm
tests/integration.sh
tests/reinstall.sh
tests/audio.sh
