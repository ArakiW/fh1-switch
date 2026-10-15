#!/bin/bash
# fix24 — probe ladder. Answers two questions with 5 NROs, one SD copy.
#
# Q1  Is the fragment stage actually running, or is every triangle black
#     because both fh1_demo's grad_fsh and ladder's tri_fsh are pure
#     pass-throughs reading an `inColor` varying that fh1_vs_noubo never
#     writes?  -> S0 uses gl_FragCoord, which cannot fail that way.
#     -> S1 re-runs the exact fh1-demo configuration (grad_fsh) so we can
#        settle whether "nine green gradient triangles" was ever real.
#
# Q2  Does the uniform round trip work at all?  -> S2/S3 are a single
#     variable pair. The probe vertex shader multiplies the position by a
#     scalar that ONLY exists in the UBO. Bound  -> triangles appear.
#     Not bound -> everything collapses to one point -> nothing at all.
#     Binary answer, no ambiguity.
#
# Carried over from the R0 fix (proven on hardware): NCELL=4 tiles 2x2, an
# unconditional full-screen clear, dkCmdBufBindVtxBuffers +
# dkCmdBufBindVtxBufferState present, and dkMemBlockFlushCpuCache after
# every CPU upload.
set -e
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

OUT=/work/sp/hello-switch/build/probe
REFRAG=/work/build/refrag
mkdir -p "$OUT"
cd "$OUT"

REAL_FS_GLSL="$REFRAG/glsl/Cars/shaders_splitscreen_v16.296.ps_ps_3_0.ucode.frag.glsl"
for f in /work/build/fix15/fh1_vs_noubo.dksh "$REAL_FS_GLSL"; do
  [ -f "$f" ] || { echo "missing input: $f"; exit 1; }
done

# --- shaders -------------------------------------------------------------
# probe_fsh: colour purely from gl_FragCoord. No varying, so it cannot
# degenerate to black if the vertex stage writes nothing.
cat > probe_fsh.glsl << 'GLSL'
#version 460
layout(location = 0) out vec4 outColor;
void main() {
    // cell-local coordinates (2x2 grid of 640x360 cells)
    vec2 p = vec2(gl_FragCoord.x - 640.0 * floor(gl_FragCoord.x / 640.0),
                  gl_FragCoord.y - 360.0 * floor(gl_FragCoord.y / 360.0));
    vec2 uv = p / vec2(640.0, 360.0);
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    vec3 c = mix(vec3(0.0, 0.95, 0.25), vec3(0.0, 0.25, 0.95), uv.y);
    // yellow frame around each cell so the 2x2 tiling is unmistakable
    outColor = vec4(mix(vec3(1.0, 0.85, 0.0), c, step(0.006, edge)), 1.0);
}
GLSL

# grad_fsh: byte-identical to the fh1-demo fragment stage, kept only so
# S1 can settle whether the old result was ever a gradient.
cp /work/build/final/grad_fsh.glsl grad_fsh.glsl

# ubo_probe_vsh: the ONLY source of scale is the uniform buffer.
cat > ubo_probe_vsh.glsl << 'GLSL'
#version 460
layout(location = 0) in vec4 inPosition;
layout(std140, binding = 0) uniform Probe {
    vec4 scaleOffset;   // .x = scale, .y = horizontal nudge
};
void main() {
    gl_Position = vec4(inPosition.xy * scaleOffset.x
                     + vec2(scaleOffset.y * 0.2, 0.0), 0.0, 1.0);
}
GLSL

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

uam -s frag -o probe_fsh.dksh probe_fsh.glsl     && echo "probe_fsh.dksh  $(stat -c%s probe_fsh.dksh) B"
uam -s frag -o grad_fsh.dksh  grad_fsh.glsl      && echo "grad_fsh.dksh   $(stat -c%s grad_fsh.dksh) B"
uam -s frag -o real_fsh.dksh  real_fsh.glsl      && echo "real_fsh.dksh   $(stat -c%s real_fsh.dksh) B"
uam -s vert -o probe_vsh.dksh ubo_probe_vsh.glsl && echo "probe_vsh.dksh  $(stat -c%s probe_vsh.dksh) B"

for n in probe_fsh grad_fsh real_fsh probe_vsh; do
  /opt/devkitpro/tools/bin/bin2s -a 8 -H ${n}_dksh.h $n.dksh > $n.s
  aarch64-none-elf-gcc -x assembler-with-cpp -c $n.s -o $n.o
done
cp /work/build/fix15/fh1_vs_noubo.dksh fhv.dksh
/opt/devkitpro/tools/bin/bin2s -a 8 -H fhv_dksh.h fhv.dksh > fhv.s
aarch64-none-elf-gcc -x assembler-with-cpp -c fhv.s -o fhv.o
echo "embedded all"

# --- one source, five configurations -------------------------------------
#  0  real FH1 VS  + gl_FragCoord fragment      (is the FS alive at all?)
#  1  real FH1 VS  + fh1-demo's grad_fsh        (was the old result a gradient?)
#  2  UBO probe VS + gl_FragCoord fragment, UBO NOT bound   -> control
#  3  UBO probe VS + gl_FragCoord fragment, UBO bound       -> the answer
#  4  UBO probe VS + real FH1 fragment, all five slots bound
cat > probe.cpp << 'EOF'
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fhv_dksh.h"
#include "probe_fsh_dksh.h"
#include "grad_fsh_dksh.h"
#include "real_fsh_dksh.h"
#include "probe_vsh_dksh.h"

#ifndef PROBE
#define PROBE 0
#endif

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define NCELL    4
#define CW       640
#define CH       360
#define CODEBUF  (64*1024)
#define CMBUF    (128*1024)
#define VBOBUF   (64*1024)
#define UNIMEM   (16*1024)
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

// Layout matches the FH1 block set: slot 0 is the first 544 bytes.
// For the probe shader only scaleOffset (bytes 0..15) is read.
struct UniformImage {
    uint8_t system[544]; uint8_t _p0[224];
    uint8_t floats[4096];
    uint8_t bools[160];   uint8_t _p2[96];
    uint8_t fetch[768];
    uint8_t shared[2048];
    uint8_t _p4[16];
};
static_assert(sizeof(UniformImage) <= UNIMEM, "image fits in the memblock");
#define UNIBIND  UNIMEM

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_vboMem, g_uboMem;
static DkShader s_fhV, s_probeV, s_probeF, s_gradF, s_realF;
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
    if (!g_dev) { OUT("probe: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("probe: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_vboMem) { OUT("probe: no mem\n"); return 1; }

    uint8_t* base = (uint8_t*)dkMemBlockGetCpuAddr(g_codeMem);
    uint32_t off = 0;

    // upload + init one shader at a time, keeping track of the offset
    {
        uint32_t n = fhv_dksh_size;
        memcpy(base + off, fhv_dksh, n);
        uint32_t o_fhv = off;
        off = (off + n + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);

        n = probe_vsh_dksh_size;
        memcpy(base + off, probe_vsh_dksh, n);
        uint32_t o_pv = off;
        off = (off + n + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);

        n = probe_fsh_dksh_size;
        memcpy(base + off, probe_fsh_dksh, n);
        uint32_t o_pf = off;
        off = (off + n + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);

        n = grad_fsh_dksh_size;
        memcpy(base + off, grad_fsh_dksh, n);
        uint32_t o_gf = off;
        off = (off + n + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);

        n = real_fsh_dksh_size;
        memcpy(base + off, real_fsh_dksh, n);
        uint32_t o_rf = off;
        off = (off + n + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);

        dkMemBlockFlushCpuCache(g_codeMem, 0, off);

        DkShaderMaker m;
        dkShaderMakerDefaults(&m, g_codeMem, o_fhv); dkShaderInitialize(&s_fhV,   &m);
        dkShaderMakerDefaults(&m, g_codeMem, o_pv);  dkShaderInitialize(&s_probeV,&m);
        dkShaderMakerDefaults(&m, g_codeMem, o_pf);  dkShaderInitialize(&s_probeF,&m);
        dkShaderMakerDefaults(&m, g_codeMem, o_gf);  dkShaderInitialize(&s_gradF, &m);
        dkShaderMakerDefaults(&m, g_codeMem, o_rf);  dkShaderInitialize(&s_realF, &m);
    }

    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));

    DkCmdBufMaker cbm; dkCmdBufMakerDefaults(&cbm, g_dev);
    g_cb = dkCmdBufCreate(&cbm);
    dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++) {
        dkImageInitialize(&g_fb[i], &lay, g_fbMem, i*stride);
        arr[i] = &g_fb[i];
        DkImageView v; dkImageViewDefaults(&v, &g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb, &v, NULL);
        DkViewport fvp; fvp.x=0; fvp.y=0; fvp.width=(float)FB_W; fvp.height=(float)FB_H; fvp.near=0; fvp.far=1;
        DkScissor fsr; fsr.x=0; fsr.y=0; fsr.width=FB_W; fsr.height=FB_H;
        dkCmdBufSetViewports(g_cb, 0, &fvp, 1);
        dkCmdBufSetScissors(g_cb, 0, &fsr, 1);
        dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, 0.02f, 0.03f, 0.09f, 1.0f);
        g_fbCmd[i] = dkCmdBufFinishList(g_cb);
    }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, g_dev, nwindowGetDefault(), arr, FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("probe: no swapchain\n"); return 1; }

    // The uniform buffer only exists for the probes (S2..S4).
    DkGpuAddr uboAddr = 0;
    static UniformImage U;
    if (PROBE >= 2) {
        DkMemBlockMaker mu; dkMemBlockMakerDefaults(&mu, g_dev, UNIMEM);
        mu.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
        g_uboMem = dkMemBlockCreate(&mu);
        if (!g_uboMem) { OUT("probe: no ubo memblock\n"); return 1; }
        uboAddr = dkMemBlockGetGpuAddr(g_uboMem);
        memset(&U, 0, sizeof(U));
        // the probe vertex shader multiplies by .x and nudges by .y
        ((float*)U.system)[0] = 1.0f;
        ((float*)U.system)[1] = 0.0f;
        ((float*)U.system)[2] = 0.0f;
        ((float*)U.system)[3] = 0.0f;
        // also give the real FH1 fragment something in XeSystemConstants
        float* sc = (float*)(U.system + 136);
        float* of = (float*)(U.system + 156);
        sc[0] = sc[1] = sc[2] = 1.0f;
        of[0] = of[1] = of[2] = 0.0f;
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
        sh[0] = (PROBE >= 2) ? &s_probeV : &s_fhV;
        if      (PROBE == 1) sh[1] = &s_gradF;
        else if (PROBE == 4) sh[1] = &s_realF;
        else                 sh[1] = &s_probeF;

        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufBindRasterizerState(g_cb, &rs);
        dkCmdBufBindColorState(g_cb, &cs);
        dkCmdBufBindColorWriteState(g_cb, &cws);
        dkCmdBufBindVtxBuffers(g_cb, 0, &vbe, 1);
        dkCmdBufBindVtxBufferState(g_cb, &vb, 1);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        if (PROBE == 3) {
            dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex, 0, uboAddr, UNIBIND);
            dkCmdBufBarrier(g_cb, DkBarrier_None, DkInvalidateFlags_Descriptors);
        } else if (PROBE == 4) {
            for (uint32_t slot = 0; slot < 5; slot++) {
                dkCmdBufBindUniformBuffer(g_cb, DkStage_Vertex,   slot, uboAddr, UNIBIND);
                dkCmdBufBindUniformBuffer(g_cb, DkStage_Fragment, slot, uboAddr, UNIBIND);
            }
            dkCmdBufBarrier(g_cb, DkBarrier_None, DkInvalidateFlags_Descriptors);
        }
        if (PROBE >= 2)
            dkCmdBufPushConstants(g_cb, uboAddr, UNIBIND, 0, sizeof(U), &U);

        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("probe: armed\n");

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
for P in 0 1 2 3 4; do
  case $P in
    0) NAME="S0-fsfh"    ;;
    1) NAME="S1-gradfh"  ;;
    2) NAME="S2-ubonobind" ;;
    3) NAME="S3-ubobind"   ;;
    4) NAME="S4-realfrag"  ;;
  esac
  aarch64-none-elf-gcc \
    -specs=$DEVKITPRO/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall -isystem $DEVKITPRO/libnx/include \
    -DPROBE=$P -c "$OUT/probe.cpp" -o "$OUT/probe$P.o" 2>"$OUT/err$P.log"
  if [ ! -f "$OUT/probe$P.o" ]; then
    echo "COMPILE FAIL P=$P"; cat "$OUT/err$P.log"; exit 1
  fi
  if [ -s "$OUT/err$P.log" ]; then echo "  warnings P=$P:"; cat "$OUT/err$P.log"; fi
  aarch64-none-elf-gcc \
    -specs=$DEVKITPRO/libnx/switch.specs \
    -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -O2 -Wall -isystem $DEVKITPRO/libnx/include \
    -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib \
    -Wl,--nx-module-name=$NAME -Wl,-z,nopack-relative-relocs \
    "$OUT/probe$P.o" "$OUT/fhv.o" "$OUT/probe_vsh.o" "$OUT/probe_fsh.o" \
    "$OUT/grad_fsh.o" "$OUT/real_fsh.o" \
    -ldeko3d -lnx -o "$OUT/$NAME.elf"
  nacptool --create "$NAME" "FH1" "0.1.0" "$OUT/$NAME.nacp" --titleid=0x01000000000$((8000+P))
  elf2nro "$OUT/$NAME.elf" "$OUT/$NAME.nro" --nacp="$OUT/$NAME.nacp"
  echo "built $NAME.nro  $(stat -c%s "$OUT/$NAME.nro") B  heap=$(aarch64-none-elf-nm "$OUT/$NAME.elf" | grep -E ' __nx_heap_size' | awk '{print $2}')"
done

echo ""
ls -l "$OUT"/S*.nro
