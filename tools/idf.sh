#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Runs idf.py for one of the watches, with the ESP-IDF version pinned in
# .idf-version, so the build doesn't silently pick up whatever IDF the
# shell or editor has active.
#
#   tools/idf.sh build                     S3 watch (the default)
#   tools/idf.sh --target c6 build         C6 watch
#   tools/idf.sh --target c6 -p PORT flash monitor
#   tools/idf.sh --idf 6.0 build           another ESP-IDF, explicitly
#
# Each watch has its own build directory (build-s3/, build-c6/), sdkconfig
# (sdkconfig.esp32s3, sdkconfig.esp32c6) and dependency lock. Another
# ESP-IDF builds in build-<target>-idf<version>/ with its sdkconfig there,
# leaving the pinned build alone. OEW_TARGET sets the default target.
#
# ESP-IDF is looked up as $OEW_IDF_ROOT/esp-idf-<version> (default root
# ~/src/git/espressif), then $IDF_PATH if it has the right version.
# OEW_IDF_PATH=/path/to/esp-idf overrides the lookup.

set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
pinned="$(head -n1 "$here/.idf-version" | tr -d '[:space:]')"
want="$pinned"
target="${OEW_TARGET:-s3}"

usage() { echo "usage: $0 [--target s3|c6] [--idf X.Y] <idf.py args>" >&2; exit 2; }
while [[ $# -gt 0 ]]; do
    case "$1" in
        --idf)    [[ $# -ge 2 ]] || usage; want="$2"; shift 2 ;;
        --target) [[ $# -ge 2 ]] || usage; target="$2"; shift 2 ;;
        *)        break ;;
    esac
done
case "$target" in
    s3|esp32s3) target=esp32s3; short=s3 ;;
    c6|esp32c6) target=esp32c6; short=c6 ;;
    *) echo "unknown target '$target' (s3 or c6)" >&2; exit 2 ;;
esac

idf_version() {
    local f="$1/tools/cmake/version.cmake"
    [[ -f "$f" ]] || return 1
    local major minor
    major="$(sed -n 's/^set(IDF_VERSION_MAJOR \([0-9]*\))/\1/p' "$f")"
    minor="$(sed -n 's/^set(IDF_VERSION_MINOR \([0-9]*\))/\1/p' "$f")"
    echo "$major.$minor"
}

idf=""
if [[ -n "${OEW_IDF_PATH:-}" ]]; then
    idf="$OEW_IDF_PATH"
else
    root="${OEW_IDF_ROOT:-$HOME/src/git/espressif}"
    for cand in "$root/esp-idf-$want" "$root/esp-idf-v$want" "${IDF_PATH:-}" "$root/esp-idf"; do
        if [[ -n "$cand" && "$(idf_version "$cand" 2>/dev/null)" == "$want" ]]; then
            idf="$cand"
            break
        fi
    done
fi
if [[ -z "$idf" ]]; then
    echo "ESP-IDF $want not found; set OEW_IDF_PATH or OEW_IDF_ROOT" >&2
    exit 1
fi
found="$(idf_version "$idf" || true)"
if [[ "$found" != "$want" ]]; then
    echo "$idf is ESP-IDF $found, not $want" >&2
    exit 1
fi

export IDF_PATH="$idf"
# ESP-IDF brings its own Python environment; an active venv would make
# export.sh look for one matching that venv's Python instead.
if [[ -n "${VIRTUAL_ENV:-}" ]]; then
    PATH="$(printf '%s' "$PATH" | tr ':' '\n' | grep -vxF "$VIRTUAL_ENV/bin" | paste -sd: -)"
    unset VIRTUAL_ENV
fi
# shellcheck disable=SC1091
. "$IDF_PATH/export.sh" >/dev/null
export OEW_IDF_VERSION="$want"

cd "$here"
if [[ "$want" == "$pinned" ]]; then
    build="build-$short"
    sdkconfig="$here/sdkconfig.$target"
else
    build="build-$short-idf$want"
    sdkconfig="$here/$build/sdkconfig"
    mkdir -p "$build"
fi
echo "OpenESPWatch: $target, ESP-IDF $want, $build/" >&2
exec idf.py -B "$build" -D IDF_TARGET="$target" -D SDKCONFIG="$sdkconfig" "$@"
