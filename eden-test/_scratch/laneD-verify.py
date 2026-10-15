#!/usr/bin/env python3
"""Lane D audit: positive controls + diff=1 + owner-field semantics.

Read-only. Counts bytes actually read so every "zero hits" claim is backed by
proof the tool touched the file.
"""
import re
import sys
from pathlib import Path

RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304")
OLD = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\lastwin-20261007-20261007-123225")

print("=" * 70)
print("A. POSITIVE CONTROL -- prove we read fh1_critsec.log")
print("=" * 70)
cs_log = RUN / "fh1_critsec.log"
b = cs_log.read_bytes()
print("file        :", cs_log)
print("bytes read  :", len(b))
print("CS SAMPLE   :", b.count(b"CS SAMPLE"), "(expect 18 -> proves read)")
for pat in (b"NOT HELD", b"LEAVE-UNHELD", b"BLOCKED", b"TRY-FAIL", b"ENTER"):
    print("  %-14s %d" % (pat.decode(), b.count(pat)))

print()
print("=" * 70)
print("B. diff = 1 across ALL snapshots, newest run")
print("=" * 70)
pat = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")
for run in (RUN, OLD):
    lines = (run / "fh1_imports.log").read_text(
        encoding="utf-8", errors="replace").splitlines()
    E, L = [], []
    names = 0
    for i, l in enumerate(lines, 1):
        m = pat.match(l)
        if not m:
            continue
        names += 1
        n, name = int(m.group(1)), m.group(2)
        if name == "__imp__RtlEnterCriticalSection":
            E.append((i, n))
        elif name == "__imp__RtlLeaveCriticalSection":
            L.append((i, n))
    diffs = [e[1] - l[1] for e, l in zip(E, L)]
    uniq = sorted(set(diffs))
    frozen = [e[0] for k, e in enumerate(E) if k and e[1] == E[k - 1][1]]
    print()
    print(run.name)
    print("  TOTAL rows parsed      :", names)
    print("  Enter snapshots        :", len(E))
    print("  Leave snapshots        :", len(L))
    print("  distinct diff values   :", uniq)
    print("  count diff==0          :", sum(1 for d in diffs if d == 0))
    print("  count diff==1          :", sum(1 for d in diffs if d == 1))
    print("  negative diffs         :", [d for d in diffs if d < 0])
    print("  max Enter ever         :", max(n for _, n in E))
    if frozen:
        print("  counters frozen from   : line", frozen[0],
              "after", len(frozen), "identical snapshots")

print()
print("=" * 70)
print("C. does the enter counter keep moving in the tail? (newest run)")
print("=" * 70)
lines = (RUN / "fh1_imports.log").read_text(
    encoding="utf-8", errors="replace").splitlines()
others = []
for i, l in enumerate(lines, 1):
    m = pat.match(l)
    if not m:
        continue
    n, name = int(m.group(1)), m.group(2)
    if name != "__imp__RtlEnterCriticalSection" and name != "__imp__RtlLeaveCriticalSection":
        others.append((i, n, name))
others.sort(key=lambda t: t[1])
tail = others[-8:]
print("other __imp__ counters, highest values (do they move after 36674?):")
for i, n, name in tail:
    print("  line %6d  %10d  %s" % (i, n, name))
print()
print("same counters EARLY in the file (positive control that they move at all):")
for i, n, name in others[:8]:
    print("  line %6d  %10d  %s" % (i, n, name))
