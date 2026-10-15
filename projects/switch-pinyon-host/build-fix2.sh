#!/usr/bin/env bash
# Rebuild m3 + pinyon_host using the PROVEN e2 structure.
# Evidence (2026-09-27, real HOS 22.5.0):
#   e2-green.nro  (no console at all)            -> WORKS, green screen
#   e1-blue.nro   (console + nwindow + device)   -> CRASH in dkDeviceCreate
#   d5-dekodevice (console + device, no nwindow) -> WORKS
#   => the fatal combination is calling nwindowGetDefault() while a console
#      is active, then creating the device. m3 called consoleInit() INSIDE
#      graphicsInitialize and used nwindow throughout -> same crash.
#   => e2's queue-first + no-console ordering is the only verified path.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -Wall -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix2
mkdir -p $OUT

# ============================ p1: pinyon_host without weak POSIX overrides =====
cd /work/sp/host
mkdir -p build/fix2
cp source/main.c build/fix2/main-noweak.c
python3 /work/sp/strip-weak-overrides.py /work/sp/host/build/fix2/main-noweak.c
grep -cE '^(ssize_t pread|ssize_t pwrite|int openat)\(' build/fix2/main-noweak.c | sed 's/^/  remaining override defs: /'
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=p1noweak -Wl,-z,nopack-relative-relocs \
    build/fix2/main-noweak.c -lnx -o $OUT/p1-noweak.elf
nacptool --create "p1 no weak" "FH1" "0.1.0" $OUT/p1.nacp --titleid=0x0100000000010301
elf2nro $OUT/p1-noweak.elf $OUT/p1-noweak.nro --nacp=$OUT/p1.nacp
echo "  p1-noweak built"

# ============================ m3: rewritten with e2 ordering ==================
cd /work/m3
mkdir -p build/fix2
cat > build/fix2/m3_e2.cpp << 'EOF'
// m3 rebuilt on the VERIFIED e2 structure:
//   device -> QUEUE -> layout -> memblocks -> images -> swapchain -> render
// with NO console at all (console + nwindow + device = hard crash on hardware).
// Diagnostics go to svcOutputDebugString (OS log), not the screen.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "fh1_bentley_paint_vs_dksh.h"
#include "fh1_drop_shadow_03_ps_dksh.h"

#define FB_NUM   2
#define FB_W     1280
#define FB_H     720
#define CMBUF    (64*1024)
#define CODEBUF  (128*1024)
#define OUT(x)   svcOutputDebugString(x, sizeof(x)-1)

static DkImage   g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM];
static DkCmdList g_renderCmd;
static DkDevice      g_dev;
static DkQueue       g_queue;
static DkSwapchain   g_sc;
static DkCmdBuf      g_cb;
static DkMemBlock    g_fbMem, g_codeMem, g_cmdMem;
static DkShader      g_vert, g_frag;

static void loadShader(DkShader* p, const uint8_t* code, uint32_t size, uint32_t offset) {
    DkShaderMaker sm;
    dkShaderMakerDefaults(&sm, g_codeMem, offset);
    dkShaderInitialize(p, &sm);
    dkMemBlockFlushCpuCache(g_codeMem, offset, size);
    memcpy((void*)dkMemBlockGetCpuAddr(g_codeMem) + offset, code, size);
    dkMemBlockFlushCpuCache(g_codeMem, offset, size);
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    OUT("m3: start\n");

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    g_dev = dkDeviceCreate(&dm);
    if (!g_dev) { OUT("m3: no device\n"); return 1; }
    OUT("m3: device ok\n");

    // queue FIRST (official Example01 order)
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, g_dev);
    qm.flags = DkQueueFlags_Graphics;
    g_queue = dkQueueCreate(&qm);
    if (!g_queue) { OUT("m3: no queue\n"); return 1; }
    OUT("m3: queue ok\n");

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, g_dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    u32 fbSize  = dkImageLayoutGetSize(&lay);
    u32 fbAlign = dkImageLayoutGetAlignment(&lay);
    u32 stride  = (fbSize + fbAlign - 1) & ~(fbAlign - 1);
    u32 fbTotal = (stride*FB_NUM + DK_MEMBLOCK_ALIGNMENT - 1) & ~(DK_MEMBLOCK_ALIGNMENT - 1);
    OUT("m3: layout ok\n");

    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, g_dev, fbTotal);
    mbm.flags = DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image;
    g_fbMem = dkMemBlockCreate(&mbm);
    DkMemBlockMaker mCode; dkMemBlockMakerDefaults(&mCode, g_dev, CODEBUF);
    mCode.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached|DkMemBlockFlags_Code;
    g_codeMem = dkMemBlockCreate(&mCode);
    DkMemBlockMaker mCmd; dkMemBlockMakerDefaults(&mCmd, g_dev, CMBUF);
    mCmd.flags = DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    g_cmdMem = dkMemBlockCreate(&mCmd);
    if (!g_fbMem || !g_codeMem || !g_cmdMem) { OUT("m3: memblock fail\n"); return 1; }
    OUT("m3: memblocks ok\n");

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, g_dev);
    g_cb = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cb, g_cmdMem, 0, CMBUF);

    loadShader(&g_vert, fh1_bentley_paint_vs_dksh, fh1_bentley_paint_vs_dksh_size, 0);
    loadShader(&g_frag, fh1_drop_shadow_03_ps_dksh, fh1_drop_shadow_03_ps_dksh_size,
               (uint32_t)((fh1_bentley_paint_vs_dksh_size + 255) & ~255u));
    OUT("m3: shaders loaded\n");

    DkImage const* arr[FB_NUM];
    for (u32 i=0;i<FB_NUM;i++) {
        dkImageInitialize(&g_fb[i], &lay, g_fbMem, i*stride);
        arr[i] = &g_fb[i];
        DkImageView v; dkImageViewDefaults(&v, &g_fb[i]);
        dkCmdBufBindRenderTarget(g_cb, &v, NULL);
        g_fbCmd[i] = dkCmdBufFinishList(g_cb);
    }
    OUT("m3: images ok\n");

    {   DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, g_dev, nwindowGetDefault(), arr, FB_NUM);
        g_sc = dkSwapchainCreate(&sm); }
    if (!g_sc) { OUT("m3: no swapchain\n"); return 1; }
    OUT("m3: swapchain ok\n");

    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    DkShader const* sh[2] = { &g_vert, &g_frag };
    DkRasterizerState rs; DkColorState cs; DkColorWriteState cws;
    dkRasterizerStateDefaults(&rs);
    dkColorStateDefaults(&cs);
    dkColorWriteStateDefaults(&cws);
    dkCmdBufSetViewports(g_cb, 0, &vp, 1);
    dkCmdBufSetScissors(g_cb, 0, &sr, 1);
    dkCmdBufClearColorFloat(g_cb, 0, DkColorMask_RGBA, 0.05f, 0.05f, 0.10f, 1.0f);
    dkCmdBufBindShaders(g_cb, DkStageFlag_GraphicsMask, sh, 2);
    dkCmdBufBindRasterizerState(g_cb, &rs);
    dkCmdBufBindColorState(g_cb, &cs);
    dkCmdBufBindColorWriteState(g_cb, &cws);
    dkCmdBufDraw(g_cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    g_renderCmd = dkCmdBufFinishList(g_cb);
    OUT("m3: rendering\n");

    while (appletMainLoop()) {
        int slot = dkQueueAcquireImage(g_queue, g_sc);
        if (slot < 0) continue;
        dkQueueSubmitCommands(g_queue, g_fbCmd[slot]);
        dkQueueSubmitCommands(g_queue, g_renderCmd);
        dkQueuePresentImage(g_queue, g_sc, slot);
        dkQueueFlush(g_queue);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
    -I/work/m3/build -c build/fix2/m3_e2.cpp -o build/fix2/m3_e2.o 2>$OUT/m3.cc.err
if [ -f build/fix2/m3_e2.o ]; then
  echo "  dksh objects found: $(ls build/*.dksh.o 2>/dev/null | tr '\n' ' ')"
  # shellcheck disable=SC2086
  aarch64-none-elf-gcc $BASE -std=gnu++17 -fno-exceptions -fno-rtti \
      -Wl,--nx-module-name=m3e2 -Wl,-z,nopack-relative-relocs \
      build/fix2/m3_e2.o build/*.dksh.o -ldeko3d -lnx -o $OUT/m3-e2.elf
  echo "  m3-e2.elf size: $(stat -c%s $OUT/m3-e2.elf 2>/dev/null)"
  echo "  deko3d symbols linked: $(aarch64-none-elf-nm $OUT/m3-e2.elf | grep -c ' T dkDeviceCreate\| T dkSwapchainCreate')"
  echo "  dksh data present: $(aarch64-none-elf-nm $OUT/m3-e2.elf | grep -c fh1_bentley_paint_vs_dksh)"
  nacptool --create "M3 e2 order" "FH1" "0.1.0" $OUT/m3.nacp --titleid=0x0100000000010302
  elf2nro $OUT/m3-e2.elf $OUT/m3-e2.nro --nacp=$OUT/m3.nacp
  echo "  m3-e2 built"
else
  echo "  m3-e2 COMPILE FAILED:"; head -20 $OUT/m3.cc.err
fi

echo ""
echo "=============== results ==============="
for f in $OUT/p1-noweak.nro $OUT/m3-e2.nro; do
  [ -f "$f" ] || continue
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET')
print(f'  $(basename $f)  {len(d)} B  NRO0={d[0x10:0x14]!r}  ASET={\"0x%x\"%a if a>=0 else \"MISS\"}')"
done
