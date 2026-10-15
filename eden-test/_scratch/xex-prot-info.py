#!/usr/bin/env python3
"""Do all 354 XEX page descriptors land on a protection switch case?

xex_module.cpp:1077 protects only three info values and IGNORES the return value:

    case XEX_SECTION_CODE (1):          Protect(READ)
    case XEX_SECTION_READONLY_DATA (3): Protect(READ)
    case XEX_SECTION_DATA (2):          Protect(READ|WRITE)
    // anything else: no call at all

So a descriptor whose 4-bit info is anything else keeps whatever protection it was
born with.  The TLS template sits in descriptors 336/337, and neither is in the
XEXPROT probe's print set (i<8, i==100, i==200), so no log line covers them.

This enumerates the whole table offline and reports:
  - the distribution of info across all descriptors
  - which page index each info covers (the page cursor is cumulative:
    page += page_count, so an early mis-sized descriptor shifts every later address)
  - the cumulative page/address at descriptors 336 and 337, i.e. whether the
    addresses the loader protects are really the ones holding the TLS template

The address question matters: `address = base_address_ + page * page_size` uses the
CUMULATIVE page cursor, not the descriptor index.  If any descriptor before 336 has
a page_count that disagrees with the file's real layout, the protected address for
336 is not 0x8350E800 and the TLS copy reads a page nobody protected.
"""
import struct
from pathlib import Path

XEX = Path(r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
blob = XEX.read_bytes()
be32 = lambda o: struct.unpack_from(">I", blob, o)[0]

BASE_VA = 0x82000000
PAGE = 0x10000
SEC_OFF = 0xA8
COUNT_OFF = SEC_OFF + 0x180
DESC_OFF = SEC_OFF + 0x184
STRIDE = 0x18
TLS_RAW_VA = 0x8350E800

count = be32(COUNT_OFF)
rows = []
page = 0
for i in range(count):
    o = DESC_OFF + i * STRIDE
    v = be32(o)
    info = v & 0xF
    pcnt = v >> 4
    rows.append((i, page, info, pcnt, BASE_VA + page * PAGE, blob[o + 4:o + 4 + 0x14]))

print("=== info distribution across all %d descriptors ===" % count)
dist = {}
for _, _, info, pcnt, _, _ in rows:
    dist.setdefault(info, [0, 0])
    dist[info][0] += 1
    dist[info][1] += pcnt
names = {1: "CODE", 2: "DATA", 3: "READONLY_DATA"}
for info in sorted(dist):
    n, pages = dist[info]
    tag = names.get(info, "*** NOT PROTECTED (no switch case) ***")
    print("  info=%d  %-38s descriptors=%-4d pages=%d" % (info, tag, n, pages))
print()

unprotected = [(i, p, a, pc) for i, p, info, pc, a, _ in rows if info not in (1, 2, 3)]
if unprotected:
    print("=== descriptors that get NO Protect() call ===")
    for i, p, a, pc in unprotected:
        print("  desc[%3d] page=%-4d addr=%08X info-page-count=%d" % (i, p, a, pc))
else:
    print("=== every descriptor maps to a protection case ===")
    print()

print("=== total pages the walk covers ===")
total_pages = sum(pc for _, _, _, pc, _, _ in rows)
print("  cumulative page_count      = %d" % total_pages)
print("  implied address span       = %08X .. %08X  (%.2f MiB)"
      % (BASE_VA, BASE_VA + total_pages * PAGE, total_pages * PAGE / 1048576.0))
print("  file payload after header  = %08X .. %08X"
      % (0x4000, len(blob)))
print()

print("=== the descriptors the TLS template depends on ===")
target_page = (TLS_RAW_VA - BASE_VA) // PAGE
print("  raw_data_address %08X should be in page index %d" % (TLS_RAW_VA, target_page))
hit = None
for i, p, info, pc, a, dg in rows:
    if p <= target_page < p + pc:
        hit = (i, p, info, pc, a)
        break
if hit is None:
    print("  *** page %d is NOT covered by any descriptor ***" % target_page)
    print("      the TLS template lives in a page the loader never protects")
else:
    i, p, info, pc, a = hit
    want = BASE_VA + target_page * PAGE
    print("  desc[%3d] covers page %d  info=%d (%s)  page_count=%d" %
          (i, p, info, names.get(info, "?"), pc))
    print("  cumulative page cursor says its address is %08X" % a)
    print("  the address the TLS VA implies  is %08X" % want)
    print("  agree: %s" % ("YES" if a == want else "NO  <== addresses are shifted"))
    if a != want:
        delta = want - a
        print("  shift = %+d bytes (%+d pages)" % (delta, delta // PAGE))
print()
print("  (A 'YES' above means the loader protects exactly the page the TLS copy")
print("   reads. It does NOT by itself prove the protected page holds the right")
print("   bytes -- that still needs one runtime read.)")
