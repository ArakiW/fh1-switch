#!/usr/bin/env python3
"""Dump the complete executed-function census from the last PC ring.

The ring is the strongest instrument in this project and it is fully admissible:
fh1_pc_sample() is called by the DEFINE_REX_FUNC forwarder on EVERY guest function
entry, from every host thread, stride=1, with no per-thread filter.  So the distinct
names in one ring are a census of which guest functions actually ran.

Two things this adds that the earlier top-3 reading did not:
  1. the full 67-name list, so "the hot path" is not read off the first three rows;
  2. the worker-thread trampoline sub_82A7D410 and the three unreachable dispatch
     functions are looked up BY NAME, so their absence is a full-count fact rather
     than an inference from the head of the list.

Positive control: sub_8240A9D8 is known to run (it was the top guest-named entry in
the earlier reading).  The script refuses to conclude anything unless it is present.
"""
import collections
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")
txt = F.read_text(encoding="utf-8", errors="replace")

blocks = list(re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt))
if not blocks:
    print("CONTROL FAILED: no PC-SAMPLE block")
    raise SystemExit(1)
m = blocks[-1]
rows = []
for ln in txt[m.end():].splitlines():
    r = re.match(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", ln)
    if not r:
        if rows:
            break
        continue
    rows.append(r.group(2))

c = collections.Counter(rows)
print("=== last ring: %d rows, %d distinct names (total entries %s) ===" %
      (len(rows), len(c), m.group(1)))
print()

CONTROL = "sub_8240A9D8"
if CONTROL not in c:
    print("  CONTROL FAILED: %s absent -- known to run, so the ring parse is wrong" % CONTROL)
    raise SystemExit(1)
print("  positive control %s present x%d -- ring parse is valid" % (CONTROL, c[CONTROL]))
print()

# the four names the census asserts roles for, looked up BY NAME
CHECK = {
    "sub_82A74820": "dispatch primitive (enqueue + KeSetEvent)",
    "sub_82A746F8": "drainer thread entry",
    "sub_82A73840": "second KeSetEvent caller",
    "sub_82A75328": "near-busy writer",
    "sub_82A7D410": "worker thread START TRAMPOLINE (bctr -> real entry)",
}
print("=== the census-asserted roles, counted by name over the whole ring ===")
for name, role in CHECK.items():
    n = c.get(name, 0)
    print("  %-14s x%-5d  %s" % (name, n, role))
print()

print("=== ALL distinct names, most frequent first (no truncation) ===")
SHIM = re.compile(r"^__(save|rest|restore|savef)[\w]*$")
for name, n in sorted(c.items(), key=lambda kv: -kv[1]):
    kind = "shim" if SHIM.match(name) else "guest"
    print("  %-18s x%-5d %s" % (name, n, kind))
print()

guest_rows = sum(n for k, n in c.items() if not SHIM.match(k))
shim_rows = len(rows) - guest_rows
print("=== totals ===")
print("  guest-named rows : %d  (%.1f%%)" % (guest_rows, 100.0 * guest_rows / len(rows)))
print("  shim rows        : %d  (%.1f%%)" % (shim_rows, 100.0 * shim_rows / len(rows)))
print("  distinct guest fns: %d" % sum(1 for k in c if not SHIM.match(k)))
print("  distinct shims    : %d" % sum(1 for k in c if SHIM.match(k)))
