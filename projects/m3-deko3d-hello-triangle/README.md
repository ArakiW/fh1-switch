# m3-deko3d-hello-triangle — M3-D v1 full deko3d pipeline demo

## What this is

Extends `m3-deko3d-clear-demo` (v0) by binding real GLSL shaders and
issuing a draw call. Proves the **full deko3d pipeline** — vertex stage
→ fragment stage → framebuffer — works on a Switch aarch64 ELF.

1. Compiles `source/triangle_vsh.glsl` (vertex shader) and
   `source/color_fsh.glsl` (fragment shader) to `.dksh` via UAM
   (devkitPro's GLSL→Switch shader compiler).
2. Uses libnx's `bin2o` to convert the .dksh files to C arrays +
   matching `.h` headers; the resulting `.o` is linked directly into
   the homebrew binary (no ROMFS).
3. The C++ source loads both shaders into a code memory pool, binds
   them as the graphics pipeline, and issues a single 3-vertex draw
   call (`DkPrimitive_Triangles`, 3 verts, 1 instance).
4. Runs a libnx `appletMainLoop()` presenting RGB triangle on a dark
   background at 60 FPS until + button is pressed.

## What this proves (M3-D v1 gate)

| Claim | Status |
|---|---|
| GLSL → `.dksh` (UAM) | ✅ |
| `.dksh` → C array → linked into homebrew (no ROMFS) | ✅ |
| Shader load via `dkMemBlockGetCpuAddr` + memcpy | ✅ |
| `dkCmdBufBindShaders` (vertex + fragment) | ✅ |
| `dkCmdBufBindRasterizerState` + `ColorState` + `ColorWriteState` | ✅ |
| `dkCmdBufDraw(DkPrimitive_Triangles, 3, 1, 0, 0)` | ✅ |
| 60 FPS render loop with framebuffer present | ✅ |
| FH1's *specific* Xenos→GLSL command stream replays | ❌ (M5+, needs asset pipeline) |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
    -w /work/projects/m3-deko3d-hello-triangle \
    ac-switch-builder:latest \
    bash /work/projects/m3-deko3d-hello-triangle/build.sh
```

The build.sh:
1. Calls `uam -s vert` and `uam -s frag` to compile shaders.
2. Invokes `make`, which (via the rules in our Makefile) runs UAM +
   `bin2o` to convert .dksh to .o + .h.
3. Compiles and links the C++ source with the shader objects.
4. elf2nro produces the final `.nro`.

Output: `m3-deko3d-hello-triangle.nro` (~ 260 KB expected).

## Run on Eden

```powershell
PS> Copy-Item E:\AI\FH1_SWITCH\projects\m3-deko3d-hello-triangle\m3-deko3d-hello-triangle.nro `
>>    E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\
```

Then launch Eden → HBL → `m3-deko3d-hello-triangle`. Expected: an
RGB triangle (red top vertex, green bottom-left, blue bottom-right)
on a dark navy background, with `[m3d-tri] frame N` console lines.

## Source provenance

- Vertex shader: devkitPro's `deko_basic/source/triangle_vsh.glsl`
  (Apache 2.0; uses GLSL 4.6 hardcoded arrays + `gl_VertexID`).
- Fragment shader: devkitPro's `deko_basic/source/color_fsh.glsl`
  (Apache 2.0; pass-through).
- C++ host: based on the devkitPro `deko_basic/source/main.c`
  pattern (1:1 for deko3d object lifecycle), stripped to the
  minimum + extended with shader load + bind + draw.
- bin2o: devkitPro's libnx helper (`$(DEVKITPRO)/libnx/.../bin2o`).

## What this unblocks

- **M3-D v2 (asset pipeline)**: when M5+ has actual Xenos shaders,
  the same code path runs them via `dkCmdBufBindShaders` + draw.
- **M3-E (M3-D cleanup for plugin embedding)**: the standalone NSO
  path (m3-deko3d-backend-skeleton) sidesteps libnx but keeps the
  shader-load + bind pattern.