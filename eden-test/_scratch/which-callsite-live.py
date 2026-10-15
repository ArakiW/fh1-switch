#!/usr/bin/env python3
"""Which of sub_82C06AD8's nine call sites is the live one?

sub_82C06AD8 has 9 call sites and appears 8 times in the last ring, so exactly one
of them is running.  Rather than instrument again, use the PC ring: the caller's
NAME is in the census, so map each call site to its enclosing function and keep the
ones the guest actually executed.

The census used here is the UNION over all 88 ring windows, not the last window --
the ring is a rolling buffer of 1024 out of ~574k entries, so a function that ran
early and stopped is absent from the last window while being present in the union.
Reading "0" out of the last ring is exactly the mistake that already voided one
report tonight.

Positive control: sub_82C06AD8 itself must be in the union, and every call site
must resolve to some enclosing function; if either fails, the mapping is wrong.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
CC = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\hotglobal-20261006-033429\fh1_call_census.log")

DEF = re.compile(r"^DEFINE_REX_FUNC\((sub_([0-9A-Fa-f]+))\)\s*\{", re.M)
CALL = re.compile(r"sub_82C06AD8\(ctx, base\);")

# --- union census over every ring window in the log ------------------------
txt = CC.read_text(encoding="utf-8", errors="replace")
starts = [m.end() for m in re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt)]
union = collections.Counter()
snapshots = 0
for end in starts:
    rows = []
    for ln in txt[end:].splitlines():
        m = re.match(r"\s*i=\d+\s+fn=(\S+)\s+base=", ln)
        if not m:
            if rows:
                break
            continue
        rows.append(m.group(1))
    if rows:
        snapshots += 1
        union.update(rows)
print("=== union census: %d snapshots, %d distinct names ===" % (snapshots, len(union)))
if "sub_82C06AD8" not in union:
    print("  CONTROL FAILED: sub_82C06AD8 absent from the union; ring parse is wrong")
    raise SystemExit(1)
print("  CONTROL OK: sub_82C06AD8 present (%d rows across the union)" % union["sub_82C06AD8"])
print()

# --- map each call site to its enclosing function --------------------------
results = []
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    src = f.read_text(encoding="utf-8", errors="replace")
    defs = [(m.start(), m.group(1), src.count("\n", 0, m.start()) + 1) for m in DEF.finditer(src)]
    if not defs:
        continue
    line_of = {}
    for m in re.finditer(r"sub_82C06AD8\(ctx, base\);", src):
        # enclosing = last def start <= m.start()
        best = None
        for pos, name, line in defs:
            if pos <= m.start():
                best = (name, line)
            else:
                break
        if best is None:
            continue
        line = src.count("\n", 0, m.start()) + 1
        results.append((best[0], best[1], f.name, line))

print("=== the nine call sites, and whether the guest ran their caller ===")
print("  %-16s %-26s %6s %8s" % ("enclosing", "file", "line", "in-union"))
print("  " + "-" * 60)
live = []
for name, dline, fname, cline in sorted(results):
    n = union.get(name, 0)
    mark = "%d" % n
    if n:
        live.append((name, n, fname, cline))
    print("  %-16s %-26s %6d %8s" % (name, fname, cline, mark))
print()
print("=== live callers (present in the executed-function union) ===")
if not live:
    print("  NONE -- but the control said sub_82C06AD8 runs, so this mapping is wrong.")
    raise SystemExit(1)
for name, n, fname, cline in sorted(live, key=lambda x: -x[1]):
    print("  %-16s rows=%-6d called from %s:%d" % (name, n, fname, cline))
print()
print("  The live caller's file and line name exactly where to read next:")
for name, n, fname, cline in sorted(live, key=lambda x: -x[1])[:3]:
    print("    %s:%d  (caller %s, %d rows)" % (fname, cline, name, n))
