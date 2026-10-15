#!/usr/bin/env python3
"""Parse the XEX2 optional-header table the way xex_module.cpp actually does.

The previous attempt guessed the layout and produced two candidates that both
failed their own consistency rules.  The parser in rexglue settles it:

    struct xex2_header {            // file offset 0, magic 'XEX2'
      be32 magic; be32 module_flags; be32 header_size; be32 reserved;
      be32 security_offset; be32 header_count;      // header_count at 0x14
      xex2_opt_header headers[1];  // 0x18
    };
    struct xex2_opt_header { be32 key; union { be32 value; be32 offset; }; };

    GetOptHeader(): switch (key & 0xFF)
      0x00 -> returns the value dword
      0x01 -> pointer to the value
      else -> pointer to (header_base + offset)      <-- TLS lands here

XEX_HEADER_TLS_INFO = 0x00020104, so key & 0xFF == 0x04: the default branch.
The 16-byte xex2_opt_tls_info therefore lives at file offset `offset`, where
`offset` is the dword immediately after the key in the table.

Walks the table from the real header_count instead of scanning for the key, so a
missing header is a fact about the table and not about a byte pattern.  Dumps the
whole table, because four other keys in it are the ones this project keeps needing.

Positive control: the file must begin with 'XEX2' and header_count must be sane.
Without those, every later number is unreadable.
"""
import struct
import sys
from pathlib import Path

XEX = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex")
blob = XEX.read_bytes()

def be32(o):
    return struct.unpack_from(">I", blob, o)[0]

print("=== %s  (%d bytes) ===" % (XEX, len(blob)))
magic = blob[0:4]
print("  magic at 0x0 = %r %s" % (magic, "OK" if magic == b"XEX2" else "<-- CONTROL FAILED"))
if magic != b"XEX2":
    raise SystemExit(1)
print("  module_flags = 0x%08X" % be32(0x04))
header_size = be32(0x08)
print("  header_size  = 0x%08X (%d)" % (header_size, header_size))
print("  reserved     = 0x%08X" % be32(0x0C))
print("  security_off = 0x%08X" % be32(0x10))
header_count = be32(0x14)
print("  header_count = %d" % header_count)
if not (1 <= header_count <= 4096):
    print("  <-- CONTROL FAILED: implausible header_count")
    raise SystemExit(1)
print("  CONTROL OK -- the table header is readable, so the walk below is sound")
print()

NAMES = {
    0x00000003: "BASE_REFERENCE",
    0x00000001: "FILE_FORMAT_INFO?",
    0x00010003: "RESOURCE_INFO",
    0x00010104: "SECTIONS / SECURITY_INFO",
    0x00020104: "TLS_INFO",
    0x000203FF: "IMPORT_LIBRARIES",
    0x0003FF03: "DELTA_PATCH",
    0x0003FF04: "BASE_FILE_FORMAT",
    0x0003FF05: "FILE_FORMAT_INFO",
    0x00020100: "EXECUTION_INFO",
    0x00010001: "BASE_REFERENCE?",
    0x00010100: "VIDEO_INFO",
    0x00010102: "OVERRIDE_INFO",
    0x00010103: "BUNDLE_INFO",
    0x00020101: "ENTRY_POINT?",
    0x00020103: "GUARD_INFO",
    0x00020204: "SYSTEM_FLAGS",
    0x00020205: "XEX_SERVICES?",
    0x00020301: "PRIVILEGE_INFO",
    0x00020302: "CODE_ADDRESS",
    0x00020303: "CODE_SIZE",
    0x00020401: "ORIGINAL_PE_NAME",
    0x00020402: "IMPORT_LIBRARIES?",
    0x00020403: "BOUNDARY_INFO",
    0x00020501: "PERFORMANCE_INFO?",
    0x000103FF: "IMAGE_BASE?",
}
TLS_KEY = 0x00020104

print("=== the whole optional-header table (%d entries) ===" % header_count)
tls = None
for i in range(header_count):
    o = 0x18 + i * 8
    if o + 8 > len(blob):
        print("  table overruns the file at entry %d" % i)
        break
    key = be32(o)
    off = be32(o + 4)
    tag = NAMES.get(key, "")
    if key == TLS_KEY:
        tls = off
    print("  [%2d] @0x%04X  key=0x%08X  offset=0x%08X  %s" % (i, o, key, off, tag))

print()
if tls is None:
    print("=== VERDICT: XEX_HEADER_TLS_INFO is NOT in this XEX's table ===")
    print("    header_count=%d and the key was not among them. That is a fact about"
          % header_count)
    print("    the table, not a failure of the scan.")
    raise SystemExit(0)

print("=== TLS info: 16 bytes at file offset 0x%08X ===" % tls)
if tls + 16 > len(blob):
    print("  offset is past the end of the file -- the table is malformed or the")
    print("  offset is relative to something other than the start of the header.")
    raise SystemExit(1)
slot_count, raw_addr, data_size, raw_size = struct.unpack_from(">IIII", blob, tls)
print("  slot_count        = %u" % slot_count)
print("  raw_data_address  = 0x%08X" % raw_addr)
print("  data_size         = %u  (0x%X)" % (data_size, data_size))
print("  raw_data_size     = %u  (0x%X)" % (raw_size, raw_size))
print()
print("  what xthread.cpp will allocate per thread:")
print("    tls_slot_size   = slot_count*4 = %u" % (slot_count * 4))
print("    tls_total_size_ = slot_count*4 + data_size = %u bytes (%.1f KiB)"
      % (slot_count * 4 + data_size, (slot_count * 4 + data_size) / 1024.0))
print("    (vs the observed on-card block: 0x30015000..0x30019000 = 16384 bytes)")
print()
print("  consistency:")
print("    raw_data_size <= data_size   : %s (%u <= %u)"
      % ("OK" if raw_size <= data_size else "VIOLATED", raw_size, data_size))
print("    slot_count sane              : %s (%u)"
      % ("OK" if 0 < slot_count <= (1 << 20) else "VIOLATED", slot_count))
print("    raw_data_address in XEX VA   : %s (0x%08X)"
      % ("OK" if 0x80000000 <= raw_addr <= 0x90000000 else "VIOLATED", raw_addr))
