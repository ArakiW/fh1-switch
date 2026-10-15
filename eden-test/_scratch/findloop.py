#!/usr/bin/env python3
"""Find the loop the guest is stuck in.

The PC ring is an ordered 1024-entry window of function entries. If the guest
is spinning, that window is periodic -- the same short cycle repeating. Find
the smallest period that explains the ring, and report it.

Reporting the cycle matters more than reporting "these functions are hot": the
question is not which functions appear, it is WHICH SEQUENCE REPEATS.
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


def last_ring(text):
    blocks = []
    cur = None
    for ln in text.split("\n"):
        if ln.startswith("PC-SAMPLE"):
            cur = []
            blocks.append(cur)
            continue
        if cur is not None:
            m = re.match(r"\s+i=\d+\s+fn=(\S+)", ln)
            if m:
                cur.append(m.group(1))
    return blocks[-1] if blocks else []


def find_period(seq, max_p=400):
    """Smallest p such that seq[i] == seq[i+p] for all valid i."""
    n = len(seq)
    for p in range(1, min(max_p, n // 2) + 1):
        if all(seq[i] == seq[i + p] for i in range(0, n - p)):
            return p
    return None


def main():
    run = newest(sys.argv[1] if len(sys.argv) > 1 else "vdata2")
    if not run:
        print("no run")
        return 2
    ce = os.path.join(run, "fh1_call_census.log")
    text = io.open(ce, encoding="utf-8", errors="replace").read().replace("\x00", "")
    ring = last_ring(text)
    print("run: %s" % os.path.basename(run))
    print("ring entries: %d" % len(ring))
    if not ring:
        return 2

    # The register save/restore helpers are compiler-generated and appear inside
    # a function's own prologue/epilogue; they are not frames. Strip them so the
    # cycle search is over real guest functions.
    STUB = re.compile(r"^__(save|rest)gprlr_")
    real = [x for x in ring if not STUB.match(x)]
    print("after stripping save/restore stubs: %d" % len(real))

    p = find_period(real)
    if p and p <= 120:
        print()
        print("=== PERIODIC: the ring repeats every %d real entries ===" % p)
        cyc = real[:p]
        for i, fn in enumerate(cyc):
            print("   %3d  %s" % (i, fn))
        print()
        print("repeats %d times across the ring" % (len(real) // p))
    else:
        print()
        print("=== NOT strictly periodic (p=%s) ===" % p)
        print("top of the window:")
        for n, c in Counter(real).most_common(16):
            print("  %4d  %s" % (c, n))

    print()
    print("=== where the cycle starts (first 40 real entries) ===")
    for i, fn in enumerate(real[:40]):
        print("   %3d  %s" % (i, fn))
    return 0


if __name__ == "__main__":
    sys.exit(main())