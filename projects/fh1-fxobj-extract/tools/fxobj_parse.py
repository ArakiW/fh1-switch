#!/usr/bin/env python3
"""
fxobj_parse.py - v1 parser for Forza Horizon 1 (.fxobj) shader container files.

用途：拆 .fxobj 容器为 header + body regions + ASCII signature strings,
      给后续 M3-C Xenos→SPIR-V translator 提供 metadata。

Reverse engineering notes (2026-09-19):
- Magic `00 00 01 01` (BE = 0x00000101, version 1.01)
- 0x04-0x07: 32-bit hash (per-shader identifier, possibly SHA-1 truncated)
- 0x08-0x0B: high 32 bits of body size (LE) — small file shows 0x0000DDCC ≈ 56780
- 0x0C-0x0F: 0x000000FE sentinel or count (small file: 0x03; big file: 0xFE)
- 0x10-0x13: count field 1 (LE)
- 0x14-0x17: count field 2 (LE)
- 0x18-0x1B: low 32 bits of body size, big-endian for big file (0x0032A017)
- 0x20-0x49: header metadata (4 entry records: offset+length for sections)
- 0x50-...: body with sentinel regions (FF bytes)

Reference: see memory entry "FH1 .fxobj = Turn 10 Xenos shader container".

Usage:
    python fxobj_parse.py <input_dir> [--out <output.json>]
"""

import argparse
import json
import os
import sys
from pathlib import Path


def parse_fxobj(path: Path) -> dict:
    """Parse a single .fxobj file and return metadata dict."""
    raw = path.read_bytes()
    size = len(raw)
    if size < 80:
        return {"path": str(path), "error": f"file too small: {size} bytes"}

    # Read header (80 bytes)
    magic = raw[0x00:0x04]
    if magic != b"\x00\x00\x01\x01":
        return {"path": str(path), "error": f"bad magic: {magic.hex()}"}

    hash_field = raw[0x04:0x08].hex()
    body_size_high = int.from_bytes(raw[0x08:0x0C], "little")
    sentinel_or_count = raw[0x0C:0x10].hex()
    count1 = int.from_bytes(raw[0x10:0x14], "little")
    count2 = int.from_bytes(raw[0x14:0x18], "little")
    body_size_be = int.from_bytes(raw[0x18:0x1C], "big")
    body_size_le = int.from_bytes(raw[0x18:0x1C], "little")

    # Scan body for non-zero data sections
    body_start = 0x50
    sections = []
    in_section = False
    section_start = None
    section_kind = None  # 'data' or 'ff-sentinel'

    i = body_start
    while i < size:
        # Look at 16-byte window
        window = raw[i : i + 16]
        if len(window) < 16:
            break
        is_zero = window == b"\x00" * 16
        is_ff = window == b"\xff" * 16

        if not is_zero and not is_ff:
            # Data region starts (or continues)
            if not in_section or section_kind != "data":
                if in_section:
                    sections.append(
                        {"kind": section_kind, "offset": section_start, "length": i - section_start}
                    )
                section_start = i
                section_kind = "data"
                in_section = True
        else:
            # Zero or FF region
            if in_section:
                sections.append(
                    {"kind": section_kind, "offset": section_start, "length": i - section_start}
                )
                in_section = False
                section_start = i
                section_kind = "ff-sentinel" if is_ff else "zero-pad"
            else:
                # Continue current pad
                pass
        i += 16

    if in_section:
        sections.append(
            {"kind": section_kind, "offset": section_start, "length": size - section_start}
        )

    # Extract ASCII strings (semantic names like "Pos.uv.uv2.normalOS")
    strings = []
    ascii_start = None
    for i in range(body_start, size):
        b = raw[i]
        if 0x20 <= b < 0x7F:
            if ascii_start is None:
                ascii_start = i
        else:
            if ascii_start is not None and (i - ascii_start) >= 4:
                s = raw[ascii_start:i].decode("ascii", errors="replace")
                strings.append({"offset": ascii_start, "text": s})
            ascii_start = None

    return {
        "path": str(path),
        "size": size,
        "magic": magic.hex(),
        "hash": hash_field,
        "body_size_high_le": body_size_high,
        "sentinel_or_count": sentinel_or_count,
        "count1": count1,
        "count2": count2,
        "body_size_be": body_size_be,
        "body_size_le": body_size_le,
        "section_count": len([s for s in sections if s["kind"] == "data"]),
        "sections": sections[:20],  # limit to first 20 to keep output small
        "ascii_strings": strings[:30],  # limit
    }


def main():
    p = argparse.ArgumentParser()
    p.add_argument("input_dir", help="Directory containing .fxobj files")
    p.add_argument("--out", default=None, help="Output JSON file (default: stdout summary)")
    args = p.parse_args()

    in_dir = Path(args.input_dir)
    if not in_dir.is_dir():
        sys.exit(f"ERROR: not a directory: {in_dir}")

    fxobj_files = sorted(in_dir.rglob("*.fxobj"))
    if not fxobj_files:
        sys.exit(f"ERROR: no .fxobj files found under {in_dir}")

    results = []
    for f in fxobj_files:
        try:
            results.append(parse_fxobj(f))
        except Exception as e:
            results.append({"path": str(f), "error": str(e)})

    summary = {
        "input_dir": str(in_dir),
        "total_files": len(results),
        "successful": sum(1 for r in results if "error" not in r),
        "failed": sum(1 for r in results if "error" in r),
        "files": results,
    }

    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(summary, indent=2))
        print(f"Wrote {args.out}")
    else:
        # Summary to stdout
        print(f"Total: {summary['total_files']}, OK: {summary['successful']}, FAIL: {summary['failed']}")
        for r in results[:5]:
            if "error" in r:
                print(f"  FAIL  {r['path']}: {r['error']}")
            else:
                print(f"  OK    {r['path']}: size={r['size']}, hash={r['hash']}, "
                      f"section_count={r['section_count']}, "
                      f"ascii_strings={len(r['ascii_strings'])}")


if __name__ == "__main__":
    main()