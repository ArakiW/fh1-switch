#!/usr/bin/env python3
"""Union of ALL PC rings in the log = the functions that ever executed.

Why the union and not the last ring: fh1_pc_report() dumps only the most recent
kPcRing (1024) entries, out of g_pc_written (574,275) total.  The ring is a rolling
window, so "absent from the last ring" proves nothing about a function that ran early
-- a thread-start trampoline fires once at t=0.3 s and is gone from the window long
before the run ends.  Taking the last ring as the census is an instrument error, and
it produces a false "never ran".

Over the 89 snapshots the union is a real census of everything that executed, and it
is still bounded: only the last 1024 entries of each snapshot are visible, so a
function that ran and then scrolled out before the first snapshot can be missed.  That
residual is stated, not hidden.

Positive control: sub_8240A9D8 (known hot) must appear; and the report prints how many
snapshots contributed, so a union built from one snapshot is visible.
"""
import collections
import re
import sys
from pathlib import Path

F = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")
txt = F.read_text(encoding="utf-8", errors="replace")

starts = [m.end() for m in re.finditer(r"PC-SAMPLE entries=(\d+) samples=(\d+) stride=(\d+) ring=(\d+)", txt)]
if not starts:
    print("CONTROL FAILED: no PC-SAMPLE block")
    raise SystemExit(1)

union = collections.Counter()
per_snapshot_max = 0
nblocks = 0
for end in starts:
    rows = []
    for ln in txt[end:].splitlines():
        r = re.match(r"\s*i=(\d+)\s+fn=(\S+)\s+base=([0-9A-Fa-f]+)", ln)
        if not r:
            if rows:
                break
            continue
        rows.append(r.group(2))
    if not rows:
        continue
    nblocks += 1
    per_snapshot_max = max(per_snapshot_max, len(rows))
    union.update(rows)

print("=== union over %d snapshots (each ring <= %d rows) ===" % (nblocks, per_snapshot_max))
print("    %d distinct function names ever seen in a ring window" % len(union))
print()

CONTROL = "sub_8240A9D8"
if CONTROL not in union:
    print("  CONTROL FAILED: %s absent from every snapshot" % CONTROL)
    raise SystemExit(1)
print("  positive control %s present in %d of the snapshot windows" % (CONTROL, union[CONTROL]))
print()

CHECK = {
    "sub_82A74820": "dispatch primitive (enqueue + KeSetEvent)",
    "sub_82A746F8": "drainer thread entry",
    "sub_82A73840": "second KeSetEvent caller",
    "sub_82A75328": "near-busy writer",
    "sub_82A7D410": "worker thread START trampoline (bctr -> real entry)",
    "sub_82A6FBC0": "MAIN thread entry (from XT Execute)",
}
print("=== census-asserted roles, max count across any snapshot window ===")
for name, role in CHECK.items():
    print("  %-14s %-5s  %s" % (name, union.get(name, 0), role))
print()

# Where the 0x82A7..0x82A8 thread/job-runtime family appears at all
fam = [k for k in union if k.startswith("sub_82A7") or k.startswith("sub_82A8")]
print("=== 0x82A7/0x82A8 family (the thread+job runtime): %d names in the union ===" % len(fam))
for k in sorted(fam, key=lambda n: -union[n]):
    print("  %-16s %d" % (k, union[k]))
print()

# the evenly-spaced block
seq = sorted(k for k in union if k.startswith("sub_831"))
print("=== the evenly-spaced 0x8315 block: %d names ===" % len(seq))
if len(seq) >= 2:
    addrs = [int(k[4:], 16) for k in seq]
    addrs.sort()
    deltas = [addrs[i + 1] - addrs[i] for i in range(len(addrs) - 1)]
    print("  first=0x%08X last=0x%08X  count=%d" % (addrs[0], addrs[-1], len(addrs)))
    print("  consecutive deltas: %s" % sorted(set(deltas)))
    print("  counts: %s" % collections.Counter(union[k] for k in seq).most_common())
print()

print("=== top 25 overall ===")
for k, n in union.most_common(25):
    print("  %-18s %d" % (k, n))
