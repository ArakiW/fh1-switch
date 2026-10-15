#!/usr/bin/env bash
# Two follow-ups:
#   p2 = pinyon_host WITHOUT svcSetHeapSize (heap already in use by libnx/console
#        when we swap it -> every earlier allocation dangles).
#        NOTE: overrides and reset_stack are already removed in this variant.
#   m3clean = m3 e2 pipeline + hand-written GLSL shaders (gl_VertexID, no vertex
#        buffer, no FH1 UBO) so we get a CLEAN visible triangle proving the whole
#        device->queue->swapchain->draw->present path visually.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix3
mkdir -p $OUT

# ============================== p2 ==============================
cd /work/sp/host
mkdir -p build/fix3
cp build/fix2/main-noweak.c build/fix3/main.c
python3 - <<'PY'
p = '/work/sp/host/build/fix3/main.c'
s = open(p).read()
import re
# remove the setup_heap() call from main (keep the function definition)
before = s
s = s.replace('    setup_heap();',
              '    // setup_heap() removed: svcSetHeapSize after libnx/console already\n'
              '    // allocated from the heap moves the heap and dangles every earlier\n'
              '    // allocation. The autorun original calls it from a trampoline\n'
              '    // before anything is allocated, not from main().')
# also silence the now-unused function
s = s.replace('static void setup_heap(void) {', 'static void setup_heap(void) __attribute__((unused));\nstatic void setup_heap(void) {')
open(p,'w').write(s)
print('  setup_heap call removed: %s' % (before != s))
PY
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=p2noheap -Wl,-z,nopack-relative-relocs \
    build/fix3/main.c -lnx -o $OUT/p2.elf
nacptool --create "p2 no heap" "FH1" "0.1.0" $OUT/p2.nacp --titleid=0x0100000000010401
elf2nro $OUT/p2.elf $OUT/p2-noheapswap.nro --nacp=$OUT/p2.nacp
echo "  p2 built: $(stat -c%s $OUT/p2-noheapswap.nro) B"

# ============================== m3clean ==============================
cd /work/m3
mkdir -p build/fix3

cat > build/fix3/tri_vsh.glsl << 'GLSL'
#version 460
layout(location = 0) out vec4 outColor;
const vec2 P[3] = vec2[3](
    vec2( 0.0,  0.6),
    vec2(-0.6, -0.5),
    vec2( 0.6, -0.5)
);
void main() {
    outColor = vec4(1.0, 0.35, 0.05, 1.0);   // orange
    gl_Position = vec4(P[gl_VertexID], 0.0, 1.0);
}
GLSL

cat > build/fix3/tri_fsh.glsl << 'GLSL'
#version 460
layout(location = 0) in vec4 inColor;
layout(location = 0) out vec4 outColor;
void main() { outColor = inColor; }
GLSL

uam -s vert -o build/fix3/tri_vsh.dksh build/fix3/tri_vsh.glsl && echo "  UAM vert ok ($(stat -c%s build/fix3/tri_vsh.dksh) B)"
uam -s frag -o build/fix3/tri_fsh.dksh build/fix3/tri_fsh.glsl && echo "  UAM frag ok ($(stat -c%s build/fix3/tri_fsh.dksh) B)"

# bin2o: .dksh -> .o + _dksh.h   (dotted name: the LAST dot becomes _)
# libnx's bin2o macro is:
#   bin2s -a 8 -H `echo $(<F) | tr . _`.h $< > $tmpasm
# i.e. -H takes only the header NAME, the binary comes as a positional arg.
# Written longhand here since we are not going through switch_rules.
( cd build/fix3 && \
  /opt/devkitpro/tools/bin/bin2s -a 8 -H tri_vsh_dksh.h tri_vsh.dksh > tri_vsh.s && \
  aarch64-none-elf-gcc -x assembler-with-cpp -c tri_vsh.s -o tri_vsh.dksh.o && \
  /opt/devkitpro/tools/bin/bin2s -a 8 -H tri_fsh_dksh.h tri_fsh.dksh > tri_fsh.s && \
  aarch64-none-elf-gcc -x assembler-with-cpp -c tri_fsh.s -o tri_fsh.dksh.o ) \
  && echo "  bin2o ok: $(ls build/fix3/*.dksh.o build/fix3/*_dksh.h 2>/dev/null | tr '\n' ' ')"

cat > build/fix3/m3clean.cpp << 'EOF'
// m3 e2 pipeline + hand-written shaders. No console, no FH1 UBO, no vbo.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "tri_vsh_dksh.h"
#include "tri_fsh_dksh.h"

#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
#define CMBUF (64*1024)
#define CODEBUF (128*1024)
#define OUT(x) svcOutputDebugString(x, sizeof(x)-1)

static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkDevice g_dev; static DkQueue g_q; static DkSwapchain g_sc;
static DkCmdBuf g_cb; static DkMemBlock g_fbMem, g_codeMem, g_cmdMem;
static DkShader g_vert, g_frag;

static void loadShader(DkShader* p, const uint8_t* code, uint32_t size, uint32_t off) {
    DkShaderMaker sm; dkShaderMakerDefaults(&sm, g_codeMem, off);
    dkShaderInitialize(p, &sm);
    memcpy((void*)dkMemBlockGetCpuAddr(g_codeMem) + off, code, size);
    dkMemBlockFlushCpuCache(g_codeMem, off, size);
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("mc: no dev\n"); return 1; }
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev); qm.flags = DkQueueFlags_Graphics;
    g_q = dkQueueCreate(&qm);
    if (!g_q) { OUT("mc: no queue\n"); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    u32 sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    u32 stride=(sz+al-1)&~(al-1);
    u32 total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);

    DkMemBlockMaker mb; dkMemBlockMakerDefaults(&mb, g_dev, total);
    mb.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image;  g_fbMem  = dkMemBlockCreate(&mb);
    DkMemBlockMaker mc; dkMemBlockMakerDefaults(&mc, g_dev, CODEBUF);
    mc.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code; g_codeMem = dkMemBlockCreate(&mc);
    DkMemBlockMaker mm; dkMemBlockMakerDefaults(&mm, g_dev, CMBUF);
    mm.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached; g_cmdMem = dkMemBlockCreate(&mm);
    if (!g_fbMem||!g_codeMem||!g_cmdMem) { OUT("mc: no mem\n"); return 1; }

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm); dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);
    loadShader(&g_vert, tri_vsh_dksh, tri_vsh_dksh_size, 0);
    loadShader(&g_frag, tri_fsh_dksh, tri_fsh_dksh_size, (uint32_t)((tri_vsh_dksh_size+255)&~255u));

    DkImage const* arr[FB_NUM];
    for (u32 i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,g_fbMem,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb,&v,NULL); g_fbCmd[i]=dkCmdBufFinishList(g_cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,g_dev,nwindowGetDefault(),arr,FB_NUM);
    g_sc = dkSwapchainCreate(&sm);
    if (!g_sc) { OUT("mc: no sc\n"); return 1; }

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2]={&g_vert,&g_frag};
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs); dkColorStateDefaults(&cs); dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb,0,&vp,1);
    dkCmdBufSetScissors(g_cb,0,&sr,1);
    dkCmdBufClearColorFloat(g_cb,0,DkColorMask_RGBA,0.03f,0.05f,0.12f,1.0f);
    dkCmdBufBindShaders(g_cb,DkStageFlag_GraphicsMask,sh,2);
    dkCmdBufBindRasterizerState(g_cb,&rs);
    dkCmdBufBindColorState(g_cb,&cs);
    dkCmdBufBindColorWriteState(g_cb,&cws);
    dkCmdBufDraw(g_cb,DkPrimitive_Triangles,3,1,0,0);
    g_renderCmd=dkCmdBufFinishList(g_cb);
    OUT("mc: rendering\n");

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
    -Ibuild/fix3 -c build/fix3/m3clean.cpp -o build/fix3/m3clean.o 2>$OUT/mc.err
if [ -f build/fix3/m3clean.o ]; then
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=m3clean -Wl,-z,nopack-relative-relocs \
      build/fix3/m3clean.o build/fix3/*.dksh.o -ldeko3d -lnx -o $OUT/m3clean.elf
  echo "  m3clean.elf: $(stat -c%s $OUT/m3clean.elf)  dk* syms: $(aarch64-none-elf-nm $OUT/m3clean.elf | grep -cE ' [Tt] dk')"
  nacptool --create "M3 clean triangle" "FH1" "0.1.0" $OUT/mc.nacp --titleid=0x0100000000010402
  elf2nro $OUT/m3clean.elf $OUT/m3clean.nro --nacp=$OUT/mc.nacp
  echo "  m3clean built: $(stat -c%s $OUT/m3clean.nro) B"
else
  echo "  m3clean COMPILE FAILED:"; head -25 $OUT/mc.err
fi

echo ""
echo "=============== results ==============="
for f in $OUT/*.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET'); k=d.find(b'DKSH')
print(f'  $(basename $f)  {len(d)} B  ASET=0x{a:x}  DKSH={\"0x%x\"%k if k>=0 else \"-\"}')"
done
