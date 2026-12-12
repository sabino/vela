#!/bin/sh
# P105: closing the Z2 loader's hardware handle shuts down both rails and
# the clock. The existing loader restores firmware and calibration on wake.
set -eu

board=$(tr '\000' '\n' </proc/device-tree/compatible)
case "$board" in apple,p105ap*) ;; *) exit 0 ;; esac
loader=/sbin/z2-boot
calibration=/lib/firmware/mtcal.bin
[ -x "$loader" ] && [ -r "$calibration" ] && [ -r /lib/firmware/P105.mtprops ] || exit 1

exec 9>/run/cascadia-digitizer-power.lock
flock -x 9

is_loader() {
    [ "$(readlink "/proc/$1/exe" 2>/dev/null || true)" = "$loader" ]
}

owner=
for pid in $(pidof z2-boot || true); do
    if is_loader "$pid"; then
        owner=$pid
        break
    fi
done

if [ -e /run/cascadia-digitizer-off ]; then
    if [ -n "$owner" ]; then
        kill -TERM "$owner"
        # Wait for the driver release before a pending wake can reopen it.
        for attempt in 1 2 3 4 5 6 7 8 9 10; do
            is_loader "$owner" || exit 0
            sleep 0.05
        done
        echo 'Cascadia: the digitizer loader did not exit' >&2
        exit 1
    fi
elif [ -z "$owner" ]; then
    log=/tmp/cascadia-digitizer.log
    setsid "$loader" -c "$calibration" >"$log" 2>&1 </dev/null 9>&- &
    owner=$!
    for attempt in $(seq 1 30); do
        if grep -q '^== READY --' "$log" && is_loader "$owner"; then
            exit 0
        fi
        kill -0 "$owner" 2>/dev/null || break
        sleep 0.05
    done
    echo 'Cascadia: the digitizer did not become ready' >&2
    exit 1
fi
