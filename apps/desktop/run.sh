#!/bin/bash
# Start the multi-app XTCW desktop runner.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"

export XTCW_ROOT="$ROOT"

# Keep the fontconfig cache small for this demo.  DESKTOP_SYSTEM_FONTS=1
# switches back to the full system font set (wider glyph coverage).
if [ -z "${FONTCONFIG_FILE:-}" ] && [ "${DESKTOP_SYSTEM_FONTS:-0}" != "1" ]; then
    export FONTCONFIG_FILE="$DIR/fonts.conf"
fi
exec "$ROOT/run_lui.sh" "$DIR/desktop.lua" \
    -themeFile "$ROOT/themes.hdf" -theme default "$@"
