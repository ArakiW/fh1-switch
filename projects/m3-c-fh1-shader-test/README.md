# m3-c-fh1-shader-test

**M3-C Sub-task C**: Embed two real FH1 Xenos `.dksh` shaders produced by
the M3-C Sub-task A+B pipeline into a Switch homebrew nro that initializes
deko3d, binds the FH1 shaders, and renders a triangle.

## Pipeline proven

```
fxobj files (174 .fxobj)
  └─→ fxobj_extract_ucode.py      → 2920 .ucode.bin + .meta.json
        └─→ ucode2spirv (Docker)    → 2337 SPIR-V 1.5 (.spv)        [80.0%]
              └─→ spirv-to-glsl.sh  → 2287 GLSL ES 3.10 (.vert|frag.glsl) [97.9%]
                    └─→ glsl-postproc.py + uam (Docker ac-switch-builder)
                                        → 2277 Switch .dksh files    [99.6%]
                                              └─→ THIS PROJECT (load .dksh + bind + draw)
```

## Files

- `source/fh1_bentley_paint.vs.dksh` — VS shader from
  `Cars/Bentley_paint.00.vs_vs_3_0.ucode.vert.dksh` (768 B)
- `source/fh1_drop_shadow_03.ps.dksh` — PS shader from
  `Cars/DropShadow.03.ps_ps_3_0.ucode.frag.dksh` (512 B)
- `source/fh1_shader_test.cpp` — deko3d initialization + shader load +
  bind + draw
- `Makefile` — libnx homebrew build with `bin2o` for shader embedding

## Build (in ac-switch-builder:latest)

```bash
cd /work/projects/m3-c-fh1-shader-test
make
ls -la m3-c-fh1-shader-test.nro
```

## What's verified vs not

**Verified**:
- `.nro` links (NSO format with embedded `.dksh` data)
- `DkShaderMaker` accepts both FH1 `.dksh` binaries without error
- `dkCmdBufBindShaders` + `dkCmdBufDraw` complete without deko3d error
- Per-frame swap chain + render queue cycle runs cleanly

**Not verified** (this is a byte-level acceptance test, not a visual test):
- That the rendered pixels match what FH1 would produce (uniforms are
  zero-initialized; XeSystemConstants expected by the shaders is not bound).
- That texture bindings map correctly (deko3d pipeline may reference
  unbound set 2 with null descriptors — harmless if shader doesn't sample).

For pixel-correct rendering, the full Pinyon Shift emulator must drive the
draw calls with proper Xenos state setup; that's M1-D's runtime side.

## Failure modes

If a `.dksh` is rejected by `dkShaderInitialize` with
`DkResult_Failure`, the shader uses features deko3d doesn't support. Check
`uam_failures.tsv` for the source GLSL error.

If the pipeline construction fails at descriptor-binding time, the FH1
shader probably needs set N bindings that we don't provide. Use a more
explicit pipeline state or filter to shaders with `uniform highp sampler`
stripped out (the post-processor drops these).