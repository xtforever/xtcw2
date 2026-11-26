#!/bin/bash
# X11 update/round-trip budget check using xtrace.
#
# xtrace acts as a fake X server (:9) and forwards to a private Xvfb display.
# This lets us count CopyArea/PutImage/ClearArea requests, Expose events and
# synchronous replies for a test binary without changing the test itself.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/xtcw-xtrace.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

if ! command -v xtrace >/dev/null 2>&1; then
    echo "test_xtrace_updates SKIPPED (xtrace not installed)"
    exit 0
fi

FAKE_DISPLAY="${XTRACE_FAKE_DISPLAY:-:9}"

run_case() {
    local name="$1"
    local max_copy="$2"
    local max_put="$3"
    local max_clear="$4"
    local max_expose="$5"
    local max_replies="$6"
    local trace="$TMP/$name.xtrace"
    local log="$TMP/$name.log"
    local stats="$TMP/$name.json"

    if [ ! -x "$ROOT/tests/$name" ]; then
        echo "FAIL: missing test binary tests/$name"
        return 1
    fi

    echo "== $name"
    if ! xvfb-run -a --server-args="-screen 0 1280x1024x24" \
        bash -c 'xtrace -c -D "$1" -d "$DISPLAY" -o "$2" -- "$3"' _ \
        "$FAKE_DISPLAY" "$trace" "$ROOT/tests/$name" >"$log" 2>&1; then
        echo "FAIL: $name exited non-zero (see $log)"
        tail -20 "$log"
        return 1
    fi

    "$ROOT/tools/xtrace_stats.py" --json "$trace" >"$stats"

    if ! python3 - "$stats" "$name" "$max_copy" "$max_put" "$max_clear" \
        "$max_expose" "$max_replies" <<'PY'
import json
import sys

stats, name, mc, mp, mcl, me, mr = sys.argv[1:8]
mc, mp, mcl, me, mr = map(int, (mc, mp, mcl, me, mr))
data = json.load(open(stats))
req = data["request_types"]
ev = data["event_types"]
actual = {
    "CopyArea": req.get("CopyArea", 0),
    "PutImage": req.get("PutImage", 0),
    "ClearArea": req.get("ClearArea", 0),
    "Expose": ev.get("Expose", 0),
    "replies": data["replies"],
}
limits = {
    "CopyArea": mc,
    "PutImage": mp,
    "ClearArea": mcl,
    "Expose": me,
    "replies": mr,
}
print("   " + "  ".join(f"{k}={v}/{limits[k]}" for k, v in actual.items()))
bad = [k for k in actual if actual[k] > limits[k]]
if bad:
    print("FAIL: budget exceeded: " + ", ".join(bad))
    sys.exit(1)
PY
    then
        return 1
    fi
}

fail=0
# test name                 CopyArea PutImage ClearArea Expose Replies
run_case test_wlabel_geometry       0        0        0       2      80 || fail=1
run_case test_wmarkdown            40        5        0       6     120 || fail=1
run_case test_wretex               10        5        0       5     100 || fail=1
run_case test_wbravo               80        5       10      10     150 || fail=1
run_case test_wlistview            80        5       80      40     120 || fail=1
run_case test_mp3_widgets          50        5       20      80     150 || fail=1
run_case test_wsplitter            10        5       15      20      80 || fail=1

if [ "$fail" -ne 0 ]; then
    echo "test_xtrace_updates FAILED"
    exit 1
fi
echo "test_xtrace_updates passed"
