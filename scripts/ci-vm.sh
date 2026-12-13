#!/bin/bash
# QEMU user mode cannot validate an ARM seccomp filter. Boot an offline guest.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${CROSS:?}" "${CASCADIA_ROOT:?}"
m="$PWD/devices/a5/tools/desktop/mini"
b="$PWD/devices/a5/build/mini/arm"
vm=$(mktemp -d)
trap 'rm -rf "$vm"' EXIT
mkdir "$vm/netboot"
curl -fsSL --retry 3 \
  https://deb.debian.org/debian/dists/trixie/main/installer-armhf/20250803+deb13u8/images/netboot/vmlinuz \
  -o "$vm/netboot/vmlinuz"
curl -fsSL --retry 3 \
  https://dl-cdn.alpinelinux.org/alpine/v3.24/main/armhf/busybox-static-1.37.0-r32.apk \
  -o "$vm/busybox-static-1.37.0-r32.apk"
(cd "$vm" && sha256sum -c "$m/port/vm/SHA256SUMS")
docker build -t vela-virt:local - <"$m/port/vm/Dockerfile"
"$CROSS" -Os "$m/port/reply.c" -o "$vm/reply"
(cd "$vm" && "$m/port/vm/check.sh" "$b/codex" "$vm/reply" "$CASCADIA_ROOT/lib/ld-musl-armhf.so.1")
tests/workspace-vm.sh "$vm"
