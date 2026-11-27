#!/usr/bin/env bash
# build.sh - install build dependencies and build xtcw2 (toolkit + all demos)
#            on Debian/Ubuntu.
#
# Usage:
#   sudo ./build.sh                 # install deps; clean if the build tree is foreign
#   sudo ./build.sh --debug         # debug build (MLS_DEBUG, ASAN in commander)
#   sudo ./build.sh --clean         # force `make distclean` before building
#   sudo ./build.sh --incremental   # never auto-clean an existing build tree
#   sudo ./build.sh --no-apt        # skip apt-get (dependencies already present)
#   sudo ./build.sh --with-wcl      # also build the legacy libwcl
#   sudo ./build.sh --check         # only check dependencies, do not build
#   sudo ./build.sh -j 4            # parallel make jobs (default: nproc)
#
# The script resolves its own directory, so it can be called from anywhere.
# apt-get runs as root.  If the repository is owned by a normal user, the build
# itself is run as that user (via sudo/runuser), so build artifacts are not
# root-owned.
#
# A fresh copy of the repository often contains build/ artifacts from another
# machine.  build.sh records the host/glibc in build/.build-host and runs
# `make distclean` automatically when that stamp is missing or different.
# Use --incremental to skip this safety net.
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
cd "$ROOT"

DEBUG=0
CLEAN=0
INCREMENTAL=0
DO_APT=1
WITH_WCL=0
CHECK_ONLY=0
JOBS="$(nproc 2>/dev/null || echo 2)"

usage() {
    awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next }
         NR > 1 { exit }' "$0"
}

while [ $# -gt 0 ]; do
    case "$1" in
        --debug)        DEBUG=1; shift ;;
        --release)      DEBUG=0; shift ;;
        --clean)        CLEAN=1; shift ;;
        --incremental)  INCREMENTAL=1; shift ;;
        --no-apt)       DO_APT=0; shift ;;
        --with-wcl)     WITH_WCL=1; shift ;;
        --check)        CHECK_ONLY=1; shift ;;
        -j)             JOBS="${2:?missing value for -j}"; shift 2 ;;
        -j*)            JOBS="${1#-j}"; shift ;;
        -h|--help)      usage; exit 0 ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

# ---------------------------------------------------------------------------
# Packages
# ---------------------------------------------------------------------------
PACKAGES=(
    # compiler / build system
    build-essential
    pkg-config
    bison
    flex
    swig
    git
    gdb
    # X11 / Xt / Xaw / Xft
    libx11-dev
    libxt-dev
    libxaw7-dev
    libxmu-dev
    libxft-dev
    libfontconfig1-dev
    libfreetype6-dev
    libxrender-dev
    libxpm-dev
    libxext-dev
    libxtst-dev
    # Cairo / text shaping
    libcairo2-dev
    libharfbuzz-dev
    # Lua 5.3 + LPeg
    liblua5.3-dev
    lua5.3
    lua-lpeg
    # commander/db_mysql.so (admpanel) needs mysqlclient
    default-libmysqlclient-dev
    # mp3player DSP engine
    libmpg123-dev
    libpulse-dev
    # headless tests / screenshots / X11 access control
    xvfb
    x11-utils
    x11-xserver-utils
    xauth
    xdotool
    scrot
    python3
    python3-pil
    python3-numpy
    # fonts used by the themes/demos
    fonts-dejavu-core
    fonts-dejavu-extra
    fonts-noto-core
    # misc
    util-linux
    socat
)

# ---------------------------------------------------------------------------
# Privilege handling
# ---------------------------------------------------------------------------
if [ "$(id -u)" -eq 0 ]; then
    REPO_OWNER="$(stat -c '%U' "$ROOT")"
    if [ "$REPO_OWNER" != "root" ] && id "$REPO_OWNER" >/dev/null 2>&1; then
        BUILD_USER="$REPO_OWNER"
    else
        BUILD_USER="root"
    fi
else
    BUILD_USER="$(id -un)"
fi

as_build() {
    if [ "$BUILD_USER" = "root" ]; then
        "$@"
    else
        if command -v sudo >/dev/null 2>&1; then
            sudo -u "$BUILD_USER" -H "$@"
        else
            runuser -u "$BUILD_USER" -- "$@"
        fi
    fi
}

apt_install() {
    if [ "$DO_APT" -eq 0 ]; then
        echo "==> Skipping apt (--no-apt)"
        return 0
    fi

    local apt=(apt-get)
    if [ "$(id -u)" -ne 0 ]; then
        if ! command -v sudo >/dev/null 2>&1; then
            echo "error: apt-get needs root; run with sudo or as root." >&2
            exit 1
        fi
        apt=(sudo apt-get)
    fi

    echo "==> Installing build dependencies (apt-get)"
    "${apt[@]}" update
    DEBIAN_FRONTEND=noninteractive \
        "${apt[@]}" install -y --no-install-recommends "${PACKAGES[@]}"
}

check_deps() {
    local missing=()
    local cmd mod

    for cmd in gcc make pkg-config bison flex swig lua5.3 luac5.3 \
               Xvfb xvfb-run xauth xhost python3; do
        command -v "$cmd" >/dev/null 2>&1 || missing+=("command: $cmd")
    done

    for mod in x11 xt xaw7 xmu xft xrender xpm xext xtst \
               cairo cairo-xlib harfbuzz freetype2 fontconfig \
               lua5.3 libmpg123 libpulse-simple; do
        pkg-config --exists "$mod" >/dev/null 2>&1 \
            || missing+=("pkg-config: $mod")
    done

    # commander/makefile falls back to -I/usr/include/mysql -lmysqlclient when
    # there is no mysqlclient.pc (Debian's default-libmysqlclient-dev).
    if ! pkg-config --exists mysqlclient >/dev/null 2>&1; then
        if [ ! -f /usr/include/mysql/mysql.h ] && \
           [ ! -f /usr/include/mariadb/mysql.h ]; then
            missing+=("mysql client headers (default-libmysqlclient-dev)")
        fi
    fi

    [ -f "$ROOT/LuaRunner/nanosvg/src/nanosvg.h" ] \
        || missing+=("file: LuaRunner/nanosvg/src/nanosvg.h")

    if [ "${#missing[@]}" -ne 0 ]; then
        echo "Missing dependencies:" >&2
        printf '  - %s\n' "${missing[@]}" >&2
        echo >&2
        echo "Install them with:" >&2
        echo "  sudo ./build.sh" >&2
        return 1
    fi

    echo "==> Dependency check passed"
}

# ---------------------------------------------------------------------------
# Check-only mode
# ---------------------------------------------------------------------------
if [ "$CHECK_ONLY" -eq 1 ]; then
    check_deps
    exit 0
fi

apt_install
check_deps

# ---------------------------------------------------------------------------
# Clean a foreign/stale build tree
# ---------------------------------------------------------------------------
HOST_ID="$(uname -sm)-$(getconf GNU_LIBC_VERSION 2>/dev/null || echo unknown)"
HOST_STAMP="$ROOT/build/.build-host"
NEED_CLEAN=0

if [ "$CLEAN" -eq 1 ]; then
    NEED_CLEAN=1
elif [ "$INCREMENTAL" -eq 0 ] && [ -d "$ROOT/build" ]; then
    if [ ! -f "$HOST_STAMP" ] || \
       [ "$(cat "$HOST_STAMP" 2>/dev/null || true)" != "$HOST_ID" ]; then
        echo "==> Existing build tree has no matching host stamp; cleaning."
        echo "    (host: $HOST_ID)"
        NEED_CLEAN=1
    fi
fi

if [ "$NEED_CLEAN" -eq 1 ]; then
    echo "==> make distclean"
    as_build make distclean || true
fi

# ---------------------------------------------------------------------------
# Build toolkit + commander + tests (make all)
# ---------------------------------------------------------------------------
echo "==> make all (debug_enable=$DEBUG, -j$JOBS)"
as_build make -j"$JOBS" all "debug_enable=$DEBUG"

if [ "$WITH_WCL" -eq 1 ]; then
    echo "==> make wcl (legacy library)"
    as_build make -j"$JOBS" wcl "debug_enable=$DEBUG"
fi

# ---------------------------------------------------------------------------
# mp3player C modules (mp3fft.so is required, mp3engine.so is optional)
# ---------------------------------------------------------------------------
echo "==> Building mp3player C modules"
as_build make -C apps/mp3player/c clean
if ! as_build make -C apps/mp3player/c all; then
    echo "error: apps/mp3player/c/mp3fft.so failed to build" >&2
    exit 1
fi
if ! as_build make -C apps/mp3player/c mp3engine.so; then
    echo "warning: apps/mp3player/c/mp3engine.so failed to build;" >&2
    echo "         mp3player will use the mpg123 fallback." >&2
fi

# ---------------------------------------------------------------------------
# Lua syntax check for all demos/apps (they are interpreted, not compiled)
# ---------------------------------------------------------------------------
echo "==> Checking Lua syntax"
if command -v luac5.3 >/dev/null 2>&1; then
    lua_dirs=(demos apps lui tools cookbook/app)
    find "${lua_dirs[@]}" -name '*.lua' -print0 \
        | xargs -0 -r -n1 luac5.3 -p
    lua_count="$(find "${lua_dirs[@]}" -name '*.lua' | wc -l)"
    echo "    $lua_count Lua files OK"
else
    echo "warning: luac5.3 not found; skipping Lua syntax check" >&2
fi

# ---------------------------------------------------------------------------
# Verify the important artifacts and record the host stamp
# ---------------------------------------------------------------------------
for f in build/lib/libxtcw.so commander/commander_runner; do
    if [ ! -e "$ROOT/$f" ]; then
        echo "error: expected build artifact missing: $f" >&2
        exit 1
    fi
done

as_build bash -c 'mkdir -p "$1" && printf "%s\n" "$2" > "$1/.build-host"' \
    _ "$ROOT/build" "$HOST_ID"

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
mode="release"
[ "$DEBUG" -eq 1 ] && mode="debug"

echo
echo "==> Build complete ($mode)"
echo "    toolkit:    $ROOT/build/lib/libxtcw.so"
echo "    runner:     $ROOT/commander/commander_runner"
echo "    mp3 fft:    $ROOT/apps/mp3player/c/mp3fft.so"
[ -f "$ROOT/apps/mp3player/c/mp3engine.so" ] \
    && echo "    mp3 engine: $ROOT/apps/mp3player/c/mp3engine.so"
echo
echo "Run demos:"
echo "  ./t1.sh                              # interactive demo menu"
echo "  ./run_lui.sh demos/demo_form.lua     # single LUI demo"
echo "  ./apps/desktop/run.sh                # multi-app desktop"
echo "  ./apps/clock/run.sh                  # clock"
echo "  ./apps/mp3player/run.sh              # mp3 player"
echo "  ./run_lui.sh apps/xedit/main.lua     # xedit"
echo
echo "Without DISPLAY, run_lui.sh uses xvfb-run automatically."
