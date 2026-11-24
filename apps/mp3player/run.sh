#!/bin/bash
# Start the XTCW mp3player demo.
#
#   ./apps/mp3player/run.sh [config.lua]

set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"

export MP3PLAYER_ROOT="$ROOT"
if [ "$#" -gt 0 ]; then
    export MP3PLAYER_CONFIG="$1"
elif [ -z "${MP3PLAYER_CONFIG:-}" ]; then
    export MP3PLAYER_CONFIG="$DIR/config.lua"
fi

# Build the C FFT module on demand.  It is optional for the UI: if this fails,
# the app still starts and disables the spectrum later.
if ! make -C "$DIR/c" >/dev/null 2>&1; then
    echo "mp3player: warning: could not build mp3fft.so (spectrum will be off)" >&2
fi
if ! make -C "$DIR/c" mp3engine.so >/dev/null 2>&1; then
    echo "mp3player: warning: could not build mp3engine.so (using mpg123 fallback)" >&2
fi

# Quick preflight: a hung PipeWire/Pulse server makes paplay/pw-cat (and the
# DSP engine) block forever.  Play a few milliseconds of silence with a hard
# timeout so the user gets a clear hint instead of a frozen player.  This is
# only a diagnostic; the app still starts if the check fails.
audio_chain_probe() {
    if [ "${MP3PLAYER_SKIP_AUDIO_CHECK:-0}" = "1" ]; then
        return 0
    fi
    command -v timeout >/dev/null 2>&1 || return 0

    local player=""
    if command -v paplay >/dev/null 2>&1; then
        player="paplay"
    elif command -v pw-cat >/dev/null 2>&1; then
        player="pw-cat"
    else
        return 0
    fi

    local tmp rc=0
    tmp="$(mktemp "${TMPDIR:-/tmp}/mp3player-audio.XXXXXX")" || return 0
    # 0.05 s silence, mono s16le @ 48 kHz (4800 bytes).
    head -c 4800 /dev/zero > "$tmp" 2>/dev/null || true

    if [ "$player" = "paplay" ]; then
        timeout 2 paplay --raw --format=s16le --rate=48000 --channels=1 \
            "$tmp" >/dev/null 2>&1 || rc=$?
    else
        # pw-cat uses libsndfile for file arguments; "-" reads the raw
        # samples from stdin using --format/--rate/--channels.
        timeout 2 pw-cat --playback --format=s16 --rate=48000 --channels=1 \
            - < "$tmp" >/dev/null 2>&1 || rc=$?
    fi
    rm -f "$tmp"

    if [ "$rc" -eq 0 ]; then
        return 0
    fi

    echo "mp3player: WARNUNG: Audio-Kette antwortet nicht (Test-Playback rc=$rc)." >&2
    if [ "$rc" -eq 124 ]; then
        echo "mp3player: Der Audio-Server hängt; die Wiedergabe würde einfrieren." >&2
    fi
    if command -v pw-cat >/dev/null 2>&1; then
        local units="pipewire.service pipewire-pulse.service"
        if systemctl --user cat filter-chain.service >/dev/null 2>&1; then
            units="$units filter-chain.service"
        fi
        echo "mp3player: Neu starten mit: systemctl --user restart $units" >&2
    else
        echo "mp3player: Neu starten mit: pulseaudio -k" >&2
    fi
    echo "mp3player: Check überspringen: MP3PLAYER_SKIP_AUDIO_CHECK=1" >&2
    return 1
}

audio_chain_probe || true

exec "$ROOT/run_lui.sh" "$DIR/main.lua" -themeFile "$DIR/theme.hdf" -theme default
