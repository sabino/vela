#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for name in utilities games voice; do
  cc -O2 "tests/$name.c" -o "$out/$name" $(pkg-config --libs --cflags libcurl json-c) -lm
  "$out/$name"
  if [ -n "${CROSS:-}" ]; then
    "$CROSS" -Os "tests/$name.c" -o "$out/$name-arm"
    QEMU_CPU=cortex-a9 "${ARM_RUN:?set ARM_RUN}" "$out/$name-arm"
  fi
done
