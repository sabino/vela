#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
: "${IPAD_TOOLCHAIN:?iOS ARMv7 cross-toolchain prefix required}"
src=${1:?Path to Cascadia devices/a5/app}
out=$(realpath -m "${2:?Output directory}")
export PATH="$IPAD_TOOLCHAIN/bin:$PATH"
sdk="$IPAD_TOOLCHAIN/SDK/iPhoneOS10.3.sdk"
test -d "$sdk"
mkdir -p "$out"
python3 -B prepare.py "$src" "$out"
common=(-arch armv7 -miphoneos-version-min=9.3 -marm -isysroot "$sdk" -Os -Wall -Werror -fblocks)
cc=armv7-apple-darwin-clang
"$cc" "${common[@]}" -fobjc-arc -c Manager.m -o "$out/app.o"
"$cc" "${common[@]}" -fobjc-arc -c Storage.m -o "$out/storage.o"
"$cc" "${common[@]}" "$out/app.o" "$out/storage.o" -Wl,-dead_strip,-segalign,0x4000 -framework UIKit -framework Foundation -o "$out/Cascadia"
ldid -S "$out/Cascadia"
rsvg-convert -w 76 -h 76 "$out/icon.svg" -o "$out/icon.png"
rsvg-convert -w 152 -h 152 "$out/icon.svg" -o "$out/icon@2x.png"
files=(Cascadia Info.plist index.html icon.png icon@2x.png)
if [[ -n ${VELA_BOOT_PAIR:-} ]];then
    "$cc" "${common[@]}" -I. -I"$src" -I"$out" -DCASCADIA_BUILD='"13G36"' \
      "$out/helper.c" -Wl,-dead_strip,-segalign,0x4000 -o "$out/cascadia-helper"
    ldid -S "$out/cascadia-helper"
    files+=(cascadia-helper)
    armv7-apple-darwin-otool -hv "$out/cascadia-helper"
fi
armv7-apple-darwin-otool -hv "$out/Cascadia"
armv7-apple-darwin-otool -l "$out/Cascadia" |grep -A4 LC_VERSION_MIN_IPHONEOS
(cd "$out";sha256sum "${files[@]}" >SHA256SUMS)
echo 'Built Vela for iOS 9.3.5. The installed bundle identifier stays unchanged.'
