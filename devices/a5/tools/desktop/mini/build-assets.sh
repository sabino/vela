#!/bin/sh
set -eu
cd "$(dirname "$0")"
b=../../../build/mini
mkdir -p "$b/assets" "$b/host" "$b/../lockscreen-native"
cc -O3 silk.c -lm -o "$b/host/silk"
"$b/host/silk" >"$b/assets/silk.rgb"
cp ../../../../../assets/Inter.ttf ../../../../../assets/OFL.txt "$b/assets/"
echo "29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031  $b/assets/Inter.ttf" | sha256sum -c
python3 ../lockscreen-native/build-art.py "$b/../lockscreen-native"
mkdir -p "$b/arm/share"
cp "$b/assets/Inter.ttf" "$b/assets/OFL.txt" "$b/assets/silk.rgb" "$b/arm/share/"
