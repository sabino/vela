#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=f3180577138a3e26acc059f0e2ea7a4c40c3ffa703ce147b0299dcde8db92eb2
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) name=vela-upgrade-armv7.tar.gz; sha=56f337e25a016845c1d0d6a17d0e00d05f86e81d69715b944b79c9368309214a; stage=/tmp ;;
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
url=https://github.com/sabino/vela/releases/download/v1.4.0/$name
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
