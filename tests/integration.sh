#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
"$CROSS" -I"$b" -I"$m" -Os -Wall -Werror tests/integration.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$b/integration"
docker run --rm --memory=600m --memory-swap=768m --cpus=1.25 --network none --platform linux/arm/v7 -v "$b":/arm:ro -v "$b":/out \
  -v "$m/integration":/helpers:ro -v "$PWD/sdk/touch":/sdk:ro vela-arm-test:local sh -ec '
    adduser -D -h /home/mini codexmini
    mkdir -p /home/mini/Projects /usr/local/share/vela /etc/cascadia
    chown -R codexmini:codexmini /home/mini
    cp /sdk/counter.lua /usr/local/share/vela/
    cp /arm/vela-app /usr/local/bin/
    chmod 755 /usr/local/bin/vela-app
    chmod 644 /usr/local/share/vela/counter.lua
    sed "s@/sys/class/backlight/apple-pmu-wled@/tmp/backlight@g" /helpers/vela-control > /usr/local/bin/vela-control
    chmod 755 /usr/local/bin/vela-control
    mkdir -p /tmp/backlight
    echo 2000 > /tmp/backlight/max_brightness
    vela-control brightness 45
    test "$(cat /tmp/backlight/brightness)" = 900
    vela-control auto-lock 60
    vela-control lock-sleep 10
    vela-control double-tap 1
    vela-control reduce-motion 1
    vela-control dim-wallpaper 0
    if vela-control auto-lock 1 || vela-control brightness 0 || vela-control launch ../a; then exit 1;fi
    test "$(cat /etc/cascadia/lock-timeout-seconds)" = 60
    test "$(cat /etc/cascadia/lock-screen-timeout-seconds)" = 10
    vela-control apps | grep -q foot
    MINI_ART=/arm/share timeout 75 /arm/integration
    test "$(stat -c %U /home/mini/Projects/tracker.lua)" = codexmini
    test "$(stat -c %U /home/mini/Projects/VelaApps/tracker.vela)" = codexmini
  '
