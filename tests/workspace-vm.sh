#!/bin/bash
# Pass the same trusted VM inputs used by port/vm/check.sh, including netboot/vmlinuz.
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
vm=$(realpath "${1:?pass the ARM VM inputs directory}")
(cd "$vm"; sha256sum -c "$m/port/vm/SHA256SUMS")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
root=$tmp/root
mkdir -p "$root"/{bin,dev,proc,sys,etc,lib,sbin,tmp,run,usr/bin,usr/lib,usr/local/bin,usr/local/libexec,home/mini/Projects}
tar xzf "$vm/busybox-static-1.37.0-r32.apk" -C "$root" bin/busybox.static
cp "$b/codex" "$m/integration/mini-check" "$root/usr/local/bin"
cp "$b/vela-dictate" "$m/integration/mini-session" "$root/usr/local/libexec"
ln -s busybox.static "$root/bin/sh"
"${CROSS:?set CROSS}" -I"$b" -I"$m" -DCHECK_SETUP -Os tests/assistant.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$root/client"
"$CROSS" -Os "$m/port/reply.c" -o "$root/reply"
export CASCADIA_ROOT=${CASCADIA_ROOT:-/srv/cascadia-root}
cp -L "$CASCADIA_ROOT/lib/ld-musl-armhf.so.1" "$root/lib"
ln -s ld-musl-armhf.so.1 "$root/lib/libc.so"
# Resolve DT_NEEDED recursively, without running the target as a host executable.
needed(){
  local file="$1" dep src
  for dep in $(readelf -d "$file" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'); do
    if [[ -e "$root/lib/$dep" || -e "$root/usr/lib/$dep" ]]; then continue; fi
    for src in "$CASCADIA_ROOT/usr/lib/$dep" "$CASCADIA_ROOT/lib/$dep"; do
      if [[ -f "$src" ]]; then
        cp -L "$src" "$root/usr/lib/$dep"
        needed "$root/usr/lib/$dep"
        break
      fi
    done
    test -e "$root/usr/lib/$dep"
  done
}
cp "$CASCADIA_ROOT/usr/bin/bwrap" "$root/usr/bin/bwrap"
needed "$root/usr/bin/bwrap"
needed "$root/client"
mkdir -p "$root/etc/codex"
cp -R skills "$root/etc/codex/"
needed "$root/usr/local/libexec/vela-dictate"
sed '/^\/usr\/local\/bin\/mini-check/,$d' "$m/port/vm/init" >"$root/init"
cat >>"$root/init" <<'BOOT'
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
chown -R 1000:1000 /home/mini
/reply &
# The CLI is on tmpfs in this guest. Immediately after switch_root the
# kernel can still be freeing the initramfs. Wait for the same launch
# budget as production, with a little room for the fixture and sampler.
# The 512 MiB limit and launcher memory checks remain in force.
for i in $(seq 1 20); do
    available=$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)
    if [ "$available" -ge 199680 ]; then break; fi
    sleep 1
done
echo "Post-boot guest memory (KiB) $available"
# Sample resident memory inside Linux. Each number is one process, not a sum.
codex_rss() {
    for pid in $(pidof codex 2>/dev/null); do
        awk '/^VmRSS:/{print $2}' /proc/"$pid"/status 2>/dev/null
    done
}
/client &
client=$!
while kill -0 "$client" 2>/dev/null; do
    codex_rss >>/tmp/rss
    sleep 0.5
done
wait "$client"
result=$?
awk '{if ($1>m) m=$1} END{print "Largest sampled Codex RSS in guest (KiB)", m+0}' /tmp/rss
sleep 2
if test -z "$(codex_rss)"; then echo CODEX_EXIT_OK; fi
free -m
if test "$(cat /home/mini/Projects/arm-test.txt)" = mini-armv7; then
    echo 'CHAT_PROJECT_WRITE_OK'
fi
echo "GUEST_END $result"
poweroff -f
BOOT
cp "$m/port/vm/boot" "$root/"
split -b 8M "$root/usr/local/bin/codex" "$root/part-"
: > "$root/usr/local/bin/codex"
chmod -R 755 "$root"
(cd "$root"; find . | cpio --quiet -H newc -o --owner 0:0) | gzip -1 >"$tmp/initrd"
cp "$vm/netboot/vmlinuz" "$tmp/"
docker run --rm --network none --memory=850m --memory-swap=1024m --cpus=1.25 -v "$tmp":/vm:ro -w /vm --entrypoint timeout "${VELA_VM_IMAGE:-vela-virt:local}" \
  260 qemu-system-arm -accel tcg,tb-size=64 -M virt -cpu cortex-a15 -m 512 -smp 2 -display none -monitor none -serial stdio \
  -kernel vmlinuz -initrd initrd -append 'console=ttyAMA0 rdinit=/boot rootfstype=ramfs earlycon=pl011,0x09000000 random.trust_cpu=on panic=1' \
  -no-reboot -nic none > "$tmp/log" 2>&1 || { tail -25 "$tmp/log"; exit 2; }
grep -q GUEST_READY "$tmp/log" || { tail -20 "$tmp/log"; exit 2; }
sed -n '/GUEST_READY/,$p' "$tmp/log"
for msg in 'checks passed' 'result received yes' 'CHAT_PROJECT_WRITE_OK' 'CODEX_EXIT_OK' 'GUEST_END 0'; do
    grep -Fq "$msg" "$tmp/log"
done
