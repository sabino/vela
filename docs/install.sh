#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=99c1494cb6263e333987016f34b1f1d8a9baea65e2e52f5e2bf34becc521fc0a
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) name=vela-upgrade-armv7.tar.gz; sha=80de53bac29815d3f002dae7415ba5114d1abadc0bab0271c18383c1e3e7f7e4; stage=/tmp ;;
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
url=https://github.com/sabino/vela/releases/download/v1.3.1/$name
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
