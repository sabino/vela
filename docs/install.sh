#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=43c7ab5a8b1d7870b9b3dd3606c2b035c5e2cfb2875c88bc498b834b552cf258
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) test "$stage" = /root; name=vela-upgrade-armv7.tar.gz; sha=7ec4c4b1132869bd994f7e84c02307ce574e6544caa5ab5d93bb6fbf0301ace0; stage=/tmp ;;
        --compact) test "$stage" = /root; name=vela-compact-armv7.tar.gz; sha=6a924712cf397fb67862d505de4ad12e572096ca4a01531af1b90f4b4b1893f5; stage=/tmp ;;
        *) echo 'Usage: sh install.sh [--upgrade|--compact] [--check]' >&2; exit 2 ;;
    esac
done
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Requires root on an iPad mini P105 running Cascadia Alpine and labwc.' >&2; exit 1; }
if [ "$name" = vela-compact-armv7.tar.gz ]; then
    test "$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)" -gt 265000 ||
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
# P105 /tmp is normally 128 MiB. The verified archive and extracted
# image briefly coexist. A private, capped tmpfs avoids staging in NAND.
if [ "$name" = vela-compact-armv7.tar.gz ]; then
    mount -t tmpfs -o size=236m,mode=0700,nosuid,nodev tmpfs "$work"
    scratch=1
fi
cd "$work"
url=https://github.com/sabino/vela/releases/download/v1.6.0/$name
python3 - "$url" <<'PYTHON'
import shutil, sys, urllib.request
with urllib.request.urlopen(sys.argv[1], timeout=60) as response, open('bundle','wb') as out:
    if not response.url.startswith('https://'):
        sys.exit('HTTPS required')
    shutil.copyfileobj(response, out)
PYTHON
echo "$sha  bundle" | sha256sum -c -
tar -xzf bundle
rm bundle
sh ./install ${check:+"$check"}
