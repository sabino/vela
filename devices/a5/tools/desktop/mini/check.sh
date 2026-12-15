#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(realpath "${1:-$here/../../../build/mini/host}")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
export MINI_ART="$out"
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-unused-parameter -I"$out" -I"$here" "$here/test.c" "$out/layer-shell.c" "$out/foreign.c" "$out/xdg-shell.c" $(pkg-config --cflags --libs pangocairo wayland-client fontconfig xkbcommon libcurl json-c gio-2.0) -lm -o tests
./tests
cc -std=gnu11 -O1 -Wall -Wextra -Werror -I"$out" -I"$here" "$here/lock-test.c" "$out/layer-shell.c" "$out/xdg-shell.c" $(pkg-config --cflags --libs pangocairo wayland-client fontconfig) -lm -o lock-tests
./lock-tests
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-unused-parameter -I"$out" -I"$here" "$here/motion-test.c" "$out/layer-shell.c" "$out/foreign.c" "$out/xdg-shell.c" $(pkg-config --cflags --libs pangocairo wayland-client fontconfig xkbcommon libcurl json-c gio-2.0) -lm -o motion-tests
./motion-tests
cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-unused-parameter -I"$out" -I"$here" "$here/touch-test.c" "$out/layer-shell.c" "$out/foreign.c" "$out/xdg-shell.c" $(pkg-config --cflags --libs pangocairo wayland-client fontconfig xkbcommon libcurl json-c gio-2.0) -lm -o touch-tests
./touch-tests
for test in surface-test selection-test multitouch-test media-test apps-ui-test navigation-test media-pressure-test voice-process-test voice-bridge-test process-view-test background-test pressure-test; do
  cc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-unused-parameter -I"$out" -I"$here" \
    "$here/$test.c" "$out/layer-shell.c" "$out/foreign.c" "$out/xdg-shell.c" \
    $(pkg-config --cflags --libs pangocairo wayland-client fontconfig xkbcommon libcurl json-c gio-2.0) -lm -o "$test"
  "./$test"
done
