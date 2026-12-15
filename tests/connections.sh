#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cc -Wall -Wextra -Werror -Wno-unused-parameter -Os -Isdk/touch tests/connections.c \
    -o "$work/check" $(pkg-config --cflags --libs gtk+-3.0 lua5.4 libcurl json-c fontconfig) -lm
"$work/check"
