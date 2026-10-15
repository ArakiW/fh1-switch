// SPDX-License-Identifier: BSD-3-Clause
// fh1_shader_test_v2.cpp - M3 真集成 v2: FH1 真实 Xenos vertex shader + 真实
// XeSystemConstants UBO binding + 3 顶点 triangle vertex buffer + 手写
// fragment shader 出红色三角形.
//
// 相对 v1 的关键差异:
//   v1: FH1 vert + FH1 frag placeholder PS -> framebuffer = clear color (紫黑),
//       没有 vertex buffer binding (gl_Position 默认 = (0,0,0,1)), 没有 UBO
//       绑定 (flags=0, ndc_scale=0, ndc_offset=0) -> NDC transform 把
//       (0,0,0,1) 推到屏幕外 -> 看不见三角形.
//   v2: FH1 vert (Bentley_paint.00.vs_vs_3_0, 真 FH1 Xenos VS) + 手写红色 PS
//       (color_red_fsh.glsl) + 3 顶点 triangle vertex buffer + XeSystemConstants
//       UBO 填合理值 (flags=0, ndc_scale=(1,1,1), ndc_offset=(0,0,0)) ->
//       真看到红色三角形.
//
// FH1 Bentley_paint.00.vs_vs_3_0 在 flags=0 时:
//   _110 = (flags & 1024) ? gl_Position.w : 1/gl_Position.w -> _110 = 1/1 = 1
//   _117 = mix(gl_Position.xy, gl_Position.xy * 1, bvec2(flags & 256)) = (0,0)
//   _123 = (flags & 512) ? gl_Position.z * 1 : gl_Position.z = 0
//   gl_Position = vec4(_117, _123, 1.0) * ndc_scale + ndc_offset
//              = vec4(0, 0, 0, 1) * (1,1,1) + (0,0,0)
//              = vec4(0, 0, 0, 1)  <-- WAIT, that's still wrong
//
// 重新算 GLSL:
//   gl_Position.xy 是从 vertex buffer 来的, 不是 (0,0,0)!
//   flags=0 -> _110 = 1/gl_Position.w (= 1/1 = 1 since vertex w=1)
//   _117 = mix(gl_Position.xy, gl_Position.xy * 1, bvec2(0)) = gl_Position.xy
//   _123 = (flags & 512) ? gl_Position.z * 1 : gl_Position.z = gl_Position.z
//   vec4(_117, _123, 1.0) = (vx, vy, vz, 1.0)  <-- z = 1 not preserved
//   * ndc_scale (1,1,1) = (vx, vy, 1.0, 1.0)  <-- BAD! z forced to 1
//   + ndc_offset (0,0,0,0) = (vx, vy, 1.0, 1.0)
//
// **So Bentley_paint.00.vs_vs_3_0 with flags=0 forces z=1 and ignores vz from vertex buffer.**
// That's still a valid triangle position, just flat at z=1 (the back plane).
// Triangle WILL render — just with all 3 vertices at z=1 (depth == 1, but with
// no depth test it'll still draw).

#include <cstdint>
#include <cstdio>
#include <cstring>

#include <switch.h>
#include <deko3d.h>

#include "fh1_bentley_paint_vs_dksh.h"
#include "color_red_fsh_dksh.h"

namespace fh1v2 {

constexpr unsigned FB_NUM    = 2;
constexpr unsigned FB_W      = 1280;
constexpr unsigned FB_H      = 720;
constexpr unsigned CMD_SIZE  = 64 * 1024;
constexpr unsigned CODE_SIZE = 128 * 1024;
// DK_MEMBLOCK_ALIGNMENT = 0x1000 = 4096. Sizes must be multiples.
constexpr unsigned UBO_SIZE  = 4096;
constexpr unsigned VB_SIZE   = 4096;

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

// XeSystemConstants (std140 UBO at binding=0 in shader). Layout matches
// glsl/Cars/Bentley_paint.00.vs_vs_3_0.ucode.vert.glsl.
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
static_assert(sizeof(XeSystemConstants) <= UBO_SIZE, "XeSystemConstants > 1024 B");

static void setupSystemConstantsUBO(void) {
    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, g_device, UBO_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_uboMemBlock = dkMemBlockCreate(&mbm);

    XeSystemConstants sc;
    std::memset(&sc, 0, sizeof(sc));
    sc.flags = 0;
    sc.ndc_scale[0] = 1.0f;
    sc.ndc_scale[1] = 1.0f;
    sc.ndc_scale[2] = 1.0f;
    // sc.ndc_offset[0..2] already 0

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

static void setupVertexBuffer(void) {
    DkMemBlockMaker mbm;
    dkMemBlockMakerDefaults(&mbm, g_device, VB_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_vbMemBlock = dkMemBlockCreate(&mbm);

    std::memcpy(dkMemBlockGetCpuAddr(g_vbMemBlock), kTriangleVerts, sizeof(kTriangleVerts));
    dkMemBlockFlushCpuCache(g_vbMemBlock, 0, sizeof(kTriangleVerts));
}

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

    // Code memory block: holds the shader .dksh binaries
    dkMemBlockMakerDefaults(&mbm, g_device, CODE_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_codeMemBlock = dkMemBlockCreate(&mbm);
    g_codeMemOffset = 0;
    loadShader(&g_vertShader, fh1_bentley_paint_vs_dksh, fh1_bentley_paint_vs_dksh_size);
    loadShader(&g_fragShader, color_red_fsh_dksh,        color_red_fsh_dksh_size);

    setupSystemConstantsUBO();
    setupVertexBuffer();

    // Command buffer memory
    dkMemBlockMakerDefaults(&mbm, g_device, CMD_SIZE);
    mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmdbufMemBlock = dkMemBlockCreate(&mbm);

    DkCmdBufMaker cm;
    dkCmdBufMakerDefaults(&cm, g_device);
    g_cmdbuf = dkCmdBufCreate(&cm);
    dkCmdBufAddMemory(g_cmdbuf, g_cmdbufMemBlock, 0, CMD_SIZE);

    // Per-framebuffer bind list
    for (unsigned i = 0; i < FB_NUM; i++) {
        DkImageView imageView;
        dkImageViewDefaults(&imageView, &g_framebuffers[i]);
        dkCmdBufBindRenderTarget(g_cmdbuf, &imageView, nullptr);
        g_cmdsBindFramebuffer[i] = dkCmdBufFinishList(g_cmdbuf);
    }

    // Render list
    DkViewport viewport{0.0f, 0.0f, (float)FB_W, (float)FB_H, 0.0f, 1.0f};
    DkScissor  scissor {0, 0, FB_W, FB_H};
    DkShader const* shaders[] = { &g_vertShader, &g_fragShader };
    DkRasterizerState rasterizerState;
    DkColorState colorState;
    DkColorWriteState colorWriteState;
    dkRasterizerStateDefaults(&rasterizerState);
    dkColorStateDefaults(&colorState);
    dkColorWriteStateDefaults(&colorWriteState);

    // ---- Vertex input (NEW in v2) ----
    // Bind vertex buffer at id 0
    DkBufExtents vbExtents = { dkMemBlockGetGpuAddr(g_vbMemBlock), sizeof(kTriangleVerts) };
    dkCmdBufBindVtxBuffers(g_cmdbuf, 0, &vbExtents, 1);
    // Vertex attribute: location 0 = vec4 position (4x32-bit float)
    DkVtxAttribState attrib;
    attrib.bufferId   = 0;
    attrib.isFixed    = 0;
    attrib.offset     = 0;
    attrib.size       = DkVtxAttribSize_4x32;
    attrib.type       = DkVtxAttribType_Float;
    attrib.isBgra     = 0;
    dkCmdBufBindVtxAttribState(g_cmdbuf, &attrib, 1);
    // Vertex buffer state: stride=16 bytes, divisor=1
    DkVtxBufferState bufState;
    bufState.stride   = sizeof(Vertex);
    bufState.divisor  = 1;
    dkCmdBufBindVtxBufferState(g_cmdbuf, &bufState, 1);

    // ---- XeSystemConstants UBO (NEW in v2) ----
    // Vertex stage, binding id 0 -> matches shader's layout(binding=0, std140).
    DkBufExtents ubExtents = { dkMemBlockGetGpuAddr(g_uboMemBlock), UBO_SIZE };
    dkCmdBufBindUniformBuffers(g_cmdbuf, DkStage_Vertex, 0, &ubExtents, 1);

    dkCmdBufSetViewports(g_cmdbuf, 0, &viewport, 1);
    dkCmdBufSetScissors(g_cmdbuf, 0, &scissor, 1);
    dkCmdBufClearColorFloat(g_cmdbuf, 0, DkColorMask_RGBA, 0.05f, 0.10f, 0.15f, 1.0f);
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
    std::printf("[fh1-v2] deko3d device created (valid=%d)\n",
                (int)static_cast<bool>(g_device));
    std::printf("[fh1-v2] FH1 vert shader loaded: %zu B (Bentley_paint.00.vs_vs_3_0)\n",
                fh1_bentley_paint_vs_dksh_size);
    std::printf("[fh1-v2] Hand-written red frag shader loaded: %zu B\n",
                color_red_fsh_dksh_size);
    std::printf("[fh1-v2] framebuffers: %u x %ux%u RGBA8 + swapchain\n",
                FB_NUM, FB_W, FB_H);
    std::printf("[fh1-v2] XeSystemConstants UBO: 1024 B (flags=0, ndc_scale=(1,1,1), ndc_offset=(0,0,0))\n");
    std::printf("[fh1-v2] Vertex buffer: 3 vec4 (%.0f B) bound at location 0\n",
                (float)sizeof(kTriangleVerts));
    std::printf("[fh1-v2] Render-list: clear -> bind UBOs + VBO -> bind shaders -> draw triangle\n");
}

static void renderOneFrame(unsigned frameN) {
    int slot = dkQueueAcquireImage(g_renderQueue, g_swapchain);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsBindFramebuffer[slot]);
    dkQueueSubmitCommands(g_renderQueue, g_cmdsRender);
    dkQueuePresentImage(g_renderQueue, g_swapchain, slot);

    if ((frameN % 30) == 0) {
        std::printf("[fh1-v2] frame %u (red triangle rendered via FH1 VS, slot=%d)\n",
                    frameN, slot);
    }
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

}  // namespace fh1v2

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    fh1v2::graphicsInitialize();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;
        fh1v2::renderOneFrame(frame++);
    }

    std::printf("[fh1-v2] ran %u frames, exiting\n", frame);
    fh1v2::graphicsExit();
    return 0;
}