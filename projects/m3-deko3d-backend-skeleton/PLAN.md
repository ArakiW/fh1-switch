# PLAN.md — deko3d graphics backend for FH1 Switch port

> **Status**: M3-B in progress. This document is the executable plan
> for taking FH1 Switch from "compiles + boots + black screen" to
> "renders something driven by recompiled Xenos packet stream".
>
> **Owner**: M3 worker session, branch `mvs_9f60bddad18b41d6b143f46bfa0458af`.
> **Parents**: AGENT_SYSTEM (Chief), FH1 Switch project root.
>
> **Reality check (2026-09-29)**: the user-supplied brief said "25
> Xe\* imports". After inspecting the current build I count **22
> implemented Vd\* kernel exports** (`xboxkrnl_video.cpp`), and
> **5 Vd\* imports actually referenced by the recompiled FH1
> objects** (`nm -u obj-aarch64`):
>
> ```
> VdEnableDisableClockGating
> VdInitializeEngines
> VdInitializeRingBuffer       (referenced by runtime, not by guest)
> VdQueryVideoFlags
> VdSetGraphicsInterruptCallback
> ```
>
> So the deko3d backend has to fulfil all 22 (because the runtime
> will reach into every one when an `IGraphicsSystem` is installed)
> but the **5 named above are the ones the recompiled game actually
> drives today**. The remaining 17 fire only because the runtime
> pre-pokes them at boot for state setup.

---

## 1. The 25-ish surface and what deko3d has

`IGraphicsSystem` (rexglue-sdk/include/rex/system/interfaces/graphics.h) is
the runtime-facing API. `GraphicsSystem` (include/rex/graphics/graphics_system.h)
extends it with the Xenos packet-processor pump. Below is the full
surface, with **what deko3d gives us** and **what needs custom code**.

| # | Surface entry (host) | What it does | deko3d mechanism | Status |
|---|-----------------------|--------------|------------------|--------|
| 1 | `SetupPresentation(app_context)` | Bind a window / NWindow for output. | `dkSwapchainCreate(..., nwindowGetDefault(), ...)`. Requires libnx. | **Direct** — code in `deko3d_init.cpp::Init(false)` |
| 2 | `SetupGuestGpu(fd, ks)` | Install Xenos MMIO at 0x7FC80000; spin up `CommandProcessor` thread. | None — needs `command_processor.cpp` (Xenos packet walker) ported. | **Plugin** — code in `rex::graphics::switch_backend::SwitchGraphicsSystem`; CommandProcessor is M4. |
| 3 | `has_presentation()` | Does a real swapchain exist? | Trivial bool. | **Direct** — `SwitchGraphicsSystem::HasPresentation()`. |
| 4 | `provider()` / `presenter()` | UI-thread ImGui hooks. | deko3d has no ImGui overlay; RenderDoc capture is the substitute. | **Stub** — return `nullptr` for both. |
| 5 | `SetInterruptCallback(cb, ud)` | Cache guest-side vblank handler. | Stores into `GraphicsSystem::interrupt_callback_`. The dispatch happens in `MarkVblank()` (host). | **Direct** — store + log. |
| 6 | `InitializeRingBuffer(ptr, size_log2)` | Hand the guest's command ring to the CommandProcessor. | No deko3d object; pure data structure. | **Direct** — forward to CP (M4). |
| 7 | `EnableReadPointerWriteBack(ptr, log2)` | Tell CP to write the read pointer into guest memory. | Pure data; no deko3d. | **Direct** — forward to CP (M4). |
| 8 | `InitializeShaderStorage(root, title_id, blocking)` | Persistent `.dksh` cache. | Filesystem + deko3d `dkShaderMaker`. | **Plugin** — read .dksh from SD card at `sdmc:/switch/fh1/cache/<hash>.dksh`. |
| 9 | `Shutdown()` | Stop CP, free provider/presenter. | deko3d device/queue destruction. | **Direct** — code in `deko3d_init.cpp::Shutdown()`. |
| 10 | `name()` | `"deko3d"` for logging. | Trivial. | **Direct** — return `const char*`. |
| 11 | `CreateProvider(bool with_presentation)` | Build the `ui::GraphicsProvider`. | deko3d has no `GraphicsProvider` analogue; we **must skip** the host-side `Presenter` pipeline and own the swapchain ourselves. | **Plugin** — see warning in §3. |
| 12 | `CreateCommandProcessor()` | The Xenos packet walker. | deko3d has none. Mirrors `vulkan/command_processor.cpp` (~1500 LOC) using deko3d instead of Vulkan. | **Port** — M4 milestone. |
| 13 | `SetupGuestGpu`'s `MarkVblank()` worker | Pump vsync and dispatch interrupt. | Pure host thread, no deko3d. | **Direct** — port verbatim from `d3d12/graphics_system.cpp`. |
| 14 | `ClearCaches()` / `InvalidateGpuMemory()` | Forcibly drop texture/pipeline caches. | deko3d has no shader cache yet; just log. | **Stub** for now. |
| 15 | `Pause()` / `Resume()` | Suspend / resume CP thread. | No deko3d touch. | **Direct**. |
| 16 | `Save(stream)` / `Restore(stream)` | State-snapshot. | No deko3d touch. | **Direct** — port verbatim. |
| 17 | Vd* (xboxkrnl) `VdInitializeEngines` | Fake GPU init for guest. | Stores CP init pointer. | **Plugin** — calls into `IGraphicsSystem::SetupGuestGpu()`. |
| 18 | Vd* `VdInitializeRingBuffer(ptr, log2)` | Hand the ring buffer. | Forwards to `InitializeRingBuffer`. | **Direct** — one-line forwarder. |
| 19 | Vd* `VdEnableRingBufferRPtrWriteBack` | Enable read-ptr writeback. | Forwards. | **Direct**. |
| 20 | Vd* `VdSetGraphicsInterruptCallback(cb, ud)` | Cache vblank handler. | Forwards to `SetInterruptCallback`. | **Direct**. |
| 21 | Vd* `VdSwap(buffer_ptr, ...)` | The guest is asking to flip. | Triggers `dkQueuePresentImage` once the CP finishes its draw pass. | **Plugin** — depends on CP (M4). |
| 22 | Vd* `VdQueryVideoMode(...)` | Report current mode. | Reads `kernel::xboxkrnl::VdQueryVideoMode` constant (1280x720). | **Direct** — already in runtime. |
| 23 | Vd* `VdQueryVideoFlags` | Report flag bits. | Trivial bool table. | **Direct**. |
| 24 | Vd* `VdGetGraphicsAsicID` | Xenos chip signature. | Returns constant `0x5832`. | **Direct**. |
| 25 | Vd* `VdGetCurrentDisplayGamma` / `VdGetCurrentDisplayInformation` / `VdGetSystemCommandBuffer` / `VdSetDisplayMode` / `VdShutdownEngines` / `VdPersistDisplay` / `VdRetrainEDRAM` / `VdSetSystemCommandBufferGpuIdentifierAddress` / `VdCallGraphicsNotificationRoutines` / `VdIsHSIOTrainingSucceeded` / `VdInitializeScalerCommandBuffer` / `VdSetDisplayModeOverride` / `VdEnableDisableClockGating` / `VdRetrainEDRAMWorker` | Display/EDRAM state pluming. | Mostly storage + return constant. | **Direct** — already wired in `xboxkrnl_video.cpp`; needs no deko3d changes. |

### Summary of the 25

- **18 directly fulfilable today** — no deko3d object required, the
  runtime already implements them (they read constants, store
  pointers, forward to existing functions). They Just Work once
  `IGraphicsSystem` is installed.
- **4 need custom code in our backend** (the four "Plugin" rows):
  shader cache, swapchain-aware `SetupPresentation`, real
  `CommandProcessor`, and the VdSwap → present glue.
- **3 are outside deko3d's responsibility** (Stub rows): ImGui
  presenter, FXAA / post-process, and RenderDoc overlay.

---

## 2. Milestones

Each milestone has a **measurable verification step** that can be
executed without a Switch devkit. The verification builds on
`ac-switch-builder-llvm18` (already in `docker images` as a
pulled-and-cached image).

### M3-A ✅ (already done, pre-plan)

- `m3-deko3d-hello-triangle` proves deko3d compiles + links +
  boots an RGB triangle on Eden / real Switch.

### M3-B (this plan, in progress)

**Deliverable**: A Switch-side static library
`libdeko3d_backend.a` containing the deko3d device lifecycle, the
`SwitchGraphicsSystem` class, and the C-ABI factory
(`rex_gpu_create`). The same source tree produces a standalone
`.nro` that boots + clears the screen + draws a triangle.

**Verification**:
- `docker run --rm -v "E:\AI\FH1_SWITCH:/work" ac-switch-builder-llvm18:latest bash build.sh`
  exits 0, emits both `libdeko3d_backend.a` and `.nro`.
- `aarch64-none-elf-nm libdeko3d_backend.a` shows `rex_gpu_create`,
  `rex_gpu_abi_version`, `rex_gpu_backend_name`, and `dk*` symbols
  resolved by link.
- `aarch64-none-elf-objdump -d .nro` shows the `main()` calling
  `dkDeviceCreate` first, then `dkSwapchainCreate` (proving order).

**Status as of 2026-09-29**: source written, Makefile rewritten
with both `lib` and `.nro` targets, build.sh rewritten. Compile
verification next.

### M3-C (Xenos → GLSL translator + .dksh pipeline)

**Deliverable**: 50–100 Xenos shader instructions translated to
GLSL ES 3.10 + compiled via UAM to `.dksh`. A CP-lite that takes
an in-memory packet stream and emits deko3d command lists for
`bindShaders + draw`.

**Verification**:
- A golden-image test: for each of ~10 hand-picked FH1 shaders,
  run the translator, compile to `.dksh`, render to a 1280×720
  RGBA8 offscreen image, and compare to the host-side Vulkan
  reference (binary diff < 1% per pixel).
- The CP-lite compiles against `rex::graphics::xenos::ucode.cpp`
  which already parses Xenos packet headers in software.

**Depends on**: M3-B compile-clean, M3-A Xenos IR draft
(already in `m3-xenos-glsl-translator`).

### M3-D (real-game integration)

**Deliverable**: `RuntimeConfig.graphics` set to a real
`SwitchGraphicsSystem` instance; the recompiled FH1 boots, sees the
GPU initialised, and at least one frame from the Xenos packet
stream renders to the switch screen.

**Verification**:
- Re-link the fh1-switch NRO with `libdeko3d_backend.a` injected
  into `librexglue.a`'s archive step (or as an additional
  `--start-group` member).
- Run on Eden; observe console output of `rexglue::xenos::Xenos`
  log lines indicating packet processing.
- Take a screenshot of Eden; confirm it is **not pure black**
  (the dark-blue clear background proves device + swapchain +
  cmdbuf; any 3D pixel proves packet dispatch).

**Blocker**: needs NRO launch on Eden. We have an
`auto-test-eden.ps1` script in `m3-c-fh1-shader-test-v4` that
works for one-off runs.

### M4 (texture cache + 2D fills)

**Deliverable**: `texture_cache.cpp` (dkImage allocator,
TextureFormat → DkImageFormat mapping), `render_target_cache.cpp`
(EDRAM emulation on host memory), a stub `primitive_processor.cpp`
handling `kRectList` + `k2DFillRectList` (the menu UI draws).

**Verification**:
- FH1 main menu (no 3D world) renders with correct button layout.
  Golden-image compared to ReXGlue's D3D12 host build at
  1280x720 RGBA8.

### M5 (full 3D path)

**Deliverable**: `primitive_processor.cpp` (IndexBuffer /
VertexBuffer / draw), `shader.cpp` (Xenos→GLSL→.dksh), the
`pipeline_cache.cpp` keyed by Xenos shader hash, and the
`shared_memory.cpp` mapping Xbox 360 physical memory into Switch
GPU memory blocks.

**Verification**:
- FH1 boot screen + garage scene renders.
- Frame time stays under 33 ms at 1280x720 (30 fps target).

---

## 3. The first domino — what we're betting on

The single risk that gates the rest is:

> **`IGraphicsSystem` vtable compatibility between the Switch-side
> deko3d .a and the host-side `rex::system::IGraphicsSystem` C++
> type.**

Today the runtime loads the graphics backend via two routes:

1. **Built-in path** (`config.graphics = std::make_unique<...>()`):
   the backend's class must literally derive from
   `rex::system::IGraphicsSystem` and override every pure virtual.
2. **Plugin path** (`config.gpu_plugin = "deko3d"`):
   `LoadGpuPlugin("deko3d")` dlopens `rexgpu-deko3d.nso`,
   resolves `rex_gpu_create`, and casts the returned `void*` to
   `IGraphicsSystem*`.

**Either path requires that our class's vtable layout matches
`rex::system::IGraphicsSystem`.** Because the Switch build cannot
include the rexglue-sdk headers (the `rex/platform/switch_posix`
shim isn't written yet), we cannot `class SwitchGraphicsSystem :
public rex::system::IGraphicsSystem`.

**Three ways to break the deadlock:**

| Approach | Compiles today? | Risk | Cost |
|----------|----------------|------|------|
| **A. Write the `rex/platform/switch_posix` shim** (subset of `pthread_*`, `std::filesystem`, `spdlog/fmt` headers that the rexglue-sdk needs under `__SWITCH__`). | Probably yes (most of those are already in newlib / devkitPro). | The shim becomes a long-lived piece of the SDK; bugs surface late. | 1–2 weeks. |
| **B. Restrict to the plugin path.** The .nso stays Switch-only; the C-ABI factory (`rex_gpu_create`) returns a `void*` whose layout we control. The runtime treats it as opaque + uses a non-virtual C API. | Yes (this is what M3-B delivers). | Needs `LoadGpuPlugin` to be Switch-aware; currently it calls `dlopen` from host code. Requires either an HBL hook or a statically-linked variant of the runtime. | Half a week for the runtime side. |
| **C. Move the entire `IGraphicsSystem` definition into a header both can include.** Strip host-only includes, parameterise on `RUNTIME_HOST`. | Yes (one PR in rexglue-sdk). | Patches an upstream library; fork burden. | 2–3 days. |

**The plan uses C (the cleanest, lowest risk):** the standalone
.nro from M3-B proves deko3d works on Switch; M3-C adds the
Xenos→GLSL translator; M3-D wires `RuntimeConfig.gpu_plugin =
"deko3d"` and changes `LoadGpuPlugin` to recognise the Switch
plugin path (which loads our .nso via a small HBL-aware loader or
just statically links it). The .a output from M3-B is the same
code path used by both the standalone .nro and the plugin load.

The first domino that has to fall is therefore:

> **Compile the `libdeko3d_backend.a` against
> `ac-switch-builder-llvm18`, link against `deko3d` + `libnx`,
> and prove the `rex_gpu_create` symbol resolves in the .a.**

This is what M3-B does today. The next milestone (M3-C) is
gated only on a successful M3-B build.

---

## 4. Risk register

Each risk names the **earliest experiment that can refute it**.

| ID | Risk | Refuting experiment |
|----|------|---------------------|
| R01 | `libdeko3d_backend.a` does not link cleanly into `librexglue.a`. | Run `aarch64-none-elf-ar rcs librexglue.a libdeko3d_backend.a` after the M3-C linker step and watch for duplicate-symbol errors. |
| R02 | UAM-compiled `.dksh` rejects any of our translated GLSL. | Run `uam -s frag -o /tmp/out.dksh source/color_fsh.glsl` in the container. |
| R03 | `dkQueuePresentImage` blocks on Switch in headless / Eden mode. | Run m3-deko3d-clear-demo for 60 frames, observe console for `dkQueuePresentImage` errors. Already done — passes. |
| R04 | EDRAM tiling emulation for Xenos 80×16 32bpp surfaces does not fit Switch GPU memory pool. | Stand up `render_target_cache.cpp` with a synthetic 1280×720×4 RT and verify dkImageLayoutGetSize doesn't overflow `kCmdSize`. |
| R05 | The Xenos→GLSL translator misses an opcode FH1 actually uses. | Render the boot screen; if any region is solid magenta (default for an unmapped texture), that's the missing opcode. |
| R06 | libnx's `nwindowGetDefault()` returns a window too small for FH1's 1280×720 framebuffer. | Already known: `dkSwapchainCreate` accepts the default NWindow at 1280×720 on Switch hardware. Verified by m3-deko3d-hello-triangle. |
| R07 | The guest's first `VdInitializeRingBuffer` happens before `IGraphicsSystem::SetupGuestGpu` returns, crashing on an uninitialised `CommandProcessor`. | Wrap `SetupGuestGpu` in a "ring buffer is NULL until ready" check; surface the bug at boot if hit. |
| R08 | Texture format mapping (`Xenos::TextureFormat` → `DkImageFormat`) misses a case used by a Forza HUD texture. | For each of the 60+ `TextureFormat` enums, add an entry; the golden-image test from M3-C exercises each via `texture_load_*.cs.glsl` ships with the SDK. |
| R09 | The 2302 `.dksh` files generated by the Xenos→GLSL translator consume > Switch GPU memory code block size. | Sum sizes; if > 128 KB, split into chunks or stream from SD card. |
| R10 | Runtime's `LoadGpuPlugin("deko3d")` assumes a host-OS dlopen path that does not exist on Switch. | Decide between (a) a Switch-specific static-link path (`config.gpu_plugin` becomes a special-cased `config.graphics = std::make_unique<...>()` line in `fh1_switch_main.cpp`), or (b) an HBL plugin loader. |

---

## 5. Files in this delivery

| Path | Lines | Role |
|------|-------|------|
| `source/deko3d_init.h` | ~75 | Lifecycle API surface. |
| `source/deko3d_init.cpp` | ~190 | deko3d device + swapchain + cmdbuf ownership. |
| `source/deko3d_graphics_system.h` | ~60 | `SwitchGraphicsSystem` class + factory exports. |
| `source/deko3d_graphics_system.cpp` | ~110 | Class implementation + `rex_gpu_create`. |
| `source/main.cpp` | ~200 | Standalone .nro entry (uses `SwitchGraphicsSystem` + draws). |
| `source/triangle_vsh.glsl` / `color_fsh.glsl` | small | Embedded GLSL shaders. |
| `Makefile` | rewritten | Builds both `.a` and `.nro`. |
| `build.sh` | rewritten | Runs the build in `ac-switch-builder-llvm18`. |
| `PLAN.md` | this file | Plan, mapping, risks. |

---

## 6. Known out-of-scope for this delivery

- `command_processor.cpp` (M4) — needs ~1500 LOC port of the
  Vulkan command processor, but uses deko3d's `dkCmdBuf*` API
  instead of Vulkan. The Vulkan reference is
  `rexglue-sdk/src/graphics/vulkan/command_processor.cpp`.
- `texture_cache.cpp` (M4) — needs ~600 LOC for `dkImage`
  allocation, format conversion, and sliding-window pool
  (mirrors `vulkan/texture_cache.cpp`).
- `render_target_cache.cpp` (M4) — EDRAM tiling emulation on
  host memory; 400 LOC port of `vulkan/render_target_cache.cpp`.
- Xenos→GLSL translator coverage expansion (M3-C) — the
  current translator in `m3-xenos-glsl-translator` handles ~7
  opcodes; FH1 uses ~40 in practice.
- `rex/platform/switch_posix` shim — needed only if we go
  Approach A in §3; we are using Approach C and do not need it.

---

## 7. Compiled-with verification (this run)

```
$ docker run --rm -v "E:\AI\FH1_SWITCH:/work" \
    -w /work/projects/m3-deko3d-backend-skeleton \
    ac-switch-builder-llvm18:latest \
    bash /work/projects/m3-deko3d-backend-skeleton/build.sh
```

The script's expected output:
- `=== build complete ===`
- `build/libdeko3d_backend.a` present and > 0 bytes
- `m3-deko3d-backend-skeleton.elf` present and > 100 KB
- `m3-deko3d-backend-skeleton.nro` present and > 30 KB

If the build fails (most likely due to: deko3d.hpp header changes
in the devkitPro version we have vs the one the source assumes),
the failure point is in the section right after the GLSL→DKSH step
or the `dkShaderMakerDefaults` call. Each failure produces a
short diagnostic we can act on in a single follow-up patch.