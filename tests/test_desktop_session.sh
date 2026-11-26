#!/bin/bash
# Desktop session HDF round-trip: save open apps/geometry/state, restore them.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/xtcw-session.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

SESSION="$TMP/session.hdf"

DESKTOP_SESSION_FILE="$SESSION" \
DESKTOP_AUTOLAUNCH=clock,notes \
DESKTOP_AUTONOTES="Hello session" \
DESKTOP_AUTOCLOSE=7 \
    "$DIR/../apps/desktop/run.sh" >"$TMP/save.log" 2>&1

if [ ! -f "$SESSION" ]; then
    echo "FAIL: session file not written: $SESSION" >&2
    sed -n '1,120p' "$TMP/save.log" >&2
    exit 1
fi

for pattern in 'kind "desktop-session"' 'key "clock"' 'key "notes"' \
               'text "Hello session"'; do
    if ! grep -qF -- "$pattern" "$SESSION"; then
        echo "FAIL: missing '$pattern' in session file" >&2
        sed -n '1,160p' "$SESSION" >&2
        exit 1
    fi
done

DESKTOP_SESSION_FILE="$SESSION" \
DESKTOP_DEBUG=1 \
DESKTOP_AUTOCLOSE=5 \
    "$DIR/../apps/desktop/run.sh" >"$TMP/restore.log" 2>&1

for pattern in 'SESSION restored=2' 'Opened Clock' 'Opened Notes'; do
    if ! grep -qF -- "$pattern" "$TMP/restore.log"; then
        echo "FAIL: missing '$pattern' in restore log" >&2
        sed -n '1,160p' "$TMP/restore.log" >&2
        exit 1
    fi
done

if grep -qF 'session restore [' "$TMP/restore.log"; then
    echo "FAIL: session restore reported an error" >&2
    grep -F 'session restore [' "$TMP/restore.log" >&2
    exit 1
fi

echo "test_desktop_session.sh passed"
