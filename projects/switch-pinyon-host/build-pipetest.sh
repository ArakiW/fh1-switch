#!/usr/bin/env bash
# THE M3-C PIPELINE TEST — one NRO, three cells, that decides whether the
# postproc fix makes a real-UBO FH1 shader work end to end.
#
# The pipeline now applies two new rules (glsl-postproc.py):
#   rule 7  declare `layout(location = 0) in vec4 inPosition;` and redirect the
#           six gl_Position reads to it (the SPIR-V interface never declared a
#           position input, so those reads hit an unwritten output)
#   rule 8  give every uniform/buffer block a DISTINCT binding number
#           (SPIRV-Cross mapped the Vulkan DescriptorSet onto the GLSL binding,
#            which put XeSystemConstants and XeSharedMemory both at 0)
#
# Cell 0: the UBO shader with the UBO actually bound  <- the real question
# Cell 1: same shader, no UBO bound (control)
# Cell 2: the no-UBO inline-constant variant (known-good, second control)
#
# Cell 0 drawing means the whole chain works: Xenos ucode -> SPIR-V -> GLSL
# -> postproc -> UAM -> DKSH -> deko3d, with a runtime uniform buffer.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/pipe
mkdir -p $OUT
cd /work
mkdir -p build/pipe

echo "=== 1. run the fixed postproc on the FH1 vertex shader ==="
python3 /work/pp/glsl-postproc-oneshot.py \
    /work/spv/glsl/Cars/Bentley_paint.00.vs_vs_3_0.ucode.vert.glsl \
    /work/build/pipeline/Bentley_vs_postproc.glsl

echo ""
echo "=== 2. UAM compile the post-processed vertex shader ==="
V=/work/build/pipeline/Bentley_vs_postproc.glsl
if [ ! -f "$V" ]; then echo "  missing $V"; exit 1; fi
if uam -s vert -o build/pipe/fh1_ubo.dksh "$V"; then
  echo "  UAM OK: $(stat -c%s build/pipe/fh1_ubo.dksh) B"
  ( cd build/pipe && \
    /opt/devkitpro/tools/bin/bin2s -a 8 -H fh1_ubo_dksh.h fh1_ubo.dksh > v.s && \
    aarch64-none-elf-gcc -x assembler-with-cpp -c v.s -o fh1_ubo.dksh.o )
else
  echo "  UAM FAILED:"; head -30 "$V"; exit 1
fi

echo ""
echo "=== 3. control shaders (known good) ==="
cp build/fix15/fh1_vs_noubo.dksh build/fix15/fh1_vs_noubo_dksh.h build/fix15/fh1_vs_noubo.dksh.o build/pipe/
cp build/fix15/fh1_vs_noubo.dksh build/pipe/fh1_noubo_ref.dksh
cp build/fix15/fh1_vs_noubo.dksh build/pipe/ 2>/dev/null || true
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/pipe/
ls -la build/pipe/*.dksh.o

echo ""
echo "=== 4. control section comparison (does the postproc change it?) ==="
python3 - <<'PY'
import struct
for p, lbl in [('/work/build/pipe/fh1_ubo.dksh', 'postproc+UBO (4 blocks)'),
               ('/work/build/fix15/fh1_vs_noubo.dksh', 'no-UBO (known good)')]:
    d = open(p,'rb').read()
    magic, hsz, csz, codesz, poff, nprog = struct.unpack_from('<6I', d, 0)
    w = struct.unpack_from('<4I', d, 0x18)
    print('  %-28s size=%-5d control_sz=0x%x code_sz=0x%x  +0x004=%#x +0x008=%#x'
          % (lbl, len(d), csz, codesz, w[1], w[2]))
PY
