#!/usr/bin/env python3
"""
fxobj_enrich_meta.py - 给每个 .ucode.bin 旁边的 .meta.json 加入 ReXGlue-ready 字段:
    - ucode_data_hash (uint64, XXH3_64)
    - xenos_shader_type (kVertex=0 / kPixel=1)

让 .ucode.bin + .meta.json = 自描述 ReXGlue-ready input,
ReXGlue `Shader::Shader(xenos::ShaderType, uint64_t ucode_data_hash,
                       const uint32_t* ucode_dwords, size_t ucode_dword_count,
                       std::endian::big)` 直接吃。

Usage:
    python fxobj_enrich_meta.py <ucode_dir>
"""

import json
import sys
import xxhash
from pathlib import Path

# Mapping from .fxobj profile strings to ReXGlue xenos::ShaderType
# (ReXGlue enum at .local/rexglue-sdk/include/rex/graphics/xenos.h:33)
SHADER_TYPE_MAP = {
    "vs_3_0": {"name": "kVertex", "value": 0},
    "ps_3_0": {"name": "kPixel",  "value": 1},
}


def main():
    if len(sys.argv) < 2:
        sys.exit("Usage: fxobj_enrich_meta.py <ucode_dir>")
    ucode_dir = Path(sys.argv[1])

    meta_files = sorted(ucode_dir.rglob("*.meta.json"))
    print(f"Total .meta.json files: {len(meta_files)}")

    enriched = 0
    skipped = 0
    for meta_path in meta_files:
        meta = json.loads(meta_path.read_text())
        ucode_path = meta_path.parent / meta_path.name.replace(".meta.json", ".bin")
        if not ucode_path.exists():
            skipped += 1
            continue

        raw = ucode_path.read_bytes()
        ucode_hash = xxhash.xxh3_64(raw).intdigest()

        profile = meta.get("profile", "")
        stype_info = SHADER_TYPE_MAP.get(profile)
        if stype_info is None:
            stype_info = {"name": "UNKNOWN", "value": -1}

        meta["ucode_data_hash_xxh3_64"] = ucode_hash
        meta["xenos_shader_type"] = stype_info
        meta["ucode_size_dwords"] = len(raw) // 4

        meta_path.write_text(json.dumps(meta, indent=2))
        enriched += 1

    print(f"Enriched: {enriched}")
    print(f"Skipped (no .ucode.bin sibling): {skipped}")

    # Print sample enriched metadata
    if meta_files:
        sample = json.loads(meta_files[0].read_text())
        print(f"\nSample enriched .meta.json ({meta_files[0].name}):")
        print(json.dumps(sample, indent=2))


if __name__ == "__main__":
    main()