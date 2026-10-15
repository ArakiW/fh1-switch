// SPDX-License-Identifier: BSD-3-Clause
// fh1_shader_test_v3.cpp - M3 真集成 v3 (simplified): v2 + flags 周期切换
//
// v3 简化:
//   - 单 draw call (红色三角形), 复用 v2 的所有 geometry
//   - 每帧 memcpy UBO, flags 在 {0, 1024, 256, 512} 间循环 (每 60 frames)
//   - 4 种 flags 演示 Bentley_paint.00.vs_vs_3_0 的 4 种 NDC transform 路径
//   - 单 VBO (v2 red 三角形, 位置居中)
//   - cmdbuf 64 KB (跟 v1 PASS 一致)
//   - 每帧 dkCmdBufClear + 重新录 (cmdbuf 复用, 不 alloc)
//
// Bentley_paint.00.vs_vs_3_0 的 NDC transform GLSL:
//   _110 = (flags & 1024) ? gl_Position.w : 1/gl_Position.w
//   _117 = mix(gl_Position.xy, gl_Position.xy * _110, bvec2(flags & 256))
//   _123 = (flags & 512) ? gl_Position.z * _110 : gl_Position.z
//   gl_Position = vec4(_117, _123, _110) * ndc_scale + ndc_offset
//
// 预期视觉: 红色三角形, 每 ~1 秒 shape 变化 (passthrough / preserve-w / persp-xy / persp-z)

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <switch.h>
#include <deko3d.h>

#include "fh1_bentley_paint_vs_dksh.h"
#include "color_red_fsh_dksh.h"

namespace fh1v3 {

constexpr unsigned FB_NUM    = 2;
constexpr unsigned FB_W      = 1280;
constexpr unsigned FB_H      = 720;
constexpr unsigned CMD_SIZE  = 64 * 1024;     // matches v1 PASS in Eden
constexpr unsigned CODE_SIZE = 128 * 1024;
// DK_MEMBLOCK_ALIGNMENT = 0x1000 = 4096. Sizes must be multiples.
constexpr unsigned UBO_SIZE  = 4096;
constexpr unsigned VB_SIZE   = 4096;

constexpr uint32_t kFlagsSeq[4] = { 0, 1024, 256, 512 };
constexpr unsigned  kFlagsPeriod  = 60;
constexpr const char* kFlagsName[4] = { "passthrough", "preserve-w", "persp-xy", "persp-z" };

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

struct XeSystemConstants {
    uint32_t flags;
    uint32_t vertex_index_load_address;
    uint32_t vertex_index_endian;
    uint32_t line_loop_closing_index;
    int32_t  vertex_base_index;
    uint32_t vertex_index_reset;
    uint32_t compute_memexport_vertex_count;
    uint32_t _pad0;
    float    user_clip_planes[6 * 4];
    uint32_t vertex_index_min;
    uint32_t vertex_index_max;
    uint32_t _pad1;
    float    ndc_scale[3];
    float    point_vertex_diameter_min;
    float    ndc_offset[3];
    float    point_vertex_diameter_max;
    float    point_constant_diameter[2];
    float    point_screen_diameter_to_ndc_radius[2];
    uint32_t textures_resolution_scaled;
    uint32_t texture_swizzled_signs[2 * 4];
    uint32_t texture_swizzles[4 * 4];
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
    uint32_t edram_rt_keep_mask[2 * 4];
    float    edram_rt_clamp[4 * 4];
    float    edram_blend_constant[4];
};
static_assert(sizeof(XeSystemConstants) <= UBO_SIZE, "XeSystemConstants > 4096 B");

static void setupUBO(uint32_t flags) {
    XeSystemConstants sc;
    std::memset(&sc, 0, sizeof(sc));
    sc.flags = flags;
    sc.ndc_scale[0] = 1.0f;
    sc.ndc_scale[1] = 1.0f;
    sc.ndc_scale[2] = 1.0f;
    std::memcpy(dkMemBlockGetCpuAddr(g_uboMemBlock), &sc, sizeof(sc));
    dkMemBlockFlushCpuCache(g_uboMemBlock, 0, sizeof(sc));
}

struct Vertex {
    float x, y, z, w;
};
static_assert(sizeof(Vertex) == 16, "Vertex must be 16 bytes (vec4)");

static const Vertex kTriangleVerts[3] = {
    { 0.0f,  0.6f, 0.0f, 1.0f },
    {-0.7f, -0.4f, 0.0f, 1.0f },
    { 0.7f, -0.4f, 0.0f, 1.0f },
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
    std::printf("[fh1-v3] framebuffer ok (%u B)\n", (unsigned)(FB_NUM * fbSize));

    DkImage const* swapchainImages[FB_NUM];
    for (unsigned i = 0; i < FB_NUM; i++) {
        swapchainImages[i] = &g_framebuffers[i];
        dkImageInitialize(&g_framebuffers[i], &fbLayout, g_framebufferMemBlock, i * fbSize);
    }

    DkSwapchainMaker sm;
    dkSwapchainMakerDefaults(&sm, g_device, nwindowGetDefault(), swapchainImages, FB_NUM);
    g_swapchain = dkSwapchainCreate(&sm);
    std::printf("[fh1-v3] swapchain ok\n");

    // Code memory
    dkMemBlockMakerDefaults(&mbm, g_device, CODE_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_codeMemBlock = dkMemBlockCreate(&mbm);
    std::printf("[fh1-v3] code ok (%u B)\n", CODE_SIZE);
    g_codeMemOffset = 0;
    loadShader(&g_vertShader, fh1_bentley_paint_vs_dksh, fh1_bentley_paint_vs_dksh_size);
    loadShader(&g_fragShader, color_red_fsh_dksh,        color_red_fsh_dksh_size);

    // UBO + VB
    DkMemBlockMaker mbm_ubo;
    dkMemBlockMakerDefaults(&mbm_ubo, g_device, UBO_SIZE);
    mbm_ubo.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_uboMemBlock = dkMemBlockCreate(&mbm_ubo);
    std::printf("[fh1-v3] ubo ok (%u B)\n", UBO_SIZE);
    setupUBO(0);

    DkMemBlockMaker mbm_vb;
    dkMemBlockMakerDefaults(&mbm_vb, g_device, VB_SIZE);
    mbm_vb.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_vbMemBlock = dkMemBlockCreate(&mbm_vb);
    std::memcpy(dkMemBlockGetCpuAddr(g_vbMemBlock), kTriangleVerts, sizeof(kTriangleVerts));
    dkMemBlockFlushCpuCache(g_vbMemBlock, 0, sizeof(kTriangleVerts));
    std::printf("[fh1-v3] vb ok (%u B)\n", VB_SIZE);

    // Cmd buffer
    dkMemBlockMakerDefaults(&mbm, g_device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmdbufMemBlock = dkMemBlockCreate(&mbm);
    std::printf("[fh1-v3] cmdbuf ok (%u B)\n", CMD_SIZE);

    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, g_device);
    g_cmdbuf = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cmdbuf, g_cmdbufMemBlock, 0, CMD_SIZE);

    // Per-framebuffer bind list (constant across frames)
    for (unsigned i = 0; i < FB_NUM; i++) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &g_framebuffers[i]);
        dkCmdBufBindRenderTarget(g_cmdbuf, &imageView, nullptr);
        g_cmdsBindFramebuffer[i] = dkCmdBufFinishList(g_cmdbuf);
    }

    // Render queue
    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g_device);
    qm.flags = DkQueueFlags_Graphics;
    g_renderQueue = dkQueueCreate(&qm);

    consoleInit(nullptr);
    std::printf("[fh1-v3] all mem blocks + queue + cmdbuf ok\n");
    std::printf("[fh1-v3] FH1 VS=%zu B, red PS=%zu B\n",
                fh1_bentley_paint_vs_dksh_size, color_red_fsh_dksh_size);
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

    DkVtxAttribState attrib;
    attrib.bufferId   = 0;
    attrib.isFixed    = 0;
    attrib.offset     = 0;
    attrib.size       = DkVtxAttribSize_4x32;
    attrib.type       = DkVtxAttribType_Float;
    attrib.isBgra     = 0;
    DkVtxBufferState bufState;
    bufState.stride   = sizeof(Vertex);
    bufState.divisor  = 1;

    DkBufExtents ubExtents = { dkMemBlockGetGpuAddr(g_uboMemBlock), UBO_SIZE };
    dkCmdBufBindUniformBuffers(g_cmdbuf, DkStage_Vertex, 0, &ubExtents, 1);

    DkBufExtents vbExtents = { dkMemBlockGetGpuAddr(g_vbMemBlock), sizeof(kTriangleVerts) };
    dkCmdBufBindVtxBuffers(g_cmdbuf, 0, &vbExtents, 1);
    dkCmdBufBindVtxAttribState(g_cmdbuf, &attrib, 1);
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
        std::printf("[fh1-v3] frame %u (flags=%s=0x%x)\n",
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

}  // namespace fh1v3

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    fh1v3::graphicsInitialize();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;
        fh1v3::renderOneFrame(frame++);
    }

    std::printf("[fh1-v3] ran %u frames, exiting\n", frame);
    fh1v3::graphicsExit();
    return 0;
}