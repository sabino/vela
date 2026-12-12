#!/bin/bash
# Re-run the VM using verified local test inputs. This VM never gets a NIC.
set -eu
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
ln -s busybox.static "$tmp/root/bin/sh"
chmod -R 755 "$tmp/root"
(cd "$tmp/root"; find . | cpio --quiet -H newc -o --owner 0:0) >"$tmp/initrd"
cp netboot/vmlinuz "$tmp/"
docker run --rm --network none --memory=850m -v "$tmp":/vm:ro -w /vm cascadia-mini-armtest:local     timeout 120 qemu-system-arm -M virt -cpu cortex-a15 -m 512 -smp 2 -display none -monitor none -serial stdio     -kernel vmlinuz -initrd initrd -append 'console=ttyAMA0 rdinit=/init earlycon=pl011,0x09000000 random.trust_cpu=on panic=1'     -no-reboot -nic none >"$tmp/log" 2>&1
for expect in 'checks passed' WRITE_DENIED PARENT_DENIED 'result received yes' 'Workspace 0' 'Readonly 0' PROJECT_WRITE_OK 'GUEST_END 0'; do
    grep -F "$expect" "$tmp/log"
done
