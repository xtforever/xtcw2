#!/bin/bash
# Headless smoke test for the minimal simpy player.
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/simpy.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

if ! command -v mpg123 >/dev/null 2>&1; then
    echo "test_simpy: SKIPPED (mpg123 missing)"
    exit 0
fi
if ! command -v ffmpeg >/dev/null 2>&1; then
    echo "test_simpy: SKIPPED (ffmpeg missing)"
    exit 0
fi

mkdir -p "$TMP/music" "$TMP/playlists"
if ! ffmpeg -hide_banner -loglevel error -y \
    -f lavfi -i anullsrc=r=44100:cl=stereo -t 2 -q:a 9 "$TMP/music/silence.mp3" \
    >"$TMP/ffmpeg.log" 2>&1; then
    echo "test_simpy: SKIPPED (ffmpeg mp3 encoder unavailable)"
    exit 0
fi

cat > "$TMP/config.lua" <<LUA
local base = dofile("$ROOT/apps/mp3player/config.lua")
base.music_dir = "$TMP/music"
base.library_file = "$TMP/library.lua"
base.library_playlist_dir = "$TMP/playlists"
base.player = base.player or {}
base.player.engine = "mpg123"
base.player.output = "dummy"
base.player.fallback_outputs = { "dummy" }
return base
LUA

ASAN_OPTIONS="detect_leaks=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}" \
MP3PLAYER_ROOT="$ROOT" \
MP3PLAYER_CONFIG="$TMP/config.lua" \
MP3PLAYER_AUTOPLAY=1 \
MP3PLAYER_AUTOCLOSE=1200 \
timeout 25 bash "$ROOT/apps/mp3player/run_simpy.sh" "$TMP/config.lua" \
    >"$TMP/run.log" 2>&1
rc=$?

fail=0
if [ "$rc" -ne 0 ]; then
    echo "FAIL: simpy exit $rc" >&2
    tail -30 "$TMP/run.log" >&2
    fail=1
fi
if grep -qiE 'Segmentation fault|Lua CB Error|LUI Bootstrap Error|LUI load error|Failed to bootstrap|Lua syntax error|Syntax Error|Execution error|Compile-Time Lua error|AddressSanitizer|Assertion|Aborted' "$TMP/run.log"; then
    echo "FAIL: fatal pattern in simpy log" >&2
    grep -iE 'Segmentation fault|Lua CB Error|LUI Bootstrap Error|LUI load error|Failed to bootstrap|Lua syntax error|Syntax Error|Execution error|Compile-Time Lua error|AddressSanitizer|Assertion|Aborted' "$TMP/run.log" | head -5 >&2
    fail=1
fi
if ! grep -q 'SIMPY READY' "$TMP/run.log"; then
    echo "FAIL: simpy did not render" >&2
    tail -20 "$TMP/run.log" >&2
    fail=1
fi
for widget in prevalbum prev play stop next nextalbum; do
    if ! grep -q "$widget: expose" "$TMP/run.log"; then
        echo "FAIL: simpy widget $widget did not render" >&2
        fail=1
    fi
done

if [ "$fail" -ne 0 ]; then
    echo "test_simpy: FAILED" >&2
    exit 1
fi
echo "test_simpy: PASSED"
