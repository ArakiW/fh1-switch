// SPDX-License-Identifier: BSD-3-Clause
// fh1_shader_test_v4.cpp - M3 真集成 v4 (Eden-friendly Switch demo)
//
// v3 vs v4:
//   v3: 用 FH1 真 Xenos vertex shader (Bentley_paint.00.vs_vs_3_0) + 绑
//       XeSystemConstants UBO. 在 Eden 上触发 deko3d backend unmapped memory
//       (Eden 不映射 Xenos constants guest address 0x4FE 等), Eden 模拟器崩.
//   v4: 完全手写 GLSL vertex shader (ndc_vsh.glsl), 不引用任何 Xenos state.
//       flags 直接作 uniform 传入手写 UBO. Eden 上能完整跑.
//
// v4 features:
//   - 1 个手写 vertex shader (ndc_vsh.glsl) 实现 FH1 4 种 NDC transform flags
//   - 1 个手写 fragment shader (color_fsh.glsl) passthrough
//   - 1 个 UBO (NdcConstants, 32 B) 每帧重写 + flush
//   - 1 个 VBO (3 vertices, vertex + color)
//   - 1 个 draw call, 每 60 frames 切 flags (passthrough / preserve-w / persp-xy / persp-z)
//
// 在 Eden 上:
//   - v3 触发 Eden crash (unmapped Xenos memory)
//   - v4 应该 PASS (无 Xenos references, Eden deko3d backend 不需要支持 Xenos state)

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <switch.h>
#include <deko3d.h>

#include "ndc_vsh_dksh.h"
#include "color_fsh_dksh.h"

namespace fh1v4 {

constexpr unsigned FB_NUM    = 2;
constexpr unsigned FB_W      = 1280;
constexpr unsigned FB_H      = 720;
constexpr unsigned CMD_SIZE  = 64 * 1024;     // matches v1 PASS in Eden
constexpr unsigned CODE_SIZE = 128 * 1024;
// DK_MEMBLOCK_ALIGNMENT = 0x1000 = 4096.
constexpr unsigned UBO_SIZE  = 4096;
constexpr unsigned VB_SIZE   = 4096;

constexpr uint32_t kFlagsSeq[4] = { 0, 1024, 256, 512 };
constexpr unsigned  kFlagsPeriod  = 60;
constexpr const char* kFlagsName[4] = { "passthrough", "preserve-w", "persp-xy", "persp-z" };

// Hand-written NdcConstants UBO (std140). Layout matches ndc_vsh.glsl.
struct NdcConstants {
    uint32_t flags;
    float    ndc_scale_x;
    float    ndc_scale_y;
    float    ndc_scale_z;
    float    ndc_offset_x;
    float    ndc_offset_y;
    float    ndc_offset_z;
};
static_assert(sizeof(NdcConstants) <= UBO_SIZE, "NdcConstants > 4096 B");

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
static DkQueue        g_renderQueue;
static DkMemBlock     g_uboMemBlock;
static DkMemBlock     g_vbMemBlock;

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

static void setupUBO(uint32_t flags) {
    NdcConstants ubo;
    std::memset(&ubo, 0, sizeof(ubo));
    ubo.flags = flags;
    ubo.ndc_scale_x = 1.0f;
    ubo.ndc_scale_y = 1.0f;
    ubo.ndc_scale_z = 1.0f;
    std::memcpy(dkMemBlockGetCpuAddr(g_uboMemBlock), &ubo, sizeof(ubo));
    dkMemBlockFlushCpuCache(g_uboMemBlock, 0, sizeof(ubo));
}

struct Vertex {
    float pos[4];   // x, y, z, w
    float col[4];   // r, g, b, a
};
static_assert(sizeof(Vertex) == 32, "Vertex must be 32 bytes (vec4 pos + vec4 color)");

// 1 triangle (RGB corners)
static const Vertex kTriangleVerts[3] = {
    {{ 0.0f,  0.6f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f }},  // top (red)
    {{-0.7f, -0.4f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f }},  // bottom-left (green)
    {{ 0.7f, -0.4f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }},  // bottom-right (blue)
};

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
    std::printf("[fh1-v4] framebuffer ok (%u B)\n", (unsigned)(FB_NUM * fbSize));

    DkImage const* swapchainImages[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        swapchainImages[i] = &g_framebuffers[i];
        dkImageInitialize(&g_framebuffers[i], &fbLayout, g_framebufferMemBlock, i * fbSize);
    }

    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, g_device, nwindowGetDefault(), swapchainImages, FB_NUM);
    g_swapchain = dkSwapchainCreate(&sm);
    std::printf("[fh1-v4] swapchain ok\n");

    dkMemBlockMakerDefaults(&mbm, g_device, CODE_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_codeMemBlock = dkMemBlockCreate(&mbm);
    std::printf("[fh1-v4] code ok (%u B)\n", CODE_SIZE);
    g_codeMemOffset = 0;
    loadShader(&g_vertShader, ndc_vsh_dksh, ndc_vsh_dksh_size);
    loadShader(&g_fragShader, color_fsh_dksh, color_fsh_dksh_size);

    dkMemBlockMakerDefaults(&mbm, g_device, UBO_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_uboMemBlock = dkMemBlockCreate(&mbm);
    std::printf("[fh1-v4] ubo ok (%u B)\n", UBO_SIZE);
    setupUBO(0);

    dkMemBlockMakerDefaults(&mbm, g_device, VB_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_vbMemBlock = dkMemBlockCreate(&mbm);
    std::memcpy(dkMemBlockGetCpuAddr(g_vbMemBlock), kTriangleVerts, sizeof(kTriangleVerts));
    dkMemBlockFlushCpuCache(g_vbMemBlock, 0, sizeof(kTriangleVerts));
    std::printf("[fh1-v4] vb ok (%u B)\n", VB_SIZE);

    dkMemBlockMakerDefaults(&mbm, g_device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmdbufMemBlock = dkMemBlockCreate(&mbm);
    std::printf("[fh1-v4] cmdbuf ok (%u B)\n", CMD_SIZE);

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

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g_device);
    qm.flags = DkQueueFlags_Graphics;
    g_renderQueue = dkQueueCreate(&qm);

    consoleInit(nullptr);
    std::printf("[fh1-v4] all mem blocks + queue + cmdbuf ok\n");
    std::printf("[fh1-v4] VSH (hand-written NDC)=%zu B, FSH (passthrough)=%zu B\n",
                ndc_vsh_dksh_size, color_fsh_dksh_size);
}

static DkCmdList recordFrameCommands(uint32_t flags) {
    setupUBO(flags);
    dkCmdBufClear(g_cmdbuf);

    DkViewport viewport{0.0f, 0.0f, (float)FB_W, (float)FB_H, 0.0f, 1.0f};
    DkScissor  scissor {0, 0, FB_W, FB_H};
    DkRasterizerState rasterizerState;
    DkColorState colorState;
    DkColorWriteState colorWriteState;
    dkRasterizerStateDefaults(&rasterizerState);
    dkColorStateDefaults(&colorState);
    dkColorWriteStateDefaults(&colorWriteState);

    // Vertex attributes: location 0 = vec4 pos, location 1 = vec4 color
    DkVtxAttribState attribPos;
    attribPos.bufferId   = 0;
    attribPos.isFixed    = 0;
    attribPos.offset     = 0;
    attribPos.size       = DkVtxAttribSize_4x32;
    attribPos.type       = DkVtxAttribType_Float;
    attribPos.isBgra     = 0;
    DkVtxAttribState attribCol;
    attribCol.bufferId   = 0;
    attribCol.isFixed    = 0;
    attribCol.offset     = 16;
    attribCol.size       = DkVtxAttribSize_4x32;
    attribCol.type       = DkVtxAttribType_Float;
    attribCol.isBgra     = 0;
    DkVtxAttribState attribs[2] = { attribPos, attribCol };

    DkVtxBufferState bufState;
    bufState.stride   = sizeof(Vertex);
    bufState.divisor  = 1;

    DkBufExtents ubExtents = { dkMemBlockGetGpuAddr(g_uboMemBlock), UBO_SIZE };
    dkCmdBufBindUniformBuffers(g_cmdbuf, DkStage_Vertex, 0, &ubExtents, 1);

    DkBufExtents vbExtents = { dkMemBlockGetGpuAddr(g_vbMemBlock), sizeof(kTriangleVerts) };
    dkCmdBufBindVtxBuffers(g_cmdbuf, 0, &vbExtents, 1);
    dkCmdBufBindVtxAttribState(g_cmdbuf, attribs, 2);
    dkCmdBufBindVtxBufferState(g_cmdbuf, &bufState, 1);

    DkShader const* shaders[] = { &g_vertShader, &g_fragShader };

    dkCmdBufSetViewports(g_cmdbuf, 0, &viewport, 1);
    dkCmdBufSetScissors(g_cmdbuf, 0, &scissor, 1);
    dkCmdBufClearColorFloat(g_cmdbuf, 0, DkColorMask_RGBA, 0.05f, 0.10f, 0.15f, 1.0f);
    dkCmdBufBindShaders(g_cmdbuf, DkStageFlag_GraphicsMask, shaders, 2);
    dkCmdBufBindRasterizerState(g_cmdbuf, &rasterizerState);
    dkCmdBufBindColorState(g_cmdbuf, &colorState);
    dkCmdBufBindColorWriteState(g_cmdbuf, &colorWriteState);
    dkCmdBufDraw(g_cmdbuf, DkPrimitive_Triangles, 3, 1, 0, 0);

    return dkCmdBufFinishList(g_cmdbuf);
}

static void renderOneFrame(unsigned frameN) {
    int slot = dkQueueAcquireImage(g_renderQueue, g_swapchain);

    uint32_t flags = kFlagsSeq[(frameN / kFlagsPeriod) % 4];
    DkCmdList cmds = recordFrameCommands(flags);

    if ((frameN % 30) == 0) {
        std::printf("[fh1-v4] frame %u (flags=%s=0x%x)\n",
                    frameN, kFlagsName[(frameN / kFlagsPeriod) % 4], flags);
    }

    dkQueueSubmitCommands(g_renderQueue, g_cmdsBindFramebuffer[slot]);
    dkQueueSubmitCommands(g_renderQueue, cmds);
    dkQueuePresentImage(g_renderQueue, g_swapchain, slot);
}

static void graphicsExit(void) {
    dkQueueWaitIdle(g_renderQueue);
    dkQueueDestroy(g_renderQueue);
    dkCmdBufDestroy(g_cmdbuf);
    dkMemBlockDestroy(g_vbMemBlock);
    dkMemBlockDestroy(g_uboMemBlock);
    dkMemBlockDestroy(g_cmdbufMemBlock);
    dkMemBlockDestroy(g_codeMemBlock);
    dkSwapchainDestroy(g_swapchain);
    dkMemBlockDestroy(g_framebufferMemBlock);
    dkDeviceDestroy(g_device);
    consoleExit(nullptr);
}

}  // namespace fh1v4

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    fh1v4::graphicsInitialize();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;
        fh1v4::renderOneFrame(frame++);
    }

    std::printf("[fh1-v4] ran %u frames, exiting\n", frame);
    fh1v4::graphicsExit();
    return 0;
}