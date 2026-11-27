#!/bin/bash
# Build tools/widget_stub against the in-tree build/ libraries.
#
# Usage: tools/build_widget_stub.sh
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
OUT="$DIR/widget_stub"

CFLAGS=(
    -Wall -Wextra
    -I"$ROOT/utils"
    -I"$ROOT/build/include"
    -I"$ROOT/build/include/xtcw"
    -I/usr/include/freetype2
    $(pkg-config --cflags cairo cairo-xlib harfbuzz freetype2 fontconfig)
)

LIBS=(
    -L"$ROOT/build/lib" -Wl,-rpath,"$ROOT/build/lib"
    -lxtcw -lretex -lnanosvg -lutils -lutf32 -lutf8
    $(pkg-config --libs cairo cairo-xlib)
    -lXaw -lXmu -lXft -lfontconfig -lXrender -lXpm -lXext -lX11 -lXt -lm
    $(pkg-config --libs harfbuzz freetype2 fontconfig)
)

if [ ! -f "$ROOT/build/lib/libxtcw.so" ]; then
    echo "build_widget_stub: $ROOT/build/lib/libxtcw.so missing" >&2
    echo "build_widget_stub: run 'make libxtcw' first" >&2
    exit 1
fi

cc "${CFLAGS[@]}" "$DIR/widget_stub.c" -o "$OUT" "${LIBS[@]}"
echo "built $OUT"
