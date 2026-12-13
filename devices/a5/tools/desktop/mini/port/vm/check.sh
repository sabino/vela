#!/bin/bash
# Re-run the VM using verified local test inputs. This VM never gets a NIC.
set -euo pipefail
here=$(cd "$(dirname "$0")"; pwd)
codex=$(realpath "${1:?path to the ARM Codex binary}")
reply=$(realpath "${2:?path to ARM executable built from reply.c}")
musl=$(realpath "${3:?Alpine ARM lib/ld-musl-armhf.so.1}")
sha256sum -c "$here/SHA256SUMS"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/root"/{bin,dev,proc,sys,etc,lib,sbin,tmp,run,usr/bin,usr/local/bin,home/mini/Projects}
tar xzf busybox-static-1.37.0-r32.apk -C "$tmp/root" bin/busybox.static
cp "$here"/{init,test} "$tmp/root/"
cp "$codex" "$tmp/root/usr/local/bin/codex"
cp "$here/../../integration/mini-check" "$tmp/root/usr/local/bin/"
cp "$reply" "$tmp/root/reply"
cp "$musl" "$tmp/root/lib/ld-musl-armhf.so.1"
ln -s ld-musl-armhf.so.1 "$tmp/root/lib/libc.so"
alpine=$(dirname "$(dirname "$musl")")
cp "$alpine/usr/bin/bwrap" "$tmp/root/usr/bin/"
cp -L "$alpine/usr/lib/libcap.so.2" "$tmp/root/lib/"
ln -s busybox.static "$tmp/root/bin/sh"
cp "$here/boot" "$tmp/root/"
split -b 8M "$tmp/root/usr/local/bin/codex" "$tmp/root/part-"
: > "$tmp/root/usr/local/bin/codex"
chmod -R 755 "$tmp/root"
(cd "$tmp/root"; find . | cpio --quiet -H newc -o --owner 0:0) | gzip -1 >"$tmp/initrd"
cp netboot/vmlinuz "$tmp/"
docker run --rm --network none --memory=850m --memory-swap=1024m --cpus=1.25 -v "$tmp":/vm:ro -w /vm vela-virt:local \
  timeout 240 qemu-system-arm -accel tcg,tb-size=64 -M virt -cpu cortex-a15 -m 512 -smp 2 -display none -monitor none -serial stdio \
  -kernel vmlinuz -initrd initrd -append 'console=ttyAMA0 rdinit=/boot rootfstype=ramfs earlycon=pl011,0x09000000 random.trust_cpu=on panic=1' \
  -no-reboot -nic none >"$tmp/log" 2>&1 || { tail -25 "$tmp/log"; exit 2; }
grep -q GUEST_READY "$tmp/log" || { tail -20 "$tmp/log"; exit 2; }
sed -n '/GUEST_READY/,$p' "$tmp/log" | sed -E 's/\x1B\[[0-9;]*m//g; /session id:/d; s/\r$//'
for expect in 'checks passed' WRITE_DENIED PARENT_DENIED 'result received yes' 'Workspace 0' 'Readonly 0' PROJECT_WRITE_OK 'GUEST_END 0'; do
    grep -Fq "$expect" "$tmp/log"
done
