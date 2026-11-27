#!/usr/bin/env python3
"""Probe X11 MIT-SHM availability and PutImage/ShmPutImage throughput.

The interesting question for remote X11 is not whether the MIT-SHM extension
is advertised -- an SSH X11 forwarding proxy forwards the real server's
extension list -- but whether XShmAttach actually succeeds.  MIT-SHM shares a
memory segment between the client and the *server host*.  If the client runs on
another machine (ssh -X, or a TCP tunnel to a remote X server) the segment ID
is meaningless on the server, so a well-behaved toolkit falls back to
XPutImage and sends every pixel over the wire.

This probe uses ctypes and only libX11/libXext, so it runs on a bare Debian
box (including 'otto') without installing anything:

    # local baseline
    DISPLAY=:0 python3 tools/x11_shm_probe.py

    # remote, over ssh -X
    ssh -X otto 'python3 -' < tools/x11_shm_probe.py

    # remote, over a reverse tunnel otto:6009 -> localhost:6001
    ssh -R 6009:localhost:6001 otto \
        'DISPLAY=localhost:9 python3 -' < tools/x11_shm_probe.py

It prints a human-readable report and one machine-readable RESULT line.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import os
import sys
import time

# ---------------------------------------------------------------------------
# Xlib / Xext bindings
# ---------------------------------------------------------------------------

libX11 = ctypes.CDLL(ctypes.util.find_library("X11") or "libX11.so.6")
libXext = ctypes.CDLL(ctypes.util.find_library("Xext") or "libXext.so.6")
libc = ctypes.CDLL(ctypes.util.find_library("c") or "libc.so.6", use_errno=True)

Display = ctypes.c_void_p
Window = ctypes.c_ulong
Drawable = ctypes.c_ulong
GC = ctypes.c_void_p
Visual = ctypes.c_void_p
XImage = ctypes.c_void_p

ZPixmap = 2
IPC_PRIVATE = 0
IPC_CREAT = 0o1000
IPC_RMID = 0


class XShmSegmentInfo(ctypes.Structure):
    _fields_ = [
        ("shmseg", ctypes.c_ulong),
        ("shmid", ctypes.c_int),
        ("shmaddr", ctypes.c_void_p),
        ("readOnly", ctypes.c_int),
    ]


class XErrorEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("display", Display),
        ("resourceid", ctypes.c_ulong),
        ("serial", ctypes.c_ulong),
        ("error_code", ctypes.c_ubyte),
        ("request_code", ctypes.c_ubyte),
        ("minor_code", ctypes.c_ubyte),
    ]


libX11.XOpenDisplay.argtypes = [ctypes.c_char_p]
libX11.XOpenDisplay.restype = Display
libX11.XCloseDisplay.argtypes = [Display]
libX11.XCloseDisplay.restype = ctypes.c_int
libX11.XDefaultScreen.argtypes = [Display]
libX11.XDefaultScreen.restype = ctypes.c_int
libX11.XDefaultRootWindow.argtypes = [Display]
libX11.XDefaultRootWindow.restype = Window
libX11.XDefaultVisual.argtypes = [Display, ctypes.c_int]
libX11.XDefaultVisual.restype = Visual
libX11.XDefaultDepth.argtypes = [Display, ctypes.c_int]
libX11.XDefaultDepth.restype = ctypes.c_int
libX11.XDefaultGC.argtypes = [Display, ctypes.c_int]
libX11.XDefaultGC.restype = GC
libX11.XCreateSimpleWindow.argtypes = [
    Display, Window, ctypes.c_int, ctypes.c_int,
    ctypes.c_uint, ctypes.c_uint, ctypes.c_uint,
    ctypes.c_ulong, ctypes.c_ulong,
]
libX11.XCreateSimpleWindow.restype = Window
libX11.XMapWindow.argtypes = [Display, Window]
libX11.XMapWindow.restype = ctypes.c_int
libX11.XSync.argtypes = [Display, ctypes.c_int]
libX11.XSync.restype = ctypes.c_int
libX11.XCreateImage.argtypes = [
    Display, Visual, ctypes.c_uint, ctypes.c_int, ctypes.c_int,
    ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint,
    ctypes.c_int, ctypes.c_int,
]
libX11.XCreateImage.restype = XImage
libX11.XPutImage.argtypes = [
    Display, Drawable, GC, XImage,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.c_uint, ctypes.c_uint,
]
libX11.XPutImage.restype = ctypes.c_int
libX11.XDestroyImage.argtypes = [XImage]
libX11.XDestroyImage.restype = ctypes.c_int
libX11.XFree.argtypes = [ctypes.c_void_p]
libX11.XFree.restype = ctypes.c_int
libXext.XShmQueryExtension.argtypes = [Display]
libXext.XShmQueryExtension.restype = ctypes.c_int
libXext.XShmQueryVersion.argtypes = [
    Display,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
libXext.XShmQueryVersion.restype = ctypes.c_int
libXext.XShmCreateImage.argtypes = [
    Display, Visual, ctypes.c_uint, ctypes.c_int,
    ctypes.c_void_p, ctypes.POINTER(XShmSegmentInfo),
    ctypes.c_uint, ctypes.c_uint,
]
libXext.XShmCreateImage.restype = XImage
libXext.XShmAttach.argtypes = [Display, ctypes.POINTER(XShmSegmentInfo)]
libXext.XShmAttach.restype = ctypes.c_int
libXext.XShmDetach.argtypes = [Display, ctypes.POINTER(XShmSegmentInfo)]
libXext.XShmDetach.restype = ctypes.c_int
libXext.XShmPutImage.argtypes = [
    Display, Drawable, GC, XImage,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.c_uint, ctypes.c_uint, ctypes.c_int,
]
libXext.XShmPutImage.restype = ctypes.c_int

libc.shmget.argtypes = [ctypes.c_int, ctypes.c_size_t, ctypes.c_int]
libc.shmget.restype = ctypes.c_int
libc.shmat.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_int]
libc.shmat.restype = ctypes.c_void_p
libc.shmdt.argtypes = [ctypes.c_void_p]
libc.shmdt.restype = ctypes.c_int
libc.shmctl.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_void_p]
libc.shmctl.restype = ctypes.c_int
libc.umask.argtypes = [ctypes.c_int]
libc.umask.restype = ctypes.c_int

# ---------------------------------------------------------------------------
# X error capture: an XShmAttach failure is asynchronous and would normally
# terminate the process via Xlib's default handler.
# ---------------------------------------------------------------------------

ERRORS: list[tuple[int, int, int, int]] = []

ErrorHandler = ctypes.CFUNCTYPE(ctypes.c_int, Display, ctypes.POINTER(XErrorEvent))


@ErrorHandler
def _error_handler(_dpy, event):
    ev = event.contents
    ERRORS.append((ev.error_code, ev.request_code, ev.minor_code, ev.serial))
    return 0


libX11.XSetErrorHandler.argtypes = [ErrorHandler]
libX11.XSetErrorHandler.restype = ctypes.c_void_p
libX11.XSetErrorHandler(_error_handler)


def x_error_name(code: int) -> str:
    names = {
        1: "BadRequest", 2: "BadValue", 3: "BadWindow", 4: "BadPixmap",
        5: "BadAtom", 6: "BadCursor", 7: "BadFont", 8: "BadMatch",
        9: "BadDrawable", 10: "BadAccess", 11: "BadAlloc", 12: "BadColor",
        13: "BadGC", 14: "BadIDChoice", 15: "BadName", 16: "BadLength",
        17: "BadImplementation",
    }
    return names.get(code, f"XError{code}")


def describe_errors() -> str:
    if not ERRORS:
        return "none"
    parts = []
    for code, req, minor, serial in ERRORS:
        parts.append(
            f"{x_error_name(code)}(code={code}, request={req}, "
            f"minor={minor}, serial={serial})"
        )
    return "; ".join(parts)


def measure(op, target_s: float = 0.25, max_reps: int = 20000):
    """Return (ops_per_second, reps, seconds) for op() followed by XSync."""
    ERRORS.clear()
    op()                      # warm up / force any setup errors
    libX11.XSync(_dpy, 0)
    if ERRORS:
        return 0.0, 0, 0.0

    reps = 1
    total = 0
    start = time.perf_counter()
    while True:
        for _ in range(reps):
            op()
        libX11.XSync(_dpy, 0)
        total += reps
        elapsed = time.perf_counter() - start
        if elapsed >= target_s or total >= max_reps:
            break
        if elapsed <= 0:
            reps = min(max_reps - total, max(reps * 2, 1))
        else:
            reps = min(max_reps - total, max(reps, int(reps * target_s / elapsed) + 1))
        if reps <= 0:
            break
    elapsed = max(time.perf_counter() - start, 1e-9)
    return total / elapsed, total, elapsed


_dpy = None


def main() -> int:
    global _dpy

    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--width", type=int, default=100)
    ap.add_argument("--height", type=int, default=100)
    ap.add_argument("--seconds", type=float, default=0.25,
                    help="target measurement time per test (default 0.25)")
    ap.add_argument("--json", action="store_true", help="print only RESULT fields")
    args = ap.parse_args()

    display_name = os.environ.get("DISPLAY")
    _dpy = libX11.XOpenDisplay(display_name.encode() if display_name else None)
    if not _dpy:
        print(f"x11_shm_probe: cannot open display {display_name!r}", file=sys.stderr)
        return 2

    screen = libX11.XDefaultScreen(_dpy)
    root = libX11.XDefaultRootWindow(_dpy)
    visual = libX11.XDefaultVisual(_dpy, screen)
    depth = libX11.XDefaultDepth(_dpy, screen)
    gc = libX11.XDefaultGC(_dpy, screen)
    w, h = args.width, args.height

    win = libX11.XCreateSimpleWindow(_dpy, root, 0, 0, w, h, 0, 0, 0)
    libX11.XMapWindow(_dpy, win)
    libX11.XSync(_dpy, 0)

    # --- MIT-SHM capability ------------------------------------------------
    has_ext = bool(libXext.XShmQueryExtension(_dpy))
    major = ctypes.c_int()
    minor = ctypes.c_int()
    pixmaps = ctypes.c_int()
    has_version = bool(
        libXext.XShmQueryVersion(_dpy, ctypes.byref(major),
                                 ctypes.byref(minor), ctypes.byref(pixmaps))
    ) if has_ext else False

    # --- plain XPutImage ---------------------------------------------------
    image_bytes = w * h * 4
    image_buf = ctypes.create_string_buffer(image_bytes)
    ximage = libX11.XCreateImage(
        _dpy, visual, depth, ZPixmap, 0,
        ctypes.cast(image_buf, ctypes.c_void_p), w, h, 32, 0,
    )
    if not ximage:
        print("x11_shm_probe: XCreateImage failed", file=sys.stderr)
        return 3

    def put_image():
        libX11.XPutImage(_dpy, win, gc, ximage, 0, 0, 0, 0, w, h)

    put_ops, put_reps, put_secs = measure(put_image, args.seconds)

    # --- shared-memory XImage ---------------------------------------------
    ERRORS.clear()
    shm_attach = False
    shm_put_ops = 0.0
    shm_put_reps = 0
    shm_put_secs = 0.0
    shm_error = "not attempted"

    # TCP clients have no peer credentials on the server side, so Xorg's
    # shm_access() falls back to the "other" permission bits.  A 0600 segment
    # (or 0644 after the usual umask) is rejected with BadAccess over TCP,
    # even on loopback.  Create it 0666, like x11perf does.
    old_umask = libc.umask(0)
    shmid = libc.shmget(IPC_PRIVATE, image_bytes, IPC_CREAT | 0o666)
    libc.umask(old_umask)
    shmaddr = None
    shminfo = None
    xshm_image = None
    if shmid < 0:
        shm_error = f"shmget failed: errno={ctypes.get_errno()}"
    else:
        shmaddr = libc.shmat(shmid, None, 0)
        if shmaddr in (None, ctypes.c_void_p(-1).value):
            shm_error = f"shmat failed: errno={ctypes.get_errno()}"
            libc.shmctl(shmid, IPC_RMID, None)
        else:
            shminfo = XShmSegmentInfo()
            shminfo.shmid = shmid
            shminfo.shmaddr = shmaddr
            shminfo.readOnly = 0
            xshm_image = libXext.XShmCreateImage(
                _dpy, visual, depth, ZPixmap, shmaddr,
                ctypes.byref(shminfo), w, h,
            )
            if not xshm_image:
                shm_error = "XShmCreateImage failed"
                libc.shmctl(shmid, IPC_RMID, None)
            else:
                ERRORS.clear()
                attached = libXext.XShmAttach(_dpy, ctypes.byref(shminfo))
                libX11.XSync(_dpy, 0)
                # Mark for deletion only after XShmAttach(); doing it earlier
                # makes shmat() fail EINVAL on Linux 5.10 (otto), and some
                # servers reject an already-deleted segment over TCP.
                libc.shmctl(shmid, IPC_RMID, None)
                if ERRORS:
                    shm_error = describe_errors()
                elif not attached:
                    shm_error = "XShmAttach returned False"
                else:
                    shm_attach = True
                    shm_error = "none"

    if shm_attach:
        def shm_put_image():
            libXext.XShmPutImage(_dpy, win, gc, xshm_image,
                                 0, 0, 0, 0, w, h, 0)

        shm_put_ops, shm_put_reps, shm_put_secs = measure(
            shm_put_image, args.seconds)
        if ERRORS:
            shm_put_ops = 0.0
            shm_error = describe_errors()
            shm_attach = False

    # --- cleanup -----------------------------------------------------------
    # Do not call XDestroyImage(): it frees image->data, which is either our
    # ctypes buffer or a shared-memory mapping owned by shmdt()/the kernel.
    # XFree() only releases the XImage struct itself.
    if xshm_image:
        libX11.XFree(xshm_image)
    if shminfo is not None:
        if shm_attach:
            libXext.XShmDetach(_dpy, ctypes.byref(shminfo))
        libX11.XSync(_dpy, 0)
    if shmaddr not in (None, ctypes.c_void_p(-1).value):
        libc.shmdt(shmaddr)
    libX11.XFree(ximage)
    libX11.XSync(_dpy, 0)
    libX11.XCloseDisplay(_dpy)

    put_mbps = put_ops * image_bytes * 8 / 1e6 if put_ops else 0.0
    shm_mbps = shm_put_ops * image_bytes * 8 / 1e6 if shm_put_ops else 0.0

    if not args.json:
        print(f"display:        {display_name}")
        print(f"image:          {w}x{h} ({image_bytes} bytes, depth {depth})")
        print(f"MIT-SHM ext:    {has_ext}")
        if has_version:
            print(f"MIT-SHM ver:    {major.value}.{minor.value} "
                  f"sharedPixmaps={bool(pixmaps.value)}")
        print(f"XShmAttach:     {'OK' if shm_attach else 'FAILED'}"
              + ("" if shm_attach else f" ({shm_error})"))
        print(f"XPutImage:      {put_ops:9.1f} ops/s  "
              f"{put_mbps:8.1f} Mbit/s  ({put_reps} reps in {put_secs:.3f}s)")
        if shm_attach:
            print(f"XShmPutImage:   {shm_put_ops:9.1f} ops/s  "
                  f"{shm_mbps:8.1f} Mbit/s  ({shm_put_reps} reps in {shm_put_secs:.3f}s)")
        else:
            print("XShmPutImage:   unavailable (toolkit must fall back to XPutImage)")

    print(
        "RESULT "
        f"display={display_name or '-'} "
        f"width={w} height={h} "
        f"shm_ext={int(has_ext)} "
        f"shm_attach={int(shm_attach)} "
        f"putimage_ops={put_ops:.1f} "
        f"putimage_mbit={put_mbps:.1f} "
        f"shmput_ops={shm_put_ops:.1f} "
        f"shmput_mbit={shm_mbps:.1f} "
        f"shm_error={shm_error.replace(' ', '_')}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
