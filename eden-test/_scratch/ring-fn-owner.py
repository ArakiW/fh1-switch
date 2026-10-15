#!/usr/bin/env python3
"""Map every PC-ring `fn` value to the TU(s) that actually define it.

Why this matters: the ring's fn column was proven to be 100% real DEFINE_REX_FUNC
names (ring-fn-semantics.py, 67/67 distinct, 0 unmatched).  But the top buckets are
__savegprlr_29 (x59) and __restgprlr_29 (x58) -- recompiler register shims, declared
per-TU in pinyon_shift_funcs.N.h.  A TU-local name in a GLOBAL ring is ambiguous:
N different guest functions can each define a symbol with that spelling.

So the ring's 67 values are not 67 guest functions.  This script asks, for each value,
how many TUs define it, and which.  If the guest-function values collapse onto very few
TUs, the "hot path" is really one guest function, not a 3-deep call chain.

Positive control: a DEFINE_REX_FUNC name that is genuinely unique (sub_8240A2F0 encodes
its own address, so it must exist in exactly one TU).  The script refuses to conclude
unless that comes out as 1.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")

FUNC = re.compile(r"^DEFINE_REX_FUNC\((\w+)\)", re.M)

# name -> {tu_basename: line_no}
defs = collections.defaultdict(dict)
nfiles = 0
for f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    nfiles += 1
    txt = f.read_text(encoding="utf-8", errors="replace")
    for m in FUNC.finditer(txt):
        defs[m.group(1)][f.name] = txt.count("\n", 0, m.start()) + 1

print("=== parsed %d TUs, %d distinct DEFINE_REX_FUNC names ===" % (nfiles, len(defs)))
if not defs:
    print("  CONTROL FAILED: nothing parsed")
    raise SystemExit(1)

# ---- positive control: address-encoded names must be unique ----
probe = defs.get("sub_8240A2F0")
print()
print("=== positive control ===")
if not probe or len(probe) != 1:
    print("  CONTROL FAILED: sub_8240A2F0 defined in %d TUs, expected 1"
          % (len(probe) if probe else 0))
    raise SystemExit(1)
for tu, ln in probe.items():
    print("  sub_8240A2F0 -> %s:%d  (unique, as expected)" % (tu, ln))
print("  CONTROL OK -- the cross-TU collision measurement below is meaningful")

# ---- read the ring ----
txt = F.read_text(encoding="utf-8", errors="replace")
blocks = list(re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt))
if not blocks:
    print("CONTROL FAILED: no PC-SAMPLE block in %s" % F)
    raise SystemExit(1)
m = blocks[-1]
rows = []
for ln_ in txt[m.end():].splitlines():
    r = re.match(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", ln_)
    if not r:
        if rows:
            break
        continue
    rows.append((r.group(2), r.group(3)))
cnt = collections.Counter(f for f, _ in rows)
print()
print("=== last ring: %d rows, %d distinct fn values ===" % (len(rows), len(cnt)))

missing = [f for f in cnt if f not in defs]
if missing:
    print("  CONTROL FAILED: %d ring values have no DEFINE_REX_FUNC (%s)"
          % (len(missing), missing[:5]))
    raise SystemExit(1)

SHIM = re.compile(r"^__(save|rest)gp\w*$")
shim_rows = sum(n for f, n in cnt.items() if SHIM.match(f))
guest_rows = sum(n for f, n in cnt.items() if not SHIM.match(f))
print("  shim (__save*/__rest*gp*) : %d distinct, %d rows (%.1f%%)"
      % (sum(1 for f in cnt if SHIM.match(f)), shim_rows, 100.0 * shim_rows / len(rows)))
print("  guest-named               : %d distinct, %d rows (%.1f%%)"
      % (sum(1 for f in cnt if not SHIM.match(f)), guest_rows, 100.0 * guest_rows / len(rows)))

# ---- collision: address-encoded names vs TU-local names ----
print()
print("=== cross-TU collisions, by row weight ===")
print("  %-20s %-8s %-7s %s" % ("fn", "rows", "#TUs", "TUs"))
for f, n in sorted(cnt.items(), key=lambda kv: -kv[1]):
    tus = defs[f]
    if len(tus) <= 1:
        continue
    shown = ", ".join(sorted(tus)[:3])
    if len(tus) > 3:
        shown += " ...(+%d)" % (len(tus) - 3)
    print("  %-20s x%-6d %-7d %s" % (f, n, len(tus), shown))

# ---- which TUs do the guest-named rows land in? ----
print()
print("=== TU weight behind the guest-named rows (top 15) ===")
tu_rows = collections.Counter()
tu_vals = collections.defaultdict(set)
for f, n in cnt.items():
    if SHIM.match(f):
        continue
    for tu in defs[f]:
        tu_rows[tu] += n
        tu_vals[tu].add(f)
for tu, n in tu_rows.most_common(15):
    print("  %-34s rows=%-5d distinct-guest-fns=%d" % (tu, n, len(tu_vals[tu])))
print()
print("  distinct TUs carrying guest-named rows: %d" % len(tu_rows))
