#!/usr/bin/env python3
"""Read the final values of the repeating watch/summary lines in the census log.

These lines are emitted once per snapshot (89 times over the run).  This prints, for
each distinct line label, the value on the FIRST and LAST snapshot and whether it grew.
Growth is the whole point: a counter that stops moving is a livelock signature, and a
counter that never leaves zero is either "never happened" or "our instrument never saw
it" -- and those two are not the same claim.

Positive control: the script must find at least one label whose value grows, and it
prints that explicitly.  If nothing grows, the run really is static and the script says
so rather than silently reporting all-zero.
"""
import collections
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")
txt = F.read_text(encoding="utf-8", errors="replace")

# label = leading token(s) up to the first "N=<digits>" or "N" numeric field
LABEL = re.compile(r"^\s*([A-Z][A-Z0-9 _/+-]*?)\s+(\w+)=(\d+)")
NUM = re.compile(r"(\w+)=(\d+)")

series = collections.defaultdict(list)   # label -> [(snap_index, {field: value})]
snap = 0
for ln in txt.splitlines():
    if "PC-SAMPLE" in ln:
        snap += 1
        continue
    if "i=" in ln and "fn=" in ln:
        continue                      # ring row
    m = LABEL.match(ln)
    if not m:
        continue
    fields = dict(NUM.findall(ln))
    if not fields:
        continue
    series[m.group(1).strip()].append((snap, fields, ln.strip()))

print("=== %d distinct summary labels, %d snapshots ===" % (len(series), snap))
print()

grew = []
print("%-46s %10s %10s  %s" % ("label", "first", "last", "verdict"))
print("-" * 96)
for label in sorted(series):
    rows = series[label]
    f0, l0 = rows[0][1], rows[-1][1]
    keys = sorted(set(f0) | set(l0))
    # pick the most significant numeric field: prefer N / total / hits / entries
    key = None
    for cand in ("N", "entries", "samples", "total", "hits", "ring", "last_n"):
        if cand in f0 and cand in l0:
            key = cand
            break
    if key is None:
        key = keys[0] if keys else None
    if key is None:
        continue
    a, b = int(f0[key]), int(l0[key])
    if b > a:
        verdict = "GROWING  (+%d)" % (b - a)
        grew.append(label)
    elif b == a and a == 0:
        verdict = "ALWAYS ZERO"
    elif b == a:
        verdict = "flat at %d" % a
    else:
        verdict = "DECREASED"
    print("%-46s %10d %10d  %s" % (label[:46], a, b, verdict))

print()
print("=== labels that GREW: %d ===" % len(grew))
if not grew:
    print("  CONTROL FAILED: nothing grew -- either the run is fully static, or this")
    print("  file is not the instrument you think it is. Do not read the zeros below")
    print("  as facts about the guest until that is resolved.")
else:
    print("  CONTROL OK: %s ... so the counters ARE live and zeros below are meaningful"
          % ", ".join(grew[:3]))
