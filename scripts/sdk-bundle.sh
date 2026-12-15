#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
d=devices/a5/tools/desktop
tar --owner=0 --group=0 --sort=name --mtime='2026-12-15 00:00Z' --mode='u+rwX,go+rX,go-w' \
    --transform='s,^,vela-sdk/,' -czf docs/vela-sdk.tar.gz \
    sdk apps assets skills tests/components.m VERIFICATION.md native/touch.c native/connection.h native/touch-ui.h native/touch-input.h native/touch-components.h native/style.h scripts/touch-build.sh LICENSE "$d"/mini/{*.h,*.xml,*.c,build.sh} \
    "$d"/lockscreen-native/{*.c,*.xml}
sha256sum docs/vela-sdk.tar.gz
