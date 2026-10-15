#!/usr/bin/env python3
"""Analyse the fnwatch run: was the guest slowed by an unmapped-write storm,
and who caused it?

Three candidate explanations for "155 entries/s instead of 26,838":
  (a) our own probe caused a regression,
  (b) the guest entered a new state and Eden's access-violation path dominates,
  (c) the guest is genuinely doing different work.

Distinguishing them needs the STORM's onset, its address distribution, and
whether the entry rate drops at the same moment. Everything is computed from
the log; nothing is inferred.
"""
import io
import os
import re
import sys
from collections import Counter, defaultdict

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118"
EDEN = os.path.join(RUN, "eden_log.RUN.txt")
CENSUS = os.path.join(RUN, "fh1_call_census.log")

TS = re.compile(r"^\[\s*([0-9.]+)\s*\]")
UNMAPPED = re.compile(r"Unmapped\s+(Read|Write)(8|16|32|64)\s+@\s+0x([0-9A-Fa-f]+)(?:\s*=\s*0x([0-9A-Fa-f]+))?")
PCSAMPLE = re.compile(r"^PC-SAMPLE entries=(\d+)")


def read(path):
    with io.open(path, "r", encoding="utf-8-sig", errors="replace") as f:
        return f.read().replace("\x00", "").splitlines()


def main():
    if not os.path.exists(EDEN):
        print("MISSING: " + EDEN)
        return 2
    lines = read(EDEN)
    print("eden log: %d lines" % len(lines))

    # ---- 1. per-second unmapped census, split by direction and width ----
    per_sec = defaultdict(Counter)
    addr_hist = Counter()
    val_hist = Counter()
    first_by_kind = {}
    total = Counter()
    for ln in lines:
        m = TS.match(ln)
        if not m:
            continue
        sec = int(float(m.group(1)))
        u = UNMAPPED.search(ln)
        if not u:
            continue
        kind = u.group(1) + u.group(2)
        addr = int(u.group(3), 16)
        total[kind] += 1
        per_sec[sec][kind] += 1
        addr_hist[addr] += 1
        if u.group(4):
            val_hist[int(u.group(4), 16)] += 1
        if kind not in first_by_kind:
            first_by_kind[kind] = (sec, m.group(1))

    print()
    print("=== unmapped totals by kind ===")
    for k, v in total.most_common():
        sec, ts = first_by_kind[k]
        print("  %-8s %8d   first at t=%ss" % (k, v, ts))
    print("  TOTAL     %8d" % sum(total.values()))

    print()
    print("=== top 12 faulting addresses ===")
    for a, n in addr_hist.most_common(12):
        print("  0x%016X  %7d   %s" % (a, n, "(above XEX end 0x8BFFFFFF)" if a > 0x8BFFFFFF else ""))

    print()
    print("=== top 8 values WRITTEN to those addresses ===")
    for v, n in val_hist.most_common(8):
        tag = "HOST-range" if 0x0000_0001_0000_0000 <= v <= 0x0000_7FFF_FFFF_FFFF else ""
        print("  0x%016X  %7d  %s" % (v, n, tag))

    # ---- 2. entry rate vs storm, per second bucket ----
    # Map heartbeat index -> cumulative entries. Heartbeats are ~1 s apart.
    entries = []
    if os.path.exists(CENSUS):
        for ln in read(CENSUS):
            m = PCSAMPLE.match(ln)
            if m:
                entries.append((len(entries), int(m.group(1))))
    print()
    print("=== guest entry rate, by heartbeat (every 5th) ===")
    prev_i, prev_e = None, None
    for i, e in entries:
        if i % 5:
            continue
        if prev_e is None:
            print("  hb %2d  entries=%-8d" % (i, e))
        else:
            print("  hb %2d  entries=%-8d  delta=%-6d rate=%d/s" % (i, e, e - prev_e, e - prev_e))
        prev_i, prev_e = i, e
    if entries:
        print("  LAST hb %d entries=%d  -- climbing: %s" % (entries[-1][0], entries[-1][1],
              entries[-1][1] > entries[-2][1] if len(entries) > 1 else "?"))

    # ---- 3. does the storm coincide with the rate drop? ----
    print()
    print("=== unmapped faults per second, first 45 seconds (where the rate is decided) ===")
    for sec in range(0, min(45, (max(per_sec) if per_sec else 0) + 1)):
        c = per_sec.get(sec)
        if c:
            print("  t=%2ds  total=%-7d  R=%-6d W=%-6d" % (sec, sum(c.values()), c["Read64"] + c["Read32"] + c["Read8"], c["Write64"] + c["Write32"] + c["Write8"]))
        elif sec < 45:
            print("  t=%2ds  total=0" % sec)
    return 0


if __name__ == "__main__":
    sys.exit(main())