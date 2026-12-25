#!/bin/bash
# Watch macOS HID idle time and report whenever it resets.
#
# usage: tools/watch_idle.sh [poll_seconds]     (default 0.5, Ctrl-C to quit)
#
# HIDIdleTime (IOHIDSystem) is the time since the last HID input, in
# nanoseconds. Real or synthetic input posted at the HID level resets it to ~0.
# A drop between two polls is printed as a RESET line.

poll="${1:-0.5}"

idle_ms() {
    ioreg -c IOHIDSystem | awk '/"HIDIdleTime"/ { printf "%d\n", $NF / 1000000; exit }'
}

prev=$(idle_ms)
if [ -z "$prev" ]; then
    echo "could not read HIDIdleTime from ioreg" >&2
    exit 1
fi

echo "polling every ${poll}s; hands off keyboard/mouse while testing"
while true; do
    sleep "$poll"
    cur=$(idle_ms)
    [ -z "$cur" ] && continue
    printf '\ridle %7.1fs   ' "$(awk -v ms="$cur" 'BEGIN { print ms / 1000 }')"
    # Idle time only grows, so a drop of more than the poll jitter is a reset.
    if [ "$cur" -lt "$prev" ]; then
        printf '\n%s  RESET  (was %.1fs, now %.1fs)\n' \
            "$(date '+%H:%M:%S')" \
            "$(awk -v ms="$prev" 'BEGIN { print ms / 1000 }')" \
            "$(awk -v ms="$cur" 'BEGIN { print ms / 1000 }')"
    fi
    prev=$cur
done
