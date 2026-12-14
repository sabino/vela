#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=8028c0f0e2f0ee6295f6678599784af52191844df0f4842e415f0102cd964cd7
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) name=vela-upgrade-armv7.tar.gz; sha=2071ab1115b3aa4889f385307b04e5b2af01ae3c5bfb2ba4cba313bd80c7edc1; stage=/tmp ;;
        *) echo 'Usage: sh install.sh [--upgrade] [--check]' >&2; exit 2 ;;
    esac
done
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Requires root on an iPad mini P105 running Cascadia Alpine and labwc.' >&2; exit 1; }
work=$(mktemp -d "$stage/vela-stage.XXXXXX")
trap 'rm -rf "$work"' EXIT
cd "$work"
url=https://github.com/sabino/vela/releases/download/v1.3.1-r1/$name
python3 - "$url" <<'PYTHON'
import shutil, sys, urllib.request
with urllib.request.urlopen(sys.argv[1], timeout=60) as response, open('bundle','wb') as out:
    if not response.url.startswith('https://'):
        sys.exit('HTTPS required')
    shutil.copyfileobj(response, out)
PYTHON
echo "$sha  bundle" | sha256sum -c -
tar -xzf bundle
sh ./install ${check:+"$check"}
