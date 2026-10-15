# DEKO3D_BACKEND_DESIGN — ReXGlue GPU plugin for Nintendo Switch

> **Status**: design proposal, pre-implementation.
> **Author**: FH1-Switch project, 2026-09-15.
> **Risks**: R03 + R06 in `STATUS.md`.

## 1. The problem in one paragraph

ReXGlue has two existing GPU backends (`src/graphics/d3d12/` and
`src/graphics/vulkan/`) that consume the Xbox 360 **Xenos** GPU
register state produced by `src/graphics/primitive_processor.cpp` and
turn it into D3D12 / Vulkan command buffers. Neither of those
graphics APIs is available on the Switch: Switch games use NVN
(closely modelled by devkitPro's **deko3d** C++ wrapper), and
support for the legacy D3D12 / Vulkan frontends in upstream ReXGlue
is of no use to us.

The path forward, in ReXGlue's own design, is to **add a third
runtime-loaded GPU plugin**: `rexgpu-deko3d.{dll,so,nso}` (or just
`.nso` on Switch, the same homebrew module format our
`skeleton-nro.nro` already produces). Because of how the plugin
contract is structured (`src/ui/rex_app.cpp:317` is the *only*
call site, and `include/rex/system/gpu_plugin.h` defines the ABI),
host-side changes to ReXGlue are zero — we only need the new plugin
directory.

## 2. ReXGlue's plugin model (what we can reuse)

| Concern | Where in ReXGlue | What we need to do for deko3d |
|---|---|---|
| Plugin discovery | `src/system/gpu_plugin_loader.cpp:1-93` | Already supports `LoadGpuPlugin(plugin_name)`; we pass `"deko3d"` from `pinyon_shift_app.cpp:259` (or our Switch host). |
| ABI | `include/rex/system/gpu_plugin.h` (struct `GpuCreateInfo`, `GpuCreateFn`, `IGraphicsSystem`) | Re-use unchanged. |
| Factory entry | `src/graphics/plugin_main.cpp:36-51` (`rex_gpu_create`) | We provide a `rexgpu-deko3d.cpp` that switches on `info->backend == "deko3d"` and constructs a `Deko3dGraphicsSystem`. |
| Command-buffer / packet parsing | `src/graphics/{command_processor.cpp, packet_disassembler.cpp, primitive_processor.cpp, ...}` | Re-use as a host library, called from `Deko3dGraphicsSystem` on the CPU side to walk the Xenos packet stream into per-draw structures. |
| Shader pipeline (parse, optimize) | `src/graphics/pipeline/shader/{shader.cpp, ucode.cpp, ...}` + `spirv_translator.cpp` | **Replace** with a Xenos→GLSL translator (see §5). SPIR-V path is unused on Switch. |
| Windowing | `src/ui/` (SDL3) | Replace with a `dk::Window` shell that libnx provides. |

In other words, **the heavy lifting is all the host-side packet
parsing, which we keep verbatim**. What we add is:

- a thin deko3d wrapper for command-buffer recording (render passes,
  framebuffer attachments, viewport, blend state, ...);
- a Xenos register-format → GLSL translator;
- a GLSL → `.dksh` pipeline (UAM);
- command-buffer / descriptor / uniform plumbing specific to
  Tegra X1's Maxwell GPU.

## 3. Module layout

```
src/graphics/
├── d3d12/                      # (unchanged, for desktop)
├── vulkan/                     # (unchanged, for desktop)
├── deko3d/                     # NEW, our plugin
│   ├── CMakeLists.txt
│   ├── plugin_main.cpp          # rex_gpu_create factory entry
│   ├── graphics_system.{hpp,cpp}  # implements rex::graphics::IGraphicsSystem
│   ├── command_recorder.{hpp,cpp}  # wraps deko3d CmdRecorder + pass setup
│   ├── pipeline_cache.{hpp,cpp}    # Xenos shader key → dk::GraphicsPipeline cache
│   ├── framebuffer.{hpp,cpp}        # dk::Image + dk::Framebuffer abstractions
│   ├── memory.{hpp,cpp}            # dk::MemBlock + sliding-window interaction
│   └── shaders/
│       ├── translator.hpp         # Xenos→GLSL
│       ├── translator.cpp
│       ├── dksh.cpp               # UAM wrapper (uam -s frag -o foo.dksh foo.glsl)
│       └── runtime/                # pre-translated shaders bundled with the nro
│           ├── copy.dksh
│           ├── clear.dksh
│           ├── ...
```

```
projects/m3-deko3d-backend-skeleton/   # Switch端 skeleton（host compile verify）
├── Makefile
├── build.sh
├── source/
│   ├── plugin_main.cpp              # rex_gpu_create 入口
│   ├── graphics_system.cpp          # IGraphicsSystem stub
│   └── deko3d_init.cpp              # dk::DeviceMaker 初始化
└── README.md                         # 怎么在 ac-switch-builder 内编 + 跑
```

The skeleton produces an nro that loads, creates a deko3d device,
exits cleanly. It does not draw anything yet — that comes after the
translator and pipeline cache are real.

## 4. Plugin contract (verbatim from `include/rex/system/gpu_plugin.h`)

```cpp
struct GpuCreateInfo {
    rex::system::KernelState* kernel_state;   // host passes these
    void*                     user_data;
    const char*               backend;         // "d3d12" / "vulkan" / "deko3d"
};

using GpuCreateFn = rex::graphics::IGraphicsSystem*(*)(
    uint32_t abi_version, const GpuCreateInfo*);

extern "C" rex::graphics::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info) {
    if (info && info->backend && std::strcmp(info->backend, "deko3d") == 0) {
        return new rex::graphics::deko3d::Deko3dGraphicsSystem(info);
    }
    return nullptr;   // let the next plugin try
}
```

The plugin must export a single `rex_gpu_abi_version` integer constant;
we mirror ReXGlue's value.

## 5. The hard part: Xenos register bytecode → GLSL

This is the work item that deko3d's developer (fincs) flagged in
[deko3d README] when listing "20% not implemented" — ReXGlue is
**not** in that list, so we are extending ReXGlue rather than
relying on upstream deko3d features.

Xenos shader ucodes are parsed in `src/graphics/pipeline/shader/ucode.cpp`
and optimized in `shader.cpp`. The output is then handed to
`spirv_translator.cpp` which walks the Xenos instruction stream
(`aLUMUL`, `aFETCH`, `aSAMPLE`, ...) and emits SPIR-V.

We need to do the equivalent for GLSL. The pieces:

- **Xenos source language**: a small RISC-like instruction set with
  paired ALU + texture-fetch operations per instruction slot. The
  semantics are roughly that of Shader Model 4.
- **GLSL output target**: 100+ instructions of GLSL ES 3.10 that
  the deko3d / Maxwell hardware actually understands. Switch shaders
  are GLSL ES 3.10 compiled via UAM into `.dksh`.
- **Mapping table** lives in `projects/m3-deko3d-backend-skeleton/source/shaders/translator.cpp` and is built
  by an iterative, test-driven approach: pick a representative
  shader (Xenia's "Test.xenon" or one of the vendored Xbox 360 demo
  shaders), hand-translate, run both in ReXGlue's host reference
  simulator, diff pixels.

This is a multi-month project on its own, so for the v0 plan we
focus only on **getting the deko3d backend pipeline wired** with
a stub translator that emits a "passthrough" GLSL (one giant
`if-else` chain that always returns the texture sample at
0,0). Real pixel correctness comes from
`M5+`.

## 6. deko3d feature coverage (R06)

The deko3d README explicitly lists what is **not** implemented.
From our scan:

- Event synchronization primitives — we can build a wait/signal
  layer using the `dk::Fence` interface (which IS present); the
  "not implemented" note refers to the .dksh-level event language,
  which is a Xenos-specific feature we can emulate with software
  fences.
- Conditional render — Xenos uses predicate-driven draw skipping;
  we can emulate by tracking the active predicate and dropping
  draw calls when false.
- Transform feedback — Xenos uses this for vertex texture
  streaming; we can emulate by copying buffers in the host staging
  layer.
- Sparse textures — Xenos eDRAM tiling; emulate by reorganising
  texels in a software pass.
- Fragment shader interlock — Xenos uses this for shared-memory
  accesses; emulate by serialising fragments in the host.

Every one of these is a known emulation pattern; none is a blocker
for the v0 backend. The real risk is that some titles depend on
emulation-fidelity that we cannot reach. M5 will surface that
risk.

## 7. Build + run

```
ac-switch-builder:latest (existing)
  cmake -G Ninja -B out/build/deko3d -DREX_GLUE_GPU_PLUGIN=deko3d .
  cmake --build out/build/deko3d
  → out/build/deko3d/rexgpu-deko3d.so  (Linux x86_64 reference build)

devkitpro/devkitA64 (or ac-switch-builder)
  aarch64-none-elf-g++ -shared -fPIC ... -o rexgpu-deko3d.nso
  → drop into sdmc:/switch/<app>/rexgpu-deko3d.nso
  → app loads via rex::system::LoadGpuPlugin("deko3d")
```

The reference Linux build (with `deko3d` not present) is a
no-op — we build it only as a host syntax check. The Switch
build is what gets shipped.

## 8. Test strategy

| Stage | Goal | How |
|---|---|---|
| M3-A | host syntax check | Compile `rexgpu-deko3d` on Linux x86_64, link with stub deko3d headers. |
| M3-B | Switch nro skeleton | Compile `projects/m3-deko3d-backend-skeleton/` on ac-switch-builder, produces nro that creates a deko3d device. |
| M3-C | shader translator unit tests | TDD on representative Xenos shaders; golden image diff. |
| M3-D | real game load (M5) | Verify the recompiled FH1 sees a deko3d-backed graphics system. |

## 9. References

- deko3d README — feature coverage table.
- `include/rex/system/gpu_plugin.h` — ABI definition.
- `src/graphics/vulkan/` — best reference implementation for a
  working GPU plugin.
- `src/graphics/plugin_main.cpp:36-51` — factory entry point.
- `src/ui/rex_app.cpp:317` — sole call site.
- `src/graphics/spirv_translator.cpp` — model for the GLSL translator
  (one instruction at a time, write-output to a memory stream).
- `src/codegen/builders/` — generator for the recompiled host code
  that drives the GPU.