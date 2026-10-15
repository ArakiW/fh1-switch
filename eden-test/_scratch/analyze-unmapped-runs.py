#!/usr/bin/env python3
"""Characterise every guest-arena unmapped access in a run, properly.

Why this exists: I read "the last address in the log" as "where the guest is now"
twice, and both times it was wrong -- the log is interleaved across several distinct
patterns and the last line belongs to whichever one happened to be running at the
kill.  Everything below groups on address and on time instead of on log order.

Input rows are Eden's HW.Memory lines.  Guest address = host - 0x100000000, and the
0x1... host prefix is what distinguishes a guest-arena access from the emulator's own
low addresses.
"""
import re
import sys
from collections import Counter, defaultdict

LOG = sys.argv[1]
HOST_BASE = 0x100000000

ts_re = re.compile(r"^\[\s*([0-9.]+)\s*\]")
acc_re = re.compile(r"Unmapped (Read|Write)(\d+) @ (0x[0-9A-Fa-f]+)(?:\s*=\s*(0x[0-9A-Fa-f]+))?")

rows = []
with open(LOG, "r", encoding="utf-8", errors="replace") as fh:
    for line in fh:
        m = acc_re.search(line)
        if not m:
            continue
        addr = int(m.group(3), 16)
        if not (HOST_BASE <= addr < HOST_BASE + 0x40000000):
            continue
        t = ts_re.match(line)
        rows.append({
            "t": float(t.group(1)) if t else 0.0,
            "kind": m.group(1), "w": int(m.group(2)),
            "g": addr - HOST_BASE,
        })

if not rows:
    print("no guest-arena unmapped accesses at all")
    sys.exit(0)

print("log: %s" % LOG)
print("guest-arena unmapped events: %d" % len(rows))
print("time span: t=%.2f .. t=%.2f  (%.1f s)" % (rows[0]["t"], rows[-1]["t"],
                                                   rows[-1]["t"] - rows[0]["t"]))
# Counter, not a nested comprehension: the first version of this line was O(n^2)
# and a 61k-row run took minutes of pure Python arithmetic before printing anything.
kw = Counter((r["kind"], r["w"]) for r in rows)
print("kind/width: %s" % ", ".join("%s%d=%d" % (k, w, n) for (k, w), n in kw.most_common()))
print()

# ---- cluster by 64 KiB region, so distinct areas are visible -----------------
regions = Counter(r["g"] & ~0xFFFF for r in rows)
print("by 64 KiB region (top 20):")
for base, n in regions.most_common(20):
    lo = base
    hi = base + 0x10000
    print("  %08X-%08X  %7d events  %5.1f%%" % (lo, hi, n, 100.0 * n / len(rows)))
print()

# ---- the single-address-polled pattern --------------------------------------
addrc = Counter(r["g"] for r in rows)
single = [(a, n) for a, n in addrc.most_common(15)]
print("most-repeated single addresses:")
for a, n in single:
    print("  %08X  x%d" % (a, n))
repeats = sum(n for _, n in addrc.items() if n > 1)
print("  distinct addresses: %d ; events on an address seen more than once: %d"
      % (len(addrc), repeats))
print()

# ---- per-page density: 1024/page is the sweep fingerprint -------------------
pages = Counter(r["g"] & ~0xFFF for r in rows)
dens = Counter(pages.values())
print("events per 4 KiB page:")
for n in sorted(dens):
    print("  %6d events/page -> %5d pages" % (n, dens[n]))
print()

# ---- does any run of consecutive +4 exist, and how long? --------------------
best = cur = 0
best_end = cur_end = None
for i in range(1, len(rows)):
    if rows[i]["g"] == rows[i - 1]["g"] + 4 and rows[i]["kind"] == "Read":
        cur += 1
        if cur > best:
            best, best_end = cur, rows[i]["g"]
    else:
        cur = 0
print("longest consecutive +4 Read32 run: %d reads" % best)
if best_end:
    print("  ...ending at guest %08X, i.e. a sweep of %d bytes" % (best_end, (best + 1) * 4))
print()

# ---- time histogram, 10 s buckets ------------------------------------------
buckets = Counter(int(r["t"] // 10) * 10 for r in rows)
print("events per 10 s:")
for b in sorted(buckets):
    bar = "#" * min(60, buckets[b] // 40)
    print("  t=%3d-%3ds  %6d  %s" % (b, b + 10, buckets[b], bar))
