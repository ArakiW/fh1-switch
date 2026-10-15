#!/usr/bin/env python3
"""Final steady-state PC ring + the watched indirect-dispatch set.

Purpose: the census log's LAST snapshot is the state the guest is stuck in.  Ranking
the functions in that ring says what the guest is actually doing while Eden reports
92% of its unmapped traffic at 0x21E06B3FE0.

Positive control: the last PC-SAMPLE block must be reachable and must contain at least
one `fn=sub_...` row.  If the only row kind is `fn=xstart`, the parse is wrong.
"""
import re
from collections import Counter
from pathlib import Path

SD = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc")
CENSUS = SD / "fh1_call_census.log"
c = CENSUS.read_text(encoding="utf-8", errors="replace")

blocks = list(re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", c))
print("PC-SAMPLE blocks: %d" % len(blocks))
if not blocks:
    raise SystemExit("no blocks -- stop")

m = blocks[-1]
ent, smp, stride, ring = (int(x) for x in m.groups())
print()
print("=== LAST block: entries=%d samples=%d ring=%d ===" % (ent, smp, ring))
nxt = blocks[-1].end() if len(blocks) == 1 else None
# block body runs until the next non-row line
body = c[m.end():]
rows = []
for ln in body.splitlines():
    r = re.match(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", ln)
    if not r:
        if rows:
            break
        continue
    rows.append((int(r.group(1)), r.group(2), r.group(3).upper()))
print("  rows parsed: %d" % len(rows))
kinds = Counter(f for _, f, _ in rows)
if not any(f.startswith("sub_") for f in kinds):
    print("  CONTROL FAILED: no sub_ rows -> parse wrong, stop.")
    raise SystemExit(1)
print("  CONTROL OK (%d distinct fn values, %d rows are sub_*)\n"
      % (len(kinds), sum(v for k, v in kinds.items() if k.startswith("sub_"))))

print("  --- fn histogram, final ring (top 30) ---")
for f, n in kinds.most_common(30):
    print("     %-16s x%d  (%.1f%%)" % (f, n, 100.0 * n / len(rows)))

print()
print("  --- base histogram, final ring (top 12) ---")
for b, n in Counter(b for _, _, b in rows).most_common(12):
    print("     base=%s x%d" % (b, n))

print()
print("  --- index range and step pattern (is it a live ring or frozen?) ---")
idx = [i for i, _, _ in rows]
print("     i: min=%d max=%d  distinct=%d  (ring=%d)" % (min(idx), max(idx), len(set(idx)), ring))
print("     first 12 i: %s" % idx[:12])
print("     last  12 i: %s" % idx[-12:])

# ---- the watched indirect-dispatch set, last occurrence --------------------
print()
print("=== CALL-CENSUS watched set (LAST block) ===")
last_ci = c.rfind("CALL-CENSUS all_indirect=")
seg = c[last_ci:blocks[-1].start()]
for ln in seg.splitlines():
    if ln.strip():
        print("  " + ln.strip()[:118])

# ---- WALK / SWEEP / BOOTGATE of the last block ----------------------------
print()
print("=== WALK / SWEEP / BOOTGATE, LAST block ===")
tail = c[blocks[-1].end():]
stop = 0
for ln in tail.splitlines():
    if "SWEEP seq" in ln and stop > 60:
        break
    if re.match(r"^\s*(WALK|SWEEP|BOOTGATE|CALL-CENSUS|PC-SAMPLE)", ln):
        print("  " + ln.strip()[:118])
        stop += 1
        if stop > 70:
            break

# ---- where did the final block start in the log, i.e. how many snapshots ----
print()
print("=== progression of all_indirect across snapshots ===")
for i, mm in enumerate(blocks):
    ci = c.rfind("CALL-CENSUS all_indirect=", 0, mm.start())
    seg2 = c[ci:mm.start()]
    ai = re.search(r"all_indirect=(\d+)", seg2)
    wt = re.search(r"watched_total=(\d+)", seg2)
    print("  snap %2d  all_indirect=%-8s watched_total=%-6s  samples=%s"
          % (i, ai.group(1) if ai else "?", wt.group(1) if wt else "?", mm.group(2)))
