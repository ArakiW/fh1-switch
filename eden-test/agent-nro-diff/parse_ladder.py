#!/usr/bin/env python3
"""Extract just NRO header fields for the ladder samples."""
import struct
import os
import sys
from pathlib import Path


def parse_nro(path):
    with open(path, "rb") as f:
        head = f.read(0x100)
        f.seek(0, 2)
        sz = f.tell()
    offset = 0
    if head[:4] != b"NRO0":
        if head[0x08:0x10] == b"HOMEBREW" and head[0x10:0x14] == b"NRO0":
            offset = 0x10
        else:
            return None
    head_at = head[offset:]
    magic, ver, total, flags, to, ts, ro, rs, do_, ds, bss, _ = struct.unpack_from(
        "<IIIIIIIIIIII", head_at, 0
    )
    return {
        "size": sz,
        "total_size": total,
        "flags": flags,
        "text_off": to,
        "text_sz": ts,
        "ro_off": ro,
        "ro_sz": rs,
        "data_off": do_,
        "data_sz": ds,
        "bss_sz": bss,
    }


def main():
    base = Path(sys.argv[1])
    rows = []
    for p in sorted(base.glob("lad*.nro")):
        info = parse_nro(p)
        if info is None:
            continue
        # Sanity: header values monotonic with size?
        rows.append((p.name, info))
    # Print as table
    print(f"{'name':<14} {'file_size':>12} {'total':>12} {'flags':>6} {'txt_off':>10} {'txt_sz':>10} "
          f"{'ro_off':>10} {'ro_sz':>10} {'data_off':>10} {'data_sz':>10} {'bss_sz':>10}")
    for name, i in rows:
        print(f"{name:<14} {i['size']:>12,} {i['total_size']:>12,} 0x{i['flags']:04X} "
              f"{i['text_off']:>10X} {i['text_sz']:>10X} {i['ro_off']:>10X} {i['ro_sz']:>10X} "
              f"{i['data_off']:>10X} {i['data_sz']:>10X} {i['bss_sz']:>10X}")
    # Monotonicity check
    print("\nMonotonicity check (file_size vs total_size vs text_sz):")
    last = (-1, -1, -1)
    for name, i in rows:
        cur = (i["size"], i["total_size"], i["text_sz"])
        delta_size = cur[0] - last[0]
        delta_total = cur[1] - last[1]
        delta_text = cur[2] - last[2]
        ok = "OK" if delta_size >= 0 and delta_total >= 0 and delta_text >= 0 else "ANOMALY"
        print(f"  {name:<14}  dSize={delta_size:>+10}  dTotal={delta_total:>+10}  dText={delta_text:>+10}  {ok}")
        last = cur
    # ASET detection
    print("\nASET detection (look for 'ASET' at file offset = total_size):")
    for name, i in rows:
        with open(base / name, "rb") as f:
            f.seek(i["total_size"])
            d = f.read(4)
        marker = d.decode("latin1", errors="replace")
        print(f"  {name:<14}  total={i['total_size']:>10}  next4={marker!r}")


if __name__ == "__main__":
    main()