#!/usr/bin/env bash
# fix7 — two experiments, both narrowing down a confirmed-open question.
#
#   p8 : p6 (PROVEN working, full harness log on screen) + padInitializeDefault
#        called ONCE, then consoleUpdate in the loop. p7 proved that polling the
#        pad goes black, but p5 also crashed, so "padInitializeDefault alone" has
#        never actually been run without a padUpdate behind it.
#
#   m3fh1vs : PROVEN m3clean2 pipeline + REAL FH1 Bentley_paint VERTEX shader
#        + a hand-written pass-through FRAGMENT shader + a real vertex buffer.
#        m3clean2 (hand VS + hand PS) renders an orange triangle, so the pipeline,
#        the vertex buffer path and the DKSH loader are all fine. m3-fh1-vbo
#        (FH1 VS + FH1 PS + vbo) shows only the blue clear. The remaining
#        difference is the FRAGMENT shader: FH1's DropShadow.03 is a real pixel
#        shader that needs XeFetchConstants / XeBoolLoopConstants / textures that
#        we do not bind, so it emits nothing. Swapping only the PS isolates the
#        vertex stage: if the triangle appears, the Xenos VS executes correctly
#        on Switch deko3d and the gap is purely the PS's missing inputs.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix7
mkdir -p $OUT

# ============================ p8 ============================
cd /work/sp/host
mkdir -p build/fix7
cp build/fix6/p6.c build/fix7/p8.c
python3 - <<'PY'
p = '/work/sp/host/build/fix7/p8.c'
s = open(p).read()
s = s.replace('    init_sockets();',
'''    init_sockets();

    // p8: initialise the pad ONCE and never poll it. p7 (padInitializeDefault +
    // padUpdate) went black, but p5 also had a padUpdate behind it, so pad
    // init alone was never actually isolated.
    padInitializeDefault(&g_pad);
    printf("[pinyon-host] pad initialized (not polling it)\\n");
    consoleUpdate(nullptr);''')
open(p,'w').write(s)
print('  padInitializeDefault injected:', 'padInitializeDefault' in s)
PY
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=p8 -Wl,-z,nopack-relative-relocs \
    build/fix7/p8.c -lnx -o $OUT/p8.elf
nacptool --create "p8 padinit only" "FH1" "0.1.0" $OUT/p8.nacp --titleid=0x0100000000010801
elf2nro $OUT/p8.elf $OUT/p8-padinit-only.nro --nacp=$OUT/p8.nacp
echo "  p8 built: $(stat -c%s $OUT/p8-padinit-only.nro) B"

# ============================ m3fh1vs ============================
cd /work/m3
mkdir -p build/fix7
cp build/fix5/vs.dksh build/fix5/vs_dksh.h build/fix5/vs.dksh.o build/fix7/
cp build/fix4/tri_fsh.dksh build/fix4/tri_fsh_dksh.h build/fix4/tri_fsh.dksh.o build/fix7/

cat > build/fix7/m3fh1vs.cpp << 'EOF'
// PROVEN m3clean2 pipeline, with ONE substitution: the FRAGMENT shader is the
// hand-written pass-through instead of FH1's DropShadow.03.
// Everything else (DKSH control-section parsing, vertex buffer, XeSystemConstants
// UBO) is identical to m3-fh1-vbo, which showed only the blue clear.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "vs_dksh.h"
#include "tri_fsh_dksh.h"

#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
#define CMBUF (64*1024)
#define CODEBUF (128*1024)
#define VBOBUF (64*1024)
#define UBOSIZE 4096
#define OUT(x) svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader { uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs; };

struct XeSystemConstants {
    uint32_t flags;
    uint32_t pad0;
    float    ndc_scale[4];
    uint32_t pad1;
    float    ndc_offset[4];
    uint8_t  rest[UBOSIZE - 0x24];
};

static const float kVerts[12] = {
     0.0f,  0.7f, 0.0f, 1.0f,
    -0.7f, -0.6f, 0.0f, 1.0f,
     0.7f, -0.6f, 0.0f, 1.0f,
};

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc;
static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem, g_vboMem;
static DkShader g_vert, g_frag;
static uint8_t s_ctrl[2][4096];

static bool loadDksh(DkShader* out, const uint8_t* f, uint32_t n, DkMemBlock cm,
                     uint32_t off, int slot) {
    if (n < sizeof(DkshHeader)) return false;
    DkshHeader h; memcpy(&h, f, sizeof(h));
    if (h.magic != 0x48534B44u) return false;
    if (h.control_sz > sizeof(s_ctrl[0])) return false;
    if (h.control_sz + h.code_sz > n) return false;
    memcpy(s_ctrl[slot], f, h.control_sz);
    memcpy((uint8_t*)dkMemBlockGetCpuAddr(cm) + off, f + h.control_sz, h.code_sz);
    dkMemBlockFlushCpuCache(cm, off, h.code_sz);
    DkShaderMaker sm; dkShaderMakerDefaults(&sm, cm, off);
    sm.control = s_ctrl[slot];
    sm.programId = 0;
    dkShaderInitialize(out, &sm);
    return true;
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("vs: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("vs: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem||!g_vboMem) { OUT("vs: no mem\n"); return 1; }

    uint32_t vOff = 0;
    uint32_t fOff = (vs_dksh_size + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    if (!loadDksh(&g_vert, vs_dksh, vs_dksh_size, g_codeMem, vOff, 0)) { OUT("vs: fh1 vs fail\n"); return 1; }
    if (!loadDksh(&g_frag, tri_fsh_dksh, tri_fsh_dksh_size, g_codeMem, fOff, 1)) { OUT("vs: fs fail\n"); return 1; }

    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;
    xsc.ndc_scale[0] = xsc.ndc_scale[1] = xsc.ndc_scale[2] = 1.0f;
    xsc.ndc_offset[0] = xsc.ndc_offset[1] = xsc.ndc_offset[2] = 0.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);
    memcpy(dkMemBlockGetCpuAddr(g_vboMem), kVerts, sizeof(kVerts));
    dkMemBlockFlushCpuCache(g_vboMem, 0, sizeof(kVerts));
    OUT("vs: fh1 vertex + hand fragment ready\n");

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm); dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb,&v,NULL); g_fbCmd[i]=dkCmdBufFinishList(g_cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,g_dev,nwindowGetDefault(),arr,FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("vs: no sc\n"); return 1; }

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2]={&g_vert,&g_frag};
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb,0,&vp,1);
    dkCmdBufSetScissors(g_cb,0,&sr,1);
    dkCmdBufClearColorFloat(g_cb,0,DkColorMask_RGBA,0.02f,0.03f,0.10f,1.0f);

    DkBufExtents uboExt; uboExt.addr = dkMemBlockGetGpuAddr(g_uboMem); uboExt.size = UBOSIZE;
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex,   0, &uboExt, 1);
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &uboExt, 1);

    DkBufExtents vboExt; vboExt.addr = dkMemBlockGetGpuAddr(g_vboMem); vboExt.size = sizeof(kVerts);
    dkCmdBufBindVtxBuffers(g_cb, 0, &vboExt, 1);
    DkVtxBufferState vbs; vbs.stride = 16; vbs.divisor = 0;
    dkCmdBufBindVtxBufferState(g_cb, &vbs, 1);
    DkVtxAttribState vas;
    vas.bufferId = 0; vas.offset = 0;
    vas.size      = DkVtxAttribSize_4x32;
    vas.type      = DkVtxAttribType_Float;
    vas.isFixed   = 0; vas.isBgra = 0;
    dkCmdBufBindVtxAttribState(g_cb, &vas, 1);

    dkCmdBufBindShaders(g_cb,DkStageFlag_GraphicsMask,sh,2);
    dkCmdBufBindRasterizerState(g_cb,&rs);
    dkCmdBufBindColorState(g_cb,&cs);
    dkCmdBufBindColorWriteState(g_cb,&cws);
    dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    g_renderCmd=dkCmdBufFinishList(g_cb);
    OUT("vs: rendering\n");

    while (appletMainLoop()) {
        int s=dkQueueAcquireImage(g_q,g_sc);
        if (s<0) continue;
        dkQueueSubmitCommands(g_q,g_fbCmd[s]);
        dkQueueSubmitCommands(g_q,g_renderCmd);
        dkQueuePresentImage(g_q,g_sc,s);
        dkQueueFlush(g_q);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -Ibuild/fix7 -c build/fix7/m3fh1vs.cpp -o build/fix7/m3fh1vs.o 2>$OUT/vs.err
if [ -f build/fix7/m3fh1vs.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=fh1vs -Wl,-z,nopack-relative-relocs \
      build/fix7/m3fh1vs.o build/fix7/vs.dksh.o build/fix7/tri_fsh.dksh.o -ldeko3d -lnx -o $OUT/fh1vs.elf
  echo "  fh1vs.elf: $(stat -c%s $OUT/fh1vs.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/fh1vs.elf | grep -cE ' [Tt] dk')"
  nacptool --create "FH1 VS + hand PS" "FH1" "0.1.0" $OUT/vs.nacp --titleid=0x0100000000010802
  elf2nro $OUT/fh1vs.elf $OUT/m3-fh1vs.nro --nacp=$OUT/vs.nacp
  echo "  m3-fh1vs built: $(stat -c%s $OUT/m3-fh1vs.nro) B"
else
  echo "  COMPILE FAILED:"; head -20 $OUT/vs.err
fi

# ============================ promote p6 as the real pinyon_host ==============
cd /work/sp/host
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=pinyon_host -Wl,-z,nopack-relative-relocs \
    build/fix6/p6.c -lnx -o build/pinyon_host.elf
nacptool --create "Pinyon Host" "FH1" "0.1.0" build/pinyon_host.nacp --titleid=0x0100000000001002
elf2nro build/pinyon_host.elf build/pinyon_host.nro --nacp=build/pinyon_host.nacp
echo "  pinyon_host.nro rebuilt from p6: $(stat -c%s build/pinyon_host.nro) B"

echo ""
echo "=============== results ==============="
for f in $OUT/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET'); k=d.find(b'DKSH')
print(f'  $(basename $f)  {len(d)} B  ASET=0x{a:x}  DKSH={\"0x%x\"%k if k>=0 else \"-\"}')"
done
