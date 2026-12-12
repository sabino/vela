#!/bin/bash
# One-shot host command. Never schedules future work or restarts the session.
set -euo pipefail
if [[ $# != 3 || ! "$1" =~ ^--(check|install)$ || ! "$2" =~ ^[a-zA-Z0-9][.a-zA-Z0-9-]*$ ]]; then
    echo "usage: ./deploy.sh --check|--install HOST /path/to/cascadia-mini-armv7.tar.gz" >&2
    exit 2
fi
archive=$3
test -s "$archive"
digest=$(sha256sum < "$archive" | cut -d' ' -f1)
client=(ssh -o BatchMode=yes -o ConnectTimeout=5 -o StrictHostKeyChecking=yes -o IdentitiesOnly=yes -i "${CASCADIA_KEY:-$HOME/.ssh/cascadia}" "root@$2")
stage=$("${client[@]}" 'set -eu
  test "$(id -u)" = 0
  test -s /etc/alpine-release
  tr "\000" "\n" < /proc/device-tree/compatible | grep -Fxq apple,p105ap
  test -s /etc/xdg/labwc/autostart
  case "$(uname -m)" in armv7*) ;; *) exit 1;; esac
  umask 077
  mktemp -d /root/mini-stage.XXXXXX')
[[ "$stage" =~ ^/root/mini-stage\.[A-Za-z0-9]{6}$ ]] || exit 1
trap '"${client[@]}" "rm -rf $stage" || printf "Staging directory remains at %s\\n" "$stage" >&2' EXIT
"${client[@]}" "umask 077; cat > '$stage/archive'" <"$archive"
"${client[@]}" "cd '$stage' && echo '$digest  archive' | sha256sum -c - && tar xzf archive && sh install --check"
if [[ "$1" == --install ]]; then
    "${client[@]}" "cd '$stage' && sh install && /usr/local/bin/mini-check"
fi
