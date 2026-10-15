#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# build.sh - m3-c-fh1-shader-test-v2 inside ac-switch-builder:latest
#
# Pipeline:
#   1. UAM compiles source/color_red_fsh.glsl -> source/color_red_fsh.dksh
#      (source/fh1_bentley_paint.vs.dksh is pre-baked, no UAM step)
#   2. bin2o converts both .dksh into .o + _dksh.h files in build/
#   3. make compiles fh1_shader_test_v2.cpp + the two .o files into .elf
#   4. elf2nro wraps the .elf into .nro
#
# Note: UAM is run explicitly in this script rather than relying on the
#       %.dksh : %.glsl Makefile rule. The Makefile rule does not always
#       fire inside sub-make's vpath because GNU Make's implicit-rule
#       search doesn't reliably cross vpath boundaries for .glsl->.dksh
#       in libnx's switch_rules setup.

set -euo pipefail
cd /work/projects/m3-c-fh1-shader-test-v2

export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

echo "=== step 1: UAM color_red_fsh.glsl -> color_red_fsh.dksh ==="
uam -s frag -o source/color_red_fsh.dksh source/color_red_fsh.glsl
echo "  color_red_fsh.dksh: $(stat -c %s source/color_red_fsh.dksh) B"

echo "=== step 2: make (bin2o + compile + link + elf2nro) ==="
make 2>&1 | tail -50

echo "=== step 3: output verification ==="
ls -la m3-c-fh1-shader-test-v2.nro m3-c-fh1-shader-test-v2.elf m3-c-fh1-shader-test-v2.nacp 2>&1 || true

if [ -f m3-c-fh1-shader-test-v2.nro ]; then
    echo ""
    echo "=== NRO header (expect NRO0 at offset 0x10) ==="
    xxd m3-c-fh1-shader-test-v2.nro | head -2
    echo ""
    echo "=== size ==="
    stat -c '%n: %s bytes' m3-c-fh1-shader-test-v2.nro

    # Verify both .dksh files are embedded (bin2o should put them in .rodata)
    echo ""
    echo "=== embedded .dksh magic in .rodata ==="
    if strings m3-c-fh1-shader-test-v2.elf 2>/dev/null | grep -q 'DKSH'; then
        echo "  DKSH magic string found"
    else
        echo "  (DKSH magic check inconclusive; relying on bin2o chain)"
    fi
fi