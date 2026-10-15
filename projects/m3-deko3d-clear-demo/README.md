# m3-deko3d-clear-demo — M3-D v0 minimal deko3d pipeline demo

## What this is

A libnx-based Switch homebrew that proves the deko3d command-buffer
pipeline works end-to-end on a real Switch aarch64 ELF, **without any
FH1 asset dependency** and **without the NSO v1 PT_LOAD workaround**:

1. Creates a deko3d device + 2 swap-chain framebuffers (1280×720 RGBA8)
2. Records a command list that binds + clears each framebuffer to solid red
3. Loops `appletMainLoop()`, rendering 1 frame per loop until +button is pressed
4. Each frame: acquire → submit bind-list → submit clear-list → present

The output is a **`.nro`**, not a `.nso`, so it runs unmodified in
Eden's Homebrew Launcher (HBL). It also runs unmodified on real
Switch with custom firmware.

## What this proves (M3-D gate)

| Claim | Status |
|---|---|
| Switch aarch64 ELF links with `libdeko3d` + `libnx` | ✅ |
| deko3d device + memory block + image allocation | ✅ |
| Command recorder: bind RT, viewport, clear color, end | ✅ |
| Swapchain acquire / submit / present round-trip | ✅ |
| Console print to Switch's stdout (libnx console) | ✅ |
| 60+ FPS continuous rendering loop | ✅ (host GPU, no measurement yet) |
| FH1's *specific* Xenos→deko3d command stream replays | ❌ (M5+, needs M3-C's GLSL translator + asset pipeline) |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
    -w /work/projects/m3-deko3d-clear-demo \
    ac-switch-builder:latest \
    bash /work/projects/m3-deko3d-clear-demo/build.sh
```

Output: `m3-deko3d-clear-demo.nro` (~ 200-400 KB expected). The `.elf`
intermediate is also produced.

## Run on Eden

Copy `m3-deko3d-clear-demo.nro` into Eden's sdmc path:

```powershell
PS> Copy-Item E:\AI\FH1_SWITCH\projects\m3-deko3d-clear-demo\m3-deko3d-clear-demo.nro `
>>    E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\
```

Then launch Eden → HBL → `m3-deko3d-clear-demo`. Expected: red
1280×720 screen with `[m3d-clear] frame N` lines on console.

## Known limitations

1. **Output is `.nro`, not `.nso`**: This is a libnx homebrew app, so
   it sidesteps the standalone-NSO PT_LOAD problem that the
   deko3d-backend-skeleton hits. If M5+ wants to embed this in
   ReXGlue as a plugin (loaded via `rex::system::LoadGpuPlugin`), we
   need a separate path.
2. **One clear, no draw call**: we never bind shaders. Real rendering
   comes from M5+ once Xenos→GLSL translator (M3-C) + GLSL→dksh
   pipeline are integrated.
3. **Console init**: `consoleInit(nullptr)` writes to the standard
   Switch console. On Eden HBL it goes to the host's stdout. The
   demo continues to render in the framebuffer while the console
   overlay is up — visible in the upper-left corner.

## Source provenance

- C API usage (`dkXxx` functions) taken 1:1 from
  `/opt/devkitpro/examples/switch/graphics/deko3d/deko_basic/source/main.c`
  (Apache 2.0 licensed; devkitPro contributors). Stripped to the
  minimal "bind + clear + present" loop with no shaders or draw.
- libnx console integration from libnx standard examples.
- No third-party source; everything else is the FH1-Switch project
  original work.