#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=811a63d28fee6e5b3bf24d86696ad15bdaf85f28fa5d503e19e7b6a6f72875e8
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) test "$stage" = /root; name=vela-upgrade-armv7.tar.gz; sha=7643286d5c1c603a5960513830cba25f4ee64d0ccc14113b2f827f38d77fc9bc; stage=/tmp ;;
        --compact) test "$stage" = /root; name=vela-compact-armv7.tar.gz; sha=58c70da065b535134483bdfb88a530b93c7968b93ce0661b5670912f1b2f0acf; stage=/tmp ;;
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
url=https://github.com/sabino/vela/releases/download/v1.5.0/$name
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
