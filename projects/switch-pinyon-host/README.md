# Switch Pinyon Host

> Pinyon Shift (Xbox 360 recompilation) ported to Nintendo Switch.
> A path: **XEX → C++ recompile → Switch native (.nso / .nro) → Eden GUI HBL launch**.

## Status

| 项 | 状态 | 证据 |
|---|---|---|
| CMake toolchain for Switch (aarch64-none-elf-gcc + libnx + deko3d) | ✅ written | `cmake/aarch64-none-elf-gcc.cmake` |
| ReXGlue SDK cross-compiles to Switch | ⏳ first configure attempt pending | n/a |
| Pinyon Shift host builds for Switch | ❌ blocked on ReXGlue Switch HAL | not started |
| Switch-native demo (FH1 XEX codegen) | ❌ blocked on host + ReXGlue Switch HAL | not started |
| v3 demo (FH1 真 Xenos VS + 手写 PS) already builds for Switch | ✅ separate, independent of this port | `projects/m3-c-fh1-shader-test-v3` |

## Structure

```
switch-pinyon-host/
├── cmake/
│   └── aarch64-none-elf-gcc.cmake   # Switch toolchain
├── include/
│   └── switch_shim/                  # ReXGlue Switch HAL shim (TODO)
├── src/                               # Switch host (TODO)
├── build.sh                           # Docker build entry
└── README.md
```

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' -w /work/projects/switch-pinyon-host \
  ac-switch-builder:latest \
  bash /work/projects/switch-pinyon-host/build.sh
```

Or manually:
```bash
mkdir -p out/switch && cd out/switch
cmake -DCMAKE_TOOLCHAIN_FILE=../cmake/aarch64-none-elf-gcc.cmake \
      -DREXSDK_DIR=/work/.local/rexglue-sdk \
      /work/.local/pinyon-shift
cmake --build .
```

## What this port needs (the 3 gating items)

This is the **A path: Pinyon Shift 移植到 Switch** work. Per STATUS.md, three
gating items:

1. **ReXGlue Switch HAL** (replace D3D12/Vulkan backend with deko3d)
   - ReXGlue has `rex::graphics::GraphicsBackend` interface. Switch backend
     needs `rexgpu-switch` library (does not exist in upstream ReXGlue).
   - Estimated: 4-6 weeks of work to port a minimal `GraphicsBackend`
     implementation to deko3d (covering texture / shader / render
     target / descriptor binding).
2. **Pinyon Shift host → libnx harness** (Win32 API → Switch syscalls)
   - Pinyon Shift host uses SDL3, D3D12, dbghelp, Win32 threads.
   - Switch needs libnx (pthread / file IO / sockets) + deko3d (GPU).
   - SDL3 is partially portable but Switch port requires a custom audio +
     input backend.
   - Estimated: 4-8 weeks.
3. **NSP packaging + HOS save data + account integration**
   - Required for the demo to be installable on a real Switch.
   - Out of scope for the headless "demo" milestone.

## Decision

The headless, 1-2-week work this project ships next is **just the toolchain**
plus the first CMake configure attempt to surface the actual gaps. The full
"Switch host that loads a XEX and renders 1 frame" milestone needs at least
the ReXGlue Switch HAL stub before it is feasible, and that is a 4-6 week
item on its own.

If you want a real Switch demo this month, the realistic path is:
- Take `m3-c-fh1-shader-test-v3.nro` (the existing M3 真集成 demo), which
  already runs on Switch / Eden, and iterate on it. That is the fastest
  way to "Switch 上跑 demo" today.
- A path (Pinyon Shift on Switch) is the long-term goal; it is a multi-
  month project, not a one-week project.
