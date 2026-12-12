#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
"${CROSS:?set CROSS}" -I"$b" -I"$m" -Os tests/assistant.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$b/assistant-test"
sed 's/for (int n = 1/for (int n = 2/' "$m/port/reply.c" > "$b/one-reply.c"
"$CROSS" -Os "$b/one-reply.c" -o "$b/reply"
docker run --rm --network none --platform linux/arm/v7 -v "$b":/arm:ro -v "$m/integration":/scripts:ro "${VELA_IMAGE:-vela-arm-test:local}" sh -ec '
  adduser -D -h /home/mini codexmini
  mkdir -p /home/mini/.codex /home/mini/Projects /usr/local/libexec
  cp /arm/codex /usr/local/bin
  cp /scripts/mini-session /arm/vela-dictate /usr/local/libexec
  chmod 755 /usr/local/libexec/* /usr/local/bin/codex
  cat > /home/mini/.codex/config.toml <<CONFIG
model="gpt-5.2"
model_provider="fixture"
[model_providers.fixture]
name="Fixture"
base_url="http://127.0.0.1:8123/v1"
wire_api="responses"
request_max_retries=0
stream_max_retries=0
CONFIG
  chown -R codexmini:codexmini /home/mini
  /arm/reply &
  timeout 110 /arm/assistant-test
'
