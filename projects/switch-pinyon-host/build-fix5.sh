#!/usr/bin/env bash
# fix5 — three builds, one round:
#   p4 : pinyon_host with consoleUpdate in the loop and NO pad at all.
#        If this shows the log lines, the pad subsystem is the only problem.
#   p5 : same as p4 but with padInitializeDefault() (no padUpdate call).
#        Separates "padInitialize itself faults" from "padUpdate faults".
#   m3fh1: m3clean2 pipeline (proven) + the real FH1 .dksh shaders, now with
#        correct control-section parsing AND a XeSystemConstants UBO bound at
#        binding 0 so the Xenos vertex shader gets real NDC transform inputs.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix5
mkdir -p $OUT

# ======================= p4 / p5 =======================
cd /work/sp/host
mkdir -p build/fix5
for variant in p4 p5; do
  cp build/fix3/main.c build/fix5/$variant.c
  python3 - "$variant" <<'PY'
import sys
v = sys.argv[1]
p = '/work/sp/host/build/fix5/%s.c' % v
s = open(p).read()
# drop the pad init + padUpdate we added in fix4 (this file predates it)
s = s.replace('    padInitializeDefault(&g_pad);', '')
s = s.replace('        padUpdate(&g_pad);', '        consoleUpdate(nullptr);')
# log_stack_info reads __stack_top; keep it but make it non-fatal
if v == 'p5':
    s = s.replace('    init_sockets();',
                  '    init_sockets();\n\n    // p5 isolates padInitializeDefault: init it, but do NOT poll it.\n'
                  '    padInitializeDefault(&g_pad);\n    printf("[pinyon-host] pad initialized ok\\n"); consoleUpdate(nullptr);')
s = s.replace('static int g_sockets_initialized = 0;',
              'static int g_sockets_initialized = 0;\nstatic PadState g_pad;')
open(p,'w').write(s)
print('  %s: padUpdate=%s padInit=%s' % (v,
      'padUpdate' in s, 'padInitializeDefault' in s))
PY
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=$variant -Wl,-z,nopack-relative-relocs \
      build/fix5/$variant.c -lnx -o $OUT/$variant.elf
  id=$([ "$variant" = p4 ] && echo 0601 || echo 0602)
  nacptool --create "$variant padtest" "FH1" "0.1.0" $OUT/$variant.nacp --titleid=0x010000000001$id
  elf2nro $OUT/$variant.elf $OUT/$variant.nro --nacp=$OUT/$variant.nacp
  echo "  $variant built: $(stat -c%s $OUT/$variant.nro) B"
done

# ======================= m3fh1 =======================
cd /work/m3
mkdir -p build/fix5
cp source/fh1_bentley_paint.vs.dksh build/fix5/vs.dksh
cp source/fh1_drop_shadow_03.ps.dksh   build/fix5/ps.dksh
( cd build/fix5 && \
  /opt/devkitpro/tools/bin/bin2s -a 8 -H vs_dksh.h vs.dksh > vs.s && \
  aarch64-none-elf-gcc -x assembler-with-cpp -c vs.s -o vs.dksh.o && \
  /opt/devkitpro/tools/bin/bin2s -a 8 -H ps_dksh.h ps.dksh > ps.s && \
  aarch64-none-elf-gcc -x assembler-with-cpp -c ps.s -o ps.dksh.o ) \
  && echo "  bin2o ok: $(ls build/fix5/*.dksh.o 2>/dev/null | tr '\n' ' ')"

cat > build/fix5/m3fh1.cpp << 'EOF'
// Proven m3clean2 pipeline + the real FH1 Xenos-derived .dksh shaders.
// Two fixes over the earlier attempts:
//   1. .dksh is [DkshHeader][control][code]; the control section MUST be
//      handed to DkShaderMaker.control (official SampleFramework/CShader.cpp
//      uses codemem + ctrlmem and .setControl(ctrlmem)).
//   2. The FH1 vertex shader is an NDC transform: it reads
//      XeSystemConstants{flags, ndc_scale, ndc_offset} from a UBO at
//      binding 0. Bind a real one, otherwise gl_Position is garbage and the
//      primitive smears across the whole screen.
// Layout comes from the M3-C translator output for
//   Cars/Bentley_paint.00.vs_vs_3_0  (an NDC-transform VS).
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "vs_dksh.h"
#include "ps_dksh.h"

#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
#define CMBUF (64*1024)
#define CODEBUF (128*1024)
#define UBOSIZE 4096
#define OUT(x) svcOutputDebugString(x, sizeof(x)-1)

struct DkshHeader {
    uint32_t magic, header_sz, control_sz, code_sz, programs_off, num_programs;
};

// XeSystemConstants, 4096-byte std140 UBO. Only these three fields matter for
// the NDC transform; everything else is zero.
//   0x00 u32  flags        (0 = plain passthrough)
//   0x04 vec3 ndc_scale    (1,1,1 for identity)
//   0x10 vec3 ndc_offset   (0,0,0 for identity)
struct XeSystemConstants {
    uint32_t flags;
    uint32_t pad0;
    float    ndc_scale[4];     // xyz used
    uint32_t pad1;
    float    ndc_offset[4];    // xyz used
    uint8_t  rest[UBOSIZE - 0x24];
};

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc;
static DkCmdBuf g_cb;
static DkMemBlock g_fbMem, g_codeMem, g_cmdMem, g_uboMem;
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
    if (!g_dev) { OUT("fh1: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("fh1: no queue\n"); return 1; }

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
    if (!g_fbMem||!g_codeMem||!g_cmdMem||!g_uboMem) { OUT("fh1: no mem\n"); return 1; }

    uint32_t vOff = 0;
    uint32_t fOff = (vs_dksh_size + DK_SHADER_CODE_ALIGNMENT - 1) & ~(DK_SHADER_CODE_ALIGNMENT - 1);
    if (!loadDksh(&g_vert, vs_dksh, vs_dksh_size, g_codeMem, vOff, 0)) { OUT("fh1: vs fail\n"); return 1; }
    if (!loadDksh(&g_frag, ps_dksh, ps_dksh_size, g_codeMem, fOff, 1)) { OUT("fh1: fs fail\n"); return 1; }

    // write the real NDC transform constants
    static XeSystemConstants xsc;
    memset(&xsc, 0, sizeof(xsc));
    xsc.flags = 0;                          // passthrough
    xsc.ndc_scale[0] = xsc.ndc_scale[1] = xsc.ndc_scale[2] = 1.0f;
    xsc.ndc_offset[0] = xsc.ndc_offset[1] = xsc.ndc_offset[2] = 0.0f;
    memcpy(dkMemBlockGetCpuAddr(g_uboMem), &xsc, sizeof(xsc));
    dkMemBlockFlushCpuCache(g_uboMem, 0, UBOSIZE);
    OUT("fh1: shaders + ubo ok\n");

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm); dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    DkImage const* arr[FB_NUM];
    for (uint32_t i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb,&v,NULL); g_fbCmd[i]=dkCmdBufFinishList(g_cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,g_dev,nwindowGetDefault(),arr,FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("fh1: no sc\n"); return 1; }

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2]={&g_vert,&g_frag};
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb,0,&vp,1);
    dkCmdBufSetScissors(g_cb,0,&sr,1);
    dkCmdBufClearColorFloat(g_cb,0,DkColorMask_RGBA,0.02f,0.03f,0.10f,1.0f);
    // bind XeSystemConstants at binding 0. This deko3d (0.5-era) takes a single
    // DkStage enum, not a DkStageFlag mask, so bind the two graphics stages
    // separately. The NDC transform lives in the VS; the fragment stage gets
    // the same block so flags-dependent code there also sees real values.
    DkBufExtents uboExt;
    uboExt.addr = dkMemBlockGetGpuAddr(g_uboMem);
    uboExt.size = UBOSIZE;
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Vertex,   0, &uboExt, 1);
    dkCmdBufBindUniformBuffers(g_cb, DkStage_Fragment, 0, &uboExt, 1);
    dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
    dkCmdBufBindRasterizerState(g_cb,&rs);
    dkCmdBufBindColorState(g_cb,&cs);
    dkCmdBufBindColorWriteState(g_cb,&cws);
    // no vertex buffer: this VS is an NDC transform over whatever comes in,
    // so with 3 vertices it will still show something (possibly degenerate)
    dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    g_renderCmd=dkCmdBufFinishList(g_cb);
    OUT("fh1: rendering\n");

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
    -Ibuild/fix5 -c build/fix5/m3fh1.cpp -o build/fix5/m3fh1.o 2>$OUT/fh1.err
if [ -f build/fix5/m3fh1.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=m3fh1 -Wl,-z,nopack-relative-relocs \
      build/fix5/m3fh1.o build/fix5/*.dksh.o -ldeko3d -lnx -o $OUT/m3fh1.elf
  echo "  m3fh1.elf: $(stat -c%s $OUT/m3fh1.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/m3fh1.elf | grep -cE ' [Tt] dk')"
  nacptool --create "M3 FH1 shaders" "FH1" "0.1.0" $OUT/fh1.nacp --titleid=0x0100000000010603
  elf2nro $OUT/m3fh1.elf $OUT/m3-fh1.nro --nacp=$OUT/fh1.nacp
  echo "  m3-fh1 built: $(stat -c%s $OUT/m3-fh1.nro) B"
else
  echo "  m3-fh1 COMPILE FAILED:"; head -25 $OUT/fh1.err
fi

echo ""
echo "=============== results ==============="
for f in $OUT/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET'); k=d.find(b'DKSH')
print(f'  $(basename $f)  {len(d)} B  ASET=0x{a:x}  DKSH={\"0x%x\"%k if k>=0 else \"-\"}')"
done
