#!/bin/bash
# Measure the memory footprint of N digital-clock instances.
#
# Usage: ./apps/clock/measure_memory.sh [N]
#
# PSS ("Proportional Set Size") is the right metric for shared libraries:
# pages shared by several processes are divided between them.  Summing PSS
# across all instances gives the real RAM cost of running the group.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
N="${1:-3}"
SELF="$(readlink -f "$0")"

if [ -z "${FONTCONFIG_FILE:-}" ] && [ "${CLOCK_SYSTEM_FONTS:-0}" != "1" ]; then
    export FONTCONFIG_FILE="$DIR/fonts.conf"
fi

# Re-exec under a virtual display when no X server is available.
if [ -z "${DISPLAY:-}" ]; then
    exec xvfb-run --auto-servernum "$SELF" "$@"
fi

RUNNER="$ROOT/commander/commander_runner"
if [ ! -x "$RUNNER" ]; then
    echo "error: $RUNNER not found; run 'make all' from $ROOT" >&2
    exit 1
fi

TMPDIR="$(mktemp -d "${TMPDIR:-/tmp}/clock-mem.XXXXXX")"
PIDS=()
cleanup() {
    local pid
    for pid in "${PIDS[@]:-}"; do
        kill "$pid" 2>/dev/null || true
    done
    for pid in "${PIDS[@]:-}"; do
        wait "$pid" 2>/dev/null || true
    done
    rm -rf "$TMPDIR"
}
trap cleanup EXIT

cd "$ROOT/commander"
for i in $(seq 1 "$N"); do
    "$RUNNER" -Luafile "$DIR/clock.lua" >"$TMPDIR/clock.$i.log" 2>&1 &
    PIDS+=("$!")
done

# Give Xt time to create the windows and load the fonts.
sleep 3

printf 'instances: %s\n' "$N"
printf '%-6s %10s %10s\n' "pid" "RSS/kB" "PSS/kB"
total_pss=0
for i in "${!PIDS[@]}"; do
    pid="${PIDS[$i]}"
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "instance $((i + 1)) (pid $pid) exited early:" >&2
        sed -n '1,40p' "$TMPDIR/clock.$((i + 1)).log" >&2
        exit 1
    fi
    if [ -r "/proc/$pid/smaps_rollup" ]; then
        rss=$(awk '/^Rss:/{s+=$2} END{print s+0}' "/proc/$pid/smaps_rollup")
        pss=$(awk '/^Pss:/{s+=$2} END{print s+0}' "/proc/$pid/smaps_rollup")
    else
        rss=$(awk '/^VmRSS:/{print $2}' "/proc/$pid/status")
        pss=$rss
    fi
    printf '%-6s %10s %10s\n' "$pid" "$rss" "$pss"
    total_pss=$((total_pss + pss))
done

avg_pss=$((total_pss / N))
printf '%-6s %10s %10s\n' "TOTAL" "" "$total_pss"
printf '%-6s %10s %10s\n' "AVG" "" "$avg_pss"
