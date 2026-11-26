#!/bin/bash
# Build libXt 1.3.x into build/local without touching the system libraries.
#
# libXt 1.3.0 added arbitrary button numbers (1-255) in translation tables:
#   <BtnDown>Button8: ...
# libXt 1.2.1 only knows Button1..Button5.
#
# Usage:
#   ./tools/build_local_libxt.sh
#   LD_LIBRARY_PATH="$PWD/build/local/libXt-1.3.1/lib" ./run_lui.sh tools/widget_help.lua

set -euo pipefail

ROOT="$(cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.3.1"
URL="https://www.x.org/releases/individual/lib/libXt-${VERSION}.tar.xz"
SHA256="e0a774b33324f4d4c05b199ea45050f87206586d81655f8bef4dba434d931288"
SRC="$ROOT/build/local/src"
TARBALL="$SRC/libXt-${VERSION}.tar.xz"
PREFIX="$ROOT/build/local/libXt-${VERSION}"
BUILD="$SRC/libXt-${VERSION}-build"

if [ -f "$PREFIX/lib/libXt.so.6" ]; then
    echo "libXt $VERSION already installed in $PREFIX"
    exit 0
fi

mkdir -p "$SRC"
if [ ! -f "$TARBALL" ]; then
    echo "Downloading $URL"
    curl -L --fail --silent --show-error -o "$TARBALL" "$URL"
fi
echo "$SHA256  $TARBALL" | sha256sum -c -

rm -rf "$SRC/libXt-${VERSION}" "$BUILD"
tar -C "$SRC" -xf "$TARBALL"
mkdir -p "$BUILD"
cd "$BUILD"

"$SRC/libXt-${VERSION}/configure" \
    --prefix="$PREFIX" \
    --disable-specs \
    --disable-unit-tests \
    --without-xmlto \
    --without-fop \
    --without-xsltproc

JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"
make -j"$JOBS"
make install

echo
echo "libXt $VERSION installed in $PREFIX"
echo "Use it for this project with:"
echo "  LD_LIBRARY_PATH=\"$PREFIX/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}\" ./run_lui.sh tools/widget_help.lua"
