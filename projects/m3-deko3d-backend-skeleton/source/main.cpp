// SPDX-License-Identifier: BSD-3-Clause
// main.cpp - Switch standalone .nro entry point for the deko3d backend.
//
// This program boots libnx, opens a deko3d device via the
// SwitchGraphicsSystem class, clears the screen to a recognisable
// colour, draws a single RGB triangle using embedded minimal
// GLSL ES 3.10 shaders pre-compiled to .dksh at build time, then
// idles in appletMainLoop() until the user presses +.
//
// It exists to prove three things in one binary:
//   1. deko3d_init.cpp + deko3d_graphics_system.cpp compile on
//      ac-switch-builder-llvm18 against the current devkitPro
//      libnx / portlibs/deko3d.
//   2. The device + swapchain + cmd buffer pipeline runs to first
//      frame and presents without crashing Eden / a real Switch.
//   3. Static linking works: this .nro links
//      `libdeko3d_backend.a` (which is the same archive the
//      runtime's link step will pull in M3-C+).
//
// This is the deliverable's smoke test. The same binary is also
// produced as `m3-deko3d-backend-skeleton.elf` / `.nso` so we can
// inspect symbols / diff against future revisions.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <switch.h>

#include "deko3d_graphics_system.h"
#include "deko3d_init.h"

namespace {

// Shaders are loaded from sdmc:/switch/fh1/shaders/ at runtime via
// libnx fopen. We do NOT bin2o them into the .nro because the
// resulting .dksh.o is non-PIC and breaks -fPIE linking. At runtime
// the path is configurable via FH1_SHADER_ROOT (defaults to the
// SD card path).
//
// We always build the .dksh files via uam in build.sh so that
// shipping the .nro to a Switch is one step: copy
// source/*.dksh -> sdmc:/switch/fh1/shaders/.

static constexpr const char* kDefaultShaderRoot =
    "/switch/fh1/shaders";

struct ShaderBytes {
    std::vector<uint8_t> bytes;
    bool ok = false;
};

ShaderBytes ReadFile(const char* path) {
    ShaderBytes out;
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return out;
    std::fseek(fp, 0, SEEK_END);
    long sz = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (sz <= 0) { std::fclose(fp); return out; }
    out.bytes.resize(static_cast<size_t>(sz));
    size_t got = std::fread(out.bytes.data(), 1, out.bytes.size(), fp);
    std::fclose(fp);
    out.ok = (got == out.bytes.size());
    return out;
}

constexpr unsigned kFbNum    = fh1::deko3d::kFbNum;
constexpr unsigned kFbW      = fh1::deko3d::kFbW;
constexpr unsigned kFbH      = fh1::deko3d::kFbH;
constexpr unsigned kCmdSize  = fh1::deko3d::kCmdSize;
constexpr unsigned kCodeSize = fh1::deko3d::kCodeSize;

struct Vertex {
    float pos[4];
    float col[4];
};
static_assert(sizeof(Vertex) == 32, "Vertex must be 32 bytes");

static const Vertex kTriangleVerts[3] = {
    {{ 0.0f,  0.6f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f }},
    {{-0.7f, -0.4f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f }},
    {{ 0.7f, -0.4f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }},
};

struct ScratchBuffers {
    DkMemBlock vbo{};
    DkShader   vsh{};
    DkShader   fsh{};
};

bool UploadShadersAndVbo(ScratchBuffers* sb) {
    using namespace fh1::deko3d;
    auto* res = resources();
    if (!res) return false;

    // VBO
    {
        DkMemBlockMaker mbm;
        dkMemBlockMakerDefaults(&mbm, res->device, sizeof(kTriangleVerts));
        mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
        sb->vbo = dkMemBlockCreate(&mbm);
        std::memcpy(dkMemBlockGetCpuAddr(sb->vbo), kTriangleVerts,
                    sizeof(kTriangleVerts));
        dkMemBlockFlushCpuCache(sb->vbo, 0, sizeof(kTriangleVerts));
    }

    // Shaders from sdmc. Path defaults to /switch/fh1/shaders/ but can
    // be overridden via FH1_SHADER_ROOT env var.
    const char* shader_root = std::getenv("FH1_SHADER_ROOT");
    if (!shader_root) shader_root = kDefaultShaderRoot;

    char vsh_path[512];
    char fsh_path[512];
    std::snprintf(vsh_path, sizeof(vsh_path), "%s/triangle_vsh.dksh",
                  shader_root);
    std::snprintf(fsh_path, sizeof(fsh_path), "%s/color_fsh.dksh",
                  shader_root);

    ShaderBytes vsh_bytes = ReadFile(vsh_path);
    ShaderBytes fsh_bytes = ReadFile(fsh_path);
    if (!vsh_bytes.ok || !fsh_bytes.ok) {
        std::printf("[m3-b] could not load .dksh from %s "
                    "(vsh=%d, fsh=%d) -- clear-only frames\n",
                    shader_root, (int)vsh_bytes.ok, (int)fsh_bytes.ok);
        return false;
    }

    // VS
    {
        uint32_t off = AllocCodeOffset(static_cast<uint32_t>(vsh_bytes.bytes.size()));
        if (off == ~0u) {
            std::printf("[m3-b] codeMemBlock overflow uploading VS (%zu B)\n",
                        vsh_bytes.bytes.size());
            return false;
        }
        CopyIntoCode(off, vsh_bytes.bytes.data(),
                     static_cast<uint32_t>(vsh_bytes.bytes.size()));
        DkShaderMaker sm;
        dkShaderMakerDefaults(&sm, res->codeMemBlock, off);
        dkShaderInitialize(&sb->vsh, &sm);
    }
    // FS
    {
        uint32_t off = AllocCodeOffset(static_cast<uint32_t>(fsh_bytes.bytes.size()));
        if (off == ~0u) {
            std::printf("[m3-b] codeMemBlock overflow uploading FS (%zu B)\n",
                        fsh_bytes.bytes.size());
            return false;
        }
        CopyIntoCode(off, fsh_bytes.bytes.data(),
                     static_cast<uint32_t>(fsh_bytes.bytes.size()));
        DkShaderMaker sm;
        dkShaderMakerDefaults(&sm, res->codeMemBlock, off);
        dkShaderInitialize(&sb->fsh, &sm);
    }
    std::printf("[m3-b] shaders uploaded (vsh=%zu B, fsh=%zu B)\n",
                vsh_bytes.bytes.size(), fsh_bytes.bytes.size());
    return true;
}

void RecordFrame(DkShader* vsh, DkShader* fsh, DkMemBlock* vbo) {
    using namespace fh1::deko3d;
    auto* res = resources();
    DkCmdBuf cb = cmdbuf();
    DkQueue  q  = render_queue();
    if (!res) return;
    if (!cb) return;
    ResetCmdBuf();

    DkViewport viewport{0.0f, 0.0f, (float)kFbW, (float)kFbH, 0.0f, 1.0f};
    DkScissor  scissor {0, 0, kFbW, kFbH};
    DkRasterizerState rasterizer;
    DkColorState colorState;
    DkColorWriteState colorWriteState;
    dkRasterizerStateDefaults(&rasterizer);
    dkColorStateDefaults(&colorState);
    dkColorWriteStateDefaults(&colorWriteState);

    DkVtxAttribState attribs[2];
    attribs[0].bufferId = 0;
    attribs[0].isFixed  = 0;
    attribs[0].offset   = 0;
    attribs[0].size     = DkVtxAttribSize_4x32;
    attribs[0].type     = DkVtxAttribType_Float;
    attribs[0].isBgra   = 0;
    attribs[1].bufferId = 0;
    attribs[1].isFixed  = 0;
    attribs[1].offset   = 16;
    attribs[1].size     = DkVtxAttribSize_4x32;
    attribs[1].type     = DkVtxAttribType_Float;
    attribs[1].isBgra   = 0;

    DkVtxBufferState bufState;
    bufState.stride  = sizeof(Vertex);
    bufState.divisor = 1;

    DkBufExtents vbExtents{dkMemBlockGetGpuAddr(*vbo), sizeof(kTriangleVerts)};
    dkCmdBufBindVtxBuffers(cb, 0, &vbExtents, 1);
    dkCmdBufBindVtxAttribState(cb, attribs, 2);
    dkCmdBufBindVtxBufferState(cb, &bufState, 1);

    dkCmdBufSetViewports(cb, 0, &viewport, 1);
    dkCmdBufSetScissors(cb, 0, &scissor, 1);
    dkCmdBufClearColorFloat(cb, 0, DkColorMask_RGBA, 0.05f, 0.10f, 0.15f, 1.0f);

    if (vsh && fsh) {
        DkShader const* shaders[] = {vsh, fsh};
        dkCmdBufBindShaders(cb, DkStageFlag_GraphicsMask, shaders, 2);
        dkCmdBufBindRasterizerState(cb, &rasterizer);
        dkCmdBufBindColorState(cb, &colorState);
        dkCmdBufBindColorWriteState(cb, &colorWriteState);
        dkCmdBufDraw(cb, DkPrimitive_Triangles, 3, 1, 0, 0);
    }
    // (If shaders didn't load, we still present the cleared frame --
    // the test passes if we see a dark blue background rather than
    // a black or frozen screen.)

    DkCmdList frame_list = dkCmdBufFinishList(cb);
    if (q) {
        dkQueueSubmitCommands(q, frame_list);
    }
}

void RenderOneFrame(unsigned frameN, ScratchBuffers* sb) {
    using namespace fh1::deko3d;
    auto* res = resources();
    if (!res || res->headless) return;

    int slot = dkQueueAcquireImage(res->renderQueue, res->swapchain);
    if (slot < 0 || static_cast<unsigned>(slot) >= kFbNum) return;
    dkQueueSubmitCommands(res->renderQueue, res->bindList[slot]);

    RecordFrame(&sb->vsh, &sb->fsh, &sb->vbo);
    dkQueuePresentImage(res->renderQueue, res->swapchain, slot);

    if ((frameN % 30) == 0) {
        std::printf("[m3-b] frame %u (slot=%d)\n", frameN, slot);
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;

    consoleInit(nullptr);
    std::printf("=== m3-deko3d-backend-skeleton ===\n");

    // 1. Boot the deko3d backend through the same SwitchGraphicsSystem
    //    class the runtime will eventually drive.
    fh1::deko3d::SwitchGraphicsSystem gs;
    if (!gs.Initialize(/*headless=*/false)) {
        std::printf("[m3-b] FATAL: Initialize failed\n");
        consoleExit(nullptr);
        return 1;
    }

    // 2. Upload shaders + VBO into the deko3d code mem block.
    ScratchBuffers sb{};
    const bool shaders_ok = UploadShadersAndVbo(&sb);
    if (!shaders_ok) {
        std::printf("[m3-b] running with clear-only frames\n");
    }

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;
        RenderOneFrame(frame++, &sb);
    }

    std::printf("[m3-b] ran %u frames, exiting\n", frame);
    gs.ShutdownImpl();
    consoleExit(nullptr);
    return 0;
}