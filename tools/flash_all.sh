#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Flashes every watch on USB, one after the other, each with the firmware
# for its own chip (tools/idf.sh reads the chip on the port and picks the
# build). Ports without an ESP32 (a phone, a headset) are skipped.
#
#   tools/flash_all.sh            full flash: bootloader, partition table,
#                                 app and assets; settings (NVS) are kept
#   tools/flash_all.sh --app      the app only (when the assets are unchanged)
#   tools/flash_all.sh --erase    erase everything first: settings, pairings
#                                 and statistics are lost (asks first)
#
# Both targets are built first, so the watches are flashed from a finished
# build. A flash that fails (a USB hiccup) is tried once more. Each port's
# output goes to /tmp/flash_all-<port>.log.

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
idf="$here/tools/idf.sh"
action=(flash)
case "${1:-}" in
    "")       ;;
    --app)    action=(app-flash) ;;
    --erase)  action=(erase-flash flash) ;;
    -h|--help) sed -n '3,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "usage: $0 [--app | --erase]" >&2; exit 2 ;;
esac

shopt -s nullglob
ports=(/dev/cu.usbmodem* /dev/ttyACM* /dev/ttyUSB*)
shopt -u nullglob
if [[ ${#ports[@]} -eq 0 ]]; then
    echo "no USB serial ports found" >&2
    exit 1
fi

if [[ "${action[0]}" == erase-flash ]]; then
    read -r -p "Erase ALL connected watches (settings, pairings, statistics)? [y/N] " ok
    [[ "$ok" == [yY]* ]] || exit 1
fi

for t in s3 c6; do
    echo "== building $t"
    if ! "$idf" --target "$t" build >"/tmp/flash_all-build-$t.log" 2>&1; then
        echo "build $t failed, see /tmp/flash_all-build-$t.log" >&2
        exit 1
    fi
done

results=()
failed=0
for port in "${ports[@]}"; do
    log="/tmp/flash_all-$(basename "$port").log"
    result=""
    for attempt in 1 2; do
        [[ -e "$port" ]] || { result="gone"; break; }
        echo "== $port (${action[*]}, attempt $attempt)"
        "$idf" -p "$port" "${action[@]}" >"$log" 2>&1
        rc=$?
        chip="$(sed -n 's/^OpenESPWatch: esp32\([a-z0-9]*\),.*/\1/p' "$log" | head -n1 | tr a-z A-Z)"
        if grep -q "no ESP32 answered" "$log"; then
            result="skipped (no ESP32)"
            break
        fi
        if [[ $rc -eq 0 ]]; then
            result="ok, ESP32-$chip"
            break
        fi
        result="FAILED, ESP32-${chip:-?} (see $log)"
        sleep 3
    done
    [[ "$result" == FAILED* || "$result" == gone ]] && failed=1
    results+=("$port: $result")
done

echo
printf '%s\n' "${results[@]}"
exit $failed
