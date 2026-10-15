#!/usr/bin/env python3
"""
fxobj_pipeline.py - 端到端 M3-C pipeline orchestrator.

把 4 个 stage 一键串起来:
    1. fxobj_parse.py: 174 .fxobj → parsed.json (metadata + ASCII strings)
    2. fxobj_analyze.py: parsed.json → analyzed.json (per-entry shader segmentation)
    3. fxobj_extract_ucode.py: analyzed.json → ucode/<name>.<idx>.<type>_<profile>.ucode.bin (+ .meta.json)
    4. fxobj_enrich_meta.py: 加入 ucode_data_hash_xxh3_64 + xenos_shader_type

输出:
    projects/fh1-fxobj-extract/
        parsed.json        (v1 metadata)
        analyzed.json      (v2 entries)
        ucode/             (v3 raw ucode binaries)
            <name>.<idx>.<type>_<profile>.ucode.bin
            <name>.<idx>.<type>_<profile>.ucode.meta.json
            ucode_hashes.json (lookup table)

Usage:
    python fxobj_pipeline.py <shaders_dir> --out <work_dir>
    python fxobj_pipeline.py projects/fh1-fxobj-extract/shaders
                              --out projects/fh1-fxobj-extract
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

THIS_DIR = Path(__file__).parent


def run_step(script_name: str, *args) -> None:
    """Run a sibling fxobj_*.py script and abort on failure."""
    script_path = THIS_DIR / script_name
    print(f"\n=== Running {script_name} {' '.join(args)} ===")
    result = subprocess.run(
        [sys.executable, str(script_path), *args],
        check=True,
    )
    if result.returncode != 0:
        sys.exit(f"Step {script_name} failed")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("shaders_dir", help="Directory containing .fxobj files")
    p.add_argument("--out", default=".", help="Working directory for output files")
    args = p.parse_args()

    shaders_dir = Path(args.shaders_dir)
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    if not shaders_dir.is_dir():
        sys.exit(f"ERROR: not a directory: {shaders_dir}")

    parsed_json = out_dir / "parsed.json"
    analyzed_json = out_dir / "analyzed.json"
    ucode_dir = out_dir / "ucode"

    # Stage 1: parse
    run_step("fxobj_parse.py", str(shaders_dir), "--out", str(parsed_json))

    # Stage 2: analyze
    run_step(
        "fxobj_analyze.py",
        str(shaders_dir),
        "--out", str(analyzed_json),
    )

    # Stage 3: extract ucode binaries
    run_step(
        "fxobj_extract_ucode.py",
        str(shaders_dir),
        "--analyzed", str(analyzed_json),
        "--out", str(ucode_dir),
    )

    # Stage 4: enrich metadata with hash + ShaderType
    run_step("fxobj_enrich_meta.py", str(ucode_dir))

    # Stage 5: hash table (already created by fxobj_hash_ucode.py in stage 4 side-effect)
    # (fxobj_enrich_meta.py now supersedes fxobj_hash_ucode.py)

    print("\n=== Pipeline complete ===")
    print(f"Parsed JSON:  {parsed_json}")
    print(f"Analyzed JSON: {analyzed_json}")
    print(f"Ucode dir:    {ucode_dir}")

    # Summary
    summary = {
        "shaders_dir": str(shaders_dir),
        "out_dir": str(out_dir),
        "parsed_json_size": parsed_json.stat().st_size if parsed_json.exists() else 0,
        "analyzed_json_size": analyzed_json.stat().st_size if analyzed_json.exists() else 0,
        "ucode_dir_files": sum(1 for _ in ucode_dir.rglob("*")),
    }
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()