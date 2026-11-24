#!/bin/bash
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
export MP3PLAYER_ROOT="$ROOT"
if [ "$#" -gt 0 ]; then
    export MP3PLAYER_CONFIG="$1"
elif [ -z "${MP3PLAYER_CONFIG:-}" ]; then
    export MP3PLAYER_CONFIG="$DIR/config.lua"
fi
exec "$ROOT/run_lui.sh" "$DIR/library_ui.lua" -themeFile "$DIR/theme.hdf" -theme default
