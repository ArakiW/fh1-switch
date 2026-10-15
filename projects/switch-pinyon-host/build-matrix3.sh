#!/usr/bin/env bash
# fix10 — matrix v3. Two real bugs found by reading v2's own output.
#
# BUG A — render target slot mismatch.
#   m3clean2 built ONE bind-render-target command list PER framebuffer
#   (g_fbCmd[FB_NUM]) and submitted g_fbCmd[slot]. Matrix v2 collapsed that to a
#   single g_bindFb that always binds fb[0], while dkQueueAcquireImage alternates
#   between slots 0 and 1. So half the presented frames showed framebuffer 1,
#   which was never rendered into — that is the noise-block corruption visible
#   in the photo of the real screen while the in-game capture (one clean slot)
#   looked fine.
#
# BUG B — no triangles even in cell 0.
#   Cell 0 is byte-identical in configuration to the verified m3clean2, so the
#   difference must be in the recording. Matrix v2 bound a uniform buffer to
#   Vertex and Fragment for every cell; the hand-written shaders declare no UBO
#   at all and m3clean2 bound none. v3 binds the UBO ONLY for the cells that
#   actually use the FH1 vertex shader, and reproduces m3clean2's exact
#   recording order for cells 0 and 1.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix10
mkdir -p $OUT

cd /work/m3
mkdir -p build/fix10
for f in tri_vsh tri_fsh; do
  cp build/fix4/$f.dksh build/fix4/${f}_dksh.h build/fix4/$f.dksh.o build/fix10/
done
cp build/fix5/vs.dksh build/fix5/vs_dksh.h build/fix5/vs.dksh.o build/fix10/
cp build/fix5/ps.dksh build/fix5/ps_dksh.h build/fix5/ps.dksh.o build/fix10/

cat > build/fix10/matrix3.cpp << 'EOF'
// ============================================================
//  FH1 SHADER MATRIX v3
//   - per-slot bind-render-target command lists (fixes slot mismatch)
//   - UBO bound only for the cells that use the FH1 vertex shader
//   - cells 0 and 1 reproduce the verified m3clean2 recording exactly
//   - geometry pre-transformed into each cell, so no per-cell viewport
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
#define CMBUF    (512*1024)
#define CODEBUF  (256*1024)
#define VBOBUF   (64*1024)
#define UBOSIZE  4096
#define NCELL    9
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };
struct XeSystemConstants {
    uint32_t flags; uint32_t pad0;
    float ndc_scale[4]; uint32_t pad1; float ndc_offset[4];
    uint8_t rest[UBOSIZE - 0x24];
};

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
static const float kBg[NCELL][3] = {
    {0.14f,0.00f,0.14f},{0.14f,0.14f,0.00f},{0.00f,0.14f,0.14f},
    {0.14f,0.00f,0.00f},{0.00f,0.14f,0.00f},{0.06f,0.06f,0.06f},
    {0.14f,0.07f,0.00f},{0.00f,0.07f,0.14f},{0.00f,0.00f,0.14f},
};
static const float kTri[NCELL][3] = {
    {1.0f,0.45f,0.10f},{1.0f,0.65f,0.10f},{1.0f,0.85f,0.10f},
    {1.0f,0.10f,0.35f},{1.0f,0.30f,0.45f},{1.0f,0.55f,0.65f},
    {0.20f,1.0f,0.20f},{0.35f,1.0f,0.45f},{0.55f,1.0f,0.85f},
};

static const uint32_t CW = 427, CH = 240;
static float kVerts[NCELL * 3 * 4];
static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

static DkImage  g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM];      // one PER SLOT (the v2 bug)
static DkCmdList g_matrixCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
static DkShader s_handV, s_handF, s_fh1V, s_fh1F;
static uint8_t s_ctrl[4][4096];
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
        uint32_t x0 = (uint32_t)(i%3)*CW, y0 = (uint32_t)(i/3)*CH;
        uint32_t w = (i%3==2) ? (FB_W-x0) : CW, h = CH;
        float* d = &kVerts[i*12];
        d[0]=px2ndcX(x0+w*0.50f); d[1]=px2ndcY(y0+h*0.14f); d[2]=0; d[3]=1;
        d[4]=px2ndcX(x0+w*0.14f); d[5]=px2ndcY(y0+h*0.86f); d[6]=0; d[7]=1;
        d[8]=px2ndcX(x0+w*0.86f); d[9]=px2ndcY(y0+h*0.86f); d[10]=0; d[11]=1;
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("mx3: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("mx3: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("mx3: no mem\n"); return 1; }

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_handV, tri_vsh_dksh, tri_vsh_dksh_size, 0);
    ok &= loadDksh(&s_handF, tri_fsh_dksh, tri_fsh_dksh_size, 1);
    ok &= loadDksh(&s_fh1V,  vs_dksh,    vs_dksh_size,    2);
    ok &= loadDksh(&s_fh1F,  ps_dksh,    ps_dksh_size,    3);
    if (!ok) { OUT("mx3: dksh fail\n"); return 1; }

    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    // per-slot bind lists (the v2 bug)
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
    if (!g_sc) { OUT("mx3: no sc\n"); return 1; }

    DkViewport vp;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    dkCmdBufSetViewports(g_cb, 0, &vp, 1);

    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufBindRasterizerState(g_cb, &rs);
    dkCmdBufBindColorState(g_cb, &cs);
    dkCmdBufBindColorWriteState(g_cb, &cws);

    DkBufExtents vboExt; vboExt.addr = dkMemBlockGetGpuAddr(g_vboMem); vboExt.size = sizeof(kVerts);
    DkVtxBufferState vbs; vbs.stride=16; vbs.divisor=0;
    DkVtxAttribState vas; memset(&vas,0,sizeof(vas));
    vas.bufferId=0; vas.offset=0; vas.size=DkVtxAttribSize_4x32; vas.type=DkVtxAttribType_Float;
    vas.isFixed=0; vas.isBgra=0;

    for (int i = 0; i < NCELL; i++) {
        const CellCfg& c = kCfg[i];
        uint32_t cx=(uint32_t)(i%3)*CW, cy=(uint32_t)(i/3)*CH;
        uint32_t cw=(i%3==2)?(FB_W-cx):CW;

        DkScissor sr; sr.x=cx; sr.y=cy; sr.width=cw; sr.height=CH;
        dkCmdBufSetScissors(g_cb, 0, &sr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, kBg[i][0], kBg[i][1], kBg[i][2], 1.0f);

        // UBO ONLY for the FH1 vertex shader (m3clean2 bound none)
        if (c.vs == V_FH1) {
            static XeSystemConstants xsc;
            memset(&xsc, 0, sizeof(xsc));
            xsc.flags = c.flags;
            xsc.ndc_scale[0]=xsc.ndc_scale[1]=xsc.ndc_scale[2]=c.scale;
            xsc.ndc_offset[0]=xsc.ndc_offset[1]=xsc.ndc_offset[2]=0.0f;
            memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
            dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);
            DkBufExtents ue; ue.addr=dkMemBlockGetGpuAddr(g_uboMem); ue.size=UBOSIZE;
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex, 0, &ue, 1);
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &ue, 1);
        }

        if (c.attr == A_3X32_S12) {
            DkVtxBufferState s12; s12.stride=12; s12.divisor=0;
            dkCmdBufBindVtxBuffers(g_cb, 0, &vboExt, 1);
            dkCmdBufBindVtxBufferState(g_cb, &s12, 1);
            DkVtxAttribState a3; memset(&a3,0,sizeof(a3));
            a3.bufferId=0; a3.offset=0; a3.size=DkVtxAttribSize_3x32; a3.type=DkVtxAttribType_Float;
            dkCmdBufBindVtxAttribState(g_cb, &a3, 1);
        } else if (c.attr == A_4X32_S16) {
            dkCmdBufBindVtxBuffers(g_cb, 0, &vboExt, 1);
            dkCmdBufBindVtxBufferState(g_cb, &vbs, 1);
            dkCmdBufBindVtxAttribState(g_cb, &vas, 1);
        }

        DkShader const* sh[2];
        sh[0] = (c.vs==V_FH1) ? &s_fh1V : &s_handV;
        sh[1] = (c.fs==F_FH1) ? &s_fh1F : &s_handF;
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, (uint32_t)(i*3), 0);
    }
    g_matrixCmd = dkCmdBufFinishList(g_cb);
    OUT("mx3: matrix rendering\n");

    while (appletMainLoop()) {
        int s = dkQueueAcquireImage(g_q, g_sc);
        if (s < 0) continue;
        dkQueueSubmitCommands(g_q, g_fbCmd[s]);     // correct slot this time
        dkQueueSubmitCommands(g_q, g_matrixCmd);
        dkQueuePresentImage(g_q, g_sc, s);
        dkQueueFlush(g_q);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix10 -c build/fix10/matrix3.cpp -o build/fix10/matrix3.o 2>$OUT/mx3.err
if [ -f build/fix10/matrix3.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=matrix3 -Wl,-z,nopack-relative-relocs \
      build/fix10/matrix3.o build/fix10/*.dksh.o -ldeko3d -lnx -o $OUT/matrix3.elf
  echo "  matrix3.elf: $(stat -c%s $OUT/matrix3.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/matrix3.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 matrix v3" "FH1" "0.1.0" $OUT/mx3.nacp --titleid=0x0100000000011000
  elf2nro $OUT/matrix3.elf $OUT/m3-matrix3.nro --nacp=$OUT/mx3.nacp
  echo "  m3-matrix3 built: $(stat -c%s $OUT/m3-matrix3.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/mx3.err
fi
