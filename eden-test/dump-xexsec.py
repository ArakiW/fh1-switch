#!/usr/bin/env python3
"""dump-xexsec.py -- read the FH1 XEX security header straight off the host file
and print what the guest-side loader should have seen.

The guest reported: base_address_=0x82000000, page_size=65536,
page_descriptor_count=354, and the first four page descriptors all
raw=0x00000013 (info=3, page_count=1).  The loader then called
BaseHeap::Protect(0x82000000, 0x80000000) -- a size that implies
page_count == 0x8000, i.e. one descriptor claiming 2 GiB.  Either the loader
misreads the header, or the header is not where the loader thinks it is.

This script answers that with no guest involved.
"""
import struct
import sys

PATH = r"E:\AI\FH1_SWITCH\.local\game\base2\default.xex"

# rexglue's xex2_header: magic/module_flags/header_size/reserved/
# security_offset/header_count, all big-endian, starting at 0x0.
def be32(b, off):
    return struct.unpack_from(">I", b, off)[0]

def main():
    with open(PATH, "rb") as f:
        data = f.read()

    print(f"file size      = {len(data)} (0x{len(data):X})")
    magic = data[0:4]
    print(f"magic          = {magic!r}")
    if magic != b"XEX2":
        print("NOT AN XEX2 FILE")
        return 1

    header_size = be32(data, 0x08)
    security_offset = be32(data, 0x10)
    header_count = be32(data, 0x14)
    print(f"header_size    = 0x{header_size:X}")
    print(f"security_offset= 0x{security_offset:X}")
    print(f"header_count   = {header_count}")

    # xex2_security_info (rexglue include/rex/system/util/xex2_info.h):
    #   0x000 header_size, 0x004 image_size,
    #   0x008 rsa_signature[0x100],
    #   0x108 unk_108, 0x10C image_flags, 0x110 load_address,
    #   0x114 section_digest[0x14],
    #   0x128 import_table_count, 0x12C import_table_digest[0x14],
    #   0x140 xgd2_media_id[0x10], 0x150 aes_key[0x10],
    #   0x160 export_table, 0x164 header_digest[0x14],
    #   0x178 region, 0x17C allowed_media_types,
    #   0x180 page_descriptor_count, 0x184 page_descriptors[1]
    sec = security_offset
    if sec + 0x184 > len(data):
        print(f"security header at 0x{sec:X} is OUTSIDE the file")
        return 1
    sec_header_size = be32(data, sec + 0x000)
    image_size = be32(data, sec + 0x004)
    load_address = be32(data, sec + 0x110)
    import_table_count = be32(data, sec + 0x128)
    export_table = be32(data, sec + 0x160)
    page_descriptor_count = be32(data, sec + 0x180)
    print()
    print(f"--- xex2_security_info @ file offset 0x{sec:X} ---")
    print(f"  header_size          = 0x{sec_header_size:X}")
    print(f"  image_size           = 0x{image_size:X}  ({image_size/1024/1024:.2f} MiB)")
    print(f"  load_address         = 0x{load_address:08X}")
    print(f"  import_table_count   = {import_table_count}")
    print(f"  export_table         = 0x{export_table:08X}")
    print(f"  page_descriptor_count= {page_descriptor_count}")

    # sanity: the RSA signature should be non-trivial
    sig = data[sec + 8: sec + 0x108]
    print(f"  rsa_signature        = {sig[:8].hex()}... ({len(set(sig))} distinct bytes)")

    print()
    print(f"--- first 8 page descriptors (file offset 0x{sec + 0x184:X}) ---")
    base = sec + 0x184
    total = 0
    hist = {}
    for i in range(min(page_descriptor_count, 4096)):
        raw = be32(data, base + i * 0x18)
        info = raw & 0xF
        count = raw >> 4
        total += count
        hist[info] = hist.get(info, 0) + 1
        if i < 8:
            print(f"  desc[{i}] raw=0x{raw:08X} info={info} page_count={count}")
    print()
    print(f"  total pages          = {total}  ({total * 65536 / 1024 / 1024:.2f} MiB at 64 KiB/page)")
    print(f"  info histogram       = {hist}")
    print(f"  guest said count={354}; file says {page_descriptor_count}")
    return 0

if __name__ == "__main__":
    sys.exit(main())
