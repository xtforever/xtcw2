#!/usr/bin/env python3
"""Throttled TCP proxy for X11 connections.

Run a real X server on TCP (for example Xvfb :101 -listen tcp -ac), then:

    tools/x11_throttle_proxy.py --port 6009 --upstream 127.0.0.1:6101 --mbit 100 --rtt-ms 20

and start the client with:

    DISPLAY=127.0.0.1:9 ./apps/desktop/run.sh

The proxy forwards the X11 byte stream unchanged; it only delays the first
chunk of each direction (RTT) and rate-limits both directions to the requested
bandwidth.  It is deliberately protocol-agnostic, so it can also be used with
xtrace or x11perf.
"""
import argparse
import asyncio
import contextlib
import signal
import sys
import time


class TokenBucket:
    def __init__(self, rate_bytes_s, burst_bytes):
        self.rate = max(0.0, float(rate_bytes_s))
        self.burst = max(1.0, float(burst_bytes))
        self.tokens = self.burst
        self.last = time.monotonic()
        self.lock = asyncio.Lock()

    async def consume(self, amount):
        if self.rate <= 0:
            return
        if amount > self.burst:
            # Very large writes are split by the stream reader, but be safe.
            amount = self.burst
        async with self.lock:
            while True:
                now = time.monotonic()
                self.tokens = min(self.burst,
                                  self.tokens + (now - self.last) * self.rate)
                self.last = now
                if self.tokens >= amount:
                    self.tokens -= amount
                    return
                await asyncio.sleep((amount - self.tokens) / self.rate)


class Stats:
    def __init__(self):
        self.c2s = 0
        self.s2c = 0
        self.connections = 0
        self.active = 0
        self.last_activity = time.monotonic()
        self.started = time.monotonic()

    def add(self, direction, n):
        self.last_activity = time.monotonic()
        if direction == "c2s":
            self.c2s += n
        else:
            self.s2c += n

    def total(self):
        return self.c2s + self.s2c

    def report(self, label):
        dt = max(1e-9, time.monotonic() - self.started)
        total = self.total()
        print(
            f"{label}: total={total/1024:.1f} KiB "
            f"({total*8/dt/1e6:.1f} Mbit/s) "
            f"c2s={self.c2s/1024:.1f} KiB s2c={self.s2c/1024:.1f} KiB",
            flush=True,
        )


async def forward(reader, writer, bucket, direction, delay_s, stats):
    first = True
    try:
        while True:
            data = await reader.read(65536)
            if not data:
                break
            if first and delay_s > 0:
                await asyncio.sleep(delay_s)
                first = False
            await bucket.consume(len(data))
            stats.add(direction, len(data))
            writer.write(data)
            await writer.drain()
    finally:
        with contextlib.suppress(Exception):
            writer.close()
            await writer.wait_closed()


async def handle(client_reader, client_writer, args, bucket, stats):
    peer = client_writer.get_extra_info("peername")
    print(f"connect: {peer}", flush=True)
    stats.connections += 1
    stats.active += 1
    stats.last_activity = time.monotonic()
    try:
        if args.upstream_unix:
            upstream_reader, upstream_writer = await asyncio.open_unix_connection(
                args.upstream_unix
            )
        else:
            upstream_reader, upstream_writer = await asyncio.open_connection(
                args.upstream_host, args.upstream_port
            )
    except Exception as e:
        print(f"connect failed: {peer}: {e}", file=sys.stderr, flush=True)
        client_writer.close()
        return

    delay_s = max(0.0, args.rtt_ms / 2000.0)
    try:
        await asyncio.gather(
            forward(client_reader, upstream_writer, bucket, "c2s", delay_s, stats),
            forward(upstream_reader, client_writer, bucket, "s2c", delay_s, stats),
        )
    except (ConnectionResetError, BrokenPipeError):
        pass
    finally:
        with contextlib.suppress(Exception):
            client_writer.close()
            await client_writer.wait_closed()
        with contextlib.suppress(Exception):
            upstream_writer.close()
            await upstream_writer.wait_closed()
        stats.active -= 1
        stats.last_activity = time.monotonic()
        print(f"disconnect: {peer}", flush=True)


async def main_async(args):
    rate = args.mbit * 1_000_000.0 / 8.0
    burst = args.burst_kib * 1024.0
    bucket = TokenBucket(rate, burst)
    stats = Stats()
    stop = asyncio.Event()

    def on_signal():
        stop.set()

    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        with contextlib.suppress(NotImplementedError):
            loop.add_signal_handler(sig, on_signal)

    async def client_cb(reader, writer):
        await handle(reader, writer, args, bucket, stats)

    servers = []
    for host in (args.listen, "::1" if args.listen == "127.0.0.1" else None):
        if not host:
            continue
        try:
            srv = await asyncio.start_server(client_cb, host=host, port=args.port)
            servers.append(srv)
            upstream_desc = (args.upstream_unix if args.upstream_unix
                             else f"{args.upstream_host}:{args.upstream_port}")
            print(f"listening on {host}:{args.port} -> {upstream_desc}",
                  flush=True)
        except OSError as e:
            print(f"listen {host}:{args.port} failed: {e}", file=sys.stderr,
                  flush=True)

    if not servers:
        return 1

    async def report_loop():
        while not stop.is_set():
            try:
                await asyncio.wait_for(stop.wait(), timeout=args.stats_interval)
            except asyncio.TimeoutError:
                stats.report("stats")

    reporter = asyncio.create_task(report_loop())

    if args.idle_exit > 0:
        async def idle_loop():
            while not stop.is_set():
                await asyncio.sleep(0.5)
                if (stats.connections > 0 and stats.active == 0 and
                        time.monotonic() - stats.last_activity >= args.idle_exit):
                    print("idle exit", flush=True)
                    stop.set()
                    return
        asyncio.create_task(idle_loop())

    try:
        await stop.wait()
    finally:
        stop.set()
        reporter.cancel()
        with contextlib.suppress(asyncio.CancelledError):
            await reporter
        for srv in servers:
            srv.close()
        for srv in servers:
            with contextlib.suppress(Exception):
                await srv.wait_closed()
        stats.report("final")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--listen", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=6009)
    ap.add_argument("--upstream", default="127.0.0.1:6101",
                    help="real X server host:port (default 127.0.0.1:6101 = :101)")
    ap.add_argument("--upstream-unix", default="",
                    help="real X server Unix socket, e.g. /tmp/.X11-unix/X0")
    ap.add_argument("--mbit", type=float, default=100.0,
                    help="bidirectional bandwidth limit in Mbit/s (0 = unlimited)")
    ap.add_argument("--rtt-ms", type=float, default=0.0,
                    help="one-way delay is half of this, applied once per direction")
    ap.add_argument("--burst-kib", type=float, default=1024.0)
    ap.add_argument("--stats-interval", type=float, default=1.0)
    ap.add_argument("--idle-exit", type=float, default=0.0,
                    help="exit after N seconds with no active client (0 = never)")
    args = ap.parse_args()

    if args.upstream_unix:
        args.upstream_host = None
        args.upstream_port = None
    else:
        host, sep, port = args.upstream.rpartition(":")
        if not sep:
            print("--upstream must be host:port", file=sys.stderr)
            return 2
        args.upstream_host = host
        args.upstream_port = int(port)

    try:
        return asyncio.run(main_async(args))
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())
