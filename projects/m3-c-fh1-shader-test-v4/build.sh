#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build.sh - m3-c-fh1-shader-test-v4 inside ac-switch-builder:latest
#
# Pipeline:
#   1. UAM compiles ndc_vsh.glsl + color_fsh.glsl -> .dksh
#   2. bin2o converts .dksh to .o + _dksh.h
#   3. make compiles fh1_shader_test_v4.cpp + .o -> .elf
#   4. elf2nro wraps .elf -> .nro

set -euo pipefail
cd /work/projects/m3-c-fh1-shader-test-v4

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

echo "=== step 1: UAM hand-written shaders ==="
uam -s vert -o source/ndc_vsh.dksh source/ndc_vsh.glsl
echo "  ndc_vsh.dksh: $(stat -c %s source/ndc_vsh.dksh) B"
uam -s frag -o source/color_fsh.dksh source/color_fsh.glsl
echo "  color_fsh.dksh: $(stat -c %s source/color_fsh.dksh) B"

echo "=== step 2: make (bin2o + compile + link + elf2nro) ==="
make 2>&1 | tail -40

echo "=== step 3: output ==="
ls -la m3-c-fh1-shader-test-v4.nro m3-c-fh1-shader-test-v4.elf m3-c-fh1-shader-test-v4.nacp 2>&1 || true

if [ -f m3-c-fh1-shader-test-v4.nro ]; then
    echo ""
    echo "=== NRO header (HOMEBREW @ 0x08, NRO0 @ 0x10) ==="
    od -A x -t x1 -N 32 m3-c-fh1-shader-test-v4.nro | head -2
    echo ""
    echo "=== size ==="
    stat -c '%n: %s bytes' m3-c-fh1-shader-test-v4.nro
fi