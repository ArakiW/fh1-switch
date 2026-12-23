// SPDX-License-Identifier: BSD-3-Clause
// deko3d_graphics_system.h - rexgpu-deko3d backend's IGraphicsSystem impl.
//
// Now derives from the real rex::system::IGraphicsSystem header
// (rex/system/interfaces/graphics.h). The host header compiles cleanly on
// the Switch toolchain because the rex/platform/switch_posix shim handles
// the trimmed newlib surface (POSIX types, BSD sockets, off64_t, timegm,
// endian.h). The class provides its own field layout, but inherits the
// exact vtable shape from the host, so the runtime cast
//   static_cast<rex::system::IGraphicsSystem*>(rex_gpu_create(...))
// is type-correct rather than relying on byte-for-byte ABI mirroring.

#pragma once

#include <cstdint>

// Real host interface -- guarded by the Switch shim that the SDK already
// provides via rex/platform/switch_posix.h (transitively pulled in through
// rex/platform.h, which is included by the IGraphicsSystem header chain).
#include <rex/system/interfaces/graphics.h>
#include <rex/system/gpu_plugin.h>  // kGpuPluginAbiVersion + GpuCreateInfo + GpuCreateFn

#include "deko3d_init.h"

namespace rex::runtime { class FunctionDispatcher; }
namespace rex::system  { class KernelState; }
namespace rex::ui      { class WindowedAppContext; class GraphicsProvider; class Presenter; }

// Plugin ABI matches rexglue-sdk/include/rex/system/gpu_plugin.h:
//   using GpuCreateFn = IGraphicsSystem* (*)(uint32_t, const GpuCreateInfo*);
//   inline constexpr uint32_t kGpuPluginAbiVersion = 1;
// Re-deriving from IGraphicsSystem exposes GpuCreateFn's exact signature
// here -- no more guessing. The host's LoadGpuPlugin resolves the symbol
// and calls it through the typed function pointer.
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
extern "C" uint32_t  rex_gpu_abi_version();
extern "C" const char* rex_gpu_backend_name();

namespace fh1::deko3d {

// Concrete IGraphicsSystem for the Switch. Owns a deko3d device via the
// shared fh1::deko3d::Init/Shutdown helpers.
class SwitchGraphicsSystem final : public rex::system::IGraphicsSystem {
 public:
  SwitchGraphicsSystem();
  ~SwitchGraphicsSystem() override;

  SwitchGraphicsSystem(const SwitchGraphicsSystem&) = delete;
  SwitchGraphicsSystem& operator=(const SwitchGraphicsSystem&) = delete;

  // IGraphicsSystem pure virtuals.
  rex::X_STATUS SetupPresentation(rex::ui::WindowedAppContext* app_context) override;
  rex::X_STATUS SetupGuestGpu(rex::runtime::FunctionDispatcher* function_dispatcher,
                              rex::system::KernelState* kernel_state) override;
  bool has_presentation() const override { return initialised_ && !headless_; }
  void Shutdown() override;

  // Optional capabilities -- the host-side IGraphicsSystem provides sane
  // defaults (provider()/presenter() return nullptr; the SetInterrupt/
  // InitializeRingBuffer/etc. no-ops). Override the ones we actually wire.

  // The guest registers its graphics ISR here (xboxkrnl_video.cpp's
  // VdSetGraphicsInterruptCallback_entry forwards to this).  The base class
  // records it in the program-wide GpuInterruptCallback that the host's
  // vblank dispatcher fires; this override only adds a trace line so the
  // registration is visible in the log.
  void SetInterruptCallback(uint32_t callback, uint32_t user_data) override;

  // Internal helpers used by the standalone .nro harness too.
  bool Initialize(bool headless = false);
  void ShutdownImpl();

 private:
  bool initialised_ = false;
  bool headless_    = false;
};

SwitchGraphicsSystem* CreateGraphicsSystem(bool headless = false);

}  // namespace fh1::deko3d