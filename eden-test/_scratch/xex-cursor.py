#!/usr/bin/env python3
"""Why did page index 336 not match any descriptor's cumulative range?

The previous run said page 336 is covered by no descriptor, yet 354 descriptors each
carrying page_count=1 would make the cursor equal the index and cover it trivially.
So page_count is NOT uniformly 1, and the running cursor
    page += desc.page_count
drifts away from the descriptor index.  That matters far beyond this one page: the
address the loader PROTECTS is base + page_cursor*page_size, so any desync means the
protection lands somewhere other than where the file's bytes were placed.

This prints:
  - the distribution of page_count values (not the sum, the multiset)
  - every descriptor whose page_count != 1, with the cursor before/after
  - the cursor trace around index 336
  - the descriptor that actually contains page 336, and the address mismatch
"""
import collections
import struct
from pathlib import Path

XEX = Path(r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
blob = XEX.read_bytes()
be32 = lambda o: struct.unpack_from(">I", blob, o)[0]

BASE_VA = 0x82000000
PAGE = 0x10000
SEC_OFF = 0xA8
DESC_OFF = SEC_OFF + 0x184
STRIDE = 0x18
count = be32(SEC_OFF + 0x180)

rows = []
page = 0
for i in range(count):
    o = DESC_OFF + i * STRIDE
    v = be32(o)
    info = v & 0xF
    pcnt = v >> 4
    rows.append((i, page, info, pcnt))
    page += pcnt

print("=== page_count multiset (not the sum) ===")
hist = collections.Counter(pc for _, _, _, pc in rows)
for pc in sorted(hist):
    print("  page_count=%-4d -> %d descriptors" % (pc, hist[pc]))
print("  sum = %d, descriptor count = %d" % (sum(k * v for k, v in hist.items()), count))
print()

print("=== descriptors where the cursor stops matching the index ===")
bad = [(i, p, pc) for i, p, _, pc in rows if p != i]
print("  count = %d" % len(bad))
for i, p, pc in bad[:20]:
    print("  desc[%3d] cursor=%-4d (index %d) page_count=%d  -> desync %+d"
          % (i, p, i, pc, p - i))
if not bad:
    print("  (none -- cursor == index everywhere, so page_count is 1 throughout)")
print()

print("=== cursor trace around index 336 ===")
for i, p, info, pc in rows:
    if 330 <= i <= 342:
        print("  desc[%3d] cursor=%-4d info=%d page_count=%d -> protects %08X..%08X"
              % (i, p, info, pc, BASE_VA + p * PAGE, BASE_VA + (p + pc) * PAGE))
print()

print("=== which descriptor covers page 336, if any ===")
target = 336
owner = [(i, p, info, pc) for i, p, info, pc in rows if p <= target < p + pc]
if owner:
    i, p, info, pc = owner[0]
    want = BASE_VA + target * PAGE
    got = BASE_VA + p * PAGE
    print("  desc[%3d] page_count=%d covers it, at address %08X" % (i, pc, got))
    print("  the address the TLS VA implies is %08X" % want)
    print("  mismatch: %+d bytes" % (want - got))
else:
    print("  none -- the cumulative cursor never reaches %d" % target)
    reached = max(p + pc for _, p, _, pc in rows)
    print("  the cursor tops out at page %d, so the walk ends before page %d" % (reached, target))
    print("  => descriptors and pages are not 1:1; the image the loader protects is")
    print("     shorter than the file's %d-byte payload suggests" % (len(blob) - 0x4000))
