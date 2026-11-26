#!/bin/bash
# Measure the memory footprint of the desktop runner with a set of apps.
#
# Usage: ./apps/desktop/measure_memory.sh "clock,notes"
#        ./apps/desktop/measure_memory.sh ""          # desktop only
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
APPS="${1-clock,notes}"
SELF="$(readlink -f "$0")"

if [ -z "${DISPLAY:-}" ]; then
    exec xvfb-run --auto-servernum "$SELF" "$@"
fi

if [ -z "${FONTCONFIG_FILE:-}" ] && [ "${DESKTOP_SYSTEM_FONTS:-0}" != "1" ]; then
    export FONTCONFIG_FILE="$DIR/fonts.conf"
fi

RUNNER="$ROOT/commander/commander_runner"
if [ ! -x "$RUNNER" ]; then
    echo "error: $RUNNER not found; run 'make all' from $ROOT" >&2
    exit 1
fi

cd "$ROOT/commander"
XTCW_ROOT="$ROOT" DESKTOP_AUTOOPEN="$APPS" DESKTOP_NO_SESSION=1 \
    "$RUNNER" -Luafile "$DIR/desktop.lua" \
    -themeFile "$ROOT/themes.hdf" -theme default \
    >/tmp/xtcw-desktop-mem.log 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true' EXIT

sleep 4
if ! kill -0 "$pid" 2>/dev/null; then
    echo "desktop runner exited early:" >&2
    sed -n '1,60p' /tmp/xtcw-desktop-mem.log >&2
    exit 1
fi

echo "apps: ${APPS:-<none>}"
awk '
/^Rss:/        { rss = $2 }
/^Pss:/        { pss = $2 }
/^Pss_Anon:/   { anon = $2 }
/^Pss_File:/   { file = $2 }
END {
    printf "RSS:       %8d kB\n", rss
    printf "PSS:       %8d kB\n", pss
    printf "PSS_Anon:  %8d kB\n", anon
    printf "PSS_File:  %8d kB\n", file
}
' "/proc/$pid/smaps_rollup"
