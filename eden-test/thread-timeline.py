#!/usr/bin/env python3
"""
thread-timeline.py -- turn the crash log's heartbeat blocks into a timeline.

The question this answers is "did the guest freeze or unwind": a frozen guest
keeps the same set of thread LRs for the whole run, a guest that dies keeps
losing threads. Reading 735 blocks by eye is how the earlier "4 of 7 threads
never moved" claim got made without noticing the run had already lost most of
its threads long before.

Usage:
    python thread-timeline.py [path-to-fh1_crash.log] [--every N]
"""

import re
import sys
from collections import OrderedDict

DEFAULT_LOG = (
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_crash.log"
)

RE_BLOCK_START = re.compile(r"THREADS \(heartbeat\)")
RE_THREAD = re.compile(
    r"F-handle=(?P<handle>[0-9A-Fa-f]+)\s+guest=(?P<guest>[0-9A-Fa-f]+)\s+"
    r"(?P<state>run|---|stop|\S*)\s+"
    r"(?:lr=(?P<lr>[0-9A-Fa-f]{8})\s+)?"
    r"r30=(?P<r30>[0-9A-Fa-f]{8})\s+r31=(?P<r31>[0-9A-Fa-f]{8})"
)


def main():
    path = DEFAULT_LOG
    every = 1
    args = sys.argv[1:]
    if "--every" in args:
        i = args.index("--every")
        every = max(1, int(args[i + 1]))
        del args[i:i + 2]
    if args:
        path = args[0]

    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        lines = handle.read().splitlines()

    blocks = []
    current = None
    for line in lines:
        if RE_BLOCK_START.search(line):
            if current is not None:
                blocks.append(current)
            current = []
            continue
        if current is None:
            continue
        m = RE_THREAD.search(line)
        if m:
            current.append(m.groupdict())

    if current:
        blocks.append(current)

    print("heartbeat blocks: %d" % len(blocks))
    if not blocks:
        print("no thread rows found")
        return 2

    # Which (handle -> lr) pairs appear, and how long each lr sticks.
    first_seen = OrderedDict()
    last_seen = OrderedDict()
    for idx, block in enumerate(blocks):
        for t in block:
            key = (t["handle"], t["lr"] or "--------", t["state"])
            if key not in first_seen:
                first_seen[key] = idx
            last_seen[key] = idx

    print("")
    print("%-10s %-10s %-6s %8s %8s %s" % (
        "handle", "lr", "state", "first", "last", "held for"))
    for key, f in sorted(first_seen.items(), key=lambda kv: kv[1]):
        l = last_seen[key]
        held = l - f + 1
        flag = ""
        if held > 0.5 * len(blocks):
            flag = "  <-- present for most of the run"
        print("%-10s %-10s %-6s %8d %8d %d block(s)%s" % (key[0], key[1], key[2], f, l, held, flag))

    print("")
    print("--- thread count over time ---")
    for idx in range(0, len(blocks), every):
        b = blocks[idx]
        running = sum(1 for t in b if t["state"] == "run")
        print("  block %4d/%d: %d thread(s), %d running" % (idx, len(blocks), len(b), running))

    live = blocks[-1]
    print("")
    print("--- final block ---")
    if not live:
        print("  (no threads at all)")
    for t in live:
        print("  handle=%s state=%s lr=%s r30=%s r31=%s"
              % (t["handle"], t["state"], t["lr"], t["r30"], t["r31"]))

    print("")
    print("--- reading ---")
    if not live:
        print("  the guest has NO live threads: it unwound, it did not freeze.")
    elif all(t["state"] != "run" for t in live):
        print("  every remaining thread is non-running: unwound, not frozen.")
    else:
        lrs = {t["lr"] for t in live if t["state"] == "run"}
        if len(lrs) == 1:
            print("  all running threads share lr=%s: frozen." % list(lrs)[0])
        else:
            print("  running threads at distinct LRs: %s" % sorted(lrs))
    return 0


if __name__ == "__main__":
    sys.exit(main())
