#!/usr/bin/env bash
# fix22 — a five-step ladder from the known-good fh1-demo to the real-fragment
# target, so ONE copy + ONE test round localises the regression.
#
# fh1-demo is hardware-verified (nine clean triangles): FH1 vertex shader with
# ndc_scale/ndc_offset inlined as constants, hand-written fragment shader, and
# NO uniform memblock at all.
#
# m3-frag added four things at once and came out corrupted, so we cannot tell
# which one broke. The ladder adds them one at a time:
#
#   L0  fh1-demo rebuilt                     (control: must stay clean)
#   L1  + uniform memblock created, PushConstants into it, but NOTHING bound
#   L2  + BindUniformBuffer slot 0 only
#   L3  + all five slots bound (as the fragment shader declares)
#   L4  + the real FH1 fragment shader (splitscreen_v16.296) instead of the hand one
#
# All five are emitted into one directory. Test in order; the first corrupted
# one names the culprit.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/ladder
REFRAG=/work/build/refrag
mkdir -p "$OUT"

VS_DKSH=/work/build/pipe/fh1_ubo.dksh
VS_NOUBO_DKSH=/work/build/fix15/fh1_vs_noubo.dksh
HAND_FS_GLSL=/work/build/fix4/tri_fsh.glsl
HAND_VS_GLSL=/work/build/fix3/tri_vsh.glsl
REAL_FS_GLSL="$REFRAG/glsl/Cars/shaders_splitscreen_v16.296.ps_ps_3_0.ucode.frag.glsl"
for f in "$VS_DKSH" "$VS_NOUBO_DKSH" "$HAND_FS_GLSL" "$REAL_FS_GLSL"; do
  [ -f "$f" ] || { echo "missing input: $f"; exit 1; }
done

cd "$OUT"
# --- shaders -----------------------------------------------------------
cp "$HAND_FS_GLSL"     hand_fsh.glsl
cp "$HAND_VS_GLSL"     hand_vsh.glsl
uam -s frag -o hand_fsh.dksh hand_fsh.glsl && echo "hand_fsh.dksh  $(stat -c%s hand_fsh.dksh) B"
uam -s vert -o hand_vsh.dksh hand_vsh.glsl && echo "hand_vsh.dksh  $(stat -c%s hand_vsh.dksh) B"
# real FH1 fragment, recompiled here so the bytes match what ships
python3 - "$REAL_FS_GLSL" real_fsh.glsl <<'PY'
import re, sys
s = open(sys.argv[1]).read()
s = s.replace('#version 310 es', '#version 460')
s = re.sub(r'^\s*precision\s+\w+\s+\w+\s*;\s*$', '', s, flags=re.M)
s = re.sub(r'layout\(\s*set\s*=\s*\d+\s*,', 'layout(', s)
if 'gl_SampleMask' in s and 'GL_OES_sample_variables' not in s:
    s = s.replace('#version 460', '#version 460\n#extension GL_OES_sample_variables : enable', 1)
open(sys.argv[2], 'w').write(s)
PY
uam -s frag -o real_fsh.dksh real_fsh.glsl && echo "real_fsh.dksh  $(stat -c%s real_fsh.dksh) B"
# embed
for n in hand_fsh hand_vsh real_fsh; do
  /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_dksh.h $n.dksh > $n.s
  aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.o
done
cp "$VS_DKSH"     vsubo.dksh
cp "$VS_NOUBO_DKSH" vsnoubo.dksh
for n in vsubo vsnoubo; do
  /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_dksh.h $n.dksh > $n.s
  aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.o
done
echo "embedded all"

# --- one source, five configurations ------------------------------------
cat > ladder.cpp << 'EOF'
// ============================================================
//  Five-step ladder. -DLADDER=<0..4> selects the configuration.
//    0  no uniform memblock at all                        (control)
//    1  uniform memblock + PushConstants, nothing bound
//    2  + BindUniformBuffer slot 0
//    3  + all five slots
//    4  + the real FH1 fragment shader
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "vsubo_dksh.h"
#include "vsnoubo_dksh.h"
#include "hand_fsh_dksh.h"
#include "real_fsh_dksh.h"

#ifndef LADDER
#define LADDER 0
#endif

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define NCELL    2
#define CW       640
#define CH       360
#define CODEBUF  (64*1024)
#define CMBUF    (128*1024)
#define VBOBUF   (64*1024)
#define UNIMEM   (16*1024)
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct UniformImage {
    uint8_t system[544]; uint8_t _p0[224];   // slot 0  XeSystemConstants
    uint8_t floats[4096];                    // slot 1  XeFloatConstants
    uint8_t bools[160];   uint8_t _p2[96];   // slot 2  XeBoolLoopConstants
    uint8_t fetch[768];                       // slot 3  XeFetchConstants
    uint8_t shared[2048];                     // slot 4  XeSharedMemory (trimmed)
    uint8_t _p4[16];
};
static_assert(sizeof(UniformImage) <= UNIMEM, "image fits in the memblock");
// deko3d wants a uniform binding size; make it cover the whole image so
// PushConstants(size = sizeof(image)) can never run past the declared size.
#define UNIBIND  UNIMEM
static_assert(sizeof(UniformImage) <= UNIBIND, "bind size covers the image");
static_assert(offsetof(UniformImage, floats) % 256 == 0, "slot 1 aligned");
static_assert(offsetof(UniformImage, bools)  % 256 == 0, "slot 2 aligned");
static_assert(offsetof(UniformImage, fetch)  % 256 == 0, "slot 3 aligned");
static_assert(offsetof(UniformImage, shared) % 256 == 0, "slot 4 aligned");

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem, g_uboMem;
static DkShader s_vsU, s_vsN, s_handF, s_realF;
static float kVerts[NCELL*3*4];

static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < NCELL; i++) {
        uint32_t x0=(uint32_t)(i%2)*CW, y0=(uint32_t)(i/2)*CH;
        float* d = &kVerts[i*12];
        d[0]=px2ndcX(x0+CW*0.5f);  d[1]=px2ndcY(y0+CH*0.16f); d[2]=0.0f; d[3]=1.0f;
        d[4]=px2ndcX(x0+CW*0.16f); d[5]=px2ndcY(y0+CH*0.84f); d[6]=0.0f; d[7]=1.0f;
        d[8]=px2ndcX(x0+CW*0.84f); d[9]=px2ndcY(y0+CH*0.84f); d[10]=0.0f; d[11]=1.0f;
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("lad: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("lad: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    uint32_t isz=dkImageLayoutGetSize(&lay), ial=dkImageLayoutGetAlignment(&lay);
    uint32_t stride=(isz+ial-1)&~(ial-1);
    uint32_t total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb; dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image; g_fbMem = dkMemBlockCreate(&mb);
    DkMemBlockMaker cm; dkMemBlockMakerDefaults(&cm, g_dev, CODEBUF);
    cm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&cm);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_vboMem = dkMemBlockCreate(&mv);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_vboMem) { OUT("lad: no mem\n"); return 1; }

    uint8_t* base = (uint8_t*)dkMemBlockGetCpuAddr(g_codeMem);
    const uint8_t* vsData = (LADDER == 0) ? vsnoubo_dksh : vsubo_dksh;
    uint32_t vsSize    = (LADDER == 0) ? vsnoubo_dksh_size : vsubo_dksh_size;
    const uint8_t* fsData = (LADDER == 4) ? real_fsh_dksh : hand_fsh_dksh;
    uint32_t fsSize    = (LADDER == 4) ? real_fsh_dksh_size : hand_fsh_dksh_size;

    memcpy(base, vsData, vsSize);
    DkShaderMaker vm; dkShaderMakerDefaults(&vm, g_codeMem, 0);
    dkShaderInitialize((LADDER == 0) ? &s_vsN : &s_vsU, &vm);
    uint32_t fsoff = (vsSize + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    memcpy(base + fsoff, fsData, fsSize);
    DkShaderMaker fm; dkShaderMakerDefaults(&fm, g_codeMem, fsoff);
    dkShaderInitialize((LADDER == 4) ? &s_realF : &s_handF, &fm);

    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));

    DkCmdBufMaker cbm; dkCmdBufMakerDefaults(&cbm, g_dev);
    g_cb = dkCmdBufCreate(&cbm);
    dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++) {
        dkImageInitialize(&g_fb[i], &lay, g_fbMem, i*stride);
        arr[i] = &g_fb[i];
        DkImageView v; dkImageViewDefaults(&v, &g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb, &v, NULL);
        g_fbCmd[i] = dkCmdBufFinishList(g_cb);
    }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, g_dev, nwindowGetDefault(), arr, FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("lad: no swapchain\n"); return 1; }

    // uniform memblock only exists from L1 up
    DkGpuAddr uboAddr = 0;
    static UniformImage U;
    if (LADDER >= 1) {
        DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UNIMEM);
        mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
        g_uboMem = dkMemBlockCreate(&mu);
        if (!g_uboMem) { OUT("lad: no ubo memblock\n"); return 1; }
        uboAddr = dkMemBlockGetGpuAddr(g_uboMem);
        memset(&U, 0, sizeof(U));
        {   // identity NDC transform inside the XeSystemConstants block
            float* sc = (float*)(U.system + 136);
            float* of = (float*)(U.system + 156);
            sc[0] = sc[1] = sc[2] = 1.0f;
            of[0] = of[1] = of[2] = 0.0f;
        }
    }

    for (int i = 0; i < NCELL; i++) {
        uint32_t cx=(uint32_t)(i%2)*CW, cy=(uint32_t)(i/2)*CH;
        DkViewport vp; vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=CW; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, 0.02f, 0.03f, 0.09f, 1.0f);

        DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
        dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);

        DkBufExtents vbe; vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVerts);
        DkVtxBufferState vb; vb.stride = 16; vb.divisor = 0;
        DkVtxAttribState va; memset(&va, 0, sizeof(va));
        va.bufferId = 0; va.offset = (uint32_t)(i*12*4);
        va.size = DkVtxAttribSize_4x32; va.type = DkVtxAttribType_Float;
        va.isFixed = 0; va.isBgra = 0;

        DkShader const* sh[2];
        sh[0] = (LADDER == 0) ? &s_vsN : &s_vsU;
        sh[1] = (LADDER == 4) ? &s_realF : &s_handF;
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        if (LADDER == 2) {
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex, 0, uboAddr, UNIBIND);
        } else if (LADDER == 3) {
            for (uint32_t slot = 0; slot < 5; slot++) {
                dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex,   slot, uboAddr, UNIBIND);
                dkCmdBufBindUniformBuffer(g_cb, DkStage_Fragment, slot, uboAddr, UNIBIND);
            }
            dkCmdBufBarrier(g_cb, DkBarrier_None, DkInvalidateFlags_Descriptors);
        }
        if (LADDER >= 1)
            dkCmdBufPushConstants(g_cb, uboAddr, UNIBIND, 0, sizeof(U), &U);

        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }

    while (appletMainLoop()) {
        int s = dkQueueAcquireImage(g_q, g_sc);
        if (s < 0) continue;
        dkQueueSubmitCommands(g_q, g_fbCmd[s]);
        for (int i = 0; i < NCELL; i++)
            dkQueueSubmitCommands(g_q, g_cellCmd[i]);
        dkQueuePresentImage(g_q, g_sc, s);
        dkQueueFlush(g_q);
    }
    return 0;
}
EOF

# --- build all five ------------------------------------------------------
for L in 0 1 2 3 4; do
  NAME="L${L}"
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -I"$OUT" -DLADDER=$L -c "$OUT/ladder.cpp" -o "$OUT/ladder$L.o" 2>"$OUT/err$L.log"
  if [ ! -f "$OUT/ladder$L.o" ]; then
    echo "  $NAME COMPILE FAILED:"; head -8 "$OUT/err$L.log"; continue
  fi
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -I"$OUT" \
      -Wl,--nx-module-name="$NAME" -Wl,-z,nopack-relative-relocs \
      "$OUT/ladder$L.o" "$OUT/vsubo.o" "$OUT/vsnoubo.o" \
      "$OUT/hand_fsh.o" "$OUT/real_fsh.o" \
      -ldeko3d -lnx -o "$OUT/$NAME.elf"
  nacptool --create "ladder $NAME" "FH1" "0.1.0" "$OUT/$NAME.nacp" --titleid=0x01000000000$((6000+L))
  elf2nro "$OUT/$NAME.elf" "$OUT/$NAME.nro" --nacp="$OUT/$NAME.nacp"
  printf "  %-4s %8s B  dk*=%s\n" "$NAME" "$(stat -c%s "$OUT/$NAME.nro")" \
         "$(aarch64-none-elf-nm "$OUT/$NAME.elf" | grep -cE ' [Tt] dk')"
done

echo
echo "=== ladder (test in order; the first corrupted one is the culprit) ==="
for L in 0 1 2 3 4; do
  [ -f "$OUT/L$L.nro" ] && printf "  L%s  %8s B\n" "$L" "$(stat -c%s "$OUT/L$L.nro")"
done
