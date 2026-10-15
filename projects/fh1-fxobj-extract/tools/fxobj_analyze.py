#!/usr/bin/env python3
"""
fxobj_analyze.py - v2 analysis for Forza Horizon 1 (.fxobj) shader container files.

用途：基于 fxobj_parse.py v1 输出，分析每个 .fxobj 文件的 multi-shader entry 结构,
      定位每个 shader entry 的 metadata region + Xenos ucode binary region,
      给后续 M3-C translator 提供 segmented input。

推断假设 (基于 v1 探测):
- 每个 .fxobj 含 N 个 shader entry(N=1..12)
- 每个 entry 含 ASCII metadata 块(constant names, sampler names, UPDB path, vs_3_0/ps_3_0)
- 紧跟 metadata 的可能是 Xenos microcode binary region

Strategy:
- 找每个 .fxobj 的 vs_3_0 / ps_3_0 字符串 offset,这些是 entry boundary markers
- 在每个 entry 区域内寻找:
  - ASCII metadata (constant names, sampler names, etc.)
  - binary regions (Xenos ucode dwords)
- 输出每个 entry 的: index, type (vs/ps), profile, sdk_version, ascii_metadata, ucode_region

Usage:
    python fxobj_analyze.py <input_dir> [--out <output.json>]
"""

import argparse
import json
import re
import struct
import sys
from pathlib import Path


def analyze_fxobj(path: Path) -> dict:
    """Analyze a single .fxobj file structure."""
    raw = path.read_bytes()
    size = len(raw)
    result = {
        "path": str(path),
        "size": size,
        "entries": [],
    }
    if size < 80:
        result["error"] = "file too small"
        return result

    # Find all shader profile markers (vs_3_0 / ps_3_0 / vs_4_0 / ps_4_0 / cs_5_0)
    profile_re = re.compile(rb"\b(vs|ps|cs|gs|ds|hs)_(\d)_(\d)\x00")
    profiles = []
    for m in profile_re.finditer(raw):
        profiles.append({
            "offset": m.start(),
            "type": m.group(1).decode("ascii"),
            "major": int(m.group(2)),
            "minor": int(m.group(3)),
            "full": m.group(0)[:-1].decode("ascii"),  # strip trailing \x00
        })
    result["shader_count"] = len(profiles)
    result["profiles"] = profiles

    # Find all SDK version strings (2.0.XXXXX.0 pattern)
    sdk_re = re.compile(rb"\b(\d+\.\d+\.\d+\.\d+)\x00")
    sdks = []
    for m in sdk_re.finditer(raw):
        sdks.append({"offset": m.start(), "version": m.group(1).decode("ascii")})
    result["sdk_versions"] = sdks

    # Find all UPDB build paths (&c:\Temp\UPDB\<hash>\<hash>.updb)
    updb_re = re.compile(rb"&c:\\\\Temp\\\\UPDB\\\\[0-9a-f]+\\\\([0-9a-f-]+)\.updb")
    updbs = []
    for m in updb_re.finditer(raw):
        updbs.append({
            "offset": m.start(),
            "hash": m.group(1).decode("ascii"),
        })
    result["updb_refs"] = updbs

    # Find ASCII metadata strings (>= 4 chars, printable, null-terminated or followed by non-printable)
    ascii_re = re.compile(rb"[\x20-\x7e]{4,}")
    strings = []
    for m in ascii_re.finditer(raw):
        s = m.group(0).decode("ascii", errors="replace")
        if any(c.isalpha() for c in s):  # must have letters
            strings.append({"offset": m.start(), "text": s})
    result["ascii_strings"] = strings

    # If we have shader profile markers, infer entry boundaries
    if profiles:
        # Each entry starts roughly at the profile marker offset (with some preceding metadata)
        # Walk back ~256 bytes from profile marker to find entry start
        entries = []
        for i, p in enumerate(profiles):
            # Approximate entry start: 512 bytes before profile marker
            entry_start = max(0x50, p["offset"] - 512)
            entry_end = profiles[i + 1]["offset"] - 512 if i + 1 < len(profiles) else size

            # Find Xenos ucode binary in this entry
            # Xenos ucode is big-endian 32-bit dwords; look for dense non-zero data
            ucode_start, ucode_end = find_xenos_ucode_region(raw, entry_start, entry_end)

            # Extract ASCII strings in this entry (likely metadata)
            entry_strings = [
                s for s in strings
                if entry_start <= s["offset"] < entry_end
            ]

            entries.append({
                "index": i,
                "type": p["type"],
                "profile": p["full"],
                "profile_offset": p["offset"],
                "approx_start": entry_start,
                "approx_end": entry_end,
                "ucode_start": ucode_start,
                "ucode_end": ucode_end,
                "ucode_size": (ucode_end - ucode_start) if ucode_start else 0,
                "ascii_metadata": entry_strings[:20],
            })
        result["entries"] = entries

    return result


def find_xenos_ucode_region(raw: bytes, start: int, end: int):
    """Find dense Xenos ucode binary region within [start, end).
    Xenos ucode = big-endian 32-bit dwords, mostly non-zero, no FF-pad gaps.
    """
    if end <= start:
        return None, None

    best_start = None
    best_len = 0
    cur_start = None
    cur_len = 0

    # Scan in 4-byte dword steps
    i = start
    while i + 4 <= end:
        dw = struct.unpack(">I", raw[i:i+4])[0]  # big-endian 32-bit
        if dw != 0 and dw != 0xFFFFFFFF:
            if cur_start is None:
                cur_start = i
                cur_len = 4
            else:
                cur_len += 4
        else:
            if cur_len >= 32 and cur_len > best_len:  # min 32 bytes
                best_start = cur_start
                best_len = cur_len
            cur_start = None
            cur_len = 0
        i += 4

    if cur_len >= 32 and cur_len > best_len:
        best_start = cur_start
        best_len = cur_len

    if best_start is None:
        return None, None
    return best_start, best_start + best_len


def main():
    p = argparse.ArgumentParser()
    p.add_argument("input_dir")
    p.add_argument("--out", default=None)
    args = p.parse_args()

    in_dir = Path(args.input_dir)
    fxobj_files = sorted(in_dir.rglob("*.fxobj"))

    results = []
    for f in fxobj_files:
        results.append(analyze_fxobj(f))

    summary = {
        "input_dir": str(in_dir),
        "total_files": len(results),
        "files": results,
    }

    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(json.dumps(summary, indent=2))
        print(f"Wrote {args.out}")
    else:
        # Print per-file summary
        for r in results[:5]:
            print(f"\n=== {r['path']} ===")
            print(f"  size: {r['size']}, shaders: {r.get('shader_count', 0)}")
            for e in r.get("entries", [])[:3]:
                print(f"  [{e['index']}] {e['type']} {e['profile']} "
                      f"ucode=0x{e['ucode_start']:X}..0x{e['ucode_end']:X} ({e['ucode_size']} B)")


if __name__ == "__main__":
    main()