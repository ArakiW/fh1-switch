#!/usr/bin/env bash
# fix15 — isolate the UBO binding.
#
# State: the FH1 vertex shader is now correct (UAM accepted the added
# `layout(location=0) in vec4 inPosition`; the DKSH control section's input
# count went 5 -> 7, i.e. four new component slots). It still draws nothing, so
# the remaining variable is the XeSystemConstants UBO binding.
#
# One 4x2 grid, all cells using the PATCHED FH1 vertex shader + a hand-written
# pass-through fragment shader. The only axis that varies is the UBO:
#   top row    -> UBO bound at binding 0 (Vertex + Fragment)
#   bottom row -> NO UBO bound, and the GLSL variant reads ndc_scale /
#                ndc_offset from a compile-time constant instead
# If the bottom row draws and the top row does not, the UBO bind is the problem.
# If neither draws, the problem is upstream of both.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix15
mkdir -p $OUT

cd /work
mkdir -p build/fix15
cp build/fix13/fh1_vs_fixed.dksh build/fix13/fh1_vs_fixed_dksh.h build/fix13/fh1_vs_fixed.dksh.o build/fix15/
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix15/

# --- build a NO-UBO variant of the FH1 vertex shader ---
python3 - <<'PY'
import re
s = open('/work/build/fix13/fh1_vs_fixed.glsl').read()

# Remove the XeSystemConstants block entirely and feed the transform from
# compile-time constants instead. The rest of the shader body is untouched.
s = re.sub(r'layout\(binding = 0, std140\) uniform XeSystemConstants \{.*?\} xe_uniform_system_constants;\n',
           '', s, flags=re.S)
# The two other uniform blocks and the SSBO are unused by main(); drop them too
# so the compiled shader has no resource bindings at all.
s = re.sub(r'layout\(binding = 3, std140\) uniform XeBoolLoopConstants \{.*?\} xe_uniform_bool_loop_constants;\n',
           '', s, flags=re.S)
s = re.sub(r'layout\(binding = 4, std140\) uniform XeFetchConstants \{.*?\} xe_uniform_fetch_constants;\n',
           '', s, flags=re.S)
s = re.sub(r'layout\(binding = 0, std430\) readonly buffer XeSharedMemory \{.*?\} xe_shared_memory;\n',
           '', s, flags=re.S)
# the dead loop body references bool_loop_constants; drop the whole loop
s = re.sub(r'    SPIRV_CROSS_LOOP\n    for \(;;\)\n    \{.*?\n    \}\n', '', s, flags=re.S)
# constants
s = s.replace('xe_uniform_system_constants.flags',
              '0u /* flags, no UBO */')
s = s.replace('xe_uniform_system_constants.ndc_scale',
              'vec3(1.0, 1.0, 1.0) /* ndc_scale, no UBO */')
s = s.replace('xe_uniform_system_constants.ndc_offset',
              'vec3(0.0, 0.0, 0.0) /* ndc_offset, no UBO */')
open('/work/build/fix15/fh1_vs_noubo.glsl','w').write(s)
left = [t for t in ('xe_uniform_system_constants','xe_uniform_bool_loop_constants',
                    'xe_uniform_fetch_constants','xe_shared_memory') if t in s]
print('  no-ubo variant: leftover uniform refs =', left if left else 'none')
print('  inPosition declared:', 'in vec4 inPosition' in s)
PY

if uam -s vert -o build/fix15/fh1_vs_noubo.dksh build/fix15/fh1_vs_noubo.glsl; then
  echo "  UAM OK: $(stat -c%s build/fix15/fh1_vs_noubo.dksh) B"
  ( cd build/fix15 && \
    /opt/devkitpro/tools/bin/bin2s -a 8 -H fh1_vs_noubo_dksh.h fh1_vs_noubo.dksh > nb.s && \
    aarch64-none-elf-gcc -x assembler-with-cpp -c nb.s -o fh1_vs_noubo.dksh.o )
  echo "  bin2o ok"
else
  echo "  UAM FAILED:"; grep -n error build/fix15/fh1_vs_noubo.glsl | head -5
  head -20 build/fix15/fh1_vs_noubo.glsl
  exit 1
fi

cat > build/fix15/ubotest.cpp << 'EOF'
// UBO isolation test. All cells: PATCHED FH1 vertex shader + hand fragment.
// Top row: UBO bound. Bottom row: no UBO bound, and the vertex shader variant
// gets ndc_scale/ndc_offset from compile-time constants.
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_vs_fixed_dksh.h"
#include "fh1_vs_noubo_dksh.h"
#include "tri_fsh_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (256*1024)
#define CODEBUF  (256*1024)
#define VBOBUF   (64*1024)
#define UBOSIZE  4096
#define NCELL    8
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
static_assert(sizeof(XeSystemConstants) == UBOSIZE, "padded");

// cells 0-3: UBO variant, cells 4-7: no-UBO variant
// within each row, the vertex attribute format varies
struct CellCfg { int useUbo; int attr; };
static const CellCfg kCfg[NCELL] = {
    /*0*/ { 1, 0 }, /*1*/ { 1, 1 }, /*2*/ { 1, 2 }, /*3*/ { 1, 3 },
    /*4*/ { 0, 0 }, /*5*/ { 0, 1 }, /*6*/ { 0, 2 }, /*7*/ { 0, 3 },
};
static const float kBg[NCELL][3] = {
    {0.14f,0.00f,0.14f},{0.14f,0.14f,0.00f},{0.00f,0.14f,0.14f},{0.14f,0.00f,0.00f},
    {0.00f,0.14f,0.00f},{0.06f,0.06f,0.06f},{0.14f,0.07f,0.00f},{0.00f,0.07f,0.14f},
};
// attr: 0 = 4x32 f32 s16, 1 = 3x32 f32 s12, 2 = 4x16 snorm s8, 3 = 2x32 f32 s8

static const uint32_t CW = 320, CH = 360;
static float kVertsF[NCELL*3*4];
static short kVertsS[NCELL*3*4];
static float px2ndcX(float p){ return (p/(float)FB_W)*2.0f - 1.0f; }
static float px2ndcY(float p){ return 1.0f - (p/(float)FB_H)*2.0f; }

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_cellCmd[NCELL];
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc; static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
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
        uint32_t x0=(uint32_t)(i%4)*CW, y0=(uint32_t)(i/4)*CH;
        float* d = &kVertsF[i*12];
        d[0]=px2ndcX(x0+CW*0.50f); d[1]=px2ndcY(y0+CH*0.16f); d[2]=0; d[3]=1;
        d[4]=px2ndcX(x0+CW*0.16f); d[5]=px2ndcY(y0+CH*0.84f); d[6]=0; d[7]=1;
        d[8]=px2ndcX(x0+CW*0.84f); d[9]=px2ndcY(y0+CH*0.84f); d[10]=0; d[11]=1;
        short* s = &kVertsS[i*12];
        for (int k = 0; k < 12; k++) s[k] = (short)(kVertsF[i*12+k] * 32767.0f);
    }

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("ub: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("ub: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("ub: no mem\n"); return 1; }

    g_nextOff = 0;
    bool ok = true;
    ok &= loadDksh(&s_vsU, fh1_vs_fixed_dksh, fh1_vs_fixed_dksh_size, 0);
    ok &= loadDksh(&s_vsN, fh1_vs_noubo_dksh,  fh1_vs_noubo_dksh_size,  1);
    ok &= loadDksh(&s_fs,  tri_fsh_dksh,       tri_fsh_dksh_size,       2);
    if (!ok) { OUT("ub: dksh fail\n"); return 1; }

    void* vcpu = dkMemBlockGetCpuAddr(g_vboMem);
    memcpy(vcpu, kVertsF, sizeof(kVertsF));
    memcpy((uint8_t*)vcpu + sizeof(kVertsF), kVertsS, sizeof(kVertsS));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVertsF) + sizeof(kVertsS));

    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;
    xsc.ndc_scale[0]=xsc.ndc_scale[1]=xsc.ndc_scale[2]=1.0f;
    xsc.ndc_offset[0]=xsc.ndc_offset[1]=xsc.ndc_offset[2]=0.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);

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
    if (!g_sc) { OUT("ub: no sc\n"); return 1; }

    for (int i = 0; i < NCELL; i++) {
        const CellCfg& c = kCfg[i];
        uint32_t cx=(uint32_t)(i%4)*CW, cy=(uint32_t)(i/4)*CH;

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

        if (c.useUbo) {
            DkBufExtents ue; ue.addr=dkMemBlockGetGpuAddr(g_uboMem); ue.size=UBOSIZE;
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex, 0, &ue, 1);
            dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &ue, 1);
        }

        DkBufExtents vbe; vbe.addr = dkMemBlockGetGpuAddr(g_vboMem);
        vbe.size = sizeof(kVertsF) + sizeof(kVertsS);
        if (c.attr == 2) vbe.addr += sizeof(kVertsF);
        DkVtxAttribState va; memset(&va, 0, sizeof(va));
        va.bufferId = 0;
        DkVtxBufferState vb; vb.divisor = 0;
        switch (c.attr) {
            case 0: vb.stride=16; va.size=DkVtxAttribSize_4x32; va.type=DkVtxAttribType_Float;
                    va.offset=(uint32_t)(i*12*4); break;
            case 1: vb.stride=12; va.size=DkVtxAttribSize_3x32; va.type=DkVtxAttribType_Float;
                    va.offset=(uint32_t)(i*12*4); break;
            case 2: vb.stride=8;  va.size=DkVtxAttribSize_4x16; va.type=DkVtxAttribType_Snorm;
                    va.isFixed=1; va.offset=(uint32_t)(i*12*2); break;
            case 3: vb.stride=8;  va.size=DkVtxAttribSize_2x32; va.type=DkVtxAttribType_Float;
                    va.offset=(uint32_t)(i*12*4); break;
        }
        va.isBgra = 0;
        dkCmdBufBindVtxBuffers(g_cb, 0, &vbe, 1);
        dkCmdBufBindVtxBufferState(g_cb, &vb, 1);
        dkCmdBufBindVtxAttribState(g_cb, &va, 1);

        DkShader const* sh[2] = { c.useUbo ? &s_vsU : &s_vsN, &s_fs };
        dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
        dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
        g_cellCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("ub: cells built\n");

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
    -Ibuild/fix15 -c build/fix15/ubotest.cpp -o build/fix15/ubotest.o 2>$OUT/ub.err
if [ -f build/fix15/ubotest.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Ibuild/fix15 \
      -Wl,--nx-module-name=ubotest -Wl,-z,nopack-relative-relocs \
      build/fix15/ubotest.o build/fix15/fh1_vs_fixed.dksh.o build/fix15/fh1_vs_noubo.dksh.o build/fix15/tri_fsh.dksh.o \
      -ldeko3d -lnx -o $OUT/ubotest.elf
  echo "  ubotest.elf: $(stat -c%s $OUT/ubotest.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/ubotest.elf | grep -cE ' [Tt] dk')"
  nacptool --create "UBO isolation" "FH1" "0.1.0" $OUT/ub.nacp --titleid=0x0100000000011500
  elf2nro $OUT/ubotest.elf $OUT/m3-ubotest.nro --nacp=$OUT/ub.nacp
  echo "  m3-ubotest built: $(stat -c%s $OUT/m3-ubotest.nro) B"
else
  echo "  COMPILE FAILED:"; head -25 $OUT/ub.err
fi
