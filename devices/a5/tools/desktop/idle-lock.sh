#!/bin/sh
# Blank the P105 display after labwc reports inactivity. The button service
# owns the screen and touch grab, so idle uses its same lock path.
set -eu
TIMEOUT_FILE=/etc/cascadia/lock-timeout-seconds
PID_FILE=/run/cascadia-idle-watch.pid

timeout_seconds() {
    seconds=$(cat "$TIMEOUT_FILE" 2>/dev/null || echo 30)
    case "$seconds" in
        ''|*[!0-9]*) seconds=30 ;;
    esac
    [ "$seconds" -ge 10 ] && [ "$seconds" -le 3600 ] || seconds=30
    echo "$seconds"
}

signal_keys() {
    keys=$(pidof p105-keys || true)
    [ -n "$keys" ] && kill "-$1" $keys
}

case "${1:-}" in
    --blank)
        signal_keys USR2
        ;;
    --lock)
        signal_keys HUP
        ;;
    --watch)
        echo $$ > "$PID_FILE"
        child=
        stop_child() {
            if [ -n "$child" ]; then
                kill "$child" 2>/dev/null || true
                wait "$child" 2>/dev/null || true
                child=
            fi
        }
        trap 'stop_child' HUP
        trap 'exit 0' INT TERM
        trap 'stop_child; rm -f "$PID_FILE"' EXIT
        while :; do
            swayidle -w timeout "$(timeout_seconds)" '/usr/local/sbin/cascadia-idle-lock --lock' &
            child=$!
            wait "$child" || true
            child=
            sleep 1
        done
        ;;
    *)
        echo 'usage: cascadia-idle-lock --watch|--lock|--blank' >&2
        exit 2
        ;;
esac
