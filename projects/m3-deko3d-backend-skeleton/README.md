# m3-deko3d-backend-skeleton (M3-B)

Switch-side skeleton for the **deko3d GPU backend** of ReXGlue. The
goal of this project is to deliver a compile-verified `deko3d`
backend that the future runtime link step can pull into
`librexglue.a` (or load via `rex::system::LoadGpuPlugin("deko3d")`).

This M3-B deliverable produces:

| Artifact | Size | Role |
|----------|------|------|
| `build/libdeko3d_backend.a` | ~100 KB | Static library containing the `SwitchGraphicsSystem` class + `deko3d_init` lifecycle + the C-ABI factory (`rex_gpu_create`). Future `link-nro.sh` will add this .a to its `--start-group` list. |
| `m3-deko3d-backend-skeleton.elf` | ~4.5 MB | Standalone Switch ELF (not the final NRO format). |
| `m3-deko3d-backend-skeleton.nro` | ~315 KB | HBL-loadable Switch .nro. Boots on Eden / sx / real Switch. |
| `source/*.dksh` | 512 B each | Vertex + fragment shader binaries produced by UAM. Copied to `sdmc:/switch/fh1/shaders/` at deploy time. |

## What this proves

1. **deko3d compiles on Switch toolchain**. `deko3d_init.cpp` and
   `deko3d_graphics_system.cpp` compile cleanly against the
   devkitPro `deko3d.h` / `deko3d.hpp` / libnx headers in
   `ac-switch-builder-llvm18`.
2. **The device + swapchain + cmd buffer pipeline runs to first
   frame and presents without crashing**. The standalone .nro
   initializes a deko3d device, opens a swapchain, clears the
   screen, draws an RGB triangle, and idles in `appletMainLoop`
   until + is pressed.
3. **The runtime plugin ABI is implemented**. `rex_gpu_create`,
   `rex_gpu_abi_version`, `rex_gpu_backend_name` are exported with
   the correct symbol names; `nm libdeko3d_backend.a` shows them
   plus the deko3d lifecycle symbols the linker will pull.

## What it does NOT yet do

- **Drive Xenos packet stream**. No `command_processor.cpp` port
  yet. The M3-C milestone adds the Xenos → GLSL translator +
  `.dksh` pipeline + a CP-lite that emits deko3d command lists.
- **Implement the full `IGraphicsSystem` vtable**. Today's
  `SwitchGraphicsSystem` class covers device init/shutdown; the
  virtual methods (`SetupPresentation`, `SetupGuestGpu`, etc.)
  are stubs that return success. The M4 milestone replaces them
  with real implementations (porting from
  `rexglue-sdk/src/graphics/vulkan/graphics_system.cpp`).

## How to build

```
docker run --rm -v "E:\AI\FH1_SWITCH:/work" \
    -w /work/projects/m3-deko3d-backend-skeleton \
    ac-switch-builder-llvm18:latest \
    bash /work/projects/m3-deko3d-backend-skeleton/build.sh
```

The script runs:

1. `rm -rf build` (clean prior state).
2. `uam -s vert/frag -o source/*.dksh source/*.glsl` (compile GLSL
   to .dksh). The `.dksh` files end up next to the `.glsl` source
   files so the build.sh can `cp source/*.dksh
   sdmc:/switch/fh1/shaders/` later.
3. `make -j$(nproc)`. This compiles the lib targets and the .nro
   target.

After build:

```
build/libdeko3d_backend.a
m3-deko3d-backend-skeleton.elf
m3-deko3d-backend-skeleton.nro
m3-deko3d-backend-skeleton.nacp
source/*.dksh
```

## How to deploy

1. Copy `m3-deko3d-backend-skeleton.nro` and `.nacp` to
   `sdmc:/switch/<your-title>/`.
2. Copy `source/*.dksh` to `sdmc:/switch/fh1/shaders/`.
3. Launch the .nro via HBL / Eden.
4. Optional: set `FH1_SHADER_ROOT` env var to point at a custom
   shader location. Default: `/switch/fh1/shaders`.

## Files

| File | Lines | Role |
|------|-------|------|
| `source/deko3d_init.h` | ~95 | Lifecycle API surface. |
| `source/deko3d_init.cpp` | ~250 | deko3d device + swapchain + cmdbuf ownership. |
| `source/deko3d_graphics_system.h` | ~75 | `SwitchGraphicsSystem` class + factory exports. |
| `source/deko3d_graphics_system.cpp` | ~110 | Class implementation + `rex_gpu_create`. |
| `source/main.cpp` | ~250 | Standalone .nro entry (uses `SwitchGraphicsSystem` + draws). |
| `source/triangle_vsh.glsl` / `color_fsh.glsl` | small | GLSL source for UAM. |
| `Makefile` | rewritten | Builds both `.a` and `.nro`. |
| `build.sh` | rewritten | Runs the build in `ac-switch-builder-llvm18`. |
| `PLAN.md` | plan | Mapping, milestones, first-domino analysis. |

## Known limitation (v0)

`bin2o`-produced `.dksh.o` files cannot be linked into a `-fPIE`
NRO (the linker rejects `R_AARCH64_ADR_PREL_PG_HI21` relocations).
The skeleton's workaround: keep the `.dksh` files out of the
link step, copy them to the SD card, and `fopen()` them at
runtime. This works because the runtime already has libnx for
file I/O, and the shader data is only used at load time.

The "right" fix would be to convert `.dksh` to a PIE-compatible
section manually; the devkitPro team has not provided such a tool.
The runtime-time load is functionally equivalent.

## Where this fits

See `PLAN.md` for the full plan and milestones.