#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Runs idf.py with the ESP-IDF version pinned in .idf-version, so the build
# doesn't silently pick up whatever IDF the shell or editor has active.
#
#   tools/idf.sh build                    pinned version, build/ and sdkconfig
#   tools/idf.sh --idf 6.0 build          another version, explicitly; it
#                                         builds in build-idf6.0/ with its
#                                         own sdkconfig there
#
# ESP-IDF is looked up as $OEW_IDF_ROOT/esp-idf-<version> (default root
# ~/src/git/espressif), then $IDF_PATH if it has the right version.
# OEW_IDF_PATH=/path/to/esp-idf overrides the lookup.

set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
pinned="$(head -n1 "$here/.idf-version" | tr -d '[:space:]')"
want="$pinned"

if [[ "${1:-}" == "--idf" ]]; then
    [[ $# -ge 2 ]] || { echo "usage: $0 [--idf X.Y] <idf.py args>" >&2; exit 2; }
    want="$2"
    shift 2
fi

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
    exec idf.py "$@"
fi
mkdir -p "build-idf$want"
exec idf.py -B "build-idf$want" -D SDKCONFIG="$here/build-idf$want/sdkconfig" "$@"
