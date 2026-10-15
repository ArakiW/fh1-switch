// SPDX-License-Identifier: BSD-3-Clause
// fh1_shader_test.cpp - M3-C Sub-task C: load FH1 Xenos .dksh shaders into
// deko3d, bind them in a pipeline state, and render a triangle to a Swapchain
// framebuffer. This proves the full Xenos->SPIR-V->GLSL ES 3.10->.dksh
// pipeline (M3-C Sub-task A+B) produces deko3d shader binaries that can be
// loaded, bound, and driven through the same dkCmdBuf calls we use for
// hand-written Switch shaders.
//
// The shaders themselves expect several UBOs (XeSystemConstants ~700 B,
// XeBoolLoopConstants ~160 B, XeFetchConstants ~768 B) and a read-only
// SSBO (XeSharedMemory). They also reference a combined-image-sampler
// (which UAM stripped from the .dksh because Switch doesn't support
// VK_KHR_combined_image_sampler in UAM). We do NOT bind those UBOs here:
// the goal is byte-level shader acceptance and pipeline construction, not
// pixel-perfect Xenos emulation (that comes from Pinyon Shift).
//
// What this proves:
//   1. FH1 .dksh files load into DkShader objects without deko3d rejecting
//      them (no format / version / signature error).
//   2. A two-stage pipeline (vert + frag) can be built around them.
//   3. dkCmdBufBindShaders + dkCmdBufDraw execute without errors.
//   4. The whole binary links and produces an .nro with valid NSO format.
//
// What this does NOT prove (yet):
//   - That the rendered pixels are visually correct (uniforms are zero-initialized;
//     output colors will be uninitialized VRAM contents or pure garbage).
//   - That texture bindings map correctly (we omit them; deko3d pipeline may
//     reference unbound set 2 with null descriptors).

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <switch.h>
#include <deko3d.h>

#include "fh1_bentley_paint_vs_dksh.h"
#include "fh1_drop_shadow_03_ps_dksh.h"

namespace fh1test {

constexpr unsigned FB_NUM   = 2;
constexpr unsigned FB_W     = 1280;
constexpr unsigned FB_H     = 720;
constexpr unsigned CMD_SIZE = 64 * 1024;
constexpr unsigned CODE_SIZE = 128 * 1024;       // FH1 .dksh + headroom

static DkDevice       g_device;
static DkMemBlock     g_framebufferMemBlock;
static DkImage        g_framebuffers[FB_NUM];
static DkSwapchain    g_swapchain;
static DkMemBlock     g_codeMemBlock;
static uint32_t       g_codeMemOffset;
static DkShader       g_vertShader;
static DkShader       g_fragShader;
static DkMemBlock     g_cmdbufMemBlock;
static DkCmdBuf       g_cmdbuf;
static DkCmdList      g_cmdsBindFramebuffer[FB_NUM];
static DkCmdList      g_cmdsRender;
static DkQueue        g_renderQueue;

static uint32_t allocCodeOffset(uint32_t size) {
    constexpr uint32_t ALIGN = 0x100;
    uint32_t offset = g_codeMemOffset;
    g_codeMemOffset += (size + ALIGN - 1) & ~(ALIGN - 1);
    return offset;
}

static void loadShader(DkShader* pShader, const uint8_t* code, uint32_t size) {
    uint32_t codeOffset = allocCodeOffset(size);
    std::memcpy(reinterpret_cast<uint8_t*>(dkMemBlockGetCpuAddr(g_codeMemBlock)) + codeOffset,
                code, size);

    DkShaderMaker sm;
    dkShaderMakerDefaults(&sm, g_codeMemBlock, codeOffset);
    dkShaderInitialize(pShader, &sm);
}

static void graphicsInitialize(void) {
    // Every step prints BEFORE and checks the handle AFTER. A deko3d call
    // that returns a null handle would otherwise be dereferenced by the very
    // next call, producing a silent data abort with zero console output --
    // which is exactly what we saw on hardware. Now the last printed line
    // tells us precisely which call failed.
    printf("[m3] step 1: dkDeviceCreate\n"); consoleUpdate(nullptr);
    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    g_device = dkDeviceCreate(&dm);
    if (g_device == nullptr) { printf("[m3] FAIL: dkDeviceCreate returned null\n"); return; }
    printf("[m3]   ok device=%p\n", (void*)g_device); consoleUpdate(nullptr);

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
    // round up to BOTH fbAlign and the 4096 dkMemBlockCreate requires
    uint32_t need = (fbSize + fbAlign - 1) & ~(fbAlign - 1);
    need = (need + DK_MEMBLOCK_ALIGNMENT - 1) & ~(DK_MEMBLOCK_ALIGNMENT - 1);
    printf("[m3] step 2: framebuffer layout size=0x%x align=0x%x -> padded 0x%x (x%u = 0x%x)\n",
           fbSize, fbAlign, need, FB_NUM, need * FB_NUM);
    consoleUpdate(nullptr);

    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, g_device, FB_NUM * need);
    mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    g_framebufferMemBlock = dkMemBlockCreate(&mbm);
    if (g_framebufferMemBlock == nullptr) { printf("[m3] FAIL: fb memblock\n"); return; }
    printf("[m3]   ok fbmemblock=%p\n", (void*)g_framebufferMemBlock); consoleUpdate(nullptr);

    DkImage const* swapchainImages[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        swapchainImages[i] = &g_framebuffers[i];
        dkImageInitialize(&g_framebuffers[i], &fbLayout, g_framebufferMemBlock, i * need);
    }

    // nwindowGetDefault() can legitimately return null when the applet has
    // no presentation window (e.g. launched in a context without a display).
    void* nwin = nwindowGetDefault();
    printf("[m3] step 3: nwindowGetDefault=%p\n", nwin); consoleUpdate(nullptr);
    if (nwin == nullptr) { printf("[m3] FAIL: no nwindow, cannot create swapchain\n"); return; }

    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, g_device, nwin, swapchainImages, FB_NUM);
    g_swapchain = dkSwapchainCreate(&sm);
    if (g_swapchain == nullptr) { printf("[m3] FAIL: dkSwapchainCreate\n"); return; }
    printf("[m3]   ok swapchain=%p\n", (void*)g_swapchain); consoleUpdate(nullptr);

    dkMemBlockMakerDefaults(&mbm, g_device, CODE_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_codeMemBlock = dkMemBlockCreate(&mbm);
    if (g_codeMemBlock == nullptr) { printf("[m3] FAIL: code memblock\n"); return; }
    g_codeMemOffset = 0;
    printf("[m3] step 4: loadShader vert+frag\n"); consoleUpdate(nullptr);
    loadShader(&g_vertShader, fh1_bentley_paint_vs_dksh, fh1_bentley_paint_vs_dksh_size);
    loadShader(&g_fragShader, fh1_drop_shadow_03_ps_dksh, fh1_drop_shadow_03_ps_dksh_size);
    printf("[m3]   ok shaders\n"); consoleUpdate(nullptr);

    dkMemBlockMakerDefaults(&mbm, g_device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmdbufMemBlock = dkMemBlockCreate(&mbm);
    if (g_cmdbufMemBlock == nullptr) { printf("[m3] FAIL: cmdbuf memblock\n"); return; }

    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, g_device);
    g_cmdbuf = dkCmdBufCreate(&cm);
    if (g_cmdbuf == nullptr) { printf("[m3] FAIL: dkCmdBufCreate\n"); return; }
    dkCmdBufAddMemory(g_cmdbuf, g_cmdbufMemBlock, 0, CMD_SIZE);
    printf("[m3] step 5: record bind + draw\n"); consoleUpdate(nullptr);

    for (unsigned i = 0; i < FB_NUM; i++) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &g_framebuffers[i]);
        dkCmdBufBindRenderTarget(g_cmdbuf, &imageView, nullptr);
        g_cmdsBindFramebuffer[i] = dkCmdBufFinishList(g_cmdbuf);
    }

    DkViewport viewport{0.0f, 0.0f, (float)FB_W, (float)FB_H, 0.0f, 1.0f};
    DkScissor  scissor {0, 0, FB_W, FB_H};
    DkShader const* shaders[] = { &g_vertShader, &g_fragShader };
    DkRasterizerState rasterizerState;
    DkColorState colorState;
    DkColorWriteState colorWriteState;
    dkRasterizerStateDefaults(&rasterizerState);
    dkColorStateDefaults(&colorState);
    dkColorWriteStateDefaults(&colorWriteState);

    dkCmdBufSetViewports(g_cmdbuf, 0, &viewport, 1);
    dkCmdBufSetScissors(g_cmdbuf, 0, &scissor, 1);
    dkCmdBufClearColorFloat(g_cmdbuf, 0, DkColorMask_RGBA, 0.05f, 0.05f, 0.10f, 1.0f);
    dkCmdBufBindShaders(g_cmdbuf, DkStageFlag_GraphicsMask, shaders, 2);
    dkCmdBufBindRasterizerState(g_cmdbuf, &rasterizerState);
    dkCmdBufBindColorState(g_cmdbuf, &colorState);
    dkCmdBufBindColorWriteState(g_cmdbuf, &colorWriteState);
    dkCmdBufDraw(g_cmdbuf, DkPrimitive_Triangles, 3, 1, 0, 0);
    g_cmdsRender = dkCmdBufFinishList(g_cmdbuf);

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g_device);
    qm.flags = DkQueueFlags_Graphics;
    g_renderQueue = dkQueueCreate(&qm);

    consoleInit(nullptr);
    std::printf("[fh1-test] deko3d device created (valid=%d)\n",
                (int)static_cast<bool>(g_device));
    std::printf("[fh1-test] FH1 .dksh loaded: vert=%zu B, frag=%zu B\n",
                fh1_bentley_paint_vs_dksh_size,
                fh1_drop_shadow_03_ps_dksh_size);
    std::printf("[fh1-test] framebuffers: %u x %ux%u RGBA8 + swapchain\n",
                FB_NUM, FB_W, FB_H);
    std::printf("[fh1-test] cmd buffer: 64 KiB (bind+clear+draw triangle)\n");
    std::printf("[fh1-test] render queue + render-list ready\n");
}

static void renderOneFrame(unsigned frameN) {
    int slot = dkQueueAcquireImage(g_renderQueue, g_swapchain);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsBindFramebuffer[slot]);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsRender);
    dkQueuePresentImage(g_renderQueue, g_swapchain, slot);

    if ((frameN % 30) == 0) {
        std::printf("[fh1-test] frame %u (FH1 vert+frag bound, slot=%d)\n",
                    frameN, slot);
    }
}

static void graphicsExit(void) {
    dkQueueWaitIdle(g_renderQueue);
    dkQueueDestroy(g_renderQueue);
    dkCmdBufDestroy(g_cmdbuf);
    dkMemBlockDestroy(g_cmdbufMemBlock);
    dkMemBlockDestroy(g_codeMemBlock);
    dkSwapchainDestroy(g_swapchain);
    dkMemBlockDestroy(g_framebufferMemBlock);
    dkDeviceDestroy(g_device);
    consoleExit(nullptr);
}

}  // namespace fh1test

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    fh1test::graphicsInitialize();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;
        fh1test::renderOneFrame(frame++);
    }

    std::printf("[fh1-test] ran %u frames, exiting\n", frame);
    fh1test::graphicsExit();
    return 0;
}