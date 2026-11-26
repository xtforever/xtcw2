#!/bin/bash
# Start the XTCW digital clock demo.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"

# Keep the fontconfig cache small for this tiny app.  CLOCK_SYSTEM_FONTS=1
# uses the normal system font set (more RAM, wider glyph coverage).
if [ -z "${FONTCONFIG_FILE:-}" ] && [ "${CLOCK_SYSTEM_FONTS:-0}" != "1" ]; then
    export FONTCONFIG_FILE="$DIR/fonts.conf"
fi

exec "$ROOT/run_lui.sh" "$DIR/clock.lua" "$@"
