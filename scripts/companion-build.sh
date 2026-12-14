#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out="devices/a5/build/mini/arm"
mkdir -p "$out"
docker run --rm --memory=600m --memory-swap=768m --cpus=1 --network none --platform linux/arm/v7 --user "$(id -u):$(id -g)" -v "$PWD/native":/src:ro -v "$PWD/devices/a5/tools":/tools:ro -v "$PWD/$out":/out -w /src "${VELA_IMAGE:-vela-arm-test:local}" sh -ec '
flags="-O2 -s -Wall -Wextra -Werror -Wno-unused-parameter -fstack-protector-strong -Wl,-z,relro,-z,now"
cc $flags -Os -static /tools/p105-keys.c -o /out/p105-keys
cc $flags autorotate.c -o /out/autorotate
cc $flags gecko.c -o /out/vela-gecko
cc $flags -Os codex-ram.c -o /out/vela-codex-ram
cc $flags -Os -DVELA_RUNTIME_TEST codex-ram.c -o /out/runtime-test
cc $flags -Os voice-peer.c -o /out/vela-voice-peer -ldatachannel -lopus -ljson-c
cc $flags -Os -DVELA_TRANSPORT_TEST voice-peer.c -o /out/voice-test -ldatachannel -lopus -ljson-c
cc $flags web.c -o /out/vela-browser $(pkg-config --cflags --libs gtk+-3.0) -ldl
cc $flags dictate.c -o /out/vela-dictate $(pkg-config --cflags --libs libcurl json-c)
'
