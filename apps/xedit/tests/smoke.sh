#!/bin/bash
# Headless smoke test for apps/xedit/main.lua.
#
# Runs the LUI app under Xvfb (run_lui.sh does that automatically when DISPLAY
# is unset), exercises set_text/insert/undo/redo/find/replace/save, and checks
# the resulting file and the smoke log.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/xedit-smoke.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

OUT="$TMP/out.txt"
LOG="$TMP/log.txt"
RUN_LOG="$TMP/run.log"
OPEN="$TMP/open.txt"

printf 'open me\n' > "$OPEN"

export XEDIT_FILE="$OPEN"
export XEDIT_SMOKE="$OUT"
export XEDIT_SMOKE_LOG="$LOG"
# fontconfig/hyphen keep process-global caches; the existing GUI tests disable
# leak detection for the same reason.
export ASAN_OPTIONS="detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}"

fail() {
    echo "test_xedit_smoke: FAIL: $*" >&2
    if [ -f "$RUN_LOG" ]; then
        echo "--- run log ---" >&2
        tail -40 "$RUN_LOG" >&2
    fi
    if [ -f "$LOG" ]; then
        echo "--- smoke log ---" >&2
        cat "$LOG" >&2
    fi
    if [ -f "$OUT" ]; then
        echo "--- output file ---" >&2
        cat "$OUT" >&2
    fi
    exit 1
}

set +e
if command -v timeout >/dev/null 2>&1; then
    timeout 40 "$ROOT/run_lui.sh" "$ROOT/apps/xedit/main.lua" >"$RUN_LOG" 2>&1
else
    "$ROOT/run_lui.sh" "$ROOT/apps/xedit/main.lua" >"$RUN_LOG" 2>&1
fi
rc=$?
set -e

if [ "$rc" -ne 0 ]; then
    fail "commander_runner exited $rc"
fi

if [ ! -s "$OUT" ]; then
    fail "output file missing or empty: $OUT"
fi
if [ ! -s "$LOG" ]; then
    fail "smoke log missing or empty: $LOG"
fi

grep -Fq 'open=open me\n' "$LOG" || fail "initial file open did not load the fixture"
grep -Fq 'find=yes' "$LOG" || fail "find did not succeed"
grep -Fq 'save=yes' "$LOG" || fail "save did not succeed"
grep -Fq 'final=Xhello xedit\n2nd line\n' "$LOG" || fail "unexpected final text in log"

grep -Fq 'Xhello xedit' "$OUT" || fail "saved file does not contain inserted text"
grep -Fq '2nd line' "$OUT" || fail "saved file does not contain replaced text"

lines=$(wc -l < "$OUT")
if [ "$lines" -ne 2 ]; then
    fail "saved file has $lines lines, expected 2"
fi

echo "test_xedit_smoke: PASSED"
