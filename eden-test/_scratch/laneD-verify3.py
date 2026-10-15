#!/usr/bin/env python3
"""Lane D part 3: are the two runs actually different? Where is __imp__ counted?"""
import hashlib
import re
from pathlib import Path

RUN = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\guestaddr-20261007-20261007-132304")
OLD = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\lastwin-20261007-20261007-123225")

print("=" * 70)
print("F. are the two runs' logs actually distinct?")
print("=" * 70)
for name in ("fh1_imports.log", "fh1_critsec.log"):
    a = (RUN / name).read_bytes()
    b = (OLD / name).read_bytes()
    print()
    print(name)
    print("  newest : %d bytes  sha1=%s" % (len(a), hashlib.sha1(a).hexdigest()[:16]))
    print("  older  : %d bytes  sha1=%s" % (len(b), hashlib.sha1(b).hexdigest()[:16]))
    print("  IDENTICAL BYTES:", a == b)

print()
print("=" * 70)
print("G. per-symbol totals, newest vs older  (are ALL counters identical?)")
print("=" * 70)
pat = re.compile(r"^\s*TOTAL\s+(\d+)\s+(\S+)\s*$")


def final_totals(p):
    best = {}
    for l in p.read_text(encoding="utf-8", errors="replace").splitlines():
        m = pat.match(l)
        if m:
            n, name = int(m.group(1)), m.group(2)
            best[name] = max(best.get(name, 0), n)
    return best


a, b = final_totals(RUN / "fh1_imports.log"), final_totals(OLD / "fh1_imports.log")
keys = sorted(set(a) | set(b))
same = diff = 0
diffs = []
for k in keys:
    if a.get(k) == b.get(k):
        same += 1
    else:
        diff += 1
        diffs.append((k, a.get(k), b.get(k)))
print("  symbols compared      :", len(keys))
print("  IDENTICAL across runs :", same)
print("  different across runs :", diff)
for k, x, y in diffs[:20]:
    print("    %-46s newest=%-8s older=%s" % (k, x, y))

print()
print("=" * 70)
print("H. where is the __imp__ counter actually incremented?")
print("=" * 70)
ROOT = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue")
cands = []
for p in ROOT.rglob("*.cpp"):
    try:
        if p.stat().st_size > 4 * 1024 * 1024:
            continue
        t = p.read_text(encoding="utf-8", errors="replace")
    except Exception:
        continue
    if "__imp__" in t and ("fetch_add" in t or "atomic" in t or "++" in t):
        cands.append(p)
print("  candidate TUs mentioning __imp__ + counter idiom:", len(cands))
for p in cands[:10]:
    print("   ", p)

# Show the counting mechanism around __imp__ if found.
for p in cands[:3]:
    t = p.read_text(encoding="utf-8", errors="replace").splitlines()
    print()
    print("### ", p)
    for i, l in enumerate(t, 1):
        if "__imp__" in l and ("fetch_add" in l or "++" in l):
            for k in range(max(0, i - 12), min(len(t), i + 4)):
                print("%6d: %s" % (k + 1, t[k].rstrip()[:150]))
            break
