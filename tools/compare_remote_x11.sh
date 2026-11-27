#!/bin/bash
# Compare X11 transports for a GUI app that runs on a remote host.
#
#   local unix socket  : app and X server on the same machine (MIT-SHM works)
#   local TCP loopback : app and X server on the same machine (MIT-SHM works)
#   remote ssh -X      : OpenSSH X11 forwarding proxy (no usable MIT-SHM)
#   remote ssh tunnel  : otto:6009 -> localhost:6001, real X server over TCP
#                        (the server may advertise MIT-SHM, but the client's
#                        shared-memory segment lives on the other machine)
#
# The probe only needs python3 + libX11 + libXext on the remote host; it is
# piped over stdin, so nothing is installed or written there.
#
# Usage:
#   tools/compare_remote_x11.sh [HOST] [LOCAL_DISPLAY]
#
#   HOST           ssh target (default: otto)
#   LOCAL_DISPLAY  existing local display, e.g. :0 (default: private Xvfb)
#
# If LOCAL_DISPLAY is omitted, a private Xvfb on a free display is started
# with "-listen tcp -ac", so the tunnel target localhost:6001 always exists.
# For a real Xorg that listens on TCP, allow the remote client yourself with
#   DISPLAY=:0 xhost +
# (the private Xvfb default uses -ac instead).  If you pass :0 and your Xorg
# does not listen on TCP, the tunnel test will fail; enable TCP or bridge the
# socket, for example:
#
#   python3 tools/x11_throttle_proxy.py --port 6001 --mbit 0 \
#       --upstream-unix /tmp/.X11-unix/X0
#
# Run from the repository root or anywhere (paths are resolved from $0).
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
PROBE="$ROOT/tools/x11_shm_probe.py"
HOST="${1:-otto}"
LOCAL_DISPLAY="${2:-}"

TMP="$(mktemp -d "${TMPDIR:-/tmp}/xtcw-x11cmp.XXXXXX")"
XVFB_PID=""
PROXY_PID=""

cleanup() {
    [ -n "$PROXY_PID" ] && kill "$PROXY_PID" 2>/dev/null || true
    [ -n "$XVFB_PID" ] && kill "$XVFB_PID" 2>/dev/null || true
    rm -rf "$TMP"
}
trap cleanup EXIT

if [ ! -f "$PROBE" ]; then
    echo "missing $PROBE" >&2
    exit 1
fi

if [ -z "$LOCAL_DISPLAY" ]; then
    for n in $(seq 90 130); do
        if [ ! -e "/tmp/.X11-unix/X$n" ]; then
            LOCAL_DISPLAY=":$n"
            break
        fi
    done
    if [ -z "$LOCAL_DISPLAY" ]; then
        echo "no free X display found" >&2
        exit 1
    fi
    Xvfb "$LOCAL_DISPLAY" -screen 0 1280x1024x24 -listen tcp -ac \
        >"$TMP/xvfb.log" 2>&1 &
    XVFB_PID=$!
    sleep 1.5
    DISPLAY="$LOCAL_DISPLAY" xhost + >/dev/null 2>&1 || true
fi

LOCAL_NUM="${LOCAL_DISPLAY#:}"
LOCAL_NUM="${LOCAL_NUM%%.*}"
TCP_PORT="$((6000 + LOCAL_NUM))"
TCP_DISPLAY="127.0.0.1:$LOCAL_NUM"

# If the chosen display has no TCP listener, bridge its Unix socket so the
# reverse tunnel has something to connect to on localhost:6001.
if ! ss -ltn 2>/dev/null | grep -q ":$TCP_PORT "; then
    if [ -S "/tmp/.X11-unix/X$LOCAL_NUM" ]; then
        python3 "$ROOT/tools/x11_throttle_proxy.py" \
            --listen 127.0.0.1 --port "$TCP_PORT" --mbit 0 \
            --upstream-unix "/tmp/.X11-unix/X$LOCAL_NUM" \
            >"$TMP/proxy.log" 2>&1 &
        PROXY_PID=$!
        sleep 1
    else
        echo "warning: display $LOCAL_DISPLAY has no TCP port $TCP_PORT" >&2
    fi
fi

run_probe() {
    local mode="$1"
    shift
    "$@" 2>"$TMP/$mode.err" | tee "$TMP/$mode.out" >/dev/null
    if ! grep -q '^RESULT ' "$TMP/$mode.out"; then
        echo "  $mode: FAILED"
        sed 's/^/    /' "$TMP/$mode.err" >&2
        return 0
    fi
    grep '^RESULT ' "$TMP/$mode.out" | awk -v mode="$mode" '
        {
            for (i = 2; i <= NF; i++) {
                split($i, a, "=")
                v[a[1]] = a[2]
            }
            printf "  %-14s %-20s shm_attach=%-2s putimage=%9.1f ops/s (%7.1f Mbit/s) shmput=%9.1f ops/s\n", \
                mode, v["display"], v["shm_attach"], v["putimage_ops"], v["putimage_mbit"], v["shmput_ops"]
        }'
}

echo "host=$HOST local_display=$LOCAL_DISPLAY tcp=$TCP_DISPLAY"
echo "image: 100x100 (40 KB per XPutImage)"
echo

echo "local baseline"
run_probe local-unix env DISPLAY="$LOCAL_DISPLAY" python3 "$PROBE" --seconds 0.2
run_probe local-tcp  env DISPLAY="$TCP_DISPLAY" python3 "$PROBE" --seconds 0.2
echo

echo "remote via ssh -X"
run_probe remote-ssh-X \
    ssh -o BatchMode=yes -o ConnectTimeout=8 -X "$HOST" \
    'python3 - --seconds 0.2' < "$PROBE"
echo

echo "remote via reverse tunnel $HOST:6009 -> localhost:$TCP_PORT"
run_probe remote-tunnel \
    ssh -o BatchMode=yes -o ConnectTimeout=8 -o ExitOnForwardFailure=yes \
    -R "6009:localhost:$TCP_PORT" "$HOST" \
    'DISPLAY=localhost:9 python3 - --seconds 0.2' < "$PROBE"
echo

echo "Interpretation:"
echo "  shm_attach=1 -> the toolkit can use XShmPutImage (no pixel copy over the wire)."
echo "  shm_attach=0 -> the toolkit must fall back to XPutImage; throughput is then"
echo "                  bounded by the network link, not by the transport."
