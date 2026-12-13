#!/bin/sh
# Run as root on an existing Cascadia Alpine installation.
set -eu
umask 077
case "${1:-}" in --check|"") ;; *) echo 'Usage: sh install.sh [--check]' >&2; exit 2;; esac
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Requires root on an iPad mini P105 running Cascadia Alpine and labwc.' >&2; exit 1; }
work=$(mktemp -d /root/vela-stage.XXXXXX)
trap 'rm -rf "$work"' EXIT
cd "$work"
url=https://github.com/sabino/vela/releases/download/v1.1.0/vela-armv7.tar.gz
python3 - "$url" <<'PYTHON'
import shutil, sys, urllib.request
with urllib.request.urlopen(sys.argv[1], timeout=60) as response, open('bundle','wb') as out:
    if not response.url.startswith('https://'):
        sys.exit('HTTPS required')
    shutil.copyfileobj(response, out)
PYTHON
echo '0e3b799e1482c1d103e15045082be1aad51bd0c16b087b3151186d1b979d756a  bundle' | sha256sum -c -
tar -xzf bundle
sh ./install "$@"
