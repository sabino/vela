#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=ede691a9be3a0490fc03736e781c2d9a6f8e5aabe7f86fdf8a23582a2a5787b5
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) test "$stage" = /root; name=vela-upgrade-armv7.tar.gz; sha=9a3f6562eba5e713ff545d1bbeed65765df08d8ed3a6fa2c1bb22cff9a77e537; stage=/tmp ;;
        --compact) test "$stage" = /root; name=vela-compact-armv7.tar.gz; sha=99cba688b5aeecafc0a0862eacead7ea3dbdd1e1e940e565ce41d92aadbae766; stage=/tmp ;;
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
url=https://github.com/sabino/vela/releases/download/v1.4.1/$name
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
