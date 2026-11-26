#!/bin/bash
# Run the LUI desktop through a 100 Mbit/s X11 proxy.
#
# The app sees DISPLAY=127.0.0.1:9 (TCP port 6009); the proxy forwards to a
# private Xvfb display over TCP and limits both directions to 100 Mbit/s.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/xtcw-100mbit.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

run_inside_xvfb() {
    local real_port="$(( ${DISPLAY#:} + 6000 ))"
    local proxy_log="$TMP/proxy.log"
    local app_log="$TMP/app.log"

    python3 "$ROOT/tools/x11_throttle_proxy.py" \
        --port 6009 --upstream "127.0.0.1:$real_port" \
        --mbit 100 --rtt-ms 20 --idle-exit 2 \
        >"$proxy_log" 2>&1 &
    local proxy_pid=$!
    sleep 1

    DISPLAY=127.0.0.1:9 \
    DESKTOP_NO_SESSION=1 \
    DESKTOP_AUTOLAUNCH=clock,notes \
    DESKTOP_AUTOCLOSE=10 \
        "$ROOT/apps/desktop/run.sh" >"$app_log" 2>&1

    wait "$proxy_pid" || true

    for pattern in "DESKTOP READY" "Opened Clock" "Opened Notes"; do
        if ! grep -qF -- "$pattern" "$app_log"; then
            echo "FAIL: missing '$pattern'" >&2
            tail -40 "$app_log" >&2
            return 1
        fi
    done

    if grep -qE 'ERROR|AddressSanitizer|app start error|app stop error' "$app_log"; then
        echo "FAIL: app error" >&2
        grep -nE 'ERROR|AddressSanitizer|app start error|app stop error' "$app_log" >&2
        return 1
    fi

    grep -E 'final:|stats:' "$proxy_log" | tail -3
    echo "test_lui_100mbit passed"
}

xvfb-run -a -l --server-args="-screen 0 1280x1024x24 -listen tcp -ac" \
    bash -c "$(declare -f run_inside_xvfb); ROOT='$ROOT' TMP='$TMP' run_inside_xvfb"
