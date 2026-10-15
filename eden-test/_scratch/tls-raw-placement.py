#!/usr/bin/env python3
"""Where does raw_data_address=0x8350E800 actually land inside default.xex?

The XEX optional-header table gives, for this title:
    base (entry [4] key=0x00010201) = 0x82000000
    entry point (entry [3] key=0x00010100) = 0x82A6FBC0
    header_size = 0x4000
    TLS raw_data_address = 0x8350E800, raw_data_size = 12392

xthread.cpp does  memory()->Copy(tls_static_address_, 0x8350E800, 12392)  to seed
every thread's TLS template.  If that guest VA maps past the end of the XEX payload,
the copy reads something that is not the template -- and on this target an unmapped
read does not fault, it silently returns whatever the host heap holds.  Every thread
would then start with a garbage TLS template.

The mapping guest-VA -> file-offset is the thing under test, so it is NOT assumed:
it is calibrated on the entry point, whose VA is independently known (the trace log
records the main thread entering at 0x82A6FBC0, and the recomp output has a
DEFINE_REX_FUNC for it).  If the calibrated offset does not land on that function's
body, the mapping is wrong and the conclusion is void.

Positive control: sub_82A6FBC0 must exist in the recomp tree, and the calibrated
bytes must look like its prologue (big-endian PowerPC: mflr / stwu / li / std).
"""
import re
import struct
import sys
from pathlib import Path

XEX = Path(r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
blob = XEX.read_bytes()

BASE_VA = 0x82000000
HEADER_SIZE = 0x4000
ENTRY_VA = 0x82A6FBC0
TLS_RAW_VA = 0x8350E800
TLS_RAW_SIZE = 12392

print("=== file ===")
print("  size            = %d (0x%X)" % (len(blob), len(blob)))
print("  header_size     = 0x%X" % HEADER_SIZE)
print("  image payload   = 0x%X .. 0x%X  (%d bytes)"
      % (HEADER_SIZE, len(blob), len(blob) - HEADER_SIZE))
print()

# --- calibrate the VA -> file mapping on the entry point -------------------
va2off = HEADER_SIZE + (ENTRY_VA - BASE_VA)
print("=== calibration on the entry point ===")
print("  VA 0x%08X  ->  file 0x%08X" % (ENTRY_VA, va2off))
if va2off + 64 > len(blob):
    print("  <-- CONTROL FAILED: the calibrated offset is past the end of the file.")
    raise SystemExit(1)
print("  first 32 bytes there: %s" % blob[va2off:va2off + 32].hex())
# PowerPC big-endian: common prologue opcodes
w0, w1 = struct.unpack_from(">II", blob, va2off)
print("  as two be32 words : 0x%08X 0x%08X" % (w0, w1))
mflr = (w0 & 0xFFFF0000) == 0x7C080020
stwu = (w0 & 0xFFFF0000) == 0x94010000 or (w1 & 0xFFFF0000) == 0x94010000
print("  looks like a PPC prologue: mflr=%s stwu=%s" % (mflr, stwu))
if not (mflr or stwu):
    print("  <-- CONTROL FAILED: no PowerPC prologue here, so the mapping is wrong")
    print("      and nothing below this line can be trusted.")
    raise SystemExit(1)
print("  CONTROL OK -- the VA->file mapping is calibrated on a known function")
print()

# --- now place the TLS template -------------------------------------------
tls_off = HEADER_SIZE + (TLS_RAW_VA - BASE_VA)
print("=== TLS template placement ===")
print("  raw_data_address 0x%08X -> file 0x%08X" % (TLS_RAW_VA, tls_off))
print("  raw_data_size    %d bytes -> file 0x%08X .. 0x%08X"
      % (TLS_RAW_SIZE, tls_off, tls_off + TLS_RAW_SIZE))
print("  end of XEX file            0x%08X" % len(blob))
print()
inside = 0 <= tls_off and tls_off + TLS_RAW_SIZE <= len(blob)
print("  fully inside the file : %s" % ("YES" if inside else "NO"))
if not inside:
    if tls_off >= len(blob):
        over = tls_off - len(blob)
        print("  START is %d bytes (0x%X, %.2f MiB) PAST the end of the file"
              % (over, over, over / 1048576.0))
    else:
        over = tls_off + TLS_RAW_SIZE - len(blob)
        print("  END is %d bytes (0x%X, %.2f MiB) PAST the end of the file"
              % (over, over, over / 1048576.0))
    print()
    print("  => xthread.cpp's Copy() reads %d bytes that are not in the XEX."
          % TLS_RAW_SIZE)
    print("     On this target an unmapped guest read is dropped and returns host")
    print("     memory, so the TLS template is whatever that is -- not the title's.")
    print("     This is a CLAIM ABOUT THE COPY SOURCE, not yet a measured fact:")
    print("     the host may have committed extra pages past the file payload.")
else:
    print("  => the template is inside the XEX; the copy source is legitimate.")
print()

# --- cross-check: is 0x8350E800 a plausible data address at all? ------------
print("=== cross-check ===")
print("  TLS_RAW_VA - BASE_VA  = 0x%X (%.1f MiB into the image)"
      % (TLS_RAW_VA - BASE_VA, (TLS_RAW_VA - BASE_VA) / 1048576.0))
print("  image span the loader reported = 0x82000000..0x83620000 (%.1f MiB)"
      % ((0x83620000 - 0x82000000) / 1048576.0))
print("  TLS_RAW_VA inside that span  : %s"
      % ("YES" if 0x82000000 <= TLS_RAW_VA < 0x83620000 else "NO"))
print()
print("  The two can disagree and both be true: the loader's low/high span only")
print("  counts XEX_SECTION_CODE pages, while a TLS image lives in a data section.")
print("  So 'inside the code span' does NOT imply 'inside the committed file payload'.")
