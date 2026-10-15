// clear_demo.cpp - M3-D minimal deko3d pipeline demo (libnx-based)
//
// This file is the C++ equivalent of the devkitPro `deko_basic` sample,
// stripped to the minimum that proves the deko3d pipeline works end-to-end
// on a Switch aarch64 ELF:
//
//   1. deko3d device + framebuffer image + swapchain object
//   2. Command buffer: bindRenderTarget + clearColorFloat + finishList
//   3. Submit to queue + present via swapchain (60 frames)
//
// Output of building: m3-deko3d-clear-demo.nro (libnx homebrew app).
// The .nro runs in Eden's HBL or on real Switch. Expected visual: a
// solid red screen with "[m3d-clear] frame N" printed on the console.
//
// API sources:
//   /opt/devkitpro/examples/switch/graphics/deko3d/deko_basic/source/main.c
//   /opt/devkitpro/libnx/include/deko3d.h
//
// We use the C API (dkXxx functions) rather than the deko3d.hpp C++
// wrappers for two reasons:
//   (a) matches the devkitPro sample one-to-one (less surface area
//       to drift out of sync);
//   (b) avoids the temptation to use the C++ wrappers in ways that
//       would conflict with M5+ ReXGlue plugin integration.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <switch.h>
#include <deko3d.h>

namespace m3d {

constexpr unsigned FB_NUM   = 2;
constexpr unsigned FB_W     = 1280;
constexpr unsigned FB_H     = 720;
constexpr unsigned CMD_SIZE = 16 * 1024;

static DkDevice        g_device;
static DkMemBlock      g_framebufferMemBlock;
static DkImage         g_framebuffers[FB_NUM];
static DkSwapchain     g_swapchain;
static DkMemBlock      g_cmdbufMemBlock;
static DkCmdBuf        g_cmdbuf;
static DkCmdList       g_cmdsBindFramebuffer[FB_NUM];
static DkCmdList       g_cmdsClear;
static DkQueue         g_renderQueue;

static void graphicsInitialize(void) {
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    g_device = dkDeviceCreate(&dm);

    DkImageLayoutMaker ilm;
    dkImageLayoutMakerDefaults(&ilm, g_device);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0] = FB_W;
    ilm.dimensions[1] = FB_H;

    DkImageLayout fbLayout;
    dkImageLayoutInitialize(&fbLayout, &ilm);

    uint32_t fbSize  = dkImageLayoutGetSize(&fbLayout);
    uint32_t fbAlign = dkImageLayoutGetAlignment(&fbLayout);
    fbSize = (fbSize + fbAlign - 1) & ~(fbAlign - 1);

    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, g_device, FB_NUM * fbSize);
    mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    g_framebufferMemBlock = dkMemBlockCreate(&mbm);

    DkImage const* swapchainImages[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        swapchainImages[i] = &g_framebuffers[i];
        dkImageInitialize(&g_framebuffers[i], &fbLayout, g_framebufferMemBlock, i * fbSize);
    }

    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, g_device, nwindowGetDefault(), swapchainImages, FB_NUM);
    g_swapchain = dkSwapchainCreate(&sm);

    dkMemBlockMakerDefaults(&mbm, g_device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmdbufMemBlock = dkMemBlockCreate(&mbm);

    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, g_device);
    g_cmdbuf = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cmdbuf, g_cmdbufMemBlock, 0, CMD_SIZE);

    for (unsigned i = 0; i < FB_NUM; i++) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &g_framebuffers[i]);
        dkCmdBufBindRenderTarget(g_cmdbuf, &imageView, nullptr);
        g_cmdsBindFramebuffer[i] = dkCmdBufFinishList(g_cmdbuf);
    }

    DkViewport viewport{0.0f, 0.0f, (float)FB_W, (float)FB_H, 0.0f, 1.0f};
    DkScissor  scissor {0, 0, FB_W, FB_H};
    dkCmdBufSetViewports(g_cmdbuf, 0, &viewport, 1);
    dkCmdBufSetScissors(g_cmdbuf, 0, &scissor, 1);
    dkCmdBufClearColorFloat(g_cmdbuf, 0, DkColorMask_RGBA, 1.0f, 0.0f, 0.0f, 1.0f);
    g_cmdsClear = dkCmdBufFinishList(g_cmdbuf);

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g_device);
    qm.flags = DkQueueFlags_Graphics;
    g_renderQueue = dkQueueCreate(&qm);

    consoleInit(nullptr);
    std::printf("[m3d-clear] deko3d device created (valid=%d)\n",
                (int)static_cast<bool>(g_device));
    std::printf("[m3d-clear] framebuffers: %u x %ux%u RGBA8 + swapchain\n",
                FB_NUM, FB_W, FB_H);
    std::printf("[m3d-clear] cmd buffer: 16 KiB (clear to red)\n");
    std::printf("[m3d-clear] render queue + clear-list + bind-list ready\n");
}

static void renderOneFrame(unsigned frameN) {
    int slot = dkQueueAcquireImage(g_renderQueue, g_swapchain);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsBindFramebuffer[slot]);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsClear);
    dkQueuePresentImage(g_renderQueue, g_swapchain, slot);

    if ((frameN % 30) == 0) {
        std::printf("[m3d-clear] frame %u (red, slot=%d)\n", frameN, slot);
    }
}

static void graphicsExit(void) {
    dkQueueWaitIdle(g_renderQueue);
    dkQueueDestroy(g_renderQueue);
    dkCmdBufDestroy(g_cmdbuf);
    dkMemBlockDestroy(g_cmdbufMemBlock);
    dkSwapchainDestroy(g_swapchain);
    dkMemBlockDestroy(g_framebufferMemBlock);
    dkDeviceDestroy(g_device);
    consoleExit(nullptr);
}

}  // namespace m3d

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    m3d::graphicsInitialize();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;  // exit on +
        m3d::renderOneFrame(frame++);
    }

    std::printf("[m3d-clear] ran %u frames, exiting\n", frame);
    m3d::graphicsExit();
    return 0;
}