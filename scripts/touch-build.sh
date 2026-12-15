#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/devices/a5/build/mini"
mkdir -p "$out/arm" "$out/licenses"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
curl -fsSL --retry 2 https://www.lua.org/ftp/lua-5.4.9.tar.gz -o "$tmp/lua.tar.gz"
(cd "$tmp"; echo '2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6  lua.tar.gz' | sha256sum -c
tar xzf lua.tar.gz --strip-components=1)
tail -n 25 "$tmp/src/lua.h" > "$out/licenses/LUA-LICENSE"
grep -q 'Permission is hereby granted' "$out/licenses/LUA-LICENSE"
docker run --rm --memory=600m --memory-swap=768m --cpus=1.25 --network none --platform linux/arm/v7 --user "$(id -u):$(id -g)" \
-v "$tmp":/lua -v "$PWD/native":/native:ro -v "$PWD/sdk":/sdk:ro -v "$out/arm":/out -w /lua/src \
"${VELA_IMAGE:-vela-arm-test:local}" sh -ec '
  make -j1 liblua.a MYCFLAGS="-Os -ffunction-sections -fdata-sections"
  cc -Os -s -fstack-protector-strong -Wl,-z,relro,-z,now,--gc-sections -Werror -Wall -Wextra -Wno-unused-parameter \
    -I. -I/sdk/touch /native/touch.c liblua.a $(pkg-config --cflags --libs gtk+-3.0 libcurl json-c fontconfig) -lm -o /out/vela-app
'
