#!/usr/bin/env bash
# fix21 — port AC-SWITCH's PROVEN uniform path verbatim.
#
# AC-SWITCH v48 renders on real hardware using this exact sequence
# (runtime/platform/switch/switch_renderer.cpp):
#
#   :292-303  one 64 KiB |Code memblock; memcpy the WHOLE .dksh file at offset 0
#             (DKSH header included); dkShaderMakerDefaults + dkShaderInitialize
#             with the default `control` — NO DKSH header parsing, NO sm.control.
#   :323-326  uniform memblock: DK_MEMBLOCK_ALIGNMENT (4096) bytes,
#             flags CpuUncached|GpuCached (no Code, no Image).
#   :750-752  dkCmdBufBindUniformBuffer(cmdbuf, DkStage_Vertex, 0,
#             GetGpuAddr(uniformMemBlock), 2*DK_UNIFORM_BUF_ALIGNMENT /*512*/)
#             recorded AFTER dkCmdBufBindShaders, with the state binds.
#   :755      dkCmdBufBarrier(..., DkInvalidateFlags_Descriptors)
#   :954-956  dkCmdBufPushConstants(cmdbuf, GetGpuAddr(uniformMemBlock),
#                                  512 /*uboSize*/, 0 /*offset*/,
#                                  sizeof(uniforms) /*dataSize*/, uniforms)
#             — the uniform DATA is written as a GPU COMMAND, per draw.
#
# What the FH1 project was doing wrong (each independently fatal):
#   1. memcpy() into CpuAddr + dkMemBlockFlushCpuCache instead of PushConstants.
#      The data never reached the GPU in draw order, so the NDC transform read
#      garbage and every draw silently vanished — which is why bind size, memblock
#      flags, stage, API form and address offset all made no difference.
#   2. Parsing the DKSH header, copying only the code section, and setting
#      sm.control by hand. AC-SWITCH (which boots) copies the whole file and
#      leaves `control` at its default.
#
# Cells:
#   0: FH1 VS with UBO, data via dkCmdBufPushConstants   <- the real question
#   1: FH1 VS, UBO bound but NO push (isolates the write)
#   2: hand-written VS, no UBO at all (known-good control)
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/push
mkdir -p $OUT
cd /work
mkdir -p build/push

# shaders: the post-processed FH1 VS (has a real XeSystemConstants UBO) plus a
# hand-written no-UBO control and a fragment shader.
cp build/pipeline/Bentley_vs_postproc.glsl build/push/
cp build/fix4/tri_fsh.glsl build/push/
cp build/fix3/tri_vsh.glsl build/push/

uam -s vert -o build/push/fh1_ubo.dksh  build/push/Bentley_vs_postproc.glsl \
  && echo "  UAM fh1_ubo    $(stat -c%s build/push/fh1_ubo.dksh) B"
uam -s frag -o build/push/grad_fsh.dksh build/push/tri_fsh.glsl \
  && echo "  UAM grad_fsh   $(stat -c%s build/push/grad_fsh.dksh) B"
uam -s vert -o build/push/hand_vsh.dksh build/push/tri_vsh.glsl \
  && echo "  UAM hand_vsh   $(stat -c%s build/push/hand_vsh.dksh) B"

cat > build/push/push.cpp << 'EOF'
// ============================================================
//  AC-SWITCH uniform path, ported verbatim.
//  See runtime/platform/switch/switch_renderer.cpp:292-326, 739-755, 954-956.
//   cell 0: FH1 VS + UBO, data pushed with dkCmdBufPushConstants  <- question
//   cell 1: FH1 VS + UBO bound, no push                                <- control
//   cell 2: hand-written VS, no UBO                                    <- control
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_ubo_data.h"
#include "grad_fsh_data.h"
#include "hand_vsh_data.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define NCELL    3
#define CMBUF    (128*1024)
#define VBOBUF   (64*1024)
#define CW       640
#define CH       360
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

// AC-SWITCH:53-54
static const uint32_t CODE_MEM_SIZE  = 64 * 1024;
static const uint32_t UNIFORM_MEM_SIZE = DK_MEMBLOCK_ALIGNMENT;          // 4096
static const uint32_t UNIFORM_BIND_SIZE = 2 * DK_UNIFORM_BUF_ALIGNMENT; // 512


// std140 XeSystemConstants, corrected offsets (ndc_scale@136, ndc_offset@156).
struct XeSystemConstants {
    uint32_t flags;                       //   0
    uint32_t vertex_index_load_address;   //   4
    uint32_t vertex_index_endian;         //   8
    uint32_t line_loop_closing_index;     //  12
    int32_t  vertex_base_index;           //  16
    uint32_t vertex_index_reset;          //  20
    uint32_t compute_memexport_vertex_count; // 24
    uint8_t  _pad0[4];                    //  28 -> 32
    float    user_clip_planes[6][4];     //  32..127
    uint32_t vertex_index_min;            // 128
    uint32_t vertex_index_max;            // 132
    float    ndc_scale[4];                // 136
    float    point_vertex_diameter_min;   // 152
    float    ndc_offset[4];               // 156
    float    point_vertex_diameter_max;   // 172
    float    point_constant_diameter[2];  // 176
    float    point_screen_diameter_to_ndc_radius[2]; // 184
    uint32_t textures_resolution_scaled;  // 192
    uint8_t  _pad1[8];                    // 200 -> 208
    uint32_t texture_swizzled_signs[2][4];// 208
    uint32_t texture_swizzles[4][4];      // 240
    float    alpha_test_reference;        // 304
    uint32_t alpha_to_mask;               // 308
    uint32_t edram_32bpp_tile_pitch_dwords_scaled; // 312
    uint32_t edram_depth_base_dwords_scaled;       // 316
    float    color_exp_bias[4];           // 320
    float    edram_poly_offset_front_scale;  // 336
    float    edram_poly_offset_back_scale;   // 340
    float    edram_poly_offset_front_offset; // 344
    float    edram_poly_offset_back_offset;  // 348
    uint32_t edram_stencil_front[2];      // 352
    uint32_t edram_stencil_back[2];       // 360
    uint32_t edram_rt_base_dwords_scaled[4];   // 368
    uint32_t edram_rt_format_flags[4];         // 384
    uint32_t edram_rt_blend_factors_ops[4];    // 400
    uint32_t edram_rt_keep_mask[2][4];         // 416
    float    edram_rt_clamp[4][4];             // 448
    float    edram_blend_constant[4];          // 512
    uint8_t  tail[UNIFORM_MEM_SIZE - 528];
};
static_assert(offsetof(XeSystemConstants, ndc_scale)  == 136, "ndc_scale @ 136");
static_assert(offsetof(XeSystemConstants, ndc_offset) == 156, "ndc_offset @ 156");

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem, g_uboMem;
static DkShader s_fh1V, s_fs, s_handV;
static float kVerts[NCELL*3*4];

static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    const uint8_t* FH1_VS  = fh1_ubo_dksh;
    uint32_t       FH1_VS_SZ  = fh1_ubo_dksh_size;
    const uint8_t* FH1_FS  = grad_fsh_dksh;
    uint32_t       FH1_FS_SZ  = grad_fsh_dksh_size;
    const uint8_t* HAND_VS = hand_vsh_dksh;
    uint32_t       HAND_VS_SZ = hand_vsh_dksh_size;
    for (int i = 0; i < NCELL; i++) {
        uint32_t x0=(uint32_t)(i%3)*CW, y0=(uint32_t)(i/3)*CH;
        float* d = &kVerts[i*12];
        d[0]=px2ndcX(x0+CW*0.50f); d[1]=px2ndcY(y0+CH*0.15f); d[2]=0.0f; d[3]=1.0f;
        d[4]=px2ndcX(x0+CW*0.14f); d[5]=px2ndcY(y0+CH*0.85f); d[6]=0.0f; d[7]=1.0f;
        d[8]=px2ndcX(x0+CW*0.86f); d[9]=px2ndcY(y0+CH*0.85f); d[10]=0.0f; d[11]=1.0f;
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("push: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("push: no queue\n"); return 1; }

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

    // ---- AC-SWITCH :292-303  code memblock, WHOLE .dksh copied, no control ----
    DkMemBlockMaker cm;
    dkMemBlockMakerDefaults(&cm, g_dev, CODE_MEM_SIZE);
    cm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&cm);
    if (!g_fbMem || !g_codeMem) { OUT("push: no mem\n"); return 1; }

    uint8_t* base = (uint8_t*)dkMemBlockGetCpuAddr(g_codeMem);
    memcpy(base, FH1_VS, FH1_VS_SZ);
    DkShaderMaker vshMaker;
    dkShaderMakerDefaults(&vshMaker, g_codeMem, 0);
    dkShaderInitialize(&s_fh1V, &vshMaker);

    uint32_t fshOff = (FH1_VS_SZ + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    memcpy(base + fshOff, FH1_FS, FH1_FS_SZ);
    DkShaderMaker fshMaker;
    dkShaderMakerDefaults(&fshMaker, g_codeMem, fshOff);
    dkShaderInitialize(&s_fs, &fshMaker);

    uint32_t handOff = (fshOff + FH1_FS_SZ + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    memcpy(base + handOff, HAND_VS, HAND_VS_SZ);
    DkShaderMaker hMaker;
    dkShaderMakerDefaults(&hMaker, g_codeMem, handOff);
    dkShaderInitialize(&s_handV, &hMaker);

    DkMemBlockMaker mb2; dkMemBlockMakerDefaults(&mb2, g_dev, CMBUF);
    mb2.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_cmdMem = dkMemBlockCreate(&mb2);
    DkMemBlockMaker mb3; dkMemBlockMakerDefaults(&mb3, g_dev, VBOBUF);
    mb3.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_vboMem = dkMemBlockCreate(&mb3);
    // ---- AC-SWITCH :323-326  uniform memblock ----
    DkMemBlockMaker mb4; dkMemBlockMakerDefaults(&mb4, g_dev, UNIFORM_MEM_SIZE);
    mb4.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_uboMem = dkMemBlockCreate(&mb4);
    if (!g_cmdMem || !g_vboMem || !g_uboMem) { OUT("push: no mem2\n"); return 1; }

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
    if (!g_sc) { OUT("push: no swapchain\n"); return 1; }

    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;
    xsc.ndc_scale[0]=xsc.ndc_scale[1]=xsc.ndc_scale[2]=1.0f;
    xsc.ndc_offset[0]=xsc.ndc_offset[1]=xsc.ndc_offset[2]=0.0f;

    DkGpuAddr uboAddr = dkMemBlockGetGpuAddr(g_uboMem);

    for (int i = 0; i < NCELL; i++) {
        uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;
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

        // ---- AC-SWITCH :739-755  order: shaders -> states -> attribs -> UBO -> barrier
        DkShader const* sh[2] = { (i == 2) ? &s_handV : &s_fh1V, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);
        if (i != 2) {
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex, 0, uboAddr, UNIFORM_BIND_SIZE);
            dkCmdBufBarrier(g_cb, DkBarrier_None, DkInvalidateFlags_Descriptors);
        }

        // ---- AC-SWITCH :954-956  the uniform DATA, pushed as a GPU command
        if (i == 0)
            dkCmdBufPushConstants(g_cb, uboAddr, UNIFORM_BIND_SIZE, 0, sizeof(xsc), &xsc);

        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("push: built (AC-SWITCH uniform path)\n");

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
# embed the three .dksh as C arrays, exactly like AC-SWITCH's embed_shaders.py
echo "=== 5. embed .dksh (bin2s, same as AC-SWITCH embed_shaders.py) ==="
( cd build/push && for n in fh1_ubo grad_fsh hand_vsh; do
    /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_data.h $n.dksh > $n.s
    aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.o
  done ) && echo "  embedded: $(ls build/push/*_data.h | tr '\n' ' ')"

echo "=== 6. compile + link ==="
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/push -c build/push/push.cpp -o build/push/push.o 2>$OUT/e.err
if [ -f build/push/push.o ]; then
  echo "  compiled push.o"
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=fh1push -Wl,-z,nopack-relative-relocs \
      build/push/push.o build/push/fh1_ubo.o build/push/grad_fsh.o build/push/hand_vsh.o \
      -ldeko3d -lnx -o $OUT/push.elf
  echo "  push.elf: $(stat -c%s $OUT/push.elf) B  dk* syms: $(aarch64-none-elf-nm $OUT/push.elf | grep -cE ' [Tt] dk')"
  nacptool --create "AC-SWITCH uniform path" "FH1-Switch" "0.1.0" $OUT/u.nacp --titleid=0x0100000000040001
  elf2nro $OUT/push.elf $OUT/m3-acswitch.nro --nacp=$OUT/u.nacp
  echo "  m3-acswitch built: $(stat -c%s $OUT/m3-acswitch.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/e.err
fi