// SPDX-License-Identifier: BSD-3-Clause
// deko3d_graphics_system.cpp - rexgpu-deko3d backend's IGraphicsSystem impl.
//
// Now derives from rex::system::IGraphicsSystem instead of replicating its
// vtable by hand. The runtime's LoadGpuPlugin can cast rex_gpu_create()'s
// void* to rex::system::IGraphicsSystem* and call any virtual safely.

#include "deko3d_graphics_system.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "deko3d_init.h"
#include "deko3d_trace.h"

namespace fh1::deko3d {

SwitchGraphicsSystem::SwitchGraphicsSystem() = default;

SwitchGraphicsSystem::~SwitchGraphicsSystem() {
  ShutdownImpl();
}

bool SwitchGraphicsSystem::Initialize(bool headless) {
  if (initialised_) return true;
  deko3d_trace::mark("SwitchGraphicsSystem::Initialize -> Init()");
  auto* res = fh1::deko3d::Init(headless);
  deko3d_trace::mark("Init() returned");
  if (!res) {
    std::printf("[deko3d-gs] Init failed\n");
    deko3d_trace::line("DEKO3D Init() returned null");
    return false;
  }
  initialised_ = true;
  headless_    = headless;
  std::printf("[deko3d-gs] SwitchGraphicsSystem::Initialize OK\n");
  deko3d_trace::line("DEKO3D SwitchGraphicsSystem::Initialize OK");
  return true;
}

void SwitchGraphicsSystem::ShutdownImpl() {
  if (!initialised_) return;
  fh1::deko3d::Shutdown();
  initialised_ = false;
  headless_    = false;
  std::printf("[deko3d-gs] SwitchGraphicsSystem::ShutdownImpl OK\n");
}

// --- IGraphicsSystem overrides -----------------------------------------------

// The SDK defines:
//   namespace rex { typedef uint32_t X_STATUS;
//                    #define X_STATUS_SUCCESS       ((X_STATUS)0x00000000L)
//                    #define X_STATUS_UNSUCCESSFUL  ((X_STATUS)0xC0000001L) }
// The macros expand to `((X_STATUS)...)`, and X_STATUS is *only* reachable
// as rex::X_STATUS. Writing `rex::X_STATUS_SUCCESS` would expand to
// `((rex::X_STATUS)...)` which then names a type that does not exist in
// the rex:: namespace -- the typedef is global-by-name within that
// namespace but the macro's `X_STATUS` resolves to the same global name,
// which is not visible from `namespace fh1::deko3d`. Use the underlying
// numeric constants and cast, so the values stay consistent with the SDK
// without re-running its broken macro expansion.
constexpr rex::X_STATUS kStatusSuccess      = static_cast<rex::X_STATUS>(0x00000000u);
constexpr rex::X_STATUS kStatusUnsuccessful = static_cast<rex::X_STATUS>(0xC0000001u);

rex::X_STATUS SwitchGraphicsSystem::SetupPresentation(
    rex::ui::WindowedAppContext* app_context) {
  // The window belongs to the rex::ui layer, not to deko3d.  This backend was
  // created headless on purpose, so there is no swapchain to set up and the
  // call is a no-op beyond guaranteeing the device exists.
  if (!initialised_) {
    if (!Initialize(/*headless=*/true)) return kStatusUnsuccessful;
  }
  (void)app_context;
  deko3d_trace::line("DEKO3D SetupPresentation: no-op (headless, runtime owns the window)");
  return kStatusSuccess;
}

rex::X_STATUS SwitchGraphicsSystem::SetupGuestGpu(
    rex::runtime::FunctionDispatcher* function_dispatcher,
    rex::system::KernelState* kernel_state) {
  if (!initialised_) {
    if (!Initialize(/*headless=*/true)) return kStatusUnsuccessful;
  }
  (void)function_dispatcher;
  (void)kernel_state;
  return kStatusSuccess;
}

void SwitchGraphicsSystem::Shutdown() {
  ShutdownImpl();
}

void SwitchGraphicsSystem::SetInterruptCallback(uint32_t callback, uint32_t user_data) {
  // The guest's graphics ISR.  xboxkrnl_video.cpp's
  // VdSetGraphicsInterruptCallback_entry forwards the guest's registration
  // here; the base class records it in the program-wide
  // rex::system::GpuInterruptCallback that the host's vblank dispatcher
  // fires.  Without this the registration was dropped on the floor and the
  // guest's ISR - the thing that flips the primary surface and raises the
  // guest's vblank event - never ran.
  //
  // The base implementation is called explicitly (not through a virtual
  // dispatch) so there is exactly one place that owns the storage.
  rex::system::IGraphicsSystem::SetInterruptCallback(callback, user_data);
  deko3d_trace::linef("DEKO3D SetInterruptCallback(%08x, %08x)", callback, user_data);
  std::printf("[deko3d-gs] SetInterruptCallback(%08x, %08x)\n", callback, user_data);
}

SwitchGraphicsSystem* CreateGraphicsSystem(bool headless) {
  auto* gs = new SwitchGraphicsSystem();
  if (!gs->Initialize(headless)) {
    delete gs;
    return nullptr;
  }
  return gs;
}

}  // namespace fh1::deko3d

// ---------------------------------------------------------------------------
// C-ABI factory exports (rexgpu-deko3d plugin ABI).
// ---------------------------------------------------------------------------

extern "C" {

uint32_t rex_gpu_abi_version() {
  // Matches rex::system::kGpuPluginAbiVersion (rex/system/gpu_plugin.h:32).
  return rex::system::kGpuPluginAbiVersion;
}

const char* rex_gpu_backend_name() {
  return "deko3d";
}

// ABI: rex::system::GpuCreateFn (rex/system/gpu_plugin.h:47).
//   IGraphicsSystem* (*)(uint32_t abi_version, const GpuCreateInfo* info)
// The runtime's LoadGpuPlugin calls this via the typed function pointer.
rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info) {
  deko3d_trace::mark("rex_gpu_create entered");
  if (abi_version != rex::system::kGpuPluginAbiVersion) {
    std::printf("[deko3d] ABI mismatch: got 0x%08x, want 0x%08x\n",
                abi_version, rex::system::kGpuPluginAbiVersion);
    deko3d_trace::linef("DEKO3D ABI mismatch got 0x%08x want 0x%08x",
                        abi_version, rex::system::kGpuPluginAbiVersion);
    return nullptr;
  }
  // Optional backend selector: "deko3d" / "any" are accepted; others
  // signal "wrong backend" so the loader can try the next plugin.
  if (info && info->backend && std::strcmp(info->backend, "deko3d") != 0 &&
      std::strcmp(info->backend, "any") != 0) {
    deko3d_trace::linef("DEKO3D backend selector rejected: %s", info->backend);
    return nullptr;
  }
  deko3d_trace::mark("rex_gpu_create -> CreateGraphicsSystem");
  // headless decides whether dkQueueCreate runs at all (deko3d_init.cpp gates it
  // on `if (!headless)`), and a headless backend has no submit queue, so no frame
  // can ever be presented. "No picture after 420 s" is therefore a property of the
  // build, not a symptom of the guest, and it is useless as a progress signal.
  //
  // It is a config decision rather than a hard-coded true because a 45-minute
  // full rebuild is the only way to change it, and there are two hypotheses that
  // look identical from the outside: (a) the queue really cannot be created
  // because of the fault poll, and (b) it can, and the guest simply never draws.
  // One build that can do both settles it without spending another cycle per
  // guess. Default is unchanged (headless), so a build with no config file
  // behaves exactly as before.
  //
  // sdmc:/fh1_deko3d.cfg, one line, `headless=0` to try the windowed path.
  bool headless = true;
  if (std::FILE* cfg = std::fopen("sdmc:/fh1_deko3d.cfg", "r")) {
    char line[64] = {0};
    if (std::fgets(line, sizeof(line), cfg)) {
      if (std::strstr(line, "headless=0")) {
        headless = false;
      }
    }
    std::fclose(cfg);
    deko3d_trace::linef("DEKO3D fh1_deko3d.cfg -> headless=%d", headless ? 1 : 0);
  }
  // The remaining concern with headless=false is nwindowGetDefault(): without a
  // default nwindow libnx throws LibnxError_BadGfxInit, and getting one means
  // gfxInitDefault(), which would put deko3d in competition with the
  // rex::ui::WindowedAppContext for the framebuffer. The XEX runtime owns
  // presentation; deko3d is only its device. That trade-off is the caller's to
  // make now, deliberately, rather than by omission.
  auto* gs = fh1::deko3d::CreateGraphicsSystem(headless);
  deko3d_trace::mark("CreateGraphicsSystem returned");
  deko3d_trace::linef("DEKO3D CreateGraphicsSystem(headless=%d) -> %s", headless ? 1 : 0,
                      gs ? "non-null" : "NULL");
  return static_cast<rex::system::IGraphicsSystem*>(gs);
}

}  // extern "C"