#!/usr/bin/env python3
"""Locate a guest address in ppc_func_mappings.bin and report its host index + neighbours.

Layout is NOT assumed: the script searches every plausible header size and reports
which one yields a self-consistent table (monotone-ish host indices, no absurd count).
A prior parser proved the (guest,host) pair-array shape on a different blob
(ppc_func_mappings_xmedia.bin); here we re-derive it on the live 3.36 MB blob.
"""
import struct
import sys
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings.bin")
TARGET = int(sys.argv[1], 0) if len(sys.argv) > 1 else 0x82C010A0
WINDOW = int(sys.argv[2], 0) if len(sys.argv) > 2 else 6

data = BLOB.read_bytes()
u32 = list(struct.unpack_from("<%dI" % (len(data) // 4), data, 0))
print("blob: %s  %d B  %d u32" % (BLOB.name, len(data), len(u32)))
print("header words: %s" % ", ".join("0x%08X" % v for v in u32[:8]))

# Positive control: a pair array over PPC guest text should have guest values that
# are large 0x8xxxxxxx / 0x7xxxxxxx addresses, and mostly distinct.
for hdr in (0, 1, 2, 3, 4):
    body = u32[hdr:]
    pairs = len(body) // 2
    ent = [(body[i], body[i + 1]) for i in range(0, len(body) - 1, 2)]
    g0 = [e[0] for e in ent]
    n_high = sum(1 for g in g0 if 0x70000000 <= g <= 0x90000000)
    n_distinct = len(set(g0))
    n_sorted = sum(1 for i in range(1, len(g0)) if g0[i] > g0[i - 1])
    print("  hdr=%d pairs=%-7d guest in 7..9 range: %-7d distinct=%-7d ascending-steps=%d"
          % (hdr, pairs, n_high, n_distinct, n_sorted))

# Pick the layout: ascending guest addresses is the strongest structural signal.
body = u32[2:]
ent = [(body[i], body[i + 1]) for i in range(0, len(body) - 1, 2)]
g0 = [e[0] for e in ent]
asc = sum(1 for i in range(1, len(g0)) if g0[i] > g0[i - 1])
if asc * 2 < len(g0):
    print()
    print("!! guest column is NOT ascending under hdr=2 -- layout guess is wrong, stop.")
    raise SystemExit(1)
print()
print("=== layout hdr=2 accepted (%d/%d ascending steps) ===" % (asc, len(g0) - 1))

idx = {}
for i, (g, h) in enumerate(ent):
    idx.setdefault(g, []).append(i)

hits = idx.get(TARGET, [])
if not hits:
    print("TARGET %08X not a key. Nearest keys:" % TARGET)
    import bisect
    keys = sorted(idx)
    p = bisect.bisect_left(keys, TARGET)
    for k in keys[max(0, p - WINDOW):p + WINDOW]:
        for i in idx[k]:
            print("  [%6d] guest=%08X host=0x%08X  (delta to target %+d)" % (i, k, ent[i][1], k - TARGET))
    raise SystemExit(0)

for i in hits:
    print("TARGET %08X at slot %d  host=0x%08X" % (TARGET, i, ent[i][1]))
    print()
    print("  slot        guest        host        d_guest   d_host")
    for j in range(max(0, i - WINDOW), min(len(ent), i + WINDOW + 1)):
        g, h = ent[j]
        mark = " <<<" if j == i else ""
        print("  [%6d]  %08X  %08X  %+8d  %+10d%s" % (j, g, h, g - TARGET, h - ent[i][1], mark))
