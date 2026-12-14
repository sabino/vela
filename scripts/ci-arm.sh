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
scripts/companion-build.sh
QEMU_CPU=cortex-a9 python3 tests/peer-audio.py "$ARM_RUN" "$b/arm/voice-test"
scripts/touch-build.sh
tests/integration.sh
tests/reinstall.sh
tests/audio.sh
