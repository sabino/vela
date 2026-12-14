#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
check=
name=vela-armv7.tar.gz
sha=22dc5f2a1bcc311661cbf1ab609f70303973bdb6dab61b2af8667229a3edba73
stage=/root
for arg in "$@"; do
    case "$arg" in
        --check) check=--check ;;
        --upgrade) name=vela-upgrade-armv7.tar.gz; sha=4cdbbb8333aaf432d818d5c3bf7913dec40c7924b8b094ea066c9e88a2966882; stage=/tmp ;;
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
url=https://github.com/sabino/vela/releases/download/v1.3.0/$name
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
