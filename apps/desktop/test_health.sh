#!/bin/bash
# Regression checks for the desktop app health monitor.
#
# Runs the desktop headlessly (run_lui.sh falls back to xvfb-run when DISPLAY
# is unset) and verifies:
#   - healthy in-process apps are not killed
#   - an app that stops answering pings is killed after the 3s timeout
#   - an app-level health() failure is detected
#   - an external process without heartbeats is killed
#   - an external commander_runner with heartbeats is kept alive
#   - no external processes are left behind
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/xtcw-health.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

fail=0

run_case() {
    local name="$1"; shift
    local log="$TMP/$name.log"
    echo "== $name" >&2
    if ! env DESKTOP_DEBUG=1 DESKTOP_NO_SESSION=1 "$@" "$DIR/run.sh" >"$log" 2>&1; then
        echo "FAIL: $name exited non-zero (see $log)" >&2
        fail=1
    fi
    printf '%s\n' "$log"
}

expect() {
    local log="$1" pattern="$2"
    if ! grep -qF -- "$pattern" "$log"; then
        echo "FAIL: missing '$pattern' in $log"
        fail=1
    fi
}

reject() {
    local log="$1" pattern="$2"
    if grep -qF -- "$pattern" "$log"; then
        echo "FAIL: unexpected '$pattern' in $log"
        fail=1
    fi
}

log=$(run_case clock_ok \
    DESKTOP_AUTOOPEN=clock DESKTOP_AUTOCLOSE=6)
expect "$log" "Opened Clock"
expect "$log" "Closed Clock"
reject "$log" "Killed unresponsive"

log=$(run_case clock_unresponsive \
    DESKTOP_UNRESPONSIVE_APP=clock DESKTOP_AUTOOPEN=clock DESKTOP_AUTOCLOSE=8)
expect "$log" "health: app clock did not respond within 3s; killing"
expect "$log" "Killed unresponsive Clock"

log=$(run_case clock_stall \
    DESKTOP_TEST_CLOCK_STALL=1 DESKTOP_AUTOOPEN=clock DESKTOP_AUTOCLOSE=12)
expect "$log" "Killed unresponsive Clock"

log=$(run_case external_hang \
    DESKTOP_TEST_EXTERNAL_HANG=1 DESKTOP_AUTOCLOSE=8)
expect "$log" "Launched Hanging Test"
expect "$log" "Killed unresponsive Hanging Test"

log=$(run_case external_healthy \
    DESKTOP_TEST_EXTERNAL_HEALTHY=1 DESKTOP_AUTOCLOSE=6)
expect "$log" "Launched External Calc"
reject "$log" "Killed unresponsive"

log=$(run_case mixed_apps \
    DESKTOP_AUTOLAUNCH=clock,notes,calc,contacts,form,cookbook,filechooser \
    DESKTOP_AUTOCLOSE=8)
expect "$log" "Opened Clock"
expect "$log" "Opened Cookbook"
expect "$log" "Opened File Chooser"
reject "$log" "Killed unresponsive"

sleep 1
if pgrep -af 'demo_calc\.lua|sleep 10|test_gridbox' | grep -v 'test_health\.sh' >/dev/null; then
    echo "FAIL: stray external process"
    pgrep -af 'demo_calc\.lua|sleep 10|test_gridbox' | grep -v 'test_health\.sh' || true
    fail=1
fi

if [ "$fail" -ne 0 ]; then
    echo "health tests FAILED"
    exit 1
fi
echo "health tests passed"
