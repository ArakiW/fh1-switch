# M3 complete roadmap — deko3d GPU backend for FH1-Switch

> Status: design + v0 skeleton. Plan for M3-D and beyond.
> Author: FH1-Switch project, 2026-09-15 (revised 2026-09-17).

## 0. What we have now (post-M3-C)

| Component | File | Status |
|---|---|---|
| M3-A design document | `docs/research/DEKO3D_BACKEND_DESIGN.md` | ✅ 9.8 KB |
| M3-B deko3d plugin skeleton (.elf) | `projects/m3-deko3d-backend-skeleton/` | ✅ 332 KB compiled |
| M3-C Xenos→GLSL translator skeleton (8 OpCode subset, 19 unit tests) | `projects/m3-xenos-glsl-translator/` | ✅ 19/19 PASS |
| `glslangValidator` integration (real GLSL compile) | (this roadmap, item 2) | ⏳ next |
| Full Xenos ucode parser (200+ instructions) | (this roadmap, item 1) | ⏳ multi-week project |
| ReXGlue-style command recorder integration with deko3d | (this roadmap, item 3) | ⏳ |
| ReXGlue Xenia-based reference compiler test | (this roadmap, item 4) | ⏳ needs Xenia / Switch |

## 1. Full Xenos ucode parser (M3-D1)

### 1.1 Why it matters

The current translator handles 8 opcodes (`kAdd` / `kMul` / `kMad` /
`kFma` / `kMov` / `kSample` / `kExport` / `kUnknown`). The real Xbox
360 vertex / pixel shader ucode set is much larger — the Xenia
project documents ~250 instructions across:
- ALU vector ops (VFAB, VADD, VMAD, VMAX, VMIN, VRSQ, VEXP, VLOG, VDP3, VDP4, VDPH, ...)
- Texture fetch (TFETCH, TFETCHL, TFETCHH, ...) and gradient fetches
- Conditional exec (EXEC, EXEC-ELSE, EXEC-END)
- Branch (JUMP, CALL, RET)
- Flow control (LOOP, ENDLOOP, REP, ENDRP)
- Predication and condition codes
- Export (depth, color, semantic packing)

### 1.2 Build plan

| Phase | Deliverable | Effort | Depends on |
|---|---|---|---|
| 1.2.a | Reference dump of one or two Xenia-tested XEX shaders (e.g. Toy Story 3's standard shaders, Halo Reach post-process) | 1 day | M1-B (need real .xex) |
| 1.2.b | Hand-decode 5–10 representative shaders (4 vertex, 4 pixel, 2 post-process) | 3 days | 1.2.a |
| 1.2.c | Author `xenos_ucode.{hpp,cpp}` decoder (LLVM-tablegen-style auto-generated op tables from a .td file) | 2 weeks | 1.2.b |
| 1.2.d | Wire decoder into the M3-C translator (replace the test-only `IrProgram` builder) | 1 week | 1.2.c |
| 1.2.e | Golden-image tests: translator output → deko3d host reference → pixel diff against Xenia reference | 2 weeks | 1.2.d |
| 1.2.f | Iterate on accuracy until per-shader pixel diff < 0.5% of Xenia's reference | 4 weeks | 1.2.e |

Total: ~10 weeks. The reference image diffs (1.2.e/f) are the
only reliable correctness check; without them we cannot tell
"translated successfully" from "translated incorrectly but GLSL
compiled".

### 1.3 Reference projects to lean on

- **Xenia emulator** — full Xenos shader implementation in
  `src/xenia/gpu/shader_*`; the closest production reference. We
  cannot link against it (BSD-2-clause, different build), but the
  IR and instruction encodings are well documented in
  `src/xenia/gpu/shader_bytecode.h`.
- **ReXGlue upstream** — `src/graphics/pipeline/shader/translator.cpp`
  already converts Xenos to SPIR-V. The cleanest starting point is
  to read that file and produce a parallel GLSL ES path, **without
  forking the SDK** (per ADR-0003 / ADR-0006). We do this by reading
  the upstream's algorithm; we write a fresh C++ implementation
  in `projects/m3-xenos-glsl-translator/`.
- **pbgl-glsl** — PixelBoost's GLSL backend. We do not link, but
  their GLSL ES 3.10 idioms (e.g. `precision highp float;`, layout
  qualifiers) are a useful cross-check.

## 2. Real GLSL validation (M3-D2, this week)

Goal: replace string-substring tests with `glslangValidator` so
we know the translator output is **syntactically valid GLSL ES 3.10**,
not just contains the right substrings.

### 2.1 Build plan

1. **Container** — the existing `fh1-rexglue-host` image is Debian
   bookworm. `apt-get install -y --no-install-recommends
   glslang-tools` pulls in `glslangValidator` (a few MB).
2. **Test harness** — `tests/main.cpp` already produces a `std::string
   glsl`. We write it to a temp file, run `glslangValidator
   --stdin -S frag < temp.glsl`, and assert exit 0. If non-zero,
   the test prints the validator's stderr and fails. This is one
   extra `system()` call per fixture — adds <100 ms total to the
   19-test suite.
3. **Coverage** — every existing test gets a "real validation"
   variant. Goal: all 19 currently-passing tests still pass after
   going through glslangValidator. New tests: a "barely valid"
   translator output (just `#version 310 es` + `void main(){}`) and
   a "intentionally broken" output (missing `;`) to confirm the
   validator catches errors.

### 2.2 Why this is the next concrete step

- **No dependencies on .xex / Switch / game dump.** glslangValidator
  is host-side and deterministic.
- **Catches real bugs that substring tests miss**: e.g. the
  current `kMad` test passes because the substring `mad(`
  matches, but the produced GLSL is `mad(r009, r010, r255)`,
  which is invalid (3 args OK, but the test fixture's literal
  `r255` was supposed to be a numeric literal, not a register).
  glslangValidator will reject this — a real catch.
- **Half a day's work** including container rebuild + new test
  variants.

## 3. deko3d command recorder integration (M3-D3, multi-week)

`rexgpu-xenos` upstream in `src/graphics/d3d12/` and
`src/graphics/vulkan/` both wrap their backend in a
`IGraphicsSystem` derived class that, on the host side, parses
the Xbox 360 guest's command stream (`command_processor.cpp`,
`packet_disassembler.cpp`) and records backend-specific draw calls.

For the deko3d backend, the equivalent is:
1. Parse the Xenos packet stream into per-draw-call structures
   (vertex buffer binds, texture binds, draw call parameters).
2. Translate each Xenos register state into a deko3d graphics
   pipeline state object (`dk::GraphicsPipeline`) and uniform buffer.
3. Submit via `dk::CmdRecorder` — `setUniformBuffer`, `bindTextures`,
   `bindPipeline`, `drawIndexed`.

deko3d provides a thin C++ wrapper (`deko3d.hpp`) for the
underlying C API. The integration is mechanical, but **large**:
~800 lines of C++ for the recorder + ~200 lines per state object
type (depth, blend, rasterizer, viewport). The work is also where
the "20% not implemented" items from the deko3d README hit
realistically (event sync, conditional render, transform feedback).

Effort: ~4 weeks. **Needs M1-B + M3-D1 + M3-D2 done first** so
that a real Xenos shader is being translated correctly before
plugging it into a deko3d recorder.

## 4. End-to-end deko3d plugin validation (M3-D4)

Once §1 + §2 + §3 are done:

1. Build the `rexgpu-deko3d` NSO (`projects/m3-deko3d-backend-skeleton/`
   currently produces an `.elf`; §M3-v1 fixes the 3-PT_LOAD issue
   to produce a real `.nso`).
2. Place the NSO in `Eden\user\sdmc\switch\` next to the existing
   `skeleton.nro` and `probe-switch-runtime.nro`.
3. From the host (a `pinyon_shift` Switch app), `dlopen` the NSO
   and call `rex_gpu_create(abi, &create_info)`. Verify:
   - It advertises ABI version `0x00010000`.
   - It creates a deko3d device.
   - It can register a framebuffer at the standard Switch
     resolution (1280x720).
4. The screenshot is the first "real" output of a Switch
   recompiled Xenos pixel shader. From there, M4+ is "just"
   productising.

This is **also** the integration-test for everything above: it
catches all the interop problems that unit tests at each layer
would miss.

## 5. Risk register (M3-D, M4+)

| Risk | Mitigation |
|---|---|
| 1.2.c — 10 weeks is too long | Plan to ship 1.2.d with a manually-maintained subset (the 8 opcodes M3-C already has) first; deko3d backend (§3) is decoupled from full ucode coverage. |
| 1.2.e — golden-image diffs depend on Xenia behaviour | Pin Xenia version, version the reference outputs. |
| 2 — glslangValidator is large (~3 MB) but Debian's package works fine on Switch; we use it host-side, not on the device. |
| 3 — deko3d missing features per its README are real for some titles; we accept "mostly right" for v0 and document the emu strategy. |
| 4 — first Switch recompiled output may be visually wrong for reasons unrelated to deko3d (e.g. ucode decode bug). Log every stage of the pipeline to local file so a misrender can be triaged without re-running. |

## 6. Time / priority

| Item | Effort | Priority | Depends on |
|---|---|---|---|
| §2 glslangValidator integration | 0.5 day | **HIGH** (no blockers, catches real bugs) | nothing |
| §1.2.c Xenos ucode parser (10 weeks) | high | MEDIUM (long, no shortcuts) | M1-B (real .xex) |
| §3 deko3d command recorder | 4 weeks | MEDIUM | §1 + M1-B |
| §4 NSO end-to-end in Eden | 1 day (assuming §1-§3 done) | **HIGH** (integration test) | §3 |

§2 is the lowest-hanging fruit and the next concrete step.
§1 + §3 are the body of M3-D and the only real "research" in
this project.

## 7. What this roadmap does NOT do

- It does not plan M4 (game menu integration), M5 (drivable
  slice), or M6+ — those need M1-B + a working M3 backend.
- It does not plan the GLSL ES 3.10 vs Vulkan SPIR-V decision.
  The translator v0 outputs GLSL ES 3.10 because deko3d / UAM
  only accepts GLSL. A future v2 could output SPIR-V via
  `glslang -G` and skip deko3d's shader compiler.
- It does not plan Switch-side multi-threaded render. The current
  ReXGlue runtime is single-threaded; the Switch has 4 CPU cores
  that we cannot use for a non-trivial speedup without rewriting
  the host's command pump, which is a much larger refactor.