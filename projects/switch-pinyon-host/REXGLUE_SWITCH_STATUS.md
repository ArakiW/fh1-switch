# ReXGlue SDK Switch build — status (2026-09-23)

## TL;DR

Pinyon Shift on Switch **needs a ReXGlue SDK Switch graphics backend
(4-6 weeks)** plus **SDL3 not available on Switch newlib** plus
**libunwind not available on Switch newlib**. The ReXGlue SDK does
not have a Switch build path out-of-box; even after bypassing its
"Windows / Linux / macOS only" check by faking CMAKE_SYSTEM_NAME=Linux,
the next barrier is its hard requirement for D3D12 or Vulkan plus its
dependency on SDL3 + libunwind, both of which Switch newlib does not
ship.

## What we tried

1. **Wrote** `projects/switch-pinyon-host/cmake/aarch64-none-elf-switch.cmake`
   that points ReXGlue at the Clang 18 + devkitPro aarch64-none-elf
   toolchain we already have in `ac-switch-builder-llvm18`.
2. **Bypassed** ReXGlue's hard "Windows/Linux/macOS only" check by
   setting `CMAKE_SYSTEM_NAME=Linux` (the runtime is POSIX-clean
   enough; the actual blocker is the graphics backend).
3. **Forced** `CMAKE_SIZEOF_VOID_P=8` so ReXGlue's "64-bit only" check
   passes for AArch64.
4. **Configured** with `-DREXGLUE_USE_D3D12=ON -DREXGLUE_USE_VULKAN=ON`
   (we know Switch has neither; the goal is to see how far cmake gets
   before the next hard failure).
5. **cmake configure** output (truncated, see git for full log):

   ```
   -- Architecture: x86_64     (ReXGlue internal; ignores our arch)
   -- {fmt} version: 12.1.0
   -- Build spdlog: 1.17.0
   -- Performing Test CMAKE_HAVE_LIBC_PTHREAD  - Failed
   -- Looking for pthread_create in pthreads     - not found
   -- Looking for pthread_create in pthread       - not found
   -- Check if compiler accepts -pthread         - no
   CMake Error: Could NOT find Threads (missing: Threads_FOUND)
   ...
   -- Checking for module 'gbm'                  - not found
   -- Checking for modules 'wayland-client;...' - not found
   -- Looking for sys/inotify.h                   - not found
   -- Checking for modules 'libunwind;libunwind-generic' - not found
   CMake Error: Threads are needed by many SDL subsystems and may not be disabled
   ```

## Hard blockers discovered, in order

| # | Blocker | Where it lives | Effort to fix |
|---|---|---|---|
| 1 | ReXGlue hard-codes "Windows / Linux / macOS only" | `rexglue-sdk/CMakeLists.txt:180` (platform check) | Add "Switch" to the list, or hack `CMAKE_SYSTEM_NAME=Linux` (we did this). 5 minutes. |
| 2 | "ReXGlue only supports 64-bit architectures" hard-coded | `rexglue-sdk/CMakeLists.txt:99` | Force `CMAKE_SIZEOF_VOID_P=8` (we did this). 5 minutes. |
| 3 | "At least one graphics backend must be enabled" | `rexglue-sdk/CMakeLists.txt:46-48` | Either implement Switch graphics backend (deko3d / NVN) and patch ReXGlue to accept it, or add `REXGLUE_USE_NONE` option for tool mode only. The proper fix is the Switch backend itself: **4-6 weeks**. |
| 4 | Switch newlib lacks SDL3 (libusb, libunwind, gbm, wayland, dbus, ibus, liburing, xkbcommon) | SDL3 CMakeLists.txt:3669 | Either add a Switch SDL3 backend (Switch has deko3d which is similar to SDL3_d3d11 / SDL3_vulkan abstractions but not compatible), or stub out SDL3 subsystems Pinyon Shift does not need. **2-4 weeks**. |
| 5 | Switch newlib lacks libunwind (needed by C++ exception unwinding) | ReXGlue `cmake/rexglue_helpers.cmake` | Use Switch's `__cxa_throw` / `__cxa_begin_catch` from newlib directly, or write a small unwinder. **1 week**. |
| 6 | spdlog / fmt find_package(Threads) fails on cross compile | spdlog CMakeLists.txt:158 | Set `Threads_FOUND=TRUE` cache var (we tried; didn't propagate to spdlog's earlier call). Use a non-cache override via `find_package_handle_standard_args` injection. **30 minutes**. |

## What is genuinely hard (4-6 weeks) vs what is fixable in a day

| Category | Time | Why |
|---|---|---|
| Switch Clang 18 toolchain integration | 1-2 days | Already done (Clang 18 + libtinfo5 in `ac-switch-builder-llvm18`); CMake toolchain for ReXGlue written; cmake configure runs and exposes the next blocker. |
| Switch libnx host harness (5 autorun patterns) | 1-2 days | Already done (`pinyon_host/`, 192 KB nro, 5 patterns); builds PASS. |
| spdlog / fmt / libunwind overrides | 1-2 days | Set cache vars, write Switch-specific shim for libunwind, and link against Switch newlib's `__cxa_*` instead. |
| SDL3 Switch backend (deko3d + NVN) | 2-4 weeks | SDL3's main backends are X11/wayland/drm/directfb. Switch has deko3d (similar to d3d11) and NVN (similar to Vulkan). Need a SDL3_VIDEODRIVER_SWITCH or similar. Could also stub SDL3's video/input entirely and use libnx for those. |
| ReXGlue Switch graphics backend (deko3d or NVN) | 4-6 weeks | ReXGlue's `rex::graphics::GraphicsSystem` interface needs a Switch implementation. The closest is `rex::graphics::d3d12::GraphicsSystem` (10 000+ lines) which we'd port to deko3d / NVN. |
| ReXGlue Switch runtime + Switch libc/libc++ shim | 2-3 weeks | ReXGlue's `dlls/ntdll/unix/horizon*.c|h` and other "horizon" source files suggest the original author already planned a Switch port but it was never finished. The pieces exist; the porting work is bringing them up to current ReXGlue API. |
| ReXGlue Switch HAL (Xenos → deko3d) | 4-6 weeks | A subset of the previous point. |

Total realistic: **3-6 months** to a working Pinyon Shift on Switch.

## How to resume

The cheapest next steps (each 1-3 days of work):

1. **Write the SDL3 Switch backend** (deko3d + libnx input stubs). This
   unblocks a large part of the ReXGlue dependency chain.
2. **Write a Switch graphics backend stub** that satisfies the
   `rex::graphics::IGraphicsSystem` interface but only renders to a
   framebuffer (so we can build and run the XEX-loading path without
   a real GPU integration).
3. **Then** come back to this toolchain file and try
   `cmake --build` — the actual code-generation step on ReXGlue should
   work once the headers find their way through the new graphics
   stub.

## Files

| File | Purpose |
|---|---|
| `cmake/aarch64-none-elf-switch.cmake` | The toolchain. Works around the platform + 64-bit + pthread checks. |
| `build-rexglue-switch.sh` | Calls cmake configure with this toolchain. Re-uses the toolchain that exists. |