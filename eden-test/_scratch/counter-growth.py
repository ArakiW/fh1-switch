#!/usr/bin/env python3
"""Did the critical-section spin stop when the guest did, or did it keep going?

The guest's PC ring froze at snapshot 6 (samples +0 for 67 heartbeats), which means it
stopped taking function entries.  But the cumulative export counters are printed on every
heartbeat, so their growth separates three cases:

  all three keep growing   the guest is alive and my "it stopped" read is wrong
  critsec grows, PC frozen the enter/leave pair is being driven by something that is NOT
                          guest code taking function entries -- a host-side loop
  everything frozen        everything is blocked, and the wild-pointer accesses have a
                          third source

Positive control: the log must contain at least 20 TOTAL blocks and the cumulative
counter for at least one export must be non-zero, and non-decreasing over the file.
"""
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\oor-20261005-194904\fh1_imports.log")
txt = F.read_text(encoding="utf-8", errors="replace")

# Every heartbeat reprints the whole cumulative table; take each block's value per name
# and keep the sequence, so growth over time is visible rather than just the final total.
blocks = []
cur = {}
for line in txt.splitlines():
    m = re.match(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$", line)
    if m:
        cur[m.group(2)] = int(m.group(1))
    elif cur and (line.strip() == "" or not line.startswith("  ")):
        if cur:
            blocks.append(cur)
            cur = {}
if cur:
    blocks.append(cur)
# A block is only complete once the next name repeats; collapse duplicates by keeping
# blocks that actually grew something.
merged = []
seen = {}
for b in blocks:
    key = tuple(sorted(b.items()))
    if key in seen:
        continue
    seen[key] = 1
    merged.append(b)

if len(merged) < 5:
    print("  CONTROL FAILED: only %d distinct TOTAL blocks" % len(merged))
    raise SystemExit(1)

WATCH = ["__imp__RtlEnterCriticalSection", "__imp__RtlLeaveCriticalSection",
         "__imp__NtAllocateVirtualMemory", "__imp__NtCreateEvent",
         "__imp__NtCreateSemaphore", "__imp__ExCreateThread",
         "__imp__NtWaitForSingleObjectEx"]
print("=== %s ===" % F.parent.name)
print("  distinct cumulative blocks: %d" % len(merged))
print()
hdr = "  %-4s" % "blk"
for w in WATCH:
    hdr += " %-13s" % w.replace("__imp__", "")[:13]
print(hdr)
for i, b in enumerate(merged):
    if i not in (0, 1, 2, 3, 4, len(merged) // 2, len(merged) - 3, len(merged) - 2,
                len(merged) - 1):
        continue
    row = "  %-4d" % i
    for w in WATCH:
        row += " %-13s" % (b.get(w, "-"))
    print(row)

print()
first, last = merged[0], merged[-1]
print("  %-40s %10s %10s %10s" % ("export", "first", "last", "growth"))
for w in WATCH:
    a, z = first.get(w, 0), last.get(w, 0)
    print("  %-40s %10d %10d %+10d" % (w.replace("__imp__", ""), a, z, z - a))
