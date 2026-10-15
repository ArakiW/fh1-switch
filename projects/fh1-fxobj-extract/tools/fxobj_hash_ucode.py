#!/usr/bin/env python3
"""Compute ucode_data_hash for each extracted .ucode.bin file."""
import xxhash
import sys
from pathlib import Path

if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Usage: fxobj_hash_ucode.py <ucode_dir>")

    ucode_dir = Path(sys.argv[1])
    files = sorted(ucode_dir.rglob("*.ucode.bin"))
    print(f"Total .ucode.bin files: {len(files)}")

    sample = files[0]
    raw = sample.read_bytes()
    h = xxhash.xxh3_64(raw).intdigest()
    print(f"Sample: {sample.name} ({len(raw)} bytes)")
    print(f"  XXH3_64 hash: {h} (0x{h:016x})")

    hashes = {}
    for f in files:
        hashes[str(f.relative_to(ucode_dir))] = xxhash.xxh3_64(f.read_bytes()).intdigest()

    out_json = ucode_dir / "ucode_hashes.json"
    import json
    out_json.write_text(json.dumps(hashes, indent=2))
    print(f"\nWrote {out_json}")

    unique = len(set(hashes.values()))
    print(f"Unique hashes: {unique} / {len(hashes)}")