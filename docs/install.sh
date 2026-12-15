#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=ea764441634419ae528396252f05008c48e8d44f12aae32028ac5146466c0df8
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) test "$stage" = /root; name=vela-upgrade-armv7.tar.gz; sha=8f02bc5e17e95af1c708915bde640ebac2d2f651349f2b06e56960aeca33482c; stage=/tmp ;;
        --compact) test "$stage" = /root; name=vela-compact-armv7.tar.gz; sha=545856cd9a1c5a9795a8e878eb111a1ef4b46a62ec95e611ace5f5709559ff8f; stage=/tmp ;;
        *) echo 'Usage: sh install.sh [--upgrade|--compact] [--check]' >&2; exit 2 ;;
    esac
done
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Requires root on an iPad mini P105 running Cascadia Alpine and labwc.' >&2; exit 1; }
# On the P105 the verified input and output share a RAM filesystem.
# As the tar reader consumes an input segment, release its pages.
chunked=0
if [ "$name" = vela-compact-armv7.tar.gz ]; then
    minimum=265000
    if command -v split >/dev/null 2>&1; then
        chunked=1
        minimum=188416
    fi
    test "$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)" -gt "$minimum" ||
        { echo "Close apps before preparing the compact install." >&2; exit 1; }
fi
work=$(mktemp -d "$stage/vela-stage.XXXXXX")
scratch=0
cleanup(){
    cd /
    if [ "$scratch" = 1 ]; then
        umount "$work" && rmdir "$work"
    else
        rm -rf "$work"
    fi
}
trap cleanup EXIT
if [ "$name" = vela-compact-armv7.tar.gz ]; then
    if [ "$chunked" = 1 ];then
        mount -t tmpfs -o size=152m,mode=0700,nosuid,nodev tmpfs "$work"
    else
        mount -t tmpfs -o size=244m,mode=0700,nosuid,nodev tmpfs "$work"
    fi
    scratch=1
fi
cd "$work"
set -o pipefail
save_archive(){
    if [ "$chunked" = 1 ]; then
        LC_ALL=C split -b 2097152 - part-
    else
        cat > bundle
    fi
}
extract_verified(){
    if [ "$chunked" = 1 ]; then
        export LC_ALL=C
        set -- part-??
        test -f "$1"
        digest=$(cat "$@" | sha256sum)
        test "${digest%% *}" = "$sha" ||
            { echo 'Checksum mismatch. Installation cancelled.' >&2; exit 1; }
        for part in "$@"; do
            cat "$part"
            rm "$part"
        done | tar -xzf -
    else
        echo "$sha  bundle" | sha256sum -c -
        tar -xzf bundle
        rm bundle
    fi
}

url=https://github.com/sabino/vela/releases/download/v1.7.0/$name
python3 - "$url" <<'PYTHON' | save_archive
import shutil, sys, urllib.request
with urllib.request.urlopen(sys.argv[1], timeout=60) as response:
    if not response.url.startswith('https://'):
        sys.exit('HTTPS required')
    shutil.copyfileobj(response, sys.stdout.buffer)
PYTHON
extract_verified
sh ./install ${check:+"$check"}
