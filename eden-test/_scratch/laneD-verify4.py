#!/usr/bin/env python3
"""Lane D part 4: where does the __imp__ counter increment, and is E-L meaningful?"""
import re
from pathlib import Path

ROOT = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue")

print("=" * 70)
print("I. the __imp__ counter increment site")
print("=" * 70)
pat = re.compile(r"__imp__")
hits = 0
for p in sorted(ROOT.rglob("*.h")) + sorted(ROOT.rglob("*.hpp")):
    try:
        t = p.read_text(encoding="utf-8", errors="replace")
    except Exception:
        continue
    if "kImportCallCount" in t or ("__imp__" in t and "extern" in t):
        print("### header:", p)
        for i, l in enumerate(t.splitlines(), 1):
            if "__imp__" in l or "kImportCallCount" in l or "g_import" in l.lower():
                print("%6d: %s" % (i, l.rstrip()[:160]))
        hits += 1
        if hits >= 4:
            break

print()
print("=" * 70)
print("J. grep for the counter table name across all sources")
print("=" * 70)
names = {}
for p in ROOT.rglob("*.cpp"):
    try:
        if p.stat().st_size > 4 * 1024 * 1024:
            continue
        t = p.read_text(encoding="utf-8", errors="replace")
    except Exception:
        continue
    for m in re.finditer(r"\b(g_import\w*|kImport\w*|g_imp\w*)\b", t):
        names.setdefault(m.group(1), set()).add(p.name)
for n, fs in sorted(names.items()):
    print("  %-28s in %s" % (n, sorted(fs)[:5]))
