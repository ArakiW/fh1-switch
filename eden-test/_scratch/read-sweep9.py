#!/usr/bin/env python3
"""Read the sweep9 run: which guest function touches the low addresses?

The PC ring already proved the guest is stuck in a 13-function lazy-init retry
loop. What was NOT known is WHICH access is faulting: the offset census over
those 13 functions matched at most 1 of the 8 fault offsets, so it is a pointer
chain, not a direct field access -- and FH1_SWEEP was attached to only two of
the eleven access macros, so SWEEP-LOW kept reporting 0.

This run has the probe on all of them. GATE: if SWEEP-LOW is still 0 the
instrument is STILL blind and nothing below means anything.
"""
import io
import os
import re
import sys
from collections import Counter

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"


def newest(prefix):
    c = sorted(d for d in os.listdir(RUNS) if d.startswith(prefix))
    return os.path.join(RUNS, c[-1]) if c else None


def main():
    run = newest("sweep9")
    if not run:
        print("no sweep9 run")
        return 2
    ce = os.path.join(run, "fh1_call_census.log")
    if not os.path.exists(ce):
        print("no census log yet")
        return 2
    txt = io.open(ce, encoding="utf-8", errors="replace").read().replace("\x00", "")

    print("run: %s" % os.path.basename(run))

    totals = re.findall(r"SWEEP-LOW total=(\d+) ring=(\d+)", txt)
    if not totals:
        print("SWEEP-LOW block absent")
        return 2
    print("SWEEP-LOW total across passes: %s ... %s  (last=%s)"
          % (totals[0][0], totals[-1][0], totals[-1][0]))

    rows = re.findall(r"SWEEP-LOW seq=(\d+) fn=(\S+) addr=([0-9A-F]+)", txt)
    print("SWEEP-LOW rows parsed   : %d" % len(rows))
    if not rows:
        print()
        print("GATE FAIL -- probe still reports 0. It is STILL blind to the path that")
        print("          produces the faults, and no conclusion may be drawn from this run.")
        return 1
    print()
    print("=== GATE PASS: the probe now fires. who is touching the low addresses? ===")
    fns = Counter(fn for _, fn, _ in rows)
    addrs = Counter(int(a, 16) for _, _, a in rows)
    for fn, n in fns.most_common(14):
        print("  %-18s x%-6d" % (fn, n))
    print()
    print("=== guest addresses seen ===")
    for a, n in sorted(addrs.items()):
        print("  0x%04X  x%d" % (a, n))
    return 0


if __name__ == "__main__":
    sys.exit(main())