#!/bin/sh
# Use the desktop button service on roots booted with an older initramfs.
# The normal boot service stays available as a fallback.
set -eu

stock=/sbin/p105-keys
updated=/usr/local/libexec/cascadia-osd/p105-keys
log=/tmp/p105-keys.log

[ -x "$updated" ] || exit 0
exec 9>/run/cascadia-osd-keys.lock
flock -n 9 || exit 0

old=$(pidof p105-keys || true)
case "$old" in ''|*[!0-9]*) exit 0 ;; esac
case "$(readlink "/proc/$old/exe")" in
    "$updated") exit 0 ;;
    "$updated (deleted)") ;; # A new copy was installed while the service ran.
    "$stock")
        if cmp -s "$stock" "$updated"; then
            exit 0
        fi
        ;;
    *) exit 0 ;;
esac
[ "$(cat /sys/class/backlight/apple-pmu-wled/bl_power 2>/dev/null)" = 0 ] || exit 0

kill -TERM "$old"
for attempt in 1 2 3 4 5 6 7 8 9 10; do
    kill -0 "$old" 2>/dev/null || break
    sleep 0.1
done
if kill -0 "$old" 2>/dev/null; then
    echo "Could not stop the old button service." >&2
    exit 1
fi

setsid "$updated" >>"$log" 2>&1 </dev/null 9>&- &
for attempt in 1 2 3 4 5 6 7 8 9 10; do
    new=$(pidof p105-keys || true)
    case "$new" in
        ''|*[!0-9]*) ;;
        *)
            if [ "$(readlink "/proc/$new/exe")" = "$updated" ]; then
                for fd in "/proc/$new/fd/"*; do
                    case "$(readlink "$fd" 2>/dev/null)" in
                        /dev/input/event*) exit 0 ;;
                    esac
                done
            fi
            ;;
    esac
    sleep 0.1
done

echo "Could not start the overlay-aware button service. Restoring the boot service." >&2
case "$new" in
    ''|*[!0-9]*) ;;
    *) [ "$(readlink "/proc/$new/exe")" != "$updated" ] || kill -TERM "$new" ;;
esac
sleep 0.2
setsid "$stock" >>"$log" 2>&1 </dev/null 9>&- &
exit 1
