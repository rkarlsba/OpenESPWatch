#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Flashes watches on USB, one after the other, each with the firmware for
# its own chip (tools/idf.sh reads the chip on the port and picks the
# build). With --all, every USB serial port is tried and ports without an
# ESP32 (a phone, a headset) are skipped.
#
#   tools/flash.sh --all                      every watch on USB
#   tools/flash.sh /dev/cu.usbmodem1101       one watch
#   tools/flash.sh PORT PORT ...              these watches
#
# What is written (combine with --all or ports):
#   (default)   full flash: bootloader, partition table, app and assets;
#               settings (NVS) are kept
#   --app       the app only (when the assets are unchanged)
#   --erase     erase everything first: settings, pairings and statistics
#               are lost (asks first)
#
# Both targets are built first, so the watches are flashed from a finished
# build. A flash that fails (a USB hiccup) is tried once more. Each port's
# output goes to /tmp/flash-<port>.log.

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
idf="$here/tools/idf.sh"
usage() { sed -n '3,22p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }

action=(flash)
all=0
ports=()
while [[ $# -gt 0 ]]; do
    case "$1" in
        --app)     action=(app-flash) ;;
        --erase)   action=(erase-flash flash) ;;
        --all)     all=1 ;;
        -h|--help) usage 0 ;;
        -*)        echo "unknown option $1" >&2; usage 2 >&2 ;;
        *)         if [[ ! -e "$1" ]]; then echo "no such port: $1" >&2; exit 2; fi
                   ports+=("$1") ;;
    esac
    shift
done
if [[ $all -eq 1 && ${#ports[@]} -gt 0 ]]; then
    echo "give either --all or ports, not both" >&2
    exit 2
fi
if [[ $all -eq 1 ]]; then
    shopt -s nullglob
    ports=(/dev/cu.usbmodem* /dev/ttyACM* /dev/ttyUSB*)
    shopt -u nullglob
    if [[ ${#ports[@]} -eq 0 ]]; then
        echo "no USB serial ports found" >&2
        exit 1
    fi
elif [[ ${#ports[@]} -eq 0 ]]; then
    usage 2 >&2
fi

if [[ "${action[0]}" == erase-flash ]]; then
    read -r -p "Erase ${#ports[@]} port(s): ${ports[*]} (settings, pairings, statistics)? [y/N] " ok
    [[ "$ok" == [yY]* ]] || exit 1
fi

for t in s3 c6; do
    echo "== building $t"
    if ! "$idf" --target "$t" build >"/tmp/flash-build-$t.log" 2>&1; then
        echo "build $t failed, see /tmp/flash-build-$t.log" >&2
        exit 1
    fi
done

results=()
failed=0
for port in "${ports[@]}"; do
    log="/tmp/flash-$(basename "$port").log"
    result=""
    for attempt in 1 2; do
        [[ -e "$port" ]] || { result="gone"; break; }
        echo "== $port (${action[*]}, attempt $attempt)"
        "$idf" -p "$port" "${action[@]}" >"$log" 2>&1
        rc=$?
        chip="$(sed -n 's/^OpenESPWatch: esp32\([a-z0-9]*\),.*/\1/p' "$log" | head -n1 | tr a-z A-Z)"
        if grep -q "no ESP32 answered" "$log"; then
            # Expected on other devices with --all; an error for a named port.
            if [[ $all -eq 1 ]]; then result="skipped (no ESP32)"; else result="FAILED, no ESP32 answered"; fi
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
