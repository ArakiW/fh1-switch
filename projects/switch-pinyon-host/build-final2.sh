#!/usr/bin/env bash
# fix16 — THE FIX.
#
# Proven by the UBO isolation grid (m3-ubotest):
#   bottom row (no UBO bound, ndc_scale/ndc_offset as compile-time constants)
#   -> clean black triangles in cells 4 (4x32 f32 stride 16) and 7 (2x32 f32 s8).
#      The FH1 Xenos vertex shader therefore executes correctly on Switch deko3d.
#   top row (UBO bound) -> nothing at all.
#
# WHY the UBO bind fails, from the SPIR-V decorations:
#   xe_uniform_system_constants   DescriptorSet=0  Binding=1
#   xe_shared_memory             DescriptorSet=0  Binding=0
# SPIRV-Cross used the DescriptorSet as the GLSL `binding`, so BOTH the UBO and
# the SSBO ended up declared at `layout(binding = 0, ...)`. Binding a std140 UBO
# there conflicts with the declared std430 SSBO, and the draw is dropped.
#
# FIX: strip the three blocks this shader never reads (XeBoolLoopConstants,
# XeFetchConstants, XeSharedMemory) and the dead loop that touched the first of
# them, leaving XeSystemConstants as the ONLY resource at binding 0. Then the
# real UBO path works and ndc_scale/ndc_offset come from actual GPU memory.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix16
mkdir -p $OUT

cd /work
mkdir -p build/fix16
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix16/
cp build/fix15/fh1_vs_noubo.dksh build/fix15/fh1_vs_noubo_dksh.h build/fix15/fh1_vs_noubo.dksh.o build/fix16/

echo "=== 1. FH1 VS with ONLY XeSystemConstants at binding 0 ==="
python3 - <<'PY'
import re
s = open('/work/build/fix13/fh1_vs_fixed.glsl').read()

# drop the three blocks the shader never reads. XeSharedMemory is an SSBO that
# SPIRV-Cross also placed at binding 0, colliding with the UBO.
s = re.sub(r'layout\(binding = 3, std140\) uniform XeBoolLoopConstants \{.*?\} xe_uniform_bool_loop_constants;\n', '', s, flags=re.S)
s = re.sub(r'layout\(binding = 4, std140\) uniform XeFetchConstants \{.*?\} xe_uniform_fetch_constants;\n', '', s, flags=re.S)
s = re.sub(r'layout\(binding = 0, std430\) readonly buffer XeSharedMemory \{.*?\} xe_shared_memory;\n', '', s, flags=re.S)
# the dead switch/loop only touched bool_loop_constants
s = re.sub(r'    SPIRV_CROSS_LOOP\n    for \(;;\)\n    \{.*?\n    \}\n', '', s, flags=re.S)

bindings = re.findall(r'layout\(([^)]*)\)', s)
print('  remaining layouts:', bindings)
left = [t for t in ('xe_uniform_bool_loop_constants','xe_uniform_fetch_constants','xe_shared_memory')
        if t in s]
print('  leftover unused blocks:', left if left else 'none')
print('  XeSystemConstants still at binding 0:', 'layout(binding = 0, std140) uniform XeSystemConstants' in s)
print('  inPosition declared:', 'in vec4 inPosition' in s)

open('/work/build/fix16/fh1_vs_uboonly.glsl','w').write(s)
PY

if uam -s vert -o build/fix16/fh1_vs_uboonly.dksh build/fix16/fh1_vs_uboonly.glsl; then
  echo "  UAM OK: $(stat -c%s build/fix16/fh1_vs_uboonly.dksh) B"
  ( cd build/fix16 && \
    /opt/devkitpro/tools/bin/bin2s -a 8 -H fh1_vs_uboonly_dksh.h fh1_vs_uboonly.dksh > uo.s && \
    aarch64-none-elf-gcc -x assembler-with-cpp -c uo.s -o fh1_vs_uboonly.dksh.o )
  echo "  bin2o ok"
else
  echo "  UAM FAILED"; head -25 build/fix16/fh1_vs_uboonly.glsl; exit 1
fi

echo ""
echo "=== 2. main() of the UBO-only variant (should read ndc_scale from the UBO) ==="
sed -n '/void main/,/^}/p' build/fix16/fh1_vs_uboonly.glsl

echo ""
echo "=== 3. build the NRO: 6 cells, 2 columns x 3 rows, full screen ==="
python3 - <<'PY'
src = open('/work/build/fix12/fh1fixed.cpp').read()
src = src.replace('#include "vs_dksh.h"', '#include "fh1_vs_uboonly_dksh.h"')
src = src.replace('#include "ps_dksh.h"\n', '')
src = src.replace('ok &= loadDksh(&s_fh1V,  vs_dksh,        vs_dksh_size,        0);',
                  'ok &= loadDksh(&s_fh1V,  fh1_vs_uboonly_dksh, fh1_vs_uboonly_dksh_size, 0);')
src = src.replace('    ok &= loadDksh(&s_fh1F,  ps_dksh,        ps_dksh_size,        2);\n', '')
src = src.replace('static DkShader s_fh1V, s_handF, s_fh1F;', 'static DkShader s_fh1V, s_handF;')
# full-screen 2x3 grid: 6 cells of 640 x 240
src = src.replace('#define NCELL    6', '#define NCELL    6')
src = src.replace('static const uint32_t CW = 427, CH = 240;', 'static const uint32_t CW = 640, CH = 240;')
src = src.replace('uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;',
                  'uint32_t cx=(uint32_t)(i%2)*CW, cy=(uint32_t)(i/2)*CH;')
src = src.replace('uint32_t w=(i%3==2)?(FB_W-x0):CW, h=CH;', 'uint32_t w=(i%2==1)?(FB_W-x0):CW, h=CH;')
src = src.replace('uint32_t cw=(i%3==2)?(FB_W-cx):CW;', 'uint32_t cw=(i%2==1)?(FB_W-cx):CW;')
# cells: 4x32 f32 / 3x32 f32 / 4x32 offset16 / 2x32 f32 / 4x16 snorm / 3x16 snorm
open('/work/build/fix16/final.cpp','w').write(src)
print('  generated final.cpp (%d bytes)' % len(src))
PY

# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix16 -c build/fix16/final.cpp -o build/fix16/final.o 2>$OUT/f.err
if [ -f build/fix16/final.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/fix16 \
      -Wl,--nx-module-name=fh1final -Wl,-z,nopack-relative-relocs \
      build/fix16/final.o build/fix16/fh1_vs_uboonly.dksh.o build/fix16/tri_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/final.elf
  echo "  final.elf: $(stat -c%s $OUT/final.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/final.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 UBO only" "FH1" "0.1.0" $OUT/f.nacp --titleid=0x0100000000011600
  elf2nro $OUT/final.elf $OUT/m3-fh1final.nro --nacp=$OUT/f.nacp
  echo "  m3-fh1final built: $(stat -c%s $OUT/m3-fh1final.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/f.err
fi
