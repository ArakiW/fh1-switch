#!/usr/bin/env bash
# build-with-nacp.sh - m3-c-fh1-shader-test.nro WITH proper NACP embedded via elf2nro --nacp
# Fixes the "无法进入" issue caused by missing ASET block.
set -euo pipefail
cd /work

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

# 1. Build via make (uses libnx switch_rules; produces .elf)
# Tell make to look in our source dir not the hardcoded /work/... path
make -f Makefile 2>&1 | tail -10

# 2. Generate proper NACP via nacptool
mkdir -p build/nacp-out
nacptool --create "M3 Shader Test" "FH1-Switch" "0.1.0" \
    build/nacp-out/m3.nacp \
    --titleid=0x0100000000001003

# 3. elf2nro with --nacp to embed ASET block
elf2nro m3-c-fh1-shader-test.elf m3-c-fh1-shader-test-with-nacp.nro \
    --nacp=build/nacp-out/m3.nacp

python3 - <<'PY'
import sys
data = open("m3-c-fh1-shader-test-with-nacp.nro", "rb").read()
aset_pos = data.find(b'ASET')
print(f"size = {len(data)} bytes, ASET@0x{aset_pos:x}" if aset_pos >= 0 else "FAIL: ASET NOT FOUND")
PY
ls -la m3-c-fh1-shader-test-with-nacp.nro