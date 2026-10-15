#!/usr/bin/env python3
"""Parse NRO header (0x0..0x80) and search for ASET/Mod0 section."""
import struct
import sys
import os
from pathlib import Path


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def parse_nro(path):
    with open(path, "rb") as f:
        head = f.read(0x100)
        f.seek(0, 2)
        sz = f.tell()
    # Detect optional HOMEbrew stub (16 bytes: branch instr + "HOMEBREW")
    offset = 0
    if head[:4] != b"NRO0":
        if head[0x08:0x10] == b"HOMEBREW" and head[0x10:0x14] == b"NRO0":
            offset = 0x10
        else:
            raise SystemExit(f"NOT an NRO: {path}: magic={head[:4]!r}, {head[8:16]!r}")
    head_at = head[offset:]
    # NRO0 layout (libnx / decaf):
    # 0x00 u32 magic 'NRO0'
    # 0x04 u32 version (always 0 in practice)
    # 0x08 u32 total_size (whole NRO incl. ASET)
    # 0x0C u32 flags (bit0 = has_mod0)
    # 0x10 u32 text_offset
    # 0x14 u32 text_size
    # 0x18 u32 ro_offset
    # 0x1C u32 ro_size
    # 0x20 u32 data_offset
    # 0x24 u32 data_size
    # 0x28 u32 bss_size
    # 0x2C u32 reserved0
    # 0x30 u32 reserved1
    # 0x34 u32 reserved3
    # 0x38 u32 mod0_offset
    # 0x3C u32 mod1_offset
    # 0x40 u32 mod2_offset
    # 0x44 u32 mod3_offset
    # 0x80... embedded NRO (text/ro/data), then ASET
    magic, ver, total, flags, to, ts, ro, rs, do_, ds, bss, _rsv0 = struct.unpack_from(
        "<IIIIIIIIIIII", head_at, 0
    )
    res0, res1, res3, m0, m1, m2, m3 = struct.unpack_from("<IIIIIII", head_at, 0x30)
    return {
        "path": path,
        "size": sz,
        "magic": magic,
        "version": ver,
        "total_size": total,
        "flags": flags,
        "has_mod0": bool(flags & 1),
        "text_offset": to,
        "text_size": ts,
        "ro_offset": ro,
        "ro_size": rs,
        "data_offset": do_,
        "data_size": ds,
        "bss_size": bss,
        "mod0_offset": m0,
        "mod1_offset": m1,
        "mod2_offset": m2,
        "mod3_offset": m3,
        "raw_head": head_at[:0x80],
        "stub_offset": offset,
    }


def hex_rows(b, cols=8, width=16):
    rows = []
    for off in range(0, min(len(b), 0x80), width):
        chunk = b[off:off + width]
        h = " ".join(f"{x:02X}" for x in chunk)
        ascii_ = "".join(chr(x) if 32 <= x < 127 else "." for x in chunk)
        rows.append(f"{off:04X}  {h:<{cols*3-1}}  {ascii_}")
    return rows


def find_aset(path, hint_offset, stub_offset):
    # Try hinted mod0 offset first
    with open(path, "rb") as f:
        f.seek(0, 2)
        sz = f.tell()
        f.seek(0)
        data = f.read()
    # Search magic 'ASET' anywhere; report first occurrence.
    first = data.find(b"ASET")
    occurrences = []
    pos = 0
    while True:
        i = data.find(b"ASET", pos)
        if i < 0:
            break
        occurrences.append(i)
        pos = i + 1
    return first, occurrences, sz, data


def parse_aset(data, off):
    # ASET layout (libnx):
    # 0x00 u32 magic 'ASET'
    # 0x04 u32 version
    # 0x08 u32 icon_offset (relative to mod0 start, qword aligned)
    # 0x0C u32 icon_size
    # 0x10 u32 nacp_offset (relative)
    # 0x14 u32 nacp_size
    # 0x18 u32 romfs_offset (relative)
    # 0x1C u32 romfs_size
    # 0x20+ (optional) Argv/FsAccess...
    if off < 0 or off + 0x40 > len(data):
        return None
    head = data[off:off + 0x40]
    if head[:4] != b"ASET":
        return None
    magic, ver, icon_off, icon_sz, nacp_off, nacp_sz, romfs_off, romfs_sz = struct.unpack_from(
        "<IIIIIIII", head, 0
    )
    return {
        "offset": off,
        "version": ver,
        "icon": (icon_off, icon_sz),
        "nacp": (nacp_off, nacp_sz),
        "romfs": (romfs_off, romfs_sz),
        "head": head,
    }


def main():
    targets = sys.argv[1:]
    for t in targets:
        info = parse_nro(t)
        print(f"=== {t} ===")
        print(f"stub_offset={info['stub_offset']} (16 means HOMEbrew prefix skipped)")
        print(
            f"file_size={info['size']:>10,}  total_size_field={info['total_size']:>10,}  "
            f"flags=0x{info['flags']:08X}  has_mod0={info['has_mod0']}  "
            f"mod0=0x{info['mod0_offset']:X}"
        )
        print(
            f"text  off=0x{info['text_offset']:08X}  size=0x{info['text_size']:X} ({info['text_size']:,})\n"
            f"ro    off=0x{info['ro_offset']:08X}  size=0x{info['ro_size']:X} ({info['ro_size']:,})\n"
            f"data  off=0x{info['data_offset']:08X}  size=0x{info['data_size']:X} ({info['data_size']:,})\n"
            f"bss   size=0x{info['bss_size']:X} ({info['bss_size']:,})\n"
            f"mod1=0x{info['mod1_offset']:X}  mod2=0x{info['mod2_offset']:X}  mod3=0x{info['mod3_offset']:X}"
        )
        print("--- header hex ---")
        for line in hex_rows(info["raw_head"]):
            print(line)
        first, occ, fsz, data = find_aset(t, info["mod0_offset"], info["stub_offset"])
        print(f"ASET occurrences: {occ[:10]}{'...' if len(occ) > 10 else ''}  (total={len(occ)})")
        aset = parse_aset(data, info["mod0_offset"])
        if aset:
            print(f"ASET at mod0 (0x{info['mod0_offset']:X}):")
            for line in hex_rows(aset["head"]):
                print(line)
            print(f"  icon   off={aset['icon'][0]:>6}  size={aset['icon'][1]:>6}")
            print(f"  nacp   off={aset['nacp'][0]:>6}  size={aset['nacp'][1]:>6}")
            print(f"  romfs  off={aset['romfs'][0]:>6}  size={aset['romfs'][1]:>6}")
        else:
            print("ASET at mod0: NOT PRESENT or invalid")
        print()


if __name__ == "__main__":
    main()