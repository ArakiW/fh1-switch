#!/usr/bin/env python3
"""
fxobj_extract_ucode.py - 抽 Forza Horizon 1 (.fxobj) 中的 Xenos microcode ucode binary。

用途：基于 fxobj_analyze.py 定位每个 shader entry 的 ucode region,
      把每个 entry 的 ucode 二进制抽成独立 .bin 文件,
      给 ReXGlue SDK `rex::graphics::Shader::Shader(xenos::ShaderType,
      uint64_t ucode_data_hash, const uint32_t* ucode_dwords,
      size_t ucode_dword_count, std::endian::big)` 直接消费。

输出：每个 .ucode.bin 都是 big-endian 32-bit dword array(直接喂给 ReXGlue)
      配套 .meta.json 含 type/profile/constants/samplers/metadata

Usage:
    python fxobj_extract_ucode.py <input_dir> --analyzed <analyzed.json> --out <output_dir>
"""

import argparse
import json
import struct
import sys
from pathlib import Path


def extract_ucode(input_dir: Path, analyzed_json: Path, out_dir: Path):
    """Extract Xenos ucode binary from each .fxobj file's analyzed metadata."""
    out_dir.mkdir(parents=True, exist_ok=True)
    analyzed = json.loads(analyzed_json.read_text())

    total_files = 0
    total_shaders = 0
    total_ucode_bytes = 0
    failures = []

    for file_info in analyzed["files"]:
        if "error" in file_info:
            continue
        src_path = Path(file_info["path"])
        # Mirror directory structure under out_dir
        rel = src_path.relative_to(input_dir)
        target_dir = out_dir / rel.parent
        target_dir.mkdir(parents=True, exist_ok=True)

        entries = file_info.get("entries", [])
        if not entries:
            continue

        total_files += 1
        for entry in entries:
            idx = entry["index"]
            shader_type = entry["type"]
            profile = entry["profile"]
            ucode_start = entry.get("ucode_start")
            ucode_end = entry.get("ucode_end")
            ucode_size = entry.get("ucode_size", 0)

            if ucode_start is None or ucode_size == 0:
                continue

            # Read raw ucode bytes from original file
            raw = src_path.read_bytes()
            ucode_bytes = raw[ucode_start:ucode_end]

            # Output filename: <shader_name>.<idx>.<type>_<profile>.ucode.bin
            shader_name = src_path.stem  # e.g. "ApendagesLogo"
            out_name = f"{shader_name}.{idx:02d}.{shader_type}_{profile}.ucode.bin"
            out_path = target_dir / out_name

            # Write raw big-endian dword array
            out_path.write_bytes(ucode_bytes)

            # Write companion metadata JSON
            meta = {
                "src": str(src_path),
                "shader_name": shader_name,
                "entry_index": idx,
                "type": shader_type,
                "profile": profile,
                "ucode_offset_in_src": ucode_start,
                "ucode_size_bytes": ucode_size,
                "ucode_size_dwords": ucode_size // 4,
                "ascii_metadata": entry.get("ascii_metadata", []),
            }
            meta_path = out_path.with_suffix(".meta.json")
            meta_path.write_text(json.dumps(meta, indent=2))

            total_shaders += 1
            total_ucode_bytes += ucode_size

    summary = {
        "input_dir": str(input_dir),
        "out_dir": str(out_dir),
        "files_processed": total_files,
        "shaders_extracted": total_shaders,
        "total_ucode_bytes": total_ucode_bytes,
        "total_ucode_kb": round(total_ucode_bytes / 1024, 2),
    }
    print(json.dumps(summary, indent=2))
    return summary


def main():
    p = argparse.ArgumentParser()
    p.add_argument("input_dir", help="Directory containing .fxobj files")
    p.add_argument("--analyzed", required=True, help="analyzed.json from fxobj_analyze.py")
    p.add_argument("--out", required=True, help="Output directory for ucode binaries")
    args = p.parse_args()

    extract_ucode(
        Path(args.input_dir),
        Path(args.analyzed),
        Path(args.out),
    )


if __name__ == "__main__":
    main()