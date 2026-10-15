#!/usr/bin/env bash
# Corrected deko3d NROs, following the OFFICIAL devkitPro example ordering:
#   consoleInit -> print diagnostics -> consoleExit -> deko3d
# plus the missing DkQueueFlags_Graphics queue.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
BASE="-specs=$DEVKITPRO/libnx/switch.specs $ARCH -O2 -isystem $DEVKITPRO/libnx/include
      -L $DEVKITPRO/portlibs/switch/lib -L $DEVKITPRO/libnx/lib"
OUT=/work/sp/hello-switch/build/fix
mkdir -p $OUT
cd /work/sp/hello-switch

# ---------------------------------------------------------------- e2: no console
cat > /tmp/e2.c << 'EOF'
// e2: pure deko3d, NO console at all. Proves the nwindow/console conflict and
// gives a visual result (green screen) with zero text dependency.
#include <stdio.h>
#include <switch.h>
#include <deko3d.h>

#define FB_NUM  2
#define FB_W    1280
#define FB_H    720
#define CMBUF   (16*1024)

static DkImage   g_fb[FB_NUM];
static DkCmdList  g_fbCmd[FB_NUM];
static DkCmdList  g_renderCmd;
static DkQueue    g_queue;
static DkCmdBuf   g_cmdbuf;
static DkMemBlock g_fbMem, g_dataMem;

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    DkDevice dev = dkDeviceCreate(&dm);
    if (!dev) { svcOutputDebugString("e2: no device\n", 17); return 1; }

    // MISSING IN ALL OUR PREVIOUS BUILDS: a graphics queue
    DkQueueMaker qm; dkQueueMakerDefaults(&qm, dev);
    qm.flags = DkQueueFlags_Graphics;
    g_queue = dkQueueCreate(&qm);
    if (!g_queue) { svcOutputDebugString("e2: no queue\n", 15); return 1; }

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, dev);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0] = FB_W; ilm.dimensions[1] = FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);

    u32 fbSize  = dkImageLayoutGetSize(&lay);
    u32 fbAlign = dkImageLayoutGetAlignment(&lay);
    // per-image stride aligned to the image's OWN alignment, then round the
    // block total up to 4096 for dkMemBlockCreate
    u32 stride = (fbSize + fbAlign - 1) & ~(fbAlign - 1);
    u32 total  = (stride * FB_NUM + DK_MEMBLOCK_ALIGNMENT - 1) & ~(DK_MEMBLOCK_ALIGNMENT - 1);

    DkMemBlockMaker mbm; dkMemBlockMakerDefaults(&mbm, dev, total);
    mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    g_fbMem = dkMemBlockCreate(&mbm);
    if (!g_fbMem) { svcOutputDebugString("e2: no fb mem\n", 14); return 1; }

    DkMemBlockMaker dm2; dkMemBlockMakerDefaults(&dm2, dev, CMBUF);
    dm2.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_dataMem = dkMemBlockCreate(&dm2);
    if (!g_dataMem) { svcOutputDebugString("e2: no data mem\n", 17); return 1; }

    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, dev);
    g_cmdbuf = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cmdbuf, g_dataMem, 0, CMBUF);

    DkImage const* fbArray[FB_NUM];
    for (u32 i = 0; i < FB_NUM; i++) {
        dkImageInitialize(&g_fb[i], &lay, g_fbMem, i * stride);
        fbArray[i] = &g_fb[i];
        DkImageView v; dkImageViewDefaults(&v, &g_fb[i]);
        dkCmdBufBindRenderTarget(g_cmdbuf, &v, NULL);
        g_fbCmd[i] = dkCmdBufFinishList(g_cmdbuf);
    }

    void* nwin = nwindowGetDefault();
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm, dev, nwin, fbArray, FB_NUM);
    DkSwapchain sc = dkSwapchainCreate(&sm);
    if (!sc) { svcOutputDebugString("e2: no swapchain\n", 19); return 1; }

    DkViewport vp; DkScissor scissor;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    scissor.x=0; scissor.y=0; scissor.width=FB_W; scissor.height=FB_H;
    dkCmdBufSetViewports(g_cmdbuf, 0, &vp, 1);
    dkCmdBufSetScissors(g_cmdbuf, 0, &scissor, 1);
    dkCmdBufClearColorFloat(g_cmdbuf, 0, DkColorMask_RGBA, 0.0f, 0.6f, 0.1f, 1.0f);
    g_renderCmd = dkCmdBufFinishList(g_cmdbuf);

    svcOutputDebugString("e2: rendering\n", 15);
    while (appletMainLoop()) {
        int slot = dkQueueAcquireImage(g_queue, sc);
        if (slot < 0) continue;
        dkQueueSubmitCommands(g_queue, g_fbCmd[slot]);
        dkQueueSubmitCommands(g_queue, g_renderCmd);
        dkQueuePresentImage(g_queue, sc, slot);
        dkQueueFlush(g_queue);
    }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=e2 -Wl,-z,nopack-relative-relocs \
    /tmp/e2.c -ldeko3d -lnx -o $OUT/e2.elf
nacptool --create "e2 nodkconsole" "FH1" "0.1.0" $OUT/e2.nacp --titleid=0x0100000000010201
elf2nro $OUT/e2.elf $OUT/e2-green.nro --nacp=$OUT/e2.nacp

# ---------------------------------------------------------------- e1: console then exit
cat > /tmp/e1.c << 'EOF'
// e1: same as e2 but with console diagnostics first, then consoleExit BEFORE
// any deko3d call (the official example's ordering).
#include <stdio.h>
#include <switch.h>
#include <deko3d.h>
#define FB_NUM 2
#define FB_W 1280
#define FB_H 720
static DkImage g_fb[FB_NUM];
static DkCmdList g_fbCmd[FB_NUM], g_renderCmd;
static DkQueue g_queue;
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("E1: console up, will exit before deko3d\n"); consoleUpdate(NULL);
    void* nwin = nwindowGetDefault();
    printf("E1: nwindow while console active = %p\n", nwin); consoleUpdate(NULL);
    DkDeviceMaker dm; dkDeviceMakerDefaults(&dm);
    DkDevice dev = dkDeviceCreate(&dm);
    printf("E1: device while console active = %p\n", (void*)dev); consoleUpdate(NULL);

    // tear the console down BEFORE using the nwindow for presentation
    consoleExit(NULL);
    printf("E1: console exited, continuing to graphics\n");

    DkQueueMaker qm; dkQueueMakerDefaults(&qm, dev); qm.flags = DkQueueFlags_Graphics;
    g_queue = dkQueueCreate(&qm);

    DkImageLayoutMaker ilm; dkImageLayoutMakerDefaults(&ilm, dev);
    ilm.flags = DkImageFlags_UsageRender|DkImageFlags_UsagePresent|DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm; ilm.dimensions[0]=FB_W; ilm.dimensions[1]=FB_H;
    DkImageLayout lay; dkImageLayoutInitialize(&lay, &ilm);
    u32 sz=dkImageLayoutGetSize(&lay), al=dkImageLayoutGetAlignment(&lay);
    u32 stride=(sz+al-1)&~(al-1);
    u32 total=(stride*FB_NUM+DK_MEMBLOCK_ALIGNMENT-1)&~(DK_MEMBLOCK_ALIGNMENT-1);
    DkMemBlockMaker mbm; dkMemBlockMakerDefaults(&mbm, dev, total);
    mbm.flags=DkMemBlockFlags_GpuCached|DkMemBlockFlags_Image;
    DkMemBlock fbm=dkMemBlockCreate(&mbm);
    DkMemBlockMaker m2; dkMemBlockMakerDefaults(&m2, dev, 16*1024);
    m2.flags=DkMemBlockFlags_CpuUncached|DkMemBlockFlags_GpuCached;
    DkMemBlock dmb=dkMemBlockCreate(&m2);
    DkCmdBufMaker cm; dkCmdBufMakerDefaults(&cm, dev);
    DkCmdBuf cb=dkCmdBufCreate(&cm); dkCmdBufAddMemory(cb,dmb,0,16*1024);
    DkImage const* arr[FB_NUM];
    for(u32 i=0;i<FB_NUM;i++){ dkImageInitialize(&g_fb[i],&lay,fbm,i*stride); arr[i]=&g_fb[i];
        DkImageView v; dkImageViewDefaults(&v,&g_fb[i]); dkCmdBufBindRenderTarget(cb,&v,NULL);
        g_fbCmd[i]=dkCmdBufFinishList(cb); }
    DkSwapchainMaker sm; dkSwapchainMakerDefaults(&sm,dev,nwindowGetDefault(),arr,FB_NUM);
    DkSwapchain sc=dkSwapchainCreate(&sm);
    if(!sc){ svcOutputDebugString("E1: swapchain failed\n",21); return 1; }
    DkViewport vp; DkScissor sr;
    vp.x=0; vp.y=0; vp.width=(float)FB_W; vp.height=(float)FB_H; vp.near=0; vp.far=1;
    sr.x=0; sr.y=0; sr.width=FB_W; sr.height=FB_H;
    dkCmdBufSetViewports(cb,0,&vp,1); dkCmdBufSetScissors(cb,0,&sr,1);
    dkCmdBufClearColorFloat(cb,0,DkColorMask_RGBA,0.0f,0.2f,0.8f,1.0f);
    g_renderCmd=dkCmdBufFinishList(cb);
    svcOutputDebugString("E1: rendering blue\n",19);
    while(appletMainLoop()){ int s=dkQueueAcquireImage(g_queue,sc); if(s<0)continue;
        dkQueueSubmitCommands(g_queue,g_fbCmd[s]); dkQueueSubmitCommands(g_queue,g_renderCmd);
        dkQueuePresentImage(g_queue,sc,s); dkQueueFlush(g_queue); }
    return 0;
}
EOF
# shellcheck disable=SC2086
aarch64-none-elf-gcc $BASE -Wl,--nx-module-name=e1 -Wl,-z,nopack-relative-relocs \
    /tmp/e1.c -ldeko3d -lnx -o $OUT/e1.elf
nacptool --create "e1 consoleexit" "FH1" "0.1.0" $OUT/e1.nacp --titleid=0x0100000000010202
elf2nro $OUT/e1.elf $OUT/e1-blue.nro --nacp=$OUT/e1.nacp

echo "=============== results ==============="
for f in $OUT/e2-green.nro $OUT/e1-blue.nro; do
  python3 -c "
d=open('$f','rb').read(); a=d.find(b'ASET')
print(f'  $(basename $f)  {len(d)} B  NRO0={d[0x10:0x14]!r}  ASET={\"0x%x\"%a if a>=0 else \"MISS\"}')"
done
