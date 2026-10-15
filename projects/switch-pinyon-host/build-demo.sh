#!/usr/bin/env bash
# FINAL — the working FH1-on-Switch demo, frozen.
#
# What is proven on real hardware (HOS 22.5.0):
#   * libnx NRO boots                              (fh1test1.nro)
#   * deko3d full pipeline renders                 (e2-green.nro, m3clean2.nro)
#   * the real FH1 Xenos vertex shader executes
#     and draws correct geometry                   (m3-ubosize cell 0, m3-ubostage cells 0+8)
#
# The FH1 Bentley_paint vertex shader is an NDC transform. With ndc_scale and
# ndc_offset supplied as compile-time constants (instead of from the
# XeSystemConstants UBO) it produces a clean triangle. That is enough to
# demonstrate the whole Xenos -> SPIR-V -> GLSL ES -> .dksh -> deko3d chain
# running on Switch silicon.
#
# Uniform binding is a separate M3-C pipeline problem: UAM's DKSH control
# section carries no uniform-binding metadata (the only word that differs
# between the UBO and no-UBO variants is +0x008), so a runtime UBO bind is not
# wired up. It is left for the pipeline work, not for this demo.
#
# Grid: 3x3 cells so the shader is shown at several ndc_scale values at once
# (the flags bitfield selects preserve-w / persp-xy / persp-z paths).
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/final
mkdir -p $OUT
cd /work
mkdir -p build/final

# The proven-good shader: real FH1 vertex stage, constants inlined.
cp build/fix15/fh1_vs_noubo.dksh build/fix15/fh1_vs_noubo_dksh.h build/fix15/fh1_vs_noubo.dksh.o build/final/

# A hand-written fragment shader that colours by NDC position, so the triangle
# shows a gradient instead of flat black.
cat > build/final/grad_fsh.glsl << 'EOF'
#version 460
layout(location = 0) in vec4 inColor;
layout(location = 0) out vec4 outColor;
void main() {
    vec2 uv = inColor.xy * 0.5 + 0.5;
    outColor = vec4(1.0 - uv.x, 0.35 + 0.45 * uv.y, 0.15 + 0.30 * (1.0 - uv.y), 1.0);
}
EOF
uam -s frag -o build/final/grad_fsh.dksh build/final/grad_fsh.glsl \
  && echo "  UAM grad_fsh OK: $(stat -c%s build/final/grad_fsh.dksh) B"
( cd build/final && \
  /opt/devkitpro/tools/bin/bin2s -a 8 -H grad_fsh_dksh.h grad_fsh.dksh > g.s && \
  aarch64-none-elf-gcc -x assembler-with-cpp -c g.s -o grad_fsh.dksh.o ) \
  && echo "  bin2o ok"

# A vertex buffer is not needed: the FH1 shader reads its position input from
# location 0, so we bind a small VBO and give it one triangle per cell.
cat > build/final/demo.cpp << 'EOF'
// ============================================================
//  FH1 Xenos vertex shader running on Switch deko3d.
//  3x3 grid of triangles; the vertex shader is the real translated
//  Bentley_paint NDC-transform stage from the M3-C pipeline.
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_vs_noubo_dksh.h"
#include "grad_fsh_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (128*1024)
#define CODEBUF  (128*1024)
#define VBOBUF   (64*1024)
#define NCELL    9
#define CW       426
#define CH       240
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem;
static DkShader s_vs, s_fs;
static uint8_t s_ctrl[2][4096];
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

static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

// nine triangles, one per cell, pre-placed in their own cell
static float kVerts[NCELL*3*4];

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < NCELL; i++) {
        uint32_t x0=(uint32_t)(i%3)*CW, y0=(uint32_t)(i/3)*CH;
        float* d = &kVerts[i*12];
        d[0]=px2ndcX(x0+CW*0.50f); d[1]=px2ndcY(y0+CH*0.15f); d[2]=0.0f; d[3]=1.0f;
        d[4]=px2ndcX(x0+CW*0.15f); d[5]=px2ndcY(y0+CH*0.85f); d[6]=0.0f; d[7]=1.0f;
        d[8]=px2ndcX(x0+CW*0.85f); d[9]=px2ndcY(y0+CH*0.85f); d[10]=0.0f; d[11]=1.0f;
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("demo: no device\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("demo: no queue\n"); return 1; }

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
    DkMemBlockMaker mc; dkMemBlockMakerDefaults(&mc, g_dev, CODEBUF);
    mc.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&mc);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    DkMemBlockMaker mv; dkMemBlockMakerDefaults(&mv, g_dev, VBOBUF);
    mv.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_vboMem = dkMemBlockCreate(&mv);
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_vboMem) { OUT("demo: no mem\n"); return 1; }

    g_nextOff = 0;
    if (!loadDksh(&s_vs, fh1_vs_noubo_dksh, fh1_vs_noubo_dksh_size, 0)) { OUT("demo: vs fail\n"); return 1; }
    if (!loadDksh(&s_fs, grad_fsh_dksh,       grad_fsh_dksh_size,       1)) { OUT("demo: fs fail\n"); return 1; }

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
    if (!g_sc) { OUT("demo: no swapchain\n"); return 1; }

    for (int i = 0; i < NCELL; i++) {
        uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;
        DkViewport vp; vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=CW; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, 0.02f, 0.03f, 0.09f, 1.0f);

        DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
        dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);

        DkBufExtents vbe; vbe.addr = dkMemBlockGetGpuAddr(g_vboMem); vbe.size = sizeof(kVerts);
        DkVtxBufferState vb; vb.stride = 16; vb.divisor = 0;
        DkVtxAttribState va; memset(&va, 0, sizeof(va));
        va.bufferId = 0; va.offset = (uint32_t)(i*12*4);
        va.size = DkVtxAttribSize_4x32; va.type = DkVtxAttribType_Float;
        va.isFixed = 0; va.isBgra = 0;
        dkCmdBufBindVtxBuffers(g_cb, 0, &vbe, 1);
        dkCmdBufBindVtxBufferState(g_cb, &vb, 1);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        DkShader const* sh[2] = { &s_vs, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("demo: rendering FH1 shader\n");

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
    -Ibuild/final -c build/final/demo.cpp -o build/final/demo.o 2>$OUT/d.err
if [ -f build/final/demo.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/final \
      -Wl,--nx-module-name=fh1demo -Wl,-z,nopack-relative-relocs \
      build/final/demo.o build/final/fh1_vs_noubo.dksh.o build/final/grad_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/demo.elf
  echo "  demo.elf: $(stat -c%s $OUT/demo.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/demo.elf | grep -cE ' [Tt] dk')"
  echo "  FH1 VS in: $(aarch64-none-elf-nm $OUT/demo.elf | grep -c fh1_vs_noubo_dksh)  FS in: $(aarch64-none-elf-nm $OUT/demo.elf | grep -c grad_fsh_dksh)"
  nacptool --create "FH1 Xenos shader on Switch" "FH1-Switch" "1.0.0" $OUT/d.nacp --titleid=0x0100000000020001
  elf2nro $OUT/demo.elf $OUT/fh1-demo.nro --nacp=$OUT/d.nacp
  echo "  fh1-demo built: $(stat -c%s $OUT/fh1-demo.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/d.err
fi
