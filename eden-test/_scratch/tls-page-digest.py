#!/usr/bin/env python3
"""Is guest VA 0x8350E800 (the TLS template) backed by real XEX file data?

xex2_page_descriptor is:
    be32 value;      // info:4 | page_count:28
    char data_digest[0x14];

A page that carries no bytes in the XEX has an all-zero digest.  So this answers the
template question offline: if the page holding raw_data_address has no data, then
xthread.cpp's Copy() copies zeros into every thread's TLS template, and the guest's
declspec(thread) defaults are silently absent.

Layout, all confirmed against the file rather than assumed:
    security info  @ security_offset (0xA8), page_descriptor_count @ +0x180,
    page_descriptors @ +0x184, stride 0x18.
    Cross-check: 0xA8 + 0x184 + count*0x18 must equal optional-header entry [0]'s
    offset, which is an independent number from the same file. If they disagree the
    layout is wrong and the digest reading below means nothing.

Positive control: descriptor 0 is the first image page and must have a NON-zero
digest (the entry point lives in page 0 or nearby). If descriptor 0's digest is also
zero, "digest zero" carries no information and the test cannot conclude anything.
"""
import struct
import sys
from pathlib import Path

XEX = Path(r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
blob = XEX.read_bytes()
be32 = lambda o: struct.unpack_from(">I", blob, o)[0]

BASE_VA = 0x82000000
PAGE = 0x10000
SEC_OFF = 0xA8
TLS_RAW_VA = 0x8350E800
TLS_RAW_SIZE = 12392

print("=== layout cross-check (two independent numbers from the file) ===")
count = be32(SEC_OFF + 0x180)
desc_off = SEC_OFF + 0x184
print("  security_offset          = 0x%X" % SEC_OFF)
print("  page_descriptor_count    = %d" % count)
print("  page_descriptors start   = 0x%X  stride 0x18" % desc_off)
end = desc_off + count * 0x18
print("  descriptors end          = 0x%X" % end)
print("  optional-header entry[0] = 0x%08X  (from the header table)" % be32(0x18 + 4))
ok_layout = (end == be32(0x18 + 4))
print("  layout agrees: %s" % ("YES" if ok_layout else "NO -- everything below is void"))
if not ok_layout:
    raise SystemExit(1)
print()

def digest(i):
    o = desc_off + i * 0x18
    return blob[o + 4:o + 4 + 0x14], o

def value(i):
    o = desc_off + i * 0x18
    return be32(o), o

print("=== positive control: descriptor 0 must have a non-zero digest ===")
d0, _ = digest(0)
print("  desc[0] digest = %s" % d0.hex())
if d0 == b"\x00" * 0x14:
    print("  CONTROL FAILED: descriptor 0's digest is zero too, so a zero digest")
    print("  carries no information. This test cannot conclude anything.")
    raise SystemExit(1)
print("  CONTROL OK -- a zero digest is meaningful in this file")
print()

page_index = (TLS_RAW_VA - BASE_VA) // PAGE
page_off = (TLS_RAW_VA - BASE_VA) % PAGE
print("=== where the TLS template lives ===")
print("  raw_data_address 0x%08X" % TLS_RAW_VA)
print("  -> page %d, offset 0x%X within that page (page size 0x%X)"
      % (page_index, page_off, PAGE))
print("  raw_data_size %d spans %d page(s) from there"
      % (TLS_RAW_SIZE, (page_off + TLS_RAW_SIZE + PAGE - 1) // PAGE))
print()

print("=== digests of the pages the template touches ===")
first = page_index
last = page_index + (page_off + TLS_RAW_SIZE + PAGE - 1) // PAGE - 1
all_data = True
for i in range(first, last + 1):
    if i >= count:
        print("  desc[%d] is PAST page_descriptor_count=%d -- no such page" % (i, count))
        all_data = False
        break
    v, o = value(i)
    dg, _ = digest(i)
    info = v & 0xF
    pcnt = v >> 4
    has = dg != b"\x00" * 0x14
    all_data = all_data and has
    print("  desc[%3d] @0x%06X  info=%d page_count=%-4d digest=%s  %s"
          % (i, o, info, pcnt, dg[:8].hex() + "..", "HAS DATA" if has else "*** ALL ZERO ***"))
print()

# how much of the whole image is backed, for context
backed = sum(1 for i in range(count) if digest(i)[0] != b"\x00" * 0x14)
print("=== context: how much of the image carries file data ===")
print("  descriptors total            : %d" % count)
print("  descriptors with non-zero digest: %d" % backed)
print("  descriptors with all-zero digest: %d" % (count - backed))
print()

print("=== VERDICT ===")
if not all_data:
    print("  The page(s) holding raw_data_address have NO file data behind them.")
    print("  xthread.cpp's Copy() therefore writes ZEROS into every thread's TLS")
    print("  template, and the title's declspec(thread) defaults never reach the guest.")
    print("  That is a fact about the XEX + the loader, not a guess about behaviour.")
else:
    print("  The page(s) holding raw_data_address DO carry file data.")
    print("  So the TLS template source is backed; whether the right 12392 bytes land")
    print("  there is still a runtime question, but 'no data at all' is ruled out.")
