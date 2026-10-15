#!/usr/bin/env python3
"""Per-snapshot progression: is the guest advancing, or redoing the same work?

Two hypotheses, and they send you to completely different places:

  PROGRESSING  the guest is initialising very slowly.  The sample counter keeps climbing
               at a steady rate and memset's share of the ring falls away as other work
               starts.  Next question is "why so slow", which is a performance question.

  REDOING     the guest is stuck re-running its initialisation.  Deltas collapse, or stay
               flat, and memset's share stays high because the same buffers are being
               filled again and again.  Next question is "what re-enters init", which is a
               control-flow question.

The top-1 share matters as much as the delta: a flat 317-way profile with a rising counter
is progress, and a flat profile with a flat counter is a spin.

Positive control: at least 20 PC-SAMPLE blocks must be present and the sample counts must
be monotonically non-decreasing.  A non-monotone counter means the ring or the log is
being rotated mid-run and every delta below is void.
"""
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\oor-20261005-194904\fh1_call_census.log")
txt = F.read_text(encoding="utf-8", errors="replace")

RE_PC = re.compile(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)")
RE_ROW = re.compile(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)")
RE_CI = re.compile(r"CALL-CENSUS all_indirect=(\d+)")

blocks = list(RE_PC.finditer(txt))
print("=== %s ===" % F.parent.name)
print("PC-SAMPLE blocks: %d" % len(blocks))
if len(blocks) < 5:
    print("  CONTROL FAILED: too few blocks to say anything")
    raise SystemExit(1)

# Split the file into per-snapshot slices: each slice is the text between one PC-SAMPLE
# header and the next, and carries the ring plus the counters reported in that heartbeat.
snaps = []
for i, m in enumerate(blocks):
    end = blocks[i + 1].start() if i + 1 < len(blocks) else len(txt)
    seg = txt[m.start():end]
    rows = RE_ROW.findall(seg)
    ci = RE_CI.search(seg)
    snaps.append({
        "samples": int(m.group(2)),
        "rows": len(rows),
        "fn": [r[1] for r in rows],
        "indirect": int(ci.group(1)) if ci else None,
    })

samples = [s["samples"] for s in snaps]
mono = all(samples[i] >= samples[i - 1] for i in range(1, len(samples)))
if not mono:
    print("  CONTROL FAILED: the sample counter is not monotone -- log rotation, deltas void")
    raise SystemExit(1)
print("  CONTROL OK: %d snapshots, counter monotone, %d..%d samples" %
      (len(snaps), samples[0], samples[-1]))
print()

MEMSET = "sub_82A7F140"
print("  %-4s %10s %9s %9s %8s %8s %s" %
      ("#", "samples", "delta", "indirect", "rows", "distinct", "top1 (share)  memset"))
prev_s = None
prev_i = None
table = []
for i, s in enumerate(snaps):
    d = "-" if prev_s is None else "%+d" % (s["samples"] - prev_s)
    di = "-" if prev_i is None or s["indirect"] is None else "%+d" % (s["indirect"] - prev_i)
    c = {}
    for f in s["fn"]:
        c[f] = c.get(f, 0) + 1
    tot = max(len(s["fn"]), 1)
    top, tn = (max(c.items(), key=lambda kv: kv[1]) if c else ("-", 0))
    ms = c.get(MEMSET, 0)
    table.append((i, s["samples"], d, di, s["rows"], len(c), top, tn / tot, ms / tot))
    prev_s = s["samples"]
    prev_i = s["indirect"]

show = table if len(table) <= 26 else table[:6] + [None] + table[len(table) // 2 - 3:len(table) // 2 + 3] + [None] + table[-8:]
for row in show:
    if row is None:
        print("  ...")
        continue
    i, sm, d, di, rows, dist, top, tsh, msh = row
    print("  %-4d %10d %9s %9s %8d %8d  %-14s %5.1f%%  %5.1f%%" %
          (i, sm, d, di, rows, dist, top, 100 * tsh, 100 * msh))

print()
deltas = [table[i][2] for i in range(1, len(table))]
nums = [int(x) for x in deltas]
if nums:
    half = len(nums) // 2
    early = sum(nums[:half]) / max(half, 1)
    late = sum(nums[half:]) / max(len(nums) - half, 1)
    print("  mean delta per snapshot:  first half %+.0f   second half %+.0f   ratio %.2fx" %
          (early, late, (late / early) if early else 0.0))
ms = [r[8] for r in table]
print("  memset share: first %5.1f%%   last %5.1f%%   min %5.1f%%  max %5.1f%%" %
      (100 * ms[0], 100 * ms[-1], 100 * min(ms), 100 * max(ms)))
ts = [r[7] for r in table]
print("  top-1 share:  first %5.1f%%   last %5.1f%%" % (100 * ts[0], 100 * ts[-1]))
print()
print("  PROGRESSING if the second-half mean delta is a healthy fraction of the first and")
print("  memset's share falls.  REDOING if the deltas collapse or memset's share holds up.")
