#!/bin/bash
# Start the minimal simpy player on the shared mp3player modules.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"

export MP3PLAYER_ROOT="$ROOT"
if [ "$#" -gt 0 ]; then
    export MP3PLAYER_CONFIG="$1"
elif [ -z "${MP3PLAYER_CONFIG:-}" ]; then
    export MP3PLAYER_CONFIG="$DIR/config.lua"
fi

# The DSP engine is optional: simpy falls back to mpg123 when it is missing.
if ! make -C "$DIR/c" mp3engine.so >/dev/null 2>&1; then
    echo "simpy: warning: could not build mp3engine.so (using mpg123 fallback)" >&2
fi

exec "$ROOT/run_lui.sh" "$DIR/simpy.lua" -themeFile "$DIR/theme.hdf" -theme default
