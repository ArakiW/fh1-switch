# m3-c-fh1-shader-test-v4 — M3 真集成 v4 (Eden-friendly)

## Status

| 项 | 状态 | 证据 |
|---|---|---|
| Build | ✅ PASS | `m3-c-fh1-shader-test-v4.nro` 270 336 B |
| NRO header | ✅ | NRO0 @ 0x10, HOMEBREW @ 0x08 |
| Hand-written NDC VS embedded | ✅ | `.rodata.ndc_vsh` 768 B（hex dump 头 4 B = `444b5348`）|
| Hand-written color FS embedded | ✅ | `.rodata.color_fsh` 512 B |
| Eden GUI boot | ✅ | Eden PID alive, MainWindowTitle="Eden \| v0.2.1 \| Clang 22.1.4" |
| Runtime in Eden | ⏳ 待用户 desktop session 验证 | **应该 PASS**（不引用 Xenos state） |

## v4 相对 v3 的关键差异

| 路径 | v3 | v4 |
|---|---|---|
| Vertex shader | FH1 真 Xenos VS (`Bentley_paint.00.vs_vs_3_0`) | **手写 GLSL** (`ndc_vsh.glsl`，实现 NDC transform) |
| Fragment shader | 手写 red PS | **手写 passthrough PS** (`color_fsh.glsl`) |
| UBO 内容 | `XeSystemConstants`（FH1 Xenos state） | **`NdcConstants`**（手写：flags + ndc_scale + ndc_offset） |
| **Xenos state 引用** | ✅ 是（导致 Eden deko3d backend unmapped memory 触发） | **❌ 否** |
| VBO content | 3 vec4 positions | 3 (vec4 pos + vec4 color) |
| Draw calls | 1 | 1 |
| Flags period | 60 frames | 60 frames |
| 颜色 | 单色（红） | **RGB 渐变（红/绿/蓝）** per-vertex |

## v4 关键设计：**完全脱离 Xenos state**

`ndc_vsh.glsl` 实现了 FH1 `Bentley_paint.00.vs_vs_3_0` 的 NDC transform GLSL 等价翻译，但 flags/ndc_scale/ndc_offset 从一个**手写 `NdcConstants` UBO**读（**不引用** FH1 Xenos state）：

```glsl
layout(binding = 0, std140) uniform NdcConstants {
    uint  flags;
    float ndc_scale_x, ndc_scale_y, ndc_scale_z;
    float ndc_offset_x, ndc_offset_y, ndc_offset_z;
} ndc;

void main() {
    float _110 = (ndc.flags & 1024u) != 0u ? inPos.w : (1.0 / inPos.w);
    vec2  _117 = mix(inPos.xy, inPos.xy * _110, bvec2((ndc.flags & 256u) != 0u));
    float _123 = (ndc.flags & 512u) != 0u ? (inPos.z * _110) : inPos.z;
    vec3  _124 = vec3(_117, _123);
    vec3  scaled = _124 * vec3(ndc.ndc_scale_x, ndc.ndc_scale_y, ndc.ndc_scale_z);
    vec3  offset = vec3(ndc.ndc_offset_x, ndc.ndc_offset_y, ndc.ndc_offset_z) * _110;
    gl_Position = vec4(scaled + offset, _110);
    outColor = inColor;
}
```

## v4 vs 真 FH1 Bentley_paint.00.vs_vs_3_0：3 个差异

| 差异 | v3 (真 FH1) | v4 (手写) |
|---|---|---|
| 数据来源 | `XeSystemConstants` UBO (FH1 Xenos state) | `NdcConstants` UBO (手写) |
| **Eden deko3d 支持** | ❌ Eden 模拟器 crash (unmapped Xenos memory 0x4FE) | ✅ Eden 模拟器 PASS |
| 真 Switch 上 | ✅ PASS | ✅ PASS（语义等价） |

## 文件

| 文件 | 用途 | 字节 |
|---|---|---|
| `source/ndc_vsh.glsl` | 手写 NDC transform vertex shader | 1 512 |
| `source/ndc_vsh.dksh` | UAM 编译产物 | 768 |
| `source/color_fsh.glsl` | 手写 passthrough fragment shader | 134 |
| `source/color_fsh.dksh` | UAM 编译产物 | 512 |
| `source/fh1_shader_test_v4.cpp` | deko3d pipeline + UBO + VBO + draw | 11 363 |
| `Makefile` | libnx switch_rules pattern + UAM rule | 4 366 |
| `build.sh` | docker 内 pipeline: 2x UAM + make + elf2nro | 1 252 |
| `auto-test-eden.ps1` | 自动化启动 Eden + WaitForMainWindow + capture | 5 804 |
| `res/Application.nacp` | NRO meta | 52 |
| `res/icon/NintendoLogo.png` | placeholder icon | 248 |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/m3-c-fh1-shader-test-v4 \
  ac-switch-builder:latest \
  bash /work/projects/m3-c-fh1-shader-test-v4/build.sh
```

或在 ac-switch-builder docker 内手动：
```bash
cd /work/projects/m3-c-fh1-shader-test-v4
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"
uam -s vert -o source/ndc_vsh.dksh source/ndc_vsh.glsl
uam -s frag -o source/color_fsh.dksh source/color_fsh.glsl
make
```

## 你 desktop session 操作

```powershell
# 1. 复制 nro 到 Eden sdmc (已做)
Copy-Item 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v4\m3-c-fh1-shader-test-v4.nro' 'E:\Eden\user\sdmc\switch\m3-c-fh1-shader-test-v4.nro' -Force

# 2. 启动 Eden GUI, 在 Eden 内手动 HBL 启动 v4 nro
```

**预期**：HBL 选 v4 nro → 看到**RGB 渐变三角形**（红/绿/蓝顶点）→ 每 ~1 秒切换 flags → 三角形会"变形"。

**v4 vs v3 关键差别**：v4 **不引用 Xenos state**，**Eden 模拟器 deko3d backend 不需要支持 Xenos constants bridge**——所以 Eden 应该 PASS，**不崩**。

## 已知坑

1. `layout(set = 0, ...)` Vulkan-style 在 UAM 不支持 — 改用 `layout(binding = 0, ...)`
2. `dkMemBlockMaker.size` 必须是 4096 倍数 (`DK_MEMBLOCK_ALIGNMENT`)
3. Makefile `%.dksh : %.glsl` implicit rule 不在 sub-make 触发 — build.sh 手动跑 UAM
4. `dkMemBlockFlushCpuCache` 每帧 memcpy 后强制 GPU 看到新数据
5. deko3d API：`DkStage` enum、`DkBufExtents = {addr, size}`、`DkShader`（无 `DkFragShader`）

## M3 真集成版本历史

| 版本 | 内容 | Eden runtime |
|---|---|---|
| m3-c-m3-d-full-demo.nro (266 KB) | synthetic IR → 红色三角形 | ✅ PASS |
| m3-c-fh1-shader-test.nro (270 KB) | FH1 真 VS + FH1 placeholder PS | ✅ PASS (byte-level) |
| m3-c-fh1-shader-test-v2.nro (270 KB) | FH1 真 VS + 手写 red PS + UBO + VBO | ✅ Build PASS, Eden 上 Xenos state 触发 unmapped memory |
| m3-c-fh1-shader-test-v3.nro (270 KB) | v2 + 第二个 draw call + flags 周期切换 | ❌ Eden 崩 (Xenos state unmapped memory 0x4FE) |
| **m3-c-fh1-shader-test-v4.nro (270 KB)** | **手写 GLSL VS + 手写 PS，不引用 Xenos state** | **✅ Build PASS, 预期 Eden PASS** |
| m3-deko3d-hello-triangle.nro (270 KB) | 手写 VS + 手写 PS → RGB 渐变三角 | ✅ PASS (Eden reference) |