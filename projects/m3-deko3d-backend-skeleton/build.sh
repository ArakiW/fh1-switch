#!/usr/bin/env bash
# m3-deko3d-backend-skeleton/build.sh
# Builds the deko3d backend skeleton inside ac-switch-builder-llvm18.
#
# What gets built:
#   - libdeko3d_backend.a:  static library (backend classes only, no main)
#   - m3-deko3d-backend-skeleton.elf:  standalone Switch .nro
#   - m3-deko3d-backend-skeleton.nro:  HBL-loadable form of the above
#
# Why both: the standalone .nro proves the deko3d pipeline works on
# Switch (or in Eden). The .a is the same source tree without
# main.cpp -- it is the future runtime link drop.

set -euo pipefail

cd /work/projects/m3-deko3d-backend-skeleton

export DEVKITPRO=/opt/devkitpro
export DEVKITA64=${DEVKITPRO}/devkitA64
export PATH=${DEVKITA64}/bin:${DEVKITPRO}/tools/bin:/opt/devkitpro/portlibs/switch/bin:${PATH}

echo "=== environment ==="
echo "DEVKITPRO=${DEVKITPRO}"
which aarch64-none-elf-g++ || true
which uam || echo "uam NOT in PATH (will build without shaders)"
ls -la /opt/devkitpro/portlibs/switch/include/deko3d.hpp 2>&1 | head -1 || true

echo ""
echo "=== clean ==="
rm -rf build
rm -f source/*.dksh source/*_dksh.h m3-deko3d-backend-skeleton.elf \
      m3-deko3d-backend-skeleton.nro m3-deko3d-backend-skeleton.nso \
      libdeko3d_backend.a 2>/dev/null || true

echo ""
echo "=== pre-build shaders (uam -> .dksh in source/) ==="
# Build .dksh files for runtime loading. They live alongside the
# source because they are not bin2o'd into the .nro -- at runtime
# they are loaded from sdmc:/switch/fh1/shaders/ via libnx fopen.
# (Linking bin2o output into a -fPIE NRO fails with
#  R_AARCH64_ADR_PREL_PG_HI21 errors.)
uam -s vert -o source/triangle_vsh.dksh source/triangle_vsh.glsl || true
uam -s frag -o source/color_fsh.dksh source/color_fsh.glsl || true
ls -la source/*.dksh 2>&1 || true

echo ""
echo "=== build (nproc=$(nproc)) ==="
make -j"$(nproc)" 2>&1 | tee build.log | tail -80

echo ""
echo "=== output ==="
ls -la m3-deko3d-backend-skeleton.elf m3-deko3d-backend-skeleton.nro \
       build/libdeko3d_backend.a 2>&1 || true

echo ""
echo "=== nm verification (deko3d symbols + factory exports) ==="
NM=/opt/devkitpro/devkitA64/bin/aarch64-none-elf-nm
${NM} build/libdeko3d_backend.a 2>/dev/null | grep -E 'rex_gpu_|deko3d::(Init|Shutdown|Create)|dk[A-Z]' | sort -u | head -30 || true
echo ""
echo "=== build complete ==="