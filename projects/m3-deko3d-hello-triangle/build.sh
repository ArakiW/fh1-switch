#!/usr/bin/env bash
# build.sh - build m3-deko3d-hello-triangle inside ac-switch-builder:latest
#
# Pipeline:
#   1. UAM compiles source/triangle_vsh.glsl + source/color_fsh.glsl to .dksh
#   2. bin2o (libnx-supplied) converts .dksh to .o + .h with C arrays
#   3. Make compiles triangle_demo.cpp + links with the .o shaders
#   4. elf2nro wraps it into m3-deko3d-hello-triangle.nro
set -euo pipefail
cd /work/projects/m3-deko3d-hello-triangle

# UAM is in /opt/devkitpro/tools/bin; PATH is normally set by devkitPro env.
# Defensive: add it explicitly.
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"

# Step 1: GLSL -> .dksh
echo "== UAM compile shaders =="
uam -s vert -o source/triangle_vsh.dksh source/triangle_vsh.glsl
uam -s frag -o source/color_fsh.dksh source/color_fsh.glsl

# Step 2: make (calls UAM + bin2o + elf2nro)
make 2>&1 | tail -30

echo "=== output ==="
ls -la m3-deko3d-hello-triangle.{nro,elf,nacp} 2>/dev/null || \
    ls -la m3-deko3d-hello-triangle.elf 2>/dev/null || \
    echo "(no elf produced; see build.log)"