#!/usr/bin/env bash
# ARM_SYSROOT points to an extracted Alpine ARMv7 development image.
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
: "${ARM_SYSROOT:?Set ARM_SYSROOT to the Alpine ARMv7 tree}"
export HOST=arm-vela-linux-musleabihf
export PATH="$base/cross:$PATH"
export LITE_CC="$HOST-gcc" AR=llvm-ar RANLIB=llvm-ranlib STRIP=llvm-strip
export LITE_HEADERS="${LITE_HEADERS:-$ARM_SYSROOT/usr/include}"
export LITE_LIB="${LITE_LIB:-$ARM_SYSROOT/usr/lib}"
export LITE_CRT="${LITE_CRT:-$ARM_SYSROOT/usr/lib/Scrt1.o}"
export LITE_GCC="$(dirname "$(find "$ARM_SYSROOT/usr" -name libgcc.a -print -quit)")"
export PKG_CONFIG_LIBDIR="${LITE_PC:-$ARM_SYSROOT/usr/lib/pkgconfig}:/usr/share/pkgconfig"
test -r "$LITE_GCC/libgcc.a"
test -r "$LITE_CRT"
test -s "$ARM_SYSROOT/usr/lib/libc.so"
"$base/build.sh" "$@"
llvm-readelf -h "$1/vela-lite" | grep -E 'Machine:.*ARM'
needed=$(llvm-readelf -d "$1/vela-lite")
if grep -Eiq 'webkit|javascript|mozjs|libwebp' <<< "$needed";then
    echo 'Unexpected hard dependency in Web Lite' >&2
    exit 1
fi
