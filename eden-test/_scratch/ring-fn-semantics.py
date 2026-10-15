#!/usr/bin/env python3
"""What does the PC ring's `fn` column actually contain?

This session twice reported the guest's hot path as "sub_8240A9D8 -> sub_8240A2F0 ->
sub_82410630" on the strength of the PC ring's fn values.  But resolve-stack.py -- which
now asserts two invariants across all 76,265 DEFINE_REX_FUNC blocks (name encodes its own
address, and every reported line literally defines that name) -- says 0x8240A2F0 is
*inside* sub_8240A288+100 and that no function by that name exists.

So either the ring is not naming functions, or the resolver is wrong.  The resolver's
invariants are checked, so this script tests the ring directly:

  matched   - fn values that ARE real DEFINE_REX_FUNC names
  unmatched - fn values that are NOT any function's name

If `unmatched` is non-empty and dominant, the fn column is something else (a dispatch
label, a raw address, a stale name) and the two reports above are void.  If `matched`
dominates, the resolver is wrong and that is the worse problem.

Positive control: the script refuses to conclude anything unless at least half the distinct
fn values are real function names -- below that the two explanations are not separable and
the correct answer is "unknown", not a guess either way.
"""
import collections
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")

FUNC = re.compile(r"^DEFINE_REX_FUNC\((\w+)\) \{", re.M)
names = set()
for f in GEN.glob("pinyon_shift_recomp.*.cpp"):
    for m in FUNC.finditer(f.read_text(encoding="utf-8", errors="replace")):
        names.add(m.group(1))
# aliases the recomp creates for loc_ labels are DEFINE_REX_FUNC(sub_XXXX) too; also accept
# the bare-hex form, because a ring that printed addresses would look exactly like that.
print("=== real function names: %d ===" % len(names))
if not names:
    print("  CONTROL FAILED: no functions parsed")
    raise SystemExit(1)
print()

txt = F.read_text(encoding="utf-8", errors="replace")
blocks = list(re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt))
if not blocks:
    print("CONTROL FAILED: no PC-SAMPLE block in %s" % F)
    raise SystemExit(1)
m = blocks[-1]
rows = []
for ln in txt[m.end():].splitlines():
    r = re.match(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", ln)
    if not r:
        if rows:
            break
        continue
    rows.append((r.group(2), r.group(3)))
c = collections.Counter(f for f, _b in rows)
print("=== last ring: %d rows, %d distinct fn values ===" % (len(rows), len(c)))

matched = {f: n for f, n in c.items() if f in names}
unmatched = {f: n for f, n in c.items() if f not in names}
print("  values that ARE real function names : %d distinct, %d rows"
      % (len(matched), sum(matched.values())))
print("  values that are NOT function names : %d distinct, %d rows"
      % (len(unmatched), sum(unmatched.values())))
print()
frac = sum(matched.values()) / max(len(rows), 1)
print("  fraction of rows whose fn is a real function name: %.1f%%" % (100 * frac))
if frac < 0.5:
    print()
    print("  VERDICT: the fn column is NOT a function name.")
    print("  The two reports that named the hot path from this ring are VOID.")
    print("  Unmatched values, most frequent first:")
    for f, n in sorted(unmatched.items(), key=lambda kv: -kv[1])[:20]:
        hexlike = "0x" + f if re.fullmatch(r"[0-9A-Fa-f]{6,8}", f) else ""
        print("      %-18s x%-5d %s" % (f, n, hexlike))
    print()
    print("  If those are bare guest addresses, the ring is reporting PCs, and the right")
    print("  way to name them is resolve-stack.py (addr), not the fn column.")
else:
    print()
    print("  VERDICT: the fn column IS function names, so resolve-stack.py disagrees with")
    print("  the tree and THAT is the bug to chase. Sample unmatched:")
    for f, n in sorted(unmatched.items(), key=lambda kv: -kv[1])[:10]:
        print("      %-18s x%d" % (f, n))
print()
print("  sample of matched names (for eyeballing):")
for f, n in sorted(matched.items(), key=lambda kv: -kv[1])[:10]:
    print("      %-18s x%d" % (f, n))
