#!/usr/bin/env bash
set -euo pipefail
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
armv7-apple-darwin-clang "${common[@]}" -c "$out/app.m" -o "$out/app.o"
armv7-apple-darwin-clang "${common[@]}" -fobjc-arc -c Storage.m -o "$out/storage.o"
armv7-apple-darwin-clang "${common[@]}" "$out/app.o" "$out/storage.o" -Wl,-segalign,0x4000 -framework UIKit -framework Foundation -o "$out/Cascadia"
ldid -S "$out/Cascadia"
armv7-apple-darwin-otool -hv "$out/Cascadia"
armv7-apple-darwin-otool -l "$out/Cascadia" |grep -A4 LC_VERSION_MIN_IPHONEOS
(cd "$out";sha256sum Cascadia index.html >SHA256SUMS)
echo 'Built only the app front end and HTML. Existing boot helpers stay in place.'
