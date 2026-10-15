#!/usr/bin/env python3
"""What is the guest actually dereferencing?  Address-offset histogram for a run.

This is the measurement that finally replaces the wild-pointer story.  The probe-free
control run showed 23,288 unmapped accesses, ALL of them on page 0x00000000, and zero
above the end of the mapping.  So the real fault source is NULL-relative addressing, and
the interesting thing is the OFFSET: a struct field walk shows a tiny, repeating set of
offsets, and that set names the shape of the structure the guest thinks it has.

Runs: pass one or more eden_log.RUN.txt paths, or a run dir under eden-test/runs.

Positive control: every run must yield at least 200 unmapped lines and at least two
distinct offsets.  Fewer than that and the histogram is not describing a walk.
"""
import collections
import re
import sys
from pathlib import Path

RE_UNM = re.compile(r"Unmapped (Read|Write)(\d+) @ 0x([0-9A-Fa-f]{16})")
RE_TS = re.compile(r"^\[\s*([0-9.]+)\]")

RUNS = Path(r"E:\AI\FH1_SWITCH\eden-test\runs")
MAPPING_END = 0x220000000      # virtual_membase_ + 0x120000000, from xmemory.cpp
VIRT_BASE = 0x100000000


def load(p):
    if p.is_dir():
        p = p / "eden_log.RUN.txt"
    return p


paths = [load(Path(a)) for a in sys.argv[1:]]
if not paths:
    cands = sorted(RUNS.glob("noprobe-*"), key=lambda q: q.stat().st_mtime)
    paths = [load(cands[-1])] if cands else []
    print("(no path given; using the newest noprobe run)")

for p in paths:
    if not p.exists():
        print("MISSING %s" % p)
        continue
    txt = p.read_text(encoding="utf-8", errors="replace")
    off = collections.Counter()
    kind = collections.Counter()
    width = collections.Counter()
    pages = collections.Counter()
    tmin, tmax = 1e18, -1.0
    total = 0
    for ln in txt.splitlines():
        m = RE_TS.match(ln)
        if m:
            t = float(m.group(1))
            tmin, tmax = min(tmin, t), max(tmax, t)
        m = RE_UNM.search(ln)
        if not m:
            continue
        total += 1
        a = int(m.group(3), 16)
        kind[m.group(1)] += 1
        width[int(m.group(2))] += 1
        pages["%08X" % (a & ~0xFFF)] += 1
        if a < MAPPING_END:
            off[a] += 1

    print("=" * 70)
    print("%s" % p.parent.name)
    print("  unmapped total %d   t=%.1f..%.1f   kinds %s   widths %s"
          % (total, tmin if tmin < 1e17 else 0, tmax, dict(kind), dict(width)))
    if total < 200:
        print("  CONTROL FAILED: fewer than 200 unmapped lines -- not a walk")
        continue
    if len(off) < 2:
        print("  CONTROL FAILED: %d distinct offsets -- not a walk" % len(off))
        continue
    print("  CONTROL OK: %d distinct addresses inside the mapping" % len(off))
    print()
    print("  pages:")
    for pg, c in pages.most_common(6):
        print("      0x%s  %d" % (pg, c))
    print()
    print("  offsets, most frequent first (this is the struct shape):")
    for a, c in off.most_common(20):
        print("      +0x%-6X  %6d" % (a, c))
    top = off.most_common(1)[0][1]
    print()
    print("  top offset carries %.1f%% of the in-mapping traffic" % (100.0 * top / total))
