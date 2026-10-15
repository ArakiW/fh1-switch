#!/usr/bin/env python3
"""Read the XEX's TLS info header straight out of default.xex.

Why bother, rather than adding a probe and rebuilding: the XEX is a file on disk.
xex2_opt_tls_info is 16 big-endian bytes --
    0x0 slot_count   0x4 raw_data_address   0x8 data_size   0xC raw_data_size
-- and those four numbers decide the size of the per-thread TLS block that
xthread.cpp allocates (tls_total_size_ = slot_count*4 + data_size).  Nothing in the
run logs prints them, so the allocation cannot be checked after the fact.  Reading
them from the XEX costs one pass over 20 MB and no build cycle.

Positive control: the scan must also find a key that is known to be present --
XEX_HEADER_TLS_INFO's own file-level existence is not what we are proving; we are
proving the byte-pattern scan finds keys at a plausible offset.  So the script
reports EVERY 0x00020104 occurrence with surrounding bytes, and sanity-checks the
candidate against three internal consistency rules.  If the rules reject every
candidate, the answer is "format not understood", not "TLS header absent".
"""
import struct
import sys
from pathlib import Path

XEX = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
KEY = 0x00020104
KEY_BE = struct.pack(">I", KEY)

blob = XEX.read_bytes()
print("=== %s ===" % XEX)
print("    size = %d bytes (%.1f MiB)" % (len(blob), len(blob) / 1048576.0))
print()

offs = []
start = 0
while True:
    i = blob.find(KEY_BE, start)
    if i < 0:
        break
    offs.append(i)
    start = i + 1

print("=== occurrences of the TLS-info key 0x%08X : %d ===" % (KEY, len(offs)))
if not offs:
    print("  CONTROL FAILED: the key never appears. Either this XEX has no TLS")
    print("  header, or the key is not stored big-endian where we looked.")
    raise SystemExit(1)
print("  scan works (the byte pattern was found), so a 0 here would be meaningful")
print()

def be32(buf, off):
    return struct.unpack_from(">I", buf, off)[0]

def be16(buf, off):
    return struct.unpack_from(">H", buf, off)[0]

accepted = 0
for off in offs:
    # The header value may sit immediately after the key, or after the usual
    # "size<<16 | key_hi" prefix.  Try both and report whichever is consistent.
    for name, base in (("value@key+4", off + 4), ("value@key+8", off + 8)):
        if base + 16 > len(blob):
            continue
        slot_count = be32(blob, base)
        raw_addr = be32(blob, base + 4)
        data_size = be32(blob, base + 8)
        raw_size = be32(blob, base + 12)
        # consistency rules
        ok = (0 < slot_count <= 1 << 20 and
              data_size <= (1 << 26) and
              raw_size <= data_size and
              0x80000000 <= raw_addr <= 0x90000000)
        print("  offset 0x%08X  [%s]" % (off, name))
        print("      slot_count      = %u" % slot_count)
        print("      raw_data_address= 0x%08X" % raw_addr)
        print("      data_size       = %u (0x%X)" % (data_size, data_size))
        print("      raw_data_size   = %u (0x%X)" % (raw_size, raw_size))
        print("      => per-thread TLS total = slots*4 + data_size = %u bytes (%.1f KiB)"
              % (slot_count * 4 + data_size, (slot_count * 4 + data_size) / 1024.0))
        print("      consistent: %s" % ("YES" if ok else "no"))
        print("      preceding 8 B: %s" % blob[max(0, off - 8):off].hex())
        if ok:
            accepted += 1
        print()

if accepted:
    print("=== VERDICT: %d self-consistent TLS header(s) found ===" % accepted)
else:
    print("=== VERDICT: no candidate passed the consistency rules ===")
    print("    The scan located the key but the surrounding layout is not the one")
    print("    assumed here. Read the raw bytes above before concluding anything;")
    print("    'no consistent header' is NOT the same claim as 'no TLS header'.")
