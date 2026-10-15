#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build.sh - m3-c-fh1-shader-test-v3 inside ac-switch-builder:latest
#
# Pipeline:
#   1. UAM compiles color_red_fsh.glsl + color_green_fsh.glsl → .dksh
#      (fh1_bentley_paint.vs.dksh is pre-baked, no UAM step)
#   2. bin2o converts all 3 .dksh into .o + _dksh.h files in build/
#   3. make compiles fh1_shader_test_v3.cpp + the .o files into .elf
#   4. elf2nro wraps the .elf into .nro
#
# Note: UAM is run explicitly in this script rather than relying on the
#       %.dksh : %.glsl Makefile rule. The Makefile rule does not always
#       fire inside sub-make's vpath because GNU Make's implicit-rule
#       search doesn't reliably cross vpath boundaries for .glsl->.dksh
#       in libnx's switch_rules setup.

set -euo pipefail
cd /work/projects/m3-c-fh1-shader-test-v3

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

echo "=== step 1: UAM red + green frag shaders ==="
uam -s frag -o source/color_red_fsh.dksh   source/color_red_fsh.glsl
echo "  color_red_fsh.dksh:   $(stat -c %s source/color_red_fsh.dksh) B"
uam -s frag -o source/color_green_fsh.dksh source/color_green_fsh.glsl
echo "  color_green_fsh.dksh: $(stat -c %s source/color_green_fsh.dksh) B"

echo "=== step 2: make (bin2o + compile + link + elf2nro) ==="
make 2>&1 | tail -50

echo "=== step 3: output ==="
ls -la m3-c-fh1-shader-test-v3.nro m3-c-fh1-shader-test-v3.elf m3-c-fh1-shader-test-v3.nacp 2>&1 || true

if [ -f m3-c-fh1-shader-test-v3.nro ]; then
    echo ""
    echo "=== NRO header ==="
    od -A x -t x1 -N 32 m3-c-fh1-shader-test-v3.nro | head -2
    echo ""
    echo "=== size ==="
    stat -c '%n: %s bytes' m3-c-fh1-shader-test-v3.nro
fi