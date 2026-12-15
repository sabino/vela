#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")"; pwd)
out=$(realpath "$src/../../../build/mini/arm")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
for name in test lock-test motion-test touch-test surface-test selection-test multitouch-test media-test apps-ui-test navigation-test media-pressure-test voice-process-test voice-bridge-test process-view-test background-test pressure-test; do
  "${CROSS:?set CROSS to the ARM compiler wrapper}" -std=gnu11 -Os -Wall -Wextra -Werror -Wno-unused-parameter -I"$out" -I"$src" "$src/$name.c" "$out"/{layer-shell,xdg-shell,foreign}.c -o "$name"
  MINI_ART="$out" QEMU_CPU=cortex-a9 "${ARM_RUN:?set ARM_RUN to a QEMU ARM wrapper}" "./$name"
done
