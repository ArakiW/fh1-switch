#!/usr/bin/env bash
# fix18 — WHY DID THE SWEEP CRASH?
#
# m3-ubosweep created FIVE UBO memblocks in the 256 B .. 16 KiB range plus a
# sixth GpuCached-only one, and crashed on real hardware. Two candidate causes:
#   A) a small uniform memblock is rejected (the smallest UBO that actually
#      contains ndc_scale at byte 136 is 144 B, and deko3d/NVN has a minimum
#      uniform block size);
#   B) having several uniform memblocks alive at once is itself the problem.
#
# This build keeps exactly ONE UBO memblock, made 4 KiB (comfortably above the
# 528 B the GLSL block needs, comfortably above any NVN minimum, and matching
# the size every earlier test used), and varies only the BIND SIZE passed to
# dkCmdBufBindUniformBuffers. Cell 0 stays a no-UBO control so the run is
# self-validating.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix18
mkdir -p $OUT

cd /work
mkdir -p build/fix18
cp build/fix16/fh1_vs_uboonly.dksh build/fix16/fh1_vs_uboonly_dksh.h build/fix16/fh1_vs_uboonly.dksh.o build/fix18/
cp build/fix15/fh1_vs_noubo.dksh  build/fix15/fh1_vs_noubo_dksh.h  build/fix15/fh1_vs_noubo.dksh.o  build/fix18/
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix18/

cat > build/fix18/ubosize.cpp << 'EOF'
// ============================================================
//  ONE 4 KiB UBO memblock. Only the size handed to
//  dkCmdBufBindUniformBuffers varies. Cell 0 = no UBO control.
//  3x3 grid of 426x240 cells covering the full 1280x720 screen.
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_vs_uboonly_dksh.h"
#include "fh1_vs_noubo_dksh.h"
#include "tri_fsh_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (256*1024)
#define CODEBUF  (256*1024)
#define VBOBUF   (64*1024)
#define UBOSIZE  4096
#define NCELL    9
#define CW       426
#define CH       240
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

struct XeSystemConstants {
    uint32_t flags;
    uint32_t vertex_index_load_address;
    uint32_t vertex_index_endian;
    uint32_t line_loop_closing_index;
    int32_t  vertex_base_index;
    uint32_t vertex_index_reset;
    uint32_t compute_memexport_vertex_count;
    uint8_t  _pad0[4];
    float    user_clip_planes[6][4];
    uint32_t vertex_index_min;
    uint32_t vertex_index_max;
    float    ndc_scale[4];
    float    point_vertex_diameter_min;
    float    ndc_offset[4];
    float    point_vertex_diameter_max;
    float    point_constant_diameter[2];
    float    point_screen_diameter_to_ndc_radius[2];
    uint32_t textures_resolution_scaled;
    uint8_t  _pad1[8];
    uint32_t texture_swizzled_signs[2][4];
    uint32_t texture_swizzles[4][4];
    float    alpha_test_reference;
    uint32_t alpha_to_mask;
    uint32_t edram_32bpp_tile_pitch_dwords_scaled;
    uint32_t edram_depth_base_dwords_scaled;
    float    color_exp_bias[4];
    float    edram_poly_offset_front_scale;
    float    edram_poly_offset_back_scale;
    float    edram_poly_offset_front_offset;
    float    edram_poly_offset_back_offset;
    uint32_t edram_stencil_front[2];
    uint32_t edram_stencil_back[2];
    uint32_t edram_rt_base_dwords_scaled[4];
    uint32_t edram_rt_format_flags[4];
    uint32_t edram_rt_blend_factors_ops[4];
    uint32_t edram_rt_keep_mask[2][4];
    float    edram_rt_clamp[4][4];
    float    edram_blend_constant[4];
    uint8_t  tail[UBOSIZE - 524];
};
static_assert(offsetof(XeSystemConstants, ndc_scale)  == 136, "ndc_scale @ 136");
static_assert(offsetof(XeSystemConstants, ndc_offset) == 156, "ndc_offset @ 156");
static_assert(sizeof(XeSystemConstants) == UBOSIZE, "block padded to UBOSIZE");

// cell 0 = no UBO (control). cells 1-8 = bind sizes, all from the same 4 KiB block.
static const uint32_t kBindSize[NCELL] = {
    0,        // cell 0: no UBO at all
    4096,     // cell 1
    528,      // cell 2  (exact GLSL block size)
    512,      // cell 3
    1024,     // cell 4
    256,      // cell 5
    144,      // cell 6  (minimum that still contains ndc_offset at byte 156? no: 160)
    160,      // cell 7
    2048,     // cell 8
};
static const float kBg[NCELL][3] = {
    {0.16f,0.00f,0.16f},{0.16f,0.16f,0.00f},{0.00f,0.16f,0.16f},
    {0.16f,0.00f,0.00f},{0.00f,0.16f,0.00f},{0.07f,0.07f,0.07f},
    {0.16f,0.09f,0.00f},{0.00f,0.09f,0.16f},{0.09f,0.00f,0.09f},
};

static float kVerts[NCELL*3*4];
static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem, g_uboMem;
static DkShader s_vsU, s_vsN, s_fs;
static uint8_t s_ctrl[3][4096];
static uint32_t g_nextOff;

static bool loadDksh(DkShader* o, const uint8_t* f, uint32_t n, int slot) {
    if (n < sizeof(DkshHeader)) return false;
    DkshHeader h; memcpy(&h, f, sizeof(h));
    if (h.magic != 0x48534B44u) return false;
    if (h.control_sz > sizeof(s_ctrl[0])) return false;
    if (h.control_sz + h.code_sz > n) return false;
    memcpy(s_ctrl[slot], f, h.control_sz);
    uint32_t off = g_nextOff;
    memcpy((uint8_t*)dkMemBlockGetCpuAddr(g_codeMem)+off, f+h.control_sz, h.code_sz);
    dkMemBlockFlushCpuCache(g_codeMem, off, h.code_sz);
    DkShaderMaker sm; dkShaderMakerDefaults(&sm, g_codeMem, off);
    sm.control = s_ctrl[slot]; sm.programId = 0;
    dkShaderInitialize(o, &sm);
    g_nextOff = (off + h.code_sz + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    return true;
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < NCELL; i++) {
        uint32_t x0=(uint32_t)(i%3)*CW, y0=(uint32_t)(i/3)*CH;
        float* d = &kVerts[i*12];
        d[0]=px2ndcX(x0+CW*0.50f); d[1]=px2ndcY(y0+CH*0.14f); d[2]=0; d[3]=1;
        d[4]=px2ndcX(x0+CW*0.14f); d[5]=px2ndcY(y0+CH*0.86f); d[6]=0; d[7]=1;
        d[8]=px2ndcX(x0+CW*0.86f); d[9]=px2ndcY(y0+CH*0.86f); d[10]=0; d[11]=1;
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("bz: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("bz: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    uint32_t sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    uint32_t stride=(sz+al-1)&~(al-1);
    uint32_t total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb; dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image; g_fbMem = dkMemBlockCreate(&mb);
    DkMemBlockMaker mc; dkMemBlockMakerDefaults(&mc, g_dev, CODEBUF);
    mc.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&mc);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_vboMem = dkMemBlockCreate(&mv);
    // ONE uniform memblock, 4 KiB
    DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UBOSIZE);
    mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_uboMem = dkMemBlockCreate(&mu);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_vboMem||!g_uboMem) { OUT("bz: no mem\n"); return 1; }

    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;
    xsc.ndc_scale[0]=xsc.ndc_scale[1]=xsc.ndc_scale[2]=1.0f;
    xsc.ndc_offset[0]=xsc.ndc_offset[1]=xsc.ndc_offset[2]=0.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_vsU, fh1_vs_uboonly_dksh, fh1_vs_uboonly_dksh_size, 0);
    ok &= loadDksh(&s_vsN, fh1_vs_noubo_dksh,   fh1_vs_noubo_dksh_size,   1);
    ok &= loadDksh(&s_fs,  tri_fsh_dksh,         tri_fsh_dksh_size,        2);
    if (!ok) { OUT("bz: dksh fail\n"); return 1; }

    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm);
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
    if (!g_sc) { OUT("bz: no sc\n"); return 1; }

    for (int i = 0; i < NCELL; i++) {
        uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;

        DkViewport vp; vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=CW; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, kBg[i][0], kBg[i][1], kBg[i][2], 1.0f);

        DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
        dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);

        if (kBindSize[i] != 0) {
            DkBufExtents ue; ue.addr = dkMemBlockGetGpuAddr(g_uboMem); ue.size = kBindSize[i];
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex,   0, &ue, 1);
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &ue, 1);
        }

        DkBufExtents vbe; vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVerts);
        DkVtxBufferState vb; vb.stride = 16; vb.divisor = 0;
        DkVtxAttribState va; memset(&va, 0, sizeof(va));
        va.bufferId = 0; va.offset = (uint32_t)(i*12*4);
        va.size = DkVtxAttribSize_4x32; va.type = DkVtxAttribType_Float;
        va.isFixed = 0; va.isBgra = 0;
        dkCmdBufBindVtxBuffers(g_cb, 0, &vbe, 1);
        dkCmdBufBindVtxBufferState(g_cb, &vb, 1);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        DkShader const* sh[2] = { kBindSize[i] ? &s_vsU : &s_vsN, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("bz: built\n");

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
    -Ibuild/fix18 -c build/fix18/ubosize.cpp -o build/fix18/ubosize.o 2>$OUT/bz.err
if [ -f build/fix18/ubosize.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/fix18 \
      -Wl,--nx-module-name=ubosize -Wl,-z,nopack-relative-relocs \
      build/fix18/ubosize.o build/fix18/fh1_vs_uboonly.dksh.o build/fix18/fh1_vs_noubo.dksh.o build/fix18/tri_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/ubosize.elf
  echo "  ubosize.elf: $(stat -c%s $OUT/ubosize.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/ubosize.elf | grep -cE ' [Tt] dk')"
  nacptool --create "UBO size only" "FH1" "0.1.0" $OUT/bz.nacp --titleid=0x0100000000011800
  elf2nro $OUT/ubosize.elf $OUT/m3-ubosize.nro --nacp=$OUT/bz.nacp
  echo "  m3-ubosize built: $(stat -c%s $OUT/m3-ubosize.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/bz.err
fi
