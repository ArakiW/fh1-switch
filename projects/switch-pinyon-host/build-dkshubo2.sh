#!/usr/bin/env bash
# fix20b — does a DKSH uniform block work AT ALL in this deko3d build?
#
# Control-section comparison of the two FH1 variants showed identical structure
# (same 24-byte header copy, same descriptor words, same NVN swizzle name table
# at +0xe8); the only differing word is +0x008: 7 with the UBO, 4 without.
# Neither encodes uniform binding metadata beyond that.
#
# So: take a hand-written shader we KNOW renders (gl_VertexID triangle, no
# attributes) and give it a deliberately trivial 16-byte std140 uniform block.
# 2x2 grid:
#   cell 0: no-UBO twin, no bind          (control, must draw)
#   cell 1: no-UBO twin, uniform bound    (does binding alone kill it?)
#   cell 2: UBO shader, uniform bound     (does a simple DKSH uniform work?)
#   cell 3: UBO shader, no bind           (does the UBO shader itself work?)
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix20
mkdir -p $OUT
cd /work

echo "=== control sections of the three hand-written test shaders ==="
python3 - <<'PY'
import struct, os
for p in ['/work/build/fix20/ubo_tri_vsh.dksh',
          '/work/build/fix20/noubo_tri_vsh.dksh',
          '/work/build/fix20/ubo_tri_fsh.dksh']:
    d = open(p,'rb').read()
    magic, hsz, csz, codesz, poff, nprog = struct.unpack_from('<6I', d, 0)
    w = struct.unpack_from('<8I', d, 0x18)
    cs = d[0x18:0x18+csz]
    nz = sum(1 for o in range(0, len(cs)-3, 4) if any(cs[o:o+4]))
    print('  %-22s size=%-5d control_sz=0x%x code_sz=0x%x  +0x004=%#x +0x008=%#x  nonzero=%d'
          % (os.path.basename(p), len(d), csz, codesz, w[1], w[2], nz))
PY

cat > /work/build/fix20/dkshubo.cpp << 'EOF'
// ============================================================
//  Does a DKSH uniform block work in this deko3d build?
//   cell 0: no-UBO shader, no bind        (control — must draw)
//   cell 1: no-UBO shader, uniform bound  (binding alone kills it?)
//   cell 2: UBO shader,    uniform bound  (simple DKSH uniform works?)
//   cell 3: UBO shader,    no bind        (UBO shader itself works?)
// ============================================================
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "ubo_tri_vsh_dksh.h"
#include "noubo_tri_vsh_dksh.h"
#include "ubo_tri_fsh_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (128*1024)
#define CODEBUF  (128*1024)
#define UBOSIZE  256
#define NCELL    4
#define CW       640
#define CH       360
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };
struct Small { float tint[4]; };
static_assert(sizeof(Small) == 16, "16 B");

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem;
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
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("dk: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("dk: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem) { OUT("dk: no mem\n"); return 1; }

    Small sm4; sm4.tint[0]=0.15f; sm4.tint[1]=0.95f; sm4.tint[2]=0.35f; sm4.tint[3]=1.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &sm4, sizeof(sm4));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_vsU, ubo_tri_vsh_dksh,   ubo_tri_vsh_dksh_size,   0);
    ok &= loadDksh(&s_vsN, noubo_tri_vsh_dksh, noubo_tri_vsh_dksh_size, 1);
    ok &= loadDksh(&s_fs,  ubo_tri_fsh_dksh,   ubo_tri_fsh_dksh_size,   2);
    if (!ok) { OUT("dk: dksh fail\n"); return 1; }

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
    if (!g_sc) { OUT("dk: no sc\n"); return 1; }

    DkGpuAddr uboAddr = dkMemBlockGetGpuAddr(g_uboMem);
    for (int i = 0; i < NCELL; i++) {
        uint32_t cx=(uint32_t)(i%2)*CW, cy=(uint32_t)(i/2)*CH;
        DkViewport vp; vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=CW; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        const float bg[NCELL][3] = { {0.14f,0.00f,0.14f}, {0.14f,0.14f,0.00f},
                          {0.00f,0.14f,0.14f}, {0.14f,0.00f,0.00f} };
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, bg[i][0], bg[i][1], bg[i][2], 1.0f);
        DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
        dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);

        // cell 0: no-UBO shader, no bind
        // cell 1: no-UBO shader, bind (isolates "binding alone")
        // cell 2: UBO shader, bind
        // cell 3: UBO shader, no bind
        if (i == 1 || i == 2)
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex, 0, uboAddr, UBOSIZE);

        DkShader const* sh[2] = { (i == 0 || i == 1) ? &s_vsN : &s_vsU, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("dk: built\n");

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
    -Ibuild/fix20 -c build/fix20/dkshubo.cpp -o build/fix20/dkshubo.o 2>$OUT/dk.err
if [ -f build/fix20/dkshubo.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/fix20 \
      -Wl,--nx-module-name=dkshubo -Wl,-z,nopack-relative-relocs \
      build/fix20/dkshubo.o build/fix20/ubo_tri_vsh.dksh.o build/fix20/noubo_tri_vsh.dksh.o build/fix20/ubo_tri_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/dkshubo.elf
  echo "  dkshubo.elf: $(stat -c%s $OUT/dkshubo.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/dkshubo.elf | grep -cE ' [Tt] dk')"
  nacptool --create "DKSH ubo check" "FH1" "0.1.0" $OUT/dk.nacp --titleid=0x0100000000012000
  elf2nro $OUT/dkshubo.elf $OUT/m3-dkshubo.nro --nacp=$OUT/dk.nacp
  echo "  m3-dkshubo built: $(stat -c%s $OUT/m3-dkshubo.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/dk.err
fi
