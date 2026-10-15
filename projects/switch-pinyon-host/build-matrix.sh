#!/usr/bin/env bash
# fix8 — ONE self-matrix NRO. Nine cells on screen, each a different
# (vertex shader, fragment shader, vertex attribute layout, UBO flags) combo.
# Each cell clears to its own dark background colour, then draws a triangle.
# Cell shows only background  -> that combination produced no geometry.
# Cell shows a triangle       -> that combination works.
# One copy, one launch, nine answers.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix8
mkdir -p $OUT

cd /work/m3
mkdir -p build/fix8
cp build/fix4/tri_vsh.dksh build/fix4/tri_vsh_dksh.h build/fix4/tri_vsh.dksh.o build/fix8/
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix8/
cp build/fix5/vs.dksh build/fix5/vs_dksh.h build/fix5/vs.dksh.o build/fix8/
cp build/fix5/ps.dksh build/fix5/ps_dksh.h build/fix5/ps.dksh.o build/fix8/

cat > build/fix8/matrix.cpp << 'EOF'
// ============================================================
//  FH1 SHADER MATRIX — nine cells, one launch, nine answers.
//
//  Cell grid (3x3 over 1280x720), each cell clears to its own dark colour and
//  then draws one triangle. A visible triangle means that combination works;
//  a flat cell means it produced no geometry.
//
//   cell  VS      PS      attribs            ubo.flags  ubo.scale
//   ----  ------  ------  -----------------  ---------  ---------
//    0    hand    hand    none (gl_VertexID)     -           -      baseline (== m3clean2, known good)
//    1    hand    hand    vbo loc0 4x32 str16   -           -      is the vertex buffer path itself OK?
//    2    FH1     hand    none (gl_VertexID)     0           1      does the FH1 VS run with no attribs?
//    3    FH1     hand    vbo loc0 4x32 str16   0           1      == m3-fh1vs, the main candidate
//    4    FH1     hand    vbo loc0 3x32 str12   0           1      does it want a 3-component position?
//    5    FH1     hand    vbo loc0 4x32 str16   1024        1      flags=1024 (preserve w)
//    6    FH1     FH1     vbo loc0 4x32 str16   0           1      full FH1 pair (known: blue only)
//    7    hand    FH1     none (gl_VertexID)     0           1      is the FH1 FRAGMENT the blocker?
//    8    FH1     hand    vbo loc0 4x32 str16   0           2      ndc_scale doubled
//
//  Cell background colours are dark and distinct; the triangle is drawn in a
//  bright colour so a working cell is unmistakable.
// ============================================================
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "tri_vsh_dksh.h"
#include "tri_fsh_dksh.h"
#include "vs_dksh.h"
#include "ps_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (256*1024)
#define CODEBUF  (256*1024)
#define VBOBUF   (64*1024)
#define UBOSIZE  4096
#define NCELL    9
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

struct XeSystemConstants {
    uint32_t flags;
    uint32_t pad0;
    float    ndc_scale[4];
    uint32_t pad1;
    float    ndc_offset[4];
    uint8_t  rest[UBOSIZE - 0x24];
};

// two NDC triangles, so a "2 triangles" case would also be visible
static const float kVerts[12] = {
     0.0f,  0.75f, 0.0f, 1.0f,
    -0.75f, -0.65f, 0.0f, 1.0f,
     0.75f, -0.65f, 0.0f, 1.0f,
};

static DkImage  g_fb[FB_NUM];
static DkCmdList g_fbCmd[NCELL];   // one bind-rendertarget list per cell (unused, single list instead)
static DkCmdList g_bindFb, g_matrixCmd;
static DkDevice   g_dev;
static DkQueue    g_q;
static DkSwapchain g_sc;
static DkCmdBuf   g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
static DkShader   s_handV, s_handF, s_fh1V, s_fh1F;
static uint8_t    s_ctrl[4][4096];

// per-cell config
enum { V_HAND = 0, V_FH1 = 1 };
enum { F_HAND = 0, F_FH1 = 1 };
enum { A_NONE = 0, A_4X32_S16, A_3X32_S12 };
struct CellCfg { int vs, fs, attr; uint32_t flags; float scale; };

static const CellCfg kCfg[NCELL] = {
    /*0*/ { V_HAND, F_HAND, A_NONE,       0,    1.0f },
    /*1*/ { V_HAND, F_HAND, A_4X32_S16,   0,    1.0f },
    /*2*/ { V_FH1,  F_HAND, A_NONE,       0,    1.0f },
    /*3*/ { V_FH1,  F_HAND, A_4X32_S16,   0,    1.0f },
    /*4*/ { V_FH1,  F_HAND, A_3X32_S12,   0,    1.0f },
    /*5*/ { V_FH1,  F_HAND, A_4X32_S16,   1024, 1.0f },
    /*6*/ { V_FH1,  F_FH1,  A_4X32_S16,   0,    1.0f },
    /*7*/ { V_HAND, F_FH1,  A_NONE,       0,    1.0f },
    /*8*/ { V_FH1,  F_HAND, A_4X32_S16,   0,    2.0f },
};

// dark distinct background per cell
static const float kBg[NCELL][3] = {
    {0.10f, 0.00f, 0.10f}, {0.10f, 0.10f, 0.00f}, {0.00f, 0.10f, 0.10f},
    {0.10f, 0.00f, 0.00f}, {0.00f, 0.10f, 0.00f}, {0.06f, 0.06f, 0.06f},
    {0.10f, 0.05f, 0.00f}, {0.00f, 0.05f, 0.10f}, {0.00f, 0.00f, 0.10f},
};
static const float kTri[NCELL][3] = {
    {1.0f, 0.4f, 0.1f}, {1.0f, 0.6f, 0.1f}, {1.0f, 0.8f, 0.1f},
    {1.0f, 0.1f, 0.3f}, {1.0f, 0.3f, 0.4f}, {1.0f, 0.5f, 0.6f},
    {0.2f, 1.0f, 0.2f}, {0.3f, 1.0f, 0.4f}, {0.5f, 1.0f, 0.8f},
};

static uint32_t g_nextOff;
static bool loadDksh(DkShader* out, const uint8_t* f, uint32_t n, int slot) {
    if (n < sizeof(DkshHeader)) return false;
    DkshHeader h; memcpy(&h, f, sizeof(h));
    if (h.magic != 0x48534B44u) return false;
    if (h.control_sz > sizeof(s_ctrl[0])) return false;
    if (h.control_sz + h.code_sz > n) return false;
    memcpy(s_ctrl[slot], f, h.control_sz);
    uint32_t off = g_nextOff;
    memcpy((uint8_t*)dkMemBlockGetCpuAddr(g_codeMem) + off, f + h.control_sz, h.code_sz);
    dkMemBlockFlushCpuCache(g_codeMem, off, h.code_sz);
    DkShaderMaker sm; dkShaderMakerDefaults(&sm, g_codeMem, off);
    sm.control = s_ctrl[slot];
    sm.programId = 0;
    dkShaderInitialize(out, &sm);
    g_nextOff = (off + h.code_sz + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    return true;
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("mx: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("mx: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("mx: no mem\n"); return 1; }

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_handV, tri_vsh_dksh, tri_vsh_dksh_size, 0);
    ok &= loadDksh(&s_handF, tri_fsh_dksh, tri_fsh_dksh_size, 1);
    ok &= loadDksh(&s_fh1V,  vs_dksh,    vs_dksh_size,    2);
    ok &= loadDksh(&s_fh1F,  ps_dksh,    ps_dksh_size,    3);
    if (!ok) { OUT("mx: dksh fail\n"); return 1; }

    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i]; }
    DkImageView v0; dkImageViewDefaults(&v0, &g_fb[0]);
    dkCmdBufBindRenderTarget(g_cb, &v0, NULL);
    g_bindFb = dkCmdBufFinishList(g_cb);

    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, g_dev, nwindowGetDefault(), arr, FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("mx: no sc\n"); return 1; }

    // 3x3 grid
    const uint32_t cw = 427, ch = 240;
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    DkBufExtents vboExt; vboExt.addr = dkMemBlockGetGpuAddr(g_vboMem); vboExt.size = sizeof(kVerts);

    for (int i = 0; i < NCELL; i++) {
        const CellCfg& c = kCfg[i];
        uint32_t cx = (i % 3) * cw;
        uint32_t cy = (i / 3) * ch;
        uint32_t x1 = (i % 3 == 2) ? (FB_W - cx) : cw;

        DkScissor sr; sr.x = cx; sr.y = cy; sr.width = x1; sr.height = ch;
        DkViewport vp; vp.x = (float)cx; vp.y = (float)cy;
        vp.width = (float)x1; vp.height = (float)ch; vp.near = 0; vp.far = 1;

        // per-cell UBO contents
        static XeSystemConstants xsc;
        memset(&xsc, 0, sizeof(xsc));
        xsc.flags = c.flags;
        xsc.ndc_scale[0] = xsc.ndc_scale[1] = xsc.ndc_scale[2] = c.scale;
        xsc.ndc_offset[0] = xsc.ndc_offset[1] = xsc.ndc_offset[2] = 0.0f;
        memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
        dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);

        dkCmdBufSetViewports(g_cb, 0, &vp, 1);
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA,
                               kBg[i][0], kBg[i][1], kBg[i][2], 1.0f);

        DkBufExtents uboExt; uboExt.addr = dkMemBlockGetGpuAddr(g_uboMem); uboExt.size = UBOSIZE;
        dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex,   0, &uboExt, 1);
        dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &uboExt, 1);

        if (c.attr == A_NONE) {
            // no vertex attributes at all
            DkVtxAttribState none; memset(&none, 0, sizeof(none));
            dkCmdBufBindVtxAttribState(g_cb, &none, 1);
        } else {
            dkCmdBufBindVtxBuffers(g_cb, 0, &vboExt, 1);
            DkVtxBufferState vbs; vbs.stride = (c.attr == A_3X32_S12) ? 12 : 16; vbs.divisor = 0;
            dkCmdBufBindVtxBufferState(g_cb, &vbs, 1);
            DkVtxAttribState vas; memset(&vas, 0, sizeof(vas));
            vas.bufferId = 0; vas.offset = 0;
            vas.size  = (c.attr == A_3X32_S12) ? DkVtxAttribSize_3x32 : DkVtxAttribSize_4x32;
            vas.type  = DkVtxAttribType_Float;
            vas.isFixed = 0; vas.isBgra = 0;
            dkCmdBufBindVtxAttribState(g_cb, &vas, 1);
        }

        DkShader const* sh[2];
        sh[0] = (c.vs == V_FH1) ? &s_fh1V : &s_handV;
        sh[1] = (c.fs == F_FH1) ? &s_fh1F : &s_handF;
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    }
    g_matrixCmd = dkCmdBufFinishList(g_cb);
    OUT("mx: matrix rendering\n");

    while (appletMainLoop()) {
        int s = dkQueueAcquireImage(g_q, g_sc);
        if (s < 0) continue;
        dkQueueSubmitCommands(g_q, g_bindFb);
        dkQueueSubmitCommands(g_q, g_matrixCmd);
        dkQueuePresentImage(g_q, g_sc, s);
        dkQueueFlush(g_q);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix8 -c build/fix8/matrix.cpp -o build/fix8/matrix.o 2>$OUT/mx.err
if [ -f build/fix8/matrix.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=matrix -Wl,-z,nopack-relative-relocs \
      build/fix8/matrix.o build/fix8/*.dksh.o -ldeko3d -lnx -o $OUT/matrix.elf
  echo "  matrix.elf: $(stat -c%s $OUT/matrix.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/matrix.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 shader matrix" "FH1" "0.1.0" $OUT/mx.nacp --titleid=0x0100000000010900
  elf2nro $OUT/matrix.elf $OUT/m3-matrix.nro --nacp=$OUT/mx.nacp
  echo "  m3-matrix built: $(stat -c%s $OUT/m3-matrix.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/mx.err
fi
