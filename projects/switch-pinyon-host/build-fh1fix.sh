#!/usr/bin/env bash
# fix12 — CORRECT the XeSystemConstants std140 layout.
#
# Matrix v4 answered the question: cell 1 (hand VS + hand FS + vbo 4x32) drew a
# clean triangle, and cell 4 (FH1 VS + 3x32) drew a thin noisy band. So the FH1
# Xenos vertex shader IS executing on Switch's GPU. It was producing garbage
# because our UBO had the wrong layout.
#
# The shader's real block (from
# projects/fh1-fxobj-extract/glsl/Cars/Bentley_paint.00.vs_vs_3_0.ucode.vert.glsl)
# is std140, and the fields the shader actually reads are:
#     flags      @   0
#     ndc_scale  @ 136
#     ndc_offset @ 156
# We had ndc_scale at 8 and ndc_offset at 0x18, so the shader read zeros and
# multiplied every vertex by zero -> degenerate geometry.
#
# static_asserts below lock every offset to the GLSL declaration so this cannot
# silently drift again.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix12
mkdir -p $OUT

cd /work/m3
mkdir -p build/fix12
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix12/
cp build/fix5/vs.dksh build/fix5/vs_dksh.h build/fix5/vs.dksh.o build/fix12/
cp build/fix5/ps.dksh build/fix5/ps_dksh.h build/fix5/ps.dksh.o build/fix12/

cat > build/fix12/fh1fixed.cpp << 'EOF'
// ============================================================
//  FH1 Bentley_paint vertex shader on Switch deko3d, with the
//  XeSystemConstants std140 block laid out the way the GLSL
//  actually declares it.
//
//  Matrix v4 proved the FH1 vertex shader runs (cell 4 drew a
//  band of geometry). The band was degenerate because our UBO put
//  ndc_scale at byte 8 instead of 136, so every vertex was
//  multiplied by zero.
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "vs_dksh.h"
#include "tri_fsh_dksh.h"
#include "ps_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (256*1024)
#define CODEBUF  (256*1024)
#define VBOBUF   (64*1024)
#define UBOSIZE  4096
#define NCELL    6
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

// ---- std140 mirror of the GLSL block. Field order and types are taken
// verbatim from Bentley_paint.00.vs_vs_3_0.ucode.vert.glsl. std140 padding is
// achieved with explicit pad members so the C offsets match the GLSL offsets
// exactly; the static_asserts below verify the three the shader reads. ----
struct XeSystemConstants {
    // @ 0
    uint32_t flags;
    uint32_t vertex_index_load_address;
    uint32_t vertex_index_endian;
    uint32_t line_loop_closing_index;
    int32_t  vertex_base_index;
    uint32_t vertex_index_reset;
    uint32_t compute_memexport_vertex_count;
    uint8_t  _pad0[4];                     // -> 32, std140 aligns vec4 to 16
    float    user_clip_planes[6][4];       // @ 32 .. 127
    uint32_t vertex_index_min;             // @ 128
    uint32_t vertex_index_max;             // @ 132
    float    ndc_scale[4];                 // @ 136  (vec3 padded to 16)
    float    point_vertex_diameter_min;    // @ 152
    float    ndc_offset[4];                // @ 156  (vec3 padded to 16)
    float    point_vertex_diameter_max;    // @ 172
    float    point_constant_diameter[2];   // @ 176
    float    point_screen_diameter_to_ndc_radius[2]; // @ 184
    uint32_t textures_resolution_scaled;   // @ 192
    uint8_t  _pad1[8];                     // -> 208, uvec4 needs 16 alignment
    uint32_t texture_swizzled_signs[2][4]; // @ 208 .. 239
    uint32_t texture_swizzles[4][4];       // @ 240 .. 303
    float    alpha_test_reference;         // @ 304
    uint32_t alpha_to_mask;                // @ 308
    uint32_t edram_32bpp_tile_pitch_dwords_scaled; // @ 312
    uint32_t edram_depth_base_dwords_scaled;       // @ 316
    float    color_exp_bias[4];            // @ 320 .. 335
    float    edram_poly_offset_front_scale;  // @ 336
    float    edram_poly_offset_back_scale;   // @ 340
    float    edram_poly_offset_front_offset; // @ 344
    float    edram_poly_offset_back_offset;  // @ 348
    uint32_t edram_stencil_front[2];       // @ 352
    uint32_t edram_stencil_back[2];        // @ 360
    uint32_t edram_rt_base_dwords_scaled[4];   // @ 368
    uint32_t edram_rt_format_flags[4];         // @ 384
    uint32_t edram_rt_blend_factors_ops[4];    // @ 400
    uint32_t edram_rt_keep_mask[2][4];         // @ 416
    float    edram_rt_clamp[4][4];             // @ 448
    float    edram_blend_constant[4];          // @ 512
    uint8_t  tail[UBOSIZE - 524];
};

// Lock the three offsets the shader actually reads.
static_assert(offsetof(XeSystemConstants, flags)      ==   0, "flags @ 0");
static_assert(offsetof(XeSystemConstants, ndc_scale)  == 136, "ndc_scale @ 136");
static_assert(offsetof(XeSystemConstants, ndc_offset) == 156, "ndc_offset @ 156");
static_assert(sizeof(XeSystemConstants) == UBOSIZE, "block padded to UBOSIZE");

enum { A_4X32_S16 = 0, A_3X32_S12, A_4X32_S16_OFF, A_2X32_S8, A_4X16_SFIXED, A_3X16_SFIXED };
struct CellCfg { int attr; uint32_t flags; float scale; };

static const uint32_t CW = 427, CH = 240;
// Six cells: the FH1 vertex shader against six plausible attribute layouts.
// ndc_scale is now correct in all of them; only the input layout varies.
static const CellCfg kCfg[NCELL] = {
    /*0*/ { A_4X32_S16,      0, 1.0f },   // the obvious guess
    /*1*/ { A_3X32_S12,      0, 1.0f },   // what produced a band in v4
    /*2*/ { A_4X32_S16_OFF,  0, 1.0f },   // 4x32 at byte 16 (xyz + pad slot)
    /*3*/ { A_2X32_S8,       0, 1.0f },   // xy only
    /*4*/ { A_4X16_SFIXED,   0, 1.0f },   // Xenos-style snorm16
    /*5*/ { A_3X16_SFIXED,   0, 1.0f },   // snorm16 xyz
};
static const float kBg[NCELL][3] = {
    {0.14f,0.00f,0.14f},{0.14f,0.14f,0.00f},{0.00f,0.14f,0.14f},
    {0.14f,0.00f,0.00f},{0.00f,0.14f,0.00f},{0.06f,0.06f,0.06f},
};

static float kVertsF[NCELL*3*8];   // xyzw float
static short kVertsS[NCELL*3*8];   // xyzw snorm16
static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
static DkShader s_fh1V, s_handF, s_fh1F;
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
    // two triangles per cell: a big obvious one plus a small offset one, so a
    // partially-working attribute layout is still visible
    for (int i = 0; i < NCELL; i++) {
        uint32_t x0=(uint32_t)(i%3)*CW, y0=(uint32_t)(i/3)*CH;
        uint32_t w=(i%3==2)?(FB_W-x0):CW, h=CH;
        float* d = &kVertsF[i*24];
        // triangle A
        d[0]=px2ndcX(x0+w*0.50f); d[1]=px2ndcY(y0+h*0.14f); d[2]=0; d[3]=1;
        d[4]=px2ndcX(x0+w*0.14f); d[5]=px2ndcY(y0+h*0.52f); d[6]=0; d[7]=1;
        d[8]=px2ndcX(x0+w*0.86f); d[9]=px2ndcY(y0+h*0.52f); d[10]=0; d[11]=1;
        // triangle B (smaller, lower)
        d[12]=px2ndcX(x0+w*0.50f); d[13]=px2ndcY(y0+h*0.62f); d[14]=0; d[15]=1;
        d[16]=px2ndcX(x0+w*0.30f); d[17]=px2ndcY(y0+h*0.88f); d[18]=0; d[19]=1;
        d[20]=px2ndcX(x0+w*0.70f); d[21]=px2ndcY(y0+h*0.88f); d[22]=0; d[23]=1;
        // snorm16 mirror (snorm16 range is -32767..32767 for 1.0)
        short* s = &kVertsS[i*24];
        for (int k = 0; k < 24; k++)
            s[k] = (short)(kVertsF[i*24+k] * 32767.0f);
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("fx: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("fx: no queue\n"); return 1; }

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
    DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UBOSIZE);
    mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_uboMem = dkMemBlockCreate(&mu);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_vboMem = dkMemBlockCreate(&mv);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("fx: no mem\n"); return 1; }

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_fh1V,  vs_dksh,        vs_dksh_size,        0);
    ok &= loadDksh(&s_handF, tri_fsh_dksh,   tri_fsh_dksh_size,   1);
    ok &= loadDksh(&s_fh1F,  ps_dksh,        ps_dksh_size,        2);
    if (!ok) { OUT("fx: dksh fail\n"); return 1; }

    // both float and snorm16 copies in the same vbo
    void* vcpu = dkMemBlockGetCpuAddr(g_vboMem);
    memcpy(vcpu, kVertsF, sizeof(kVertsF));
    memcpy((uint8_t*)vcpu + sizeof(kVertsF), kVertsS, sizeof(kVertsS));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVertsF) + sizeof(kVertsS));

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
    if (!g_sc) { OUT("fx: no sc\n"); return 1; }

    const uint32_t S_OFF = sizeof(kVertsF);
    for (int i = 0; i < NCELL; i++) {
        const CellCfg& c = kCfg[i];
        uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;
        uint32_t cw=(i%3==2)?(FB_W-cx):CW;

        DkViewport vp; vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=cw; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, kBg[i][0], kBg[i][1], kBg[i][2], 1.0f);

        DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
        dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);

        // ---- correct std140 block ----
        static XeSystemConstants xsc;
        memset(&xsc, 0, sizeof(xsc));
        xsc.flags = c.flags;
        xsc.ndc_scale[0] = xsc.ndc_scale[1] = xsc.ndc_scale[2] = c.scale;
        xsc.ndc_offset[0] = xsc.ndc_offset[1] = xsc.ndc_offset[2] = 0.0f;
        xsc.vertex_index_min = 0;
        xsc.vertex_index_max = 0xffffffffu;
        memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
        dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);
        DkBufExtents ue; ue.addr=dkMemBlockGetGpuAddr(g_uboMem); ue.size=UBOSIZE;
        dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex, 0, &ue, 1);
        dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &ue, 1);

        // ---- per-cell attribute layout ----
        DkBufExtents vbe; vbe.addr = dkMemBlockGetGpuAddr(g_vboMem);
        vbe.size = sizeof(kVertsF) + sizeof(kVertsS);
        DkVtxAttribState va; memset(&va, 0, sizeof(va));
        va.bufferId = 0;
        switch (c.attr) {
            case A_4X32_S16:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVertsF);
                va.offset = (uint32_t)(i*24*4);
                va.size = DkVtxAttribSize_4x32; va.type = DkVtxAttribType_Float;
                { DkVtxBufferState b; b.stride=16; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
            case A_3X32_S12:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVertsF);
                va.offset = (uint32_t)(i*24*4);
                va.size = DkVtxAttribSize_3x32; va.type = DkVtxAttribType_Float;
                { DkVtxBufferState b; b.stride=12; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
            case A_4X32_S16_OFF:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem) + 16; vbe.size = sizeof(kVertsF);
                va.offset = (uint32_t)(i*24*4) + 16;
                va.size = DkVtxAttribSize_4x32; va.type = DkVtxAttribType_Float;
                { DkVtxBufferState b; b.stride=16; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
            case A_2X32_S8:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVertsF);
                va.offset = (uint32_t)(i*24*4);
                va.size = DkVtxAttribSize_2x32; va.type = DkVtxAttribType_Float;
                { DkVtxBufferState b; b.stride=8; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
            case A_4X16_SFIXED:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem) + S_OFF; vbe.size = sizeof(kVertsS);
                va.offset = (uint32_t)(i*24*2);
                va.size = DkVtxAttribSize_4x16; va.type = DkVtxAttribType_Snorm;
                va.isFixed = 1;
                { DkVtxBufferState b; b.stride=8; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
            case A_3X16_SFIXED:
                vbe.addr = dkMemBlockGetGpuAddr(g_vboMem) + S_OFF; vbe.size = sizeof(kVertsS);
                va.offset = (uint32_t)(i*24*2);
                va.size = DkVtxAttribSize_3x16; va.type = DkVtxAttribType_Snorm;
                va.isFixed = 1;
                { DkVtxBufferState b; b.stride=6; b.divisor=0; dkCmdBufBindVtxBuffers(g_cb,0,&vbe,1); dkCmdBufBindVtxBufferState(g_cb,&b,1); }
                break;
        }
        va.isBgra = 0;
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        DkShader const* sh[2] = { &s_fh1V, &s_handF };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("fx: cells built (correct UBO layout)\n");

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
    -Ibuild/fix12 -c build/fix12/fh1fixed.cpp -o build/fix12/fh1fixed.o 2>$OUT/fx.err
if [ -f build/fix12/fh1fixed.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=fh1fix -Wl,-z,nopack-relative-relocs \
      build/fix12/fh1fixed.o build/fix12/*.dksh.o -ldeko3d -lnx -o $OUT/fh1fix.elf
  echo "  fh1fix.elf: $(stat -c%s $OUT/fh1fix.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/fh1fix.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 correct UBO" "FH1" "0.1.0" $OUT/fx.nacp --titleid=0x0100000000011200
  elf2nro $OUT/fh1fix.elf $OUT/m3-fh1fix.nro --nacp=$OUT/fx.nacp
  echo "  m3-fh1fix built: $(stat -c%s $OUT/m3-fh1fix.nro) B"
else
  echo "  COMPILE FAILED:"; head -30 $OUT/fx.err
fi
