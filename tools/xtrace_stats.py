#!/usr/bin/env python3
"""Summarize X11 request/reply/event counts from an xtrace log.

Usage:
    tools/xtrace_stats.py /tmp/app.xtrace
    tools/xtrace_stats.py --json /tmp/app.xtrace

The goal is regression detection: a widget that redraws too often shows up as
many CopyArea/PutImage/ClearArea requests or many Expose events, and excessive
synchronous round-trips show up in the reply count.
"""
import argparse
import collections
import json
import re
import sys

REQ = re.compile(r"^\d+:<:([0-9a-fA-F]+):\s+\d+:\s+(.*)$")
REPLY = re.compile(r"^\d+:>:[0-9a-fA-F]+:\d+:\s+Reply to ([A-Za-z0-9_]+)")
EVENT = re.compile(r"^\d+:>:[0-9a-fA-F]+:\s+Event ([A-Za-z0-9_]+)\((\d+)\)")

# Request names are either "Request(n): Name" or "EXTENSION-Request(n,m): Name".
REQ_NAME = re.compile(r"(?:[A-Za-z0-9_-]+-)?Request\([^)]*\):\s+([A-Za-z0-9_]+)")


def parse(path):
    requests = collections.Counter()
    replies = collections.Counter()
    events = collections.Counter()
    total_requests = 0
    total_replies = 0
    total_events = 0

    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = REQ.match(line)
            if m:
                total_requests += 1
                body = m.group(2)
                nm = REQ_NAME.search(body)
                requests[nm.group(1) if nm else body[:40]] += 1
                continue
            m = REPLY.match(line)
            if m:
                total_replies += 1
                replies[m.group(1)] += 1
                continue
            m = EVENT.match(line)
            if m:
                total_events += 1
                events[m.group(1)] += 1

    updates = sum(requests[n] for n in (
        "CopyArea", "PutImage", "ClearArea", "FillRectangle",
        "PolyFillRectangle", "PolyFillArc", "PolyArc", "PolyLine",
        "PolySegment", "PolyPoint",
    ))
    # Render extension requests are named RENDER-Request; the parser keeps the
    # body name after the colon, e.g. "Composite" / "CompositeGlyphs".
    render = sum(v for k, v in requests.items()
                 if k.startswith("Composite") or k.startswith("Fill") or
                 k.startswith("CreatePicture") or k.startswith("ChangePicture"))
    return {
        "requests": total_requests,
        "replies": total_replies,
        "events": total_events,
        "roundtrips": total_replies,
        "updates": updates + render,
        "request_types": dict(requests.most_common()),
        "reply_types": dict(replies.most_common()),
        "event_types": dict(events.most_common()),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("trace")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--top", type=int, default=12)
    args = ap.parse_args()

    data = parse(args.trace)
    if args.json:
        print(json.dumps(data, indent=2, sort_keys=True))
        return 0

    print(f"file:        {args.trace}")
    print(f"requests:    {data['requests']}")
    print(f"replies:     {data['replies']}  (synchronous round-trips)")
    print(f"events:      {data['events']}")
    print(f"updates:     {data['updates']}  (draw/copy/clear requests)")

    print("\nrequest types:")
    for name, count in list(data["request_types"].items())[:args.top]:
        print(f"  {count:8d}  {name}")

    print("\nevents:")
    for name, count in list(data["event_types"].items())[:args.top]:
        print(f"  {count:8d}  {name}")

    print("\nreply types:")
    for name, count in list(data["reply_types"].items())[:args.top]:
        print(f"  {count:8d}  {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
