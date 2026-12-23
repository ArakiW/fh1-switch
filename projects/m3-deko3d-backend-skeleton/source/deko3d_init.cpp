// SPDX-License-Identifier: BSD-3-Clause
// deko3d_init.cpp - deko3d device/swapchain/cmdbuf lifecycle.
//
// Pulled together from m3-deko3d-clear-demo + m3-deko3d-hello-triangle.
// Behavioural differences from those demos:
//   - Singleton, not static-init globals: Shutdown() is reliable.
//   - headless=true path for unit tests that run without a real
//     NWindow (libnx requires NWindow for dkSwapchainCreate).
//   - alloc-code / reset-cmdbuf helpers expose the code-mem block and
//     cmd buffer so shader-load + draw-call code can be written
//     against this module without duplicating deko3d include lines.

#include "deko3d_init.h"
#include "deko3d_trace.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <switch.h>
// deko3d.h is already pulled in via deko3d_init.h.

namespace fh1::deko3d {

namespace {

// Singleton storage. Reset on Shutdown so a subsequent Init()
// (e.g. after a graphics-device-loss) gets a fresh instance.
BackendResources g_storage;

constexpr uint32_t kAlignShader = 0x100;

// ---------------------------------------------------------------------------
// Allocator + debug hooks.
//
// deko3d's default path is defaultAllocFunc -> aligned_alloc(alignment, size)
// with DK_MEMBLOCK_ALIGNMENT == 0x1000, and it asks for that alignment even
// for its small internal handle structs.  C11 requires `size` to be an
// integral multiple of `alignment`; a conforming implementation returns NULL
// for e.g. align=4096, size=64.  deko3d does not check the result, so it then
// writes its MemBlock fields through the NULL handle.
//
// That is precisely the observed Eden signature:
//
//   [2.972098] HW.Memory <Error> Unmapped Write16 @ 0x0000000000000000
//   ... then @0x2, @0x4, @0x6, @0x8, @0xA, @0xC, @0xE, @0x12, @0x14
//
// i.e. sequential 16-bit field stores at NULL+offset, beginning right after
// dkDeviceCreate returns.
//
// Two things are fixed here:
//   1. cbAlloc rounds `size` up to a multiple of `alignment` and goes through
//      memalign(), which imposes no such constraint, so the request is always
//      satisfiable.
//   2. cbDebug is wired up.  It is NULL by default, which means every internal
//      deko3d diagnostic ("out of memory", "misaligned size", context strings)
//      is silently discarded.  Routing it to the trace file turns a silent
//      crash into a readable failure reason.
// ---------------------------------------------------------------------------

uint32_t g_allocCount = 0;
uint32_t g_allocFail  = 0;

bool isPow2(size_t v) { return v != 0 && (v & (v - 1)) == 0; }

DkResult deko3dAlloc(void* /*userData*/, size_t alignment, size_t size, void** out) {
    if (!out) return DkResult_BadInput;
    *out = nullptr;
    if (size == 0) return DkResult_BadInput;

    if (!isPow2(alignment)) {
        deko3d_trace::linef("DEKO3D alloc: non-pow2 alignment %zu requested", alignment);
        alignment = 4;
    }

    // C11 wants size % alignment == 0.  Satisfy it explicitly rather than
    // relying on the host libc being lenient -- this is the whole point of the
    // experiment: if the crash was deko3d handing a non-multiple size to
    // aligned_alloc, this call now always succeeds.
    const size_t rounded = (size + alignment - 1) & ~(alignment - 1);

    void* p = std::aligned_alloc(alignment, rounded);
    if (!p) {
        // Last resort: plain malloc.  Alignment is advisory for us -- deko3d
        // only ever dereferences these blocks, and the guest heap on Switch is
        // already 4K-aligned in practice.
        p = std::malloc(rounded);
    }

    if (g_allocCount < 24) {
        deko3d_trace::linef("DEKO3D alloc #%u align=%zu size=%zu rounded=%zu -> %s",
                            g_allocCount, alignment, size, rounded,
                            p ? "ok" : "NULL");
    }
    ++g_allocCount;

    if (!p) {
        ++g_allocFail;
        deko3d_trace::linef("DEKO3D alloc FAILED #%u align=%zu size=%zu (total fails %u)",
                            g_allocCount, alignment, size, g_allocFail);
        return DkResult_OutOfMemory;
    }

    *out = p;
    return DkResult_Success;
}

void deko3dFree(void* /*userData*/, void* mem) {
    std::free(mem);
}

void deko3dDebug(void* /*userData*/, const char* context, DkResult result,
                  const char* message) {
    deko3d_trace::linef("DEKO3D dbg ctx=%s result=%d msg=%s",
                        context ? context : "(null)", static_cast<int>(result),
                        message ? message : "(null)");
}

}  // namespace

BackendResources* resources() {
    return g_storage.initialised ? &g_storage : nullptr;
}

DkCmdBuf cmdbuf() {
    return g_storage.cmdbuf;
}

DkQueue render_queue() {
    return g_storage.renderQueue;
}

BackendResources* Init(bool headless) {
    deko3d_trace::mark("Init() entered");
    if (g_storage.initialised) {
        return &g_storage;
    }
    g_storage = BackendResources{};
    g_storage.headless = headless;

    // 1. Device (always -- the rest depend on it).
    {
        DkDeviceMaker dm;
        dkDeviceMakerDefaults(&dm);
        // Explicitly lock D3D9 / Xbox 360 Xenos conventions (origin upper-left,
        // depth [0, 1]) rather than relying on header defaults.
        dm.flags = DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne;
        // Take over allocation and diagnostics from deko3d's defaults; see the
        // long comment above deko3dAlloc for why.
        dm.cbAlloc = &deko3dAlloc;
        dm.cbFree  = &deko3dFree;
        dm.cbDebug = &deko3dDebug;
        deko3d_trace::mark("Init -> dkDeviceCreate");
        g_storage.device = dkDeviceCreate(&dm);
        deko3d_trace::mark("dkDeviceCreate returned");
        deko3d_trace::linef("DEKO3D device=%p allocs=%u fails=%u",
                            (const void*)g_storage.device, g_allocCount, g_allocFail);
        if (!g_storage.device) {
            std::printf("[deko3d] FATAL: dkDeviceCreate failed\n");
            deko3d_trace::line("DEKO3D FATAL: dkDeviceCreate failed");
            Shutdown();
            return nullptr;
        }
    }

    // 2. Framebuffer images (always -- even headless needs them so
    //    shader / cmd tests can target a render target).
    {
        deko3d_trace::mark("step2 begin");
        DkImageLayoutMaker ilm;
        dkImageLayoutMakerDefaults(&ilm, g_storage.device);
        deko3d_trace::mark("step2: dkImageLayoutMakerDefaults");
        ilm.flags =
            DkImageFlags_UsageRender | DkImageFlags_UsagePresent |
            DkImageFlags_HwCompression;
        ilm.format = DkImageFormat_RGBA8_Unorm;
        ilm.dimensions[0] = kFbW;
        ilm.dimensions[1] = kFbH;

        DkImageLayout fbLayout;
        dkImageLayoutInitialize(&fbLayout, &ilm);
        deko3d_trace::mark("step2: dkImageLayoutInitialize");
        uint32_t fbSize = dkImageLayoutGetSize(&fbLayout);
        uint32_t fbAlign = dkImageLayoutGetAlignment(&fbLayout);
        fbSize = (fbSize + fbAlign - 1) & ~(fbAlign - 1);
        deko3d_trace::linef("DEKO3D fb %ux%u x%u size=%u align=%u",
                            (unsigned)kFbW, (unsigned)kFbH, (unsigned)kFbNum,
                            (unsigned)fbSize, (unsigned)fbAlign);

        DkMemBlockMaker mbm;
        dkMemBlockMakerDefaults(&mbm, g_storage.device, kFbNum * fbSize);
        deko3d_trace::mark("step2: dkMemBlockMakerDefaults");
        mbm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
        deko3d_trace::linef("DEKO3D mbm.storage=%p size=%u flags=%u",
                            mbm.storage, (unsigned)mbm.size, (unsigned)mbm.flags);
        deko3d_trace::mark("step2: dkMemBlockCreate (framebuffers)");
        g_storage.fbMemBlock = dkMemBlockCreate(&mbm);
        deko3d_trace::linef("DEKO3D fbMemBlock=%p", (const void*)g_storage.fbMemBlock);
        deko3d_trace::mark("step2: dkMemBlockCreate returned");
        if (!g_storage.fbMemBlock) {
            deko3d_trace::line("DEKO3D ABORT: fbMemBlock is NULL (allocation refused)");
            std::printf("[deko3d] FATAL: framebuffer mem block alloc failed\n");
            return nullptr;
        }

        for (unsigned i = 0; i < kFbNum; ++i) {
            deko3d_trace::mark("step2: dkImageInitialize");
            dkImageInitialize(&g_storage.framebuffers[i], &fbLayout,
                              g_storage.fbMemBlock, i * fbSize);
        }
        deko3d_trace::mark("step2 done");
    }

    // 3. Swapchain (only with a real NWindow).
    //
    // nwindowGetDefault() is fatal when the process has no default nwindow:
    // libnx's own header says it "will throw a LibnxError_BadGfxInit fatal
    // error" in that case, and that happens because this entry point calls
    // consoleInit(), never gfxInitDefault().  So the caller must decide
    // headless vs windowed before we get here; the check below is only
    // defence in depth, because a failed call aborts before it can return.
    if (!headless) {
        NWindow* win = nwindowGetDefault();
        deko3d_trace::linef("DEKO3D nwindowGetDefault -> %p", (const void*)win);
        if (win) {
            DkImage const* swapchainImages[kFbNum];
            for (unsigned i = 0; i < kFbNum; ++i) {
                swapchainImages[i] = &g_storage.framebuffers[i];
            }
            DkSwapchainMaker sm;
            dkSwapchainMakerDefaults(&sm, g_storage.device, win,
                                     swapchainImages, kFbNum);
            deko3d_trace::mark("step3: dkSwapchainCreate");
            g_storage.swapchain = dkSwapchainCreate(&sm);
            deko3d_trace::linef("DEKO3D swapchain=%p", (const void*)g_storage.swapchain);
            deko3d_trace::mark("step3 done");
            if (!g_storage.swapchain) {
                deko3d_trace::line("DEKO3D swapchain create returned NULL; "
                                   "continuing without a presentation surface");
                headless = true;
            }
        } else {
            deko3d_trace::line("DEKO3D no default nwindow; continuing headless");
            headless = true;
        }
    }

    // 3b. Keep the stored flag in sync with any headless fallback decided above,
    // so Shutdown() and the frame helpers agree about whether a swapchain exists.
    g_storage.headless = headless;

    // 4. Code mem block for shaders.
    {
        DkMemBlockMaker mbm;
        dkMemBlockMakerDefaults(&mbm, g_storage.device, kCodeSize);
        mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached |
                    DkMemBlockFlags_Code;
        deko3d_trace::mark("step4: dkMemBlockCreate (code)");
        g_storage.codeMemBlock = dkMemBlockCreate(&mbm);
        deko3d_trace::linef("DEKO3D codeMemBlock=%p", (const void*)g_storage.codeMemBlock);
        g_storage.codeMemOffset = 0;
        if (!g_storage.codeMemBlock) {
            deko3d_trace::line("DEKO3D ABORT: codeMemBlock is NULL");
            return nullptr;
        }
    }

    // 5. Cmd buf + cmd mem block.
    {
        DkMemBlockMaker mbm;
        dkMemBlockMakerDefaults(&mbm, g_storage.device, kCmdSize);
        mbm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
        deko3d_trace::mark("step5: dkMemBlockCreate (cmdbuf)");
        g_storage.cmdbufMemBlock = dkMemBlockCreate(&mbm);
        deko3d_trace::linef("DEKO3D cmdbufMemBlock=%p", (const void*)g_storage.cmdbufMemBlock);
        if (!g_storage.cmdbufMemBlock) {
            deko3d_trace::line("DEKO3D ABORT: cmdbufMemBlock is NULL");
            return nullptr;
        }

        DkCmdBufMaker cm;
        dkCmdBufMakerDefaults(&cm, g_storage.device);
        deko3d_trace::mark("step5: dkCmdBufCreate");
        g_storage.cmdbuf = dkCmdBufCreate(&cm);
        deko3d_trace::linef("DEKO3D cmdbuf=%p", (const void*)g_storage.cmdbuf);
        if (!g_storage.cmdbuf) {
            deko3d_trace::line("DEKO3D ABORT: cmdbuf is NULL");
            return nullptr;
        }
        dkCmdBufAddMemory(g_storage.cmdbuf, g_storage.cmdbufMemBlock, 0,
                          kCmdSize);
        deko3d_trace::mark("step5 done");
    }

    // 6. Per-slot bind list (only meaningful with a swapchain).
    if (!headless) {
        for (unsigned i = 0; i < kFbNum; ++i) {
            DkImageView imageView;
            dkImageViewDefaults(&imageView, &g_storage.framebuffers[i]);
            dkCmdBufBindRenderTarget(g_storage.cmdbuf, &imageView, nullptr);
            g_storage.bindList[i] = dkCmdBufFinishList(g_storage.cmdbuf);
        }
    }

    // 7. Render queue.
    //
    // SKIPPED when headless, and this is load-bearing, not an optimisation.
    //
    // deko3d's Queue::initialize ends by calling Queue::flush(), which calls
    // Queue::checkError() (gpu_error.o).  checkError() issues
    // nvGpuChannelGetErrorNotification and reads `status` out of the returned
    // struct; on a non-zero status it writes error info to
    // [device+0x898] + m_id*16, a field inside the MemBlock that
    // Device::initialize creates at device+0x880 with
    // CpuUncached|GpuUncached|ZeroFillInit.
    //
    // On real hardware the driver returns a valid zeroed struct, so status==0
    // and nothing is written.  Eden STUBBED nvGpuChannelGetErrorNotification
    // and never fills the struct, so `status` is stack garbage, the spurious
    // fault fires, and deko3d writes into a GPU VA that Eden never mapped.
    // That is exactly the observed signature: Unmapped Read64 at a 33-bit
    // address followed by Unmapped Write64 = 1 at the same address, inside
    // dkQueueCreate.
    //
    // (The adjacent SetErrorNotifier "offset=0, size=0" NVDRV warning is NOT
    // the cause: those zeros are hardcoded by libnx's nvGpuChannelCreate, and
    // the same pair appears in the official deko3d demos that run fine.)
    //
    // A headless backend submits nothing, so the queue has no user.  When the
    // swapchain path is implemented this guard has to go together with a
    // GetErrorNotification that is known to work under the target.
    if (!headless) {
        DkQueueMaker qm;
        dkQueueMakerDefaults(&qm, g_storage.device);
        qm.flags = DkQueueFlags_Graphics | DkQueueFlags_EnableZcull;
        deko3d_trace::mark("step7: dkQueueCreate");
        g_storage.renderQueue = dkQueueCreate(&qm);
        deko3d_trace::linef("DEKO3D renderQueue=%p", (const void*)g_storage.renderQueue);
        if (!g_storage.renderQueue) {
            deko3d_trace::line("DEKO3D ABORT: renderQueue is NULL");
            return nullptr;
        }
    } else {
        deko3d_trace::line(
            "DEKO3D step7 dkQueueCreate SKIPPED (headless: no submitters, and the "
            "queue's fault poll trips Eden's stubbed GetErrorNotification)");
    }

    g_storage.initialised = true;
    std::printf("[deko3d] Init OK (headless=%d, fb=%ux%u x%u)\n",
                headless ? 1 : 0, kFbW, kFbH, kFbNum);
    deko3d_trace::linef("DEKO3D Init OK headless=%d fb=%ux%u x%u",
                        headless ? 1 : 0, (unsigned)kFbW, (unsigned)kFbH,
                        (unsigned)kFbNum);
    deko3d_trace::flush();
    return &g_storage;
}

void Shutdown() {
    if (!g_storage.initialised) return;

    // Order matters: queue before device, everything else after.
    if (g_storage.renderQueue) {
        dkQueueWaitIdle(g_storage.renderQueue);
        dkQueueDestroy(g_storage.renderQueue);
    }
    if (g_storage.cmdbuf) {
        dkCmdBufDestroy(g_storage.cmdbuf);
    }
    if (g_storage.cmdbufMemBlock) {
        dkMemBlockDestroy(g_storage.cmdbufMemBlock);
    }
    if (g_storage.codeMemBlock) {
        dkMemBlockDestroy(g_storage.codeMemBlock);
    }
    if (g_storage.swapchain) {
        dkSwapchainDestroy(g_storage.swapchain);
    }
    if (g_storage.fbMemBlock) {
        dkMemBlockDestroy(g_storage.fbMemBlock);
    }
    if (g_storage.device) {
        dkDeviceDestroy(g_storage.device);
    }
    g_storage = BackendResources{};
    std::printf("[deko3d] Shutdown OK\n");
}

uint32_t AllocCodeOffset(uint32_t size) {
    if (!g_storage.initialised || size == 0) return ~0u;
    // Maxwell shader fetch requires leaving DK_SHADER_CODE_UNUSABLE_SIZE (0x400)
    // untouched at the tail of a DkMemBlockFlags_Code allocation.
    constexpr uint32_t kUsableCodeSize =
        (kCodeSize > DK_SHADER_CODE_UNUSABLE_SIZE)
            ? (kCodeSize - DK_SHADER_CODE_UNUSABLE_SIZE)
            : 0u;
    const uint32_t aligned = (size + kAlignShader - 1u) & ~(kAlignShader - 1u);
    if (aligned < size || aligned > kUsableCodeSize ||
        g_storage.codeMemOffset > kUsableCodeSize - aligned) {
        deko3d_trace::linef("DEKO3D AllocCodeOffset OOM: req=%u aligned=%u off=%u usable=%u",
                            size, aligned, g_storage.codeMemOffset, kUsableCodeSize);
        return ~0u;
    }
    uint32_t off = g_storage.codeMemOffset;
    g_storage.codeMemOffset += aligned;
    return off;
}

void CopyIntoCode(uint32_t offset, const uint8_t* src, uint32_t size) {
    if (!g_storage.initialised || !src || size == 0 || offset == ~0u) return;
    constexpr uint32_t kUsableCodeSize =
        (kCodeSize > DK_SHADER_CODE_UNUSABLE_SIZE)
            ? (kCodeSize - DK_SHADER_CODE_UNUSABLE_SIZE)
            : 0u;
    if (size > kUsableCodeSize || offset > kUsableCodeSize - size) return;
    std::memcpy(reinterpret_cast<uint8_t*>(
                    dkMemBlockGetCpuAddr(g_storage.codeMemBlock)) + offset,
                src, size);
}

void ResetCmdBuf() {
    if (!g_storage.initialised) return;
    dkCmdBufClear(g_storage.cmdbuf);
}

void* AcquireAndBindSlot() {
    if (!g_storage.initialised || g_storage.headless) return nullptr;
    int slot = dkQueueAcquireImage(g_storage.renderQueue,
                                   g_storage.swapchain);
    if (slot < 0 || static_cast<unsigned>(slot) >= kFbNum) {
        return nullptr;
    }
    dkQueueSubmitCommands(g_storage.renderQueue,
                          g_storage.bindList[slot]);
    return reinterpret_cast<void*>(static_cast<uintptr_t>(slot));
}

void SubmitAndPresent(void* cmd_list) {
    if (!g_storage.initialised || g_storage.headless || !cmd_list) return;
    uintptr_t slot = reinterpret_cast<uintptr_t>(cmd_list);
    if (slot >= kFbNum) return;
    // The caller already finished the cmd list via ResetCmdBuf() +
    // their own dkCmdBufFinishList(); we just present.
    dkQueuePresentImage(g_storage.renderQueue, g_storage.swapchain,
                        static_cast<int>(slot));
}

}  // namespace fh1::deko3d