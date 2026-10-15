#!/usr/bin/env python3
"""Map the section structure of the guest-side logs, then dump the PC-sample ring.

The PC ring is the only artifact that says WHICH guest function is executing, which
is what turns "unmapped at 0x21E06B3FE0" from a symptom into a located bug.

Positive control: the PC-SAMPLE section header must appear AND the trace log must
contain the `MARK main entered` line.  If neither is found, the parsers are wrong.
"""
import re
from collections import Counter, defaultdict
from pathlib import Path

SD = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc")
CENSUS = SD / "fh1_call_census.log"
TRACE = SD / "fh1_trace.log"

c = CENSUS.read_text(encoding="utf-8", errors="replace")
t = TRACE.read_text(encoding="utf-8", errors="replace")
print("census: %d lines   trace: %d lines" % (c.count("\n"), t.count("\n")))

print()
print("=== POSITIVE CONTROL ===")
print("  trace has 'MARK main entered'      : %s" % ("MARK main entered" in t))
print("  census has 'PC-SAMPLE' header     : %s" % ("PC-SAMPLE" in c))
if "MARK main entered" not in t or "PC-SAMPLE" not in c:
    print("  CONTROL FAILED -- stop.")
    raise SystemExit(1)
print("  CONTROL OK\n")

# ---- section map of the census log -----------------------------------------
print("=== census log section map (line no -> first 90 chars) ===")
clines = c.splitlines()
sec = []
for i, ln in enumerate(clines):
    if re.match(r"^[A-Z][A-Z0-9\-]{3,}", ln) or ln.startswith("=====") or ln.startswith("---"):
        sec.append((i + 1, ln[:90]))
prev = None
for no, txt in sec:
    if txt != prev:
        print("  %7d  %s" % (no, txt))
        prev = txt
print("  (%d header-ish lines total)" % len(sec))

# ---- PC-SAMPLE ring ---------------------------------------------------------
print()
print("=== PC-SAMPLE ring ===")
m = re.search(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", c)
ent, smp, stride, ring = (int(x) for x in m.groups())
print("  header: entries=%d samples=%d stride=%d ring=%d" % (ent, smp, stride, ring))
body = c[m.end():]
rows = re.findall(r"i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", body)
print("  parsed rows: %d" % len(rows))
if not rows:
    raise SystemExit("  no rows -- parser wrong, stop.")

fns = Counter()
bases = Counter()
for i, fn, b in rows:
    fns[fn] += 1
    bases[b.upper()] += 1
print()
print("  --- distinct fn values: %d ---" % len(fns))
for fn, n in fns.most_common(25):
    print("     %-14s x%d" % (fn, n))
print()
print("  --- distinct base values: %d ---" % len(bases))
for b, n in bases.most_common(15):
    print("     0x%s x%d" % (b, n))

# ---- CALL-CENSUS watched set -----------------------------------------------
print()
print("=== CALL-CENSUS watched set ===")
for ln in clines:
    if re.search(r"hits=\d+", ln) or "all_indirect" in ln or "watched_total" in ln:
        print("  " + ln.strip()[:110])

# ---- trace timeline --------------------------------------------------------
print()
print("=== trace log: MARK lines (guest-side milestones) ===")
for ln in t.splitlines():
    if "MARK " in ln or "POSITIVE CONTROL" in ln or "image base" in ln:
        print("  " + ln.strip()[:120])

print()
print("=== trace log: timestamped [ N.NNN s] lines, count + last 25 ===")
ts = [ln for ln in t.splitlines() if re.match(r"^\[\s*\d+\.\d+ s\]", ln)]
print("  total: %d" % len(ts))
for ln in ts[-25:]:
    print("  " + ln.strip()[:120])

print()
print("=== trace log: line-kind histogram ===")
kinds = Counter()
for ln in t.splitlines():
    m2 = re.match(r"^([A-Z][A-Z0-9\- ]{2,20}) ", ln)
    if m2:
        kinds[m2.group(1).strip()] += 1
for k, n in kinds.most_common(30):
    print("  %-24s x%d" % (k, n))
