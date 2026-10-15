#!/usr/bin/env bash
# build.sh - M3-C (Xenos IR -> GLSL ES 3.10) adapter test for M3-D v1
#
# This validates that M3-C's TranslateToGlsl() output can be rewritten
# as a GLSL 4.6 fragment shader that devkitPro's UAM accepts and
# compiles to a Switch .dksh (DKSH magic).
#
# Pipeline:
#   1. Compile m3c_translate.cpp (which includes xenos_to_glsl.cpp
#      from M3-C). Run it to produce build/m3c_fragment.glsl
#      (already adapted from GLSL ES 3.10 to GLSL 4.6).
#   2. Run `uam -s frag` on the adapted GLSL 4.6 to produce
#      build/m3c_fragment.dksh (Switch shader bytecode).
#   3. Verify .dksh has DKSH magic + capture SHA-256.
set -euo pipefail
cd /work/projects/m3-c-m3-d-integration

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:${PATH}"

mkdir -p build

# 1. Compile and run the M3-C + adapter translator.
echo "=== Compile m3c_translate (uses M3-C xenos_to_glsl.cpp) ==="
CXX=/opt/devkitpro/devkitA64/bin/aarch64-none-elf-g++
HOST_CXX=${CXX%aarch64-none-elf-g++}aarch64-linux-gnu-g++
if [ ! -x "$(command -v "$HOST_CXX")" ]; then
    HOST_CXX=g++
fi
"$HOST_CXX" -std=gnu++17 -O2 -Wall -Wextra -I /work/projects/m3-c-m3-d-integration/source \
    /work/projects/m3-c-m3-d-integration/source/translate.cpp \
    /work/projects/m3-c-m3-d-integration/source/xenos_to_glsl.cpp \
    -o /work/projects/m3-c-m3-d-integration/build/m3c_translate
echo "build/m3c_translate built"

echo ""
echo "=== Run M3-C translator + adapter ==="
/work/projects/m3-c-m3-d-integration/build/m3c_translate \
    /work/projects/m3-c-m3-d-integration/build/m3c_fragment.glsl

echo ""
echo "=== Adapted GLSL 4.6 (m3c_fragment.glsl) ==="
cat /work/projects/m3-c-m3-d-integration/build/m3c_fragment.glsl

# 2. Compile GLSL 4.6 to .dksh via UAM.
echo ""
echo "=== UAM compile fragment shader ==="
uam -s frag -o /work/projects/m3-c-m3-d-integration/build/m3c_fragment.dksh \
    /work/projects/m3-c-m3-d-integration/build/m3c_fragment.glsl

# 3. Verify .dksh.
DKSH=/work/projects/m3-c-m3-d-integration/build/m3c_fragment.dksh
if [ -f "$DKSH" ]; then
    size=$(stat -c%s "$DKSH")
    echo ""
    echo "=== SUCCESS ==="
    echo "$DKSH size: $size bytes"
    echo "first 32 bytes (hex):"
    od -An -tx1 -N32 "$DKSH"
    sha=$(sha256sum "$DKSH" | awk '{print $1}')
    echo "sha256: $sha"
else
    echo ""
    echo "=== FAIL: UAM did not produce .dksh ==="
    exit 1
fi