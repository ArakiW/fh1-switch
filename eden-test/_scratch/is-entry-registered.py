#!/usr/bin/env python3
"""Does guest 0x88050800 get registered, or does RegisterTable skip it?

RegisterTable silently skips entries whose host is null or whose guest is 0, and its
"0 rejected" count only covers SetFunction's range check, NOT the skip.  So a table
whose entries mostly carry null hosts would still report "19186 registered".

Format, established by arithmetic rather than assumption: 153,504 B is 38,376 u32,
and the loader reports 19,186 mappings.  19,186 x 2 = 38,372, i.e. the file is a
(guest, host) pair array with a 2-u32 header (19,188 pairs total).  That split is
used as the positive control: the parse must yield exactly the count the loader
printed, or the layout is wrong and every answer below is void.
"""
import struct
from collections import Counter
from pathlib import Path

BLOB = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\ppc_func_mappings_xmedia.bin")
LOADER_COUNT = 19186
TARGETS = [0x88050800, 0x88050388]

data = BLOB.read_bytes()
u32 = list(struct.unpack_from("<%dI" % (len(data) // 4), data, 0))
print("blob: %s  %d B  %d u32" % (BLOB.name, len(data), len(u32)))

# Try every plausible header size and report which one reproduces the loader's count.
print()
print("=== layout search: which header size gives the loader's %d mappings? ===" % LOADER_COUNT)
best = None
for hdr in range(0, 17):
    body = u32[hdr:]
    pairs = len(body) // 2
    n_nonzero = sum(1 for i in range(0, len(body) - 1, 2) if body[i] != 0 and body[i + 1] != 0)
    print("  hdr=%-3d pairs=%-6d entries with guest!=0 and host!=0: %d" % (hdr, pairs, n_nonzero))
    if n_nonzero == LOADER_COUNT and best is None:
        best = hdr

if best is None:
    print()
    print("  NO header size reproduces %d.  The pair-array assumption is wrong;"
          " every conclusion below would be void." % LOADER_COUNT)
    raise SystemExit(1)

print()
print("=== positive control PASSED: header = %d u32 ===" % best)

body = u32[best:]
entries = [(body[i], body[i + 1]) for i in range(0, len(body) - 1, 2)]
print("  entries parsed: %d" % len(entries))
print("  header words   : %s" % ", ".join("0x%08X" % v for v in u32[:best]))

skipped = [(g, h) for g, h in entries if h == 0 or g == 0]
print("  entries RegisterTable would SKIP (host==0 or guest==0): %d" % len(skipped))

guests = {g for g, _ in entries}
print("  distinct guest addresses: %d" % len(guests))
lo, hi = min(guests), max(guests)
print("  guest address range: %08X..%08X" % (lo, hi))

print()
print("=== the two addresses the run actually faulted on ===")
for t in TARGETS:
    hit = [(g, h) for g, h in entries if g == t]
    if not hit:
        # is it inside some entry's guest value range?  (it should be an exact key)
        print("  %08X  *** NOT a key in the table ***" % t)
        print("            (it would then have to be reached by a different mechanism)")
    else:
        for g, h in hit:
            print("  %08X  FOUND   host index=%d (0x%X)" % (g, h, h))

print()
print("=== what the FATAL's two addresses mean under this layout ===")
print("  Execute(88050800)  : the xmedia XEX entry point")
print("  indirect target 0x88050388 : a callee inside the same image")
print("  both are inside %08X..%08X ?" % (lo, hi))
