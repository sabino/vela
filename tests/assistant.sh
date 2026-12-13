#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
"${CROSS:?set CROSS}" -I"$b" -I"$m" -Os tests/assistant.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$b/assistant-test"
python3 tests/app-replies.py > "$b/app-replies"
"$CROSS" -Os "$m/port/reply.c" -o "$b/reply"
# Only mount the private disposable compositor specified by the tester.
seat=()
if [[ -n "${VELA_TEST_SEAT:-}" ]]; then
  test -S "$VELA_TEST_SEAT/wayland-0"
  seat=(-v "$VELA_TEST_SEAT:/tmp/xdg-0:ro" -e XDG_RUNTIME_DIR=/tmp/xdg-0
        -e WAYLAND_DISPLAY=wayland-0 -e VELA_TEST_LAUNCH=1)
fi
docker run --rm --memory=600m --memory-swap=768m --cpus=1.25 "${seat[@]}" --network none --platform linux/arm/v7 -v "$b":/arm:ro -v "$m/integration":/scripts:ro -v "$PWD/skills":/skills:ro -v "$PWD/sdk/touch":/touch:ro "${VELA_IMAGE:-vela-arm-test:local}" sh -ec '
  adduser -D -h /home/mini codexmini
  mkdir -p /home/mini/.codex /home/mini/Projects /usr/local/libexec
  mkdir -p /etc/codex /usr/local/share/vela
  cp -R /skills /etc/codex/
  cp /touch/counter.lua /usr/local/share/vela/
  chmod -R a+rX /etc/codex/skills /usr/local/share/vela
  cp /arm/codex /arm/vela-app /scripts/vela-open /usr/local/bin
  cp /scripts/mini-session /arm/vela-dictate /usr/local/libexec
  chmod 755 /usr/local/bin/vela-open /usr/local/libexec/* /usr/local/bin/codex /usr/local/bin/vela-app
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
  /arm/reply /arm/app-replies &
  timeout 190 /arm/assistant-test
  sed "s/My week/This week/" /touch/week.lua > /tmp/expected.lua
  cmp /tmp/expected.lua /home/mini/Projects/week.lua
  su -s /bin/sh -c "cd /home/mini/Projects && vela-app read week" codexmini | cmp /tmp/expected.lua -
  test -s /home/mini/Projects/VelaApps/week.vela
  test "$(stat -c %U /home/mini/Projects/VelaApps/week.vela)" = codexmini
  if test -n "$VELA_TEST_LAUNCH"; then
    echo "Tap a day in Week on the private test seat"
    state=/home/mini/Projects/VelaApps/week.state
    for i in $(seq 1 90); do
      test -s "$state" && break
      sleep 1
    done
    grep -Eq "^[01]{21}$" "$state"
    grep -q 1 "$state"
    echo "PASS launched Week and saved a tap"
  fi
  echo "PASS scripted on-device Lua build, Calculator launch and follow-up app update"
'
