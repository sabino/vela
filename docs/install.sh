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
url=https://github.com/sabino/vela/releases/download/v1.0.0/vela-armv7.tar.gz
python3 - "$url" <<'PYTHON'
import shutil, sys, urllib.request
with urllib.request.urlopen(sys.argv[1], timeout=60) as response, open('bundle','wb') as out:
    if not response.url.startswith('https://'):
        sys.exit('HTTPS required')
    shutil.copyfileobj(response, out)
PYTHON
echo 'ad1d79a8f0b14a0debc16f8e17744f2dba68ad3f617ca85bfa48abfba152912a  bundle' | sha256sum -c -
tar -xzf bundle
sh ./install "$@"
