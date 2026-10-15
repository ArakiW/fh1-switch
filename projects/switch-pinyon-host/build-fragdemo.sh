#!/usr/bin/env bash
# First real FH1 FRAGMENT shader on Switch.
#
# The batch rebuild with the binding-collision fix produced 1075/1080 fragment
# .dksh (99.5%). Of those, 8 actually write a colour output:
#   Cars/shaders_splitscreen_v16.296 .. .303
# (car glass damage: GlassColor, FresnelScalar, TDamageGlassSampler). The other
# 1067 are placeholders that emit nothing, so they cannot validate a pipeline.
#
# 296 is the best first target: no samplers, no SSBO writes, only
# gl_FragCoord + discard + gl_SampleMask, and it now compiles.
#
# The fragment stage reads its uniforms from bindings 0..4:
#   0 XeSystemConstants  std140   544 B   (computed from the GLSL block)
#   1 XeFloatConstants   std140  4096 B
#   2 XeBoolLoopConstants std140 160 B
#   3 XeFetchConstants   std140   768 B
#   4 XeSharedMemory     std430  (unsized)
# All five are written from ONE host-side struct image, so the memory image
# mirrors exactly what the shader reads. Per the AC-SWITCH path, the data is
# uploaded with dkCmdBufPushConstants as a GPU command rather than a CPU memcpy.
#
# The vertex stage is the known-good FH1 NDC transform (post-processed with the
# inPosition input declared), fed a real triangle.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/frag
SRC=/work/build/refrag
mkdir -p "$OUT"

VS_GLSL=/work/build/pipeline/Bentley_vs_postproc.glsl
VS_DKSH=/work/build/pipe/fh1_ubo.dksh
FS_GLSL="$SRC/glsl/Cars/shaders_splitscreen_v16.296.ps_ps_3_0.ucode.frag.glsl"
FS_DKSH="$SRC/dksh/Cars/shaders_splitscreen_v16.296.ps_ps_3_0.ucode.dksh"

[ -f "$VS_DKSH" ] || { echo "missing vertex dksh: $VS_DKSH"; exit 1; }
[ -f "$FS_DKSH" ] || { echo "missing fragment dksh: $FS_DKSH"; exit 1; }
echo "vertex   dksh: $(stat -c%s "$VS_DKSH") B"
echo "fragment dksh: $(stat -c%s "$FS_DKSH") B  (shaders_splitscreen_v16.296)"

# strip the ES 3.10 -> 4.6 prep from the fragment before UAM, then recompile so
# the shipped .dksh is byte-identical to what the NRO will contain
cp "$FS_GLSL" "$OUT/frag296.glsl"
uam -s frag -o "$OUT/frag296.dksh" "$OUT/frag296.glsl" \
  && echo "  re-UAM frag OK: $(stat -c%s "$OUT/frag296.dksh") B"

# embed both
( cd "$OUT" && for n in frag296; do
    /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_dksh.h $n.dksh > $n.s
    aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.o
  done
  cp /work/build/pipe/fh1_ubo.dksh .
  /opt/devkitpro/tools/bin/bin2s -a 8 -H fh1_ubo_dksh.h fh1_ubo.dksh > vs.s
  aarch64-none-elf-gcc -x assembler-with-cpp -c vs.s -o vs.o ) \
  && echo "  embedded both dksh"

cat > "$OUT/frag.cpp" << 'EOF'
// ============================================================
//  First real FH1 fragment shader on Switch deko3d.
//    VS: Bentley_paint.00 NDC transform (hardware-verified)
//    FS: shaders_splitscreen_v16.296 (car glass damage) — the first
//        translated FH1 pixel shader that emits a colour at all.
//  Uniform upload follows the AC-SWITCH path: dkCmdBufPushConstants.
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_ubo_dksh.h"
#include "frag296_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define NCELL    2
#define CW       640
#define CH       360
#define CODEBUF  (64*1024)
#define CMBUF    (128*1024)
#define VBOBUF   (64*1024)
#define UNIMEM   (16*1024)          // DK_MEMBLOCK_ALIGNMENT multiple, holds all 5 blocks
#define UNIBIND  (8*1024)           // generous, > sum of the std140 blocks
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

// ---- the five blocks the fragment shader declares, in one image ----
struct UniformImage {
    // 0  XeSystemConstants, std140, 544 B (nsc_scale @136, ndc_offset @156)
    uint8_t system[544];   uint8_t _pad0[224];   // pad to 768
    // 1  XeFloatConstants, std140
    uint8_t floats[4096];
    // 2  XeBoolLoopConstants, std140, 160 B
    uint8_t bools[160];    uint8_t _pad2[96];    // pad to 256
    // 3  XeFetchConstants, std140, 768 B
    uint8_t fetch[768];
    // 4  XeSharedMemory, std430 (readonly, uninitialised is fine)
    uint8_t shared[8192];  uint8_t _pad4[64];
};
static_assert(sizeof(UniformImage) <= UNIMEM, "uniform image fits");
static_assert(544 % 16 == 0, "block 0 honours std140 16-byte alignment");
static_assert(offsetof(UniformImage, floats) % 256 == 0, "block 1 starts 256-aligned");
static_assert(offsetof(UniformImage, bools) % 256 == 0, "block 2 starts 256-aligned");
static_assert(offsetof(UniformImage, fetch) % 256 == 0, "block 3 starts 256-aligned");
static_assert(offsetof(UniformImage, shared) % 256 == 0, "block 4 starts 256-aligned");

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem, g_uboMem;
static DkShader s_vs, s_fs;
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
    if (!g_dev) { OUT("frag: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("frag: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    uint32_t isz=dkImageLayoutGetSize(&lay), ial=dkImageLayoutGetAlignment(&lay);
    uint32_t stride=(isz+ial-1)&~(ial-1);
    uint32_t total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb;
    dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image;
    g_fbMem = dkMemBlockCreate(&mb);
    DkMemBlockMaker cm; dkMemBlockMakerDefaults(&cm, g_dev, CODEBUF);
    cm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&cm);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_cmdMem = dkMemBlockCreate(&mm);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_vboMem = dkMemBlockCreate(&mv);
    DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UNIMEM);
    mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_uboMem = dkMemBlockCreate(&mu);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_vboMem||!g_uboMem) { OUT("frag: no mem\n"); return 1; }

    // whole .dksh at offset 0, control left at the default (AC-SWITCH path)
    uint8_t* base = (uint8_t*)dkMemBlockGetCpuAddr(g_codeMem);
    memcpy(base, fh1_ubo_dksh, fh1_ubo_dksh_size);
    DkShaderMaker vm; dkShaderMakerDefaults(&vm, g_codeMem, 0);
    dkShaderInitialize(&s_vs, &vm);
    uint32_t fsoff = (fh1_ubo_dksh_size + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    memcpy(base + fsoff, frag296_dksh, frag296_dksh_size);
    DkShaderMaker fm; dkShaderMakerDefaults(&fm, g_codeMem, fsoff);
    dkShaderInitialize(&s_fs, &fm);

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
    if (!g_sc) { OUT("frag: no swapchain\n"); return 1; }

    // identity NDC transform in the XeSystemConstants block
    static UniformImage U;
    memset(&U, 0, sizeof(U));
    {   // ndc_scale @136, ndc_offset @156 inside the 544 B block
        float* sc = (float*)(U.system + 136);
        float* of = (float*)(U.system + 156);
        sc[0] = sc[1] = sc[2] = 1.0f;
        of[0] = of[1] = of[2] = 0.0f;
    }
    DkGpuAddr uboAddr = dkMemBlockGetGpuAddr(g_uboMem);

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

        DkShader const* sh[2] = { &s_vs, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);
        // one bind per declared block slot (0..4), the AC-SWITCH form
        for (uint32_t slot = 0; slot < 5; slot++)
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex,   slot, uboAddr, UNIBIND);
        for (uint32_t slot = 0; slot < 5; slot++)
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Fragment, slot, uboAddr, UNIBIND);
        dkCmdBufBarrier(g_cb, DkBarrier_None, DkInvalidateFlags_Descriptors);
        dkCmdBufPushConstants(g_cb, uboAddr, UNIBIND, 0, sizeof(U), &U);

        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("frag: rendering FH1 vertex + fragment\n");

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
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -I"$OUT" -c "$OUT/frag.cpp" -o "$OUT/frag.o" 2>"$OUT/err.log"
if [ -f "$OUT/frag.o" ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -I"$OUT" \
      -Wl,--nx-module-name=fh1frag -Wl,-z,nopack-relative-relocs \
      "$OUT/frag.o" "$OUT/vs.o" "$OUT/frag296.o" -ldeko3d -lnx -o "$OUT/frag.elf"
  echo "  frag.elf: $(stat -c%s "$OUT/frag.elf") B  dk* syms: $(aarch64-none-elf-nm "$OUT/frag.elf" | grep -cE ' [Tt] dk')"
  echo "  FS dksh embedded: $(aarch64-none-elf-nm "$OUT/frag.elf" | grep -c frag296_d)"
  nacptool --create "FH1 vertex+fragment" "FH1-Switch" "0.1.0" "$OUT/f.nacp" --titleid=0x0100000000050001
  elf2nro "$OUT/frag.elf" "$OUT/m3-frag.nro" --nacp="$OUT/f.nacp"
  echo "  m3-frag built: $(stat -c%s "$OUT/m3-frag.nro") B"
else
  echo "  COMPILE FAILED:"; head -25 "$OUT/err.log"
fi
