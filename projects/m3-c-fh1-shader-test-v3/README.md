# m3-c-fh1-shader-test-v3 — M3 真集成 v3

## Status

| 项 | 状态 | 证据 |
|---|---|---|
| Build | ✅ PASS | `m3-c-fh1-shader-test-v3.nro` 270 336 B（9/20 2026 build） |
| NRO header | ✅ | NRO0 @ 0x10, HOMEBREW @ 0x08 |
| FH1 vert dksh 嵌入 | ✅ | `.rodata.fh1_bentley_paint_vs_dksh` 768 B（hex dump 头 4 B = `444b5348` DKSH magic） |
| 手写 red frag dksh 嵌入 | ✅ | `.rodata.color_red_fsh_dksh` 512 B（hex dump 头 4 B = `444b5348`） |
| 手写 green frag dksh 嵌入 | ✅ | `.rodata.color_green_fsh_dksh` 512 B（hex dump 头 4 B = `444b5348`） |
| 2 draw calls | ✅（cpp 内）| 红三角形 top-left + 绿三角形 bottom-right，2 次 `dkCmdBufDraw` |
| flags 周期切换 | ✅（cpp 内）| `kFlagsSeq[4] = {0, 1024, 256, 512}` 每 60 frames 循环 |
| UBO 每帧重写 | ✅（cpp 内）| `setupUBO(flags)` 每帧 `memcpy` + `dkMemBlockFlushCpuCache` |
| 真在 Switch/Eden 渲染 | ⏳ 待用户 desktop session 跑 Eden HBL 验证 | 需要 `+ button` 退出 |

## v3 相对 v2 增量

| 路径 | v2 | v3 |
|---|---|---|
| Vertex shader | `Bentley_paint.00.vs_vs_3_0` | 同 v2 |
| Fragment shaders | 1 个（red） | **2 个**（red + green）|
| Draw calls | 1 个 | **2 个**（红 + 绿）|
| XeSystemConstants.flags | 常量 0 | **每 60 frames 周期切换**（0/1024/256/512）|
| UBO 更新 | 1 次 | **每帧 memcpy**（flags 改）|
| 预期视觉 | 红三角形 | **2 三角形 + 每秒切 1 次 flags 引起 NDC transform 切换** |

## v3 演示的 4 种 Xenos NDC transform（flags 周期）

`Bentley_paint.00.vs_vs_3_0` 的核心计算：

```glsl
float _110 = (flags & 1024) ? gl_Position.w : 1/gl_Position.w;
vec2  _117 = mix(gl_Position.xy, gl_Position.xy * _110, bvec2(flags & 256));
float _123 = (flags & 512) ? gl_Position.z * _110 : gl_Position.z;
gl_Position = vec4(_117, _123, _110) * ndc_scale + ndc_offset;
```

| flags (hex) | name | 行为 |
|---|---|---|
| `0x000` | passthrough | 无 perspective divide, 三角形按 vertex buffer 原样 |
| `0x400` | preserve-w | 用 `gl_Position.w` 代替 `1/gl_Position.w` → 当 w ≠ 1 时会缩放 |
| `0x100` | persp-xy | 对 XY 做 perspective divide → 三角形中心收 1/w |
| `0x200` | persp-z | 对 Z 做 perspective divide → 影响 depth, 2D 形状不变 |

## 文件

| 文件 | 用途 | 字节 |
|---|---|---|
| `source/color_red_fsh.glsl` | 手写红色 fragment shader（来自 v2）| 292 |
| `source/color_red_fsh.dksh` | UAM 编译产物 | 512 |
| `source/color_green_fsh.glsl` | 手写绿色 fragment shader（新增）| 270 |
| `source/color_green_fsh.dksh` | UAM 编译产物 | 512 |
| `source/fh1_bentley_paint.vs.dksh` | FH1 真 Xenos VS（pre-baked from M3-C Sub-task A+B）| 768 |
| `source/fh1_shader_test_v3.cpp` | deko3d pipeline: 2 VBO + 2 PS + 2 draw call + flags 周期切换 | 14 422 |
| `Makefile` | libnx switch_rules pattern + UAM rule（2 个 frag shader）| 4 264 |
| `build.sh` | docker 内 pipeline: 2x UAM + make + elf2nro | 1 721 |
| `verify-embedded.sh` | 验证 3 个 dksh 嵌入 | 893 |
| `res/Application.nacp` | NRO meta | 52 |
| `res/icon/NintendoLogo.png` | placeholder icon | 248 |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/m3-c-fh1-shader-test-v3 \
  ac-switch-builder:latest \
  bash /work/projects/m3-c-fh1-shader-test-v3/build.sh
```

或在 ac-switch-builder docker 内手动：
```bash
cd /work/projects/m3-c-fh1-shader-test-v3
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"
uam -s frag -o source/color_red_fsh.dksh   source/color_red_fsh.glsl
uam -s frag -o source/color_green_fsh.dksh source/color_green_fsh.glsl
make
```

## Verify embedded dksh

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/m3-c-fh1-shader-test-v3 \
  ac-switch-builder:latest \
  bash /work/projects/m3-c-fh1-shader-test-v3/verify-embedded.sh
```

应该看到 3 个 .rodata.*_dksh section 的 hex dump 头 4 B 都是 `444b5348`（DKSH magic）。

## 下一步（用户 desktop session）

1. 复制 `m3-c-fh1-shader-test-v3.nro` 到 `E:\Eden\user\sdmc\switch\`
2. Eden GUI desktop session 启动 → HBL → 选 v3 nro
3. 期望：**红 + 绿 2 三角形**，每 ~1 秒切换一次 flags 引起形状变化（passthrough → preserve-w → persp-xy → persp-z）
4. `+ button` 退出
5. 把 `E:\Eden\user\log\eden_log.txt` 截屏发我

## M3 真集成版本历史

| 版本 | 内容 | 状态 |
|---|---|---|
| `m3-c-m3-d-full-demo.nro` (266 KB) | synthetic IR → real fragment → 红色三角形 | ✅ PASS |
| `m3-c-fh1-shader-test.nro` (270 KB) | FH1 真 VS + FH1 placeholder PS → 紫黑 | ✅ PASS（byte-level）|
| `m3-c-fh1-shader-test-v2.nro` (270 KB) | FH1 真 VS + 手写 red PS + UBO + VBO → 红三角 | ✅ BUILD PASS |
| **`m3-c-fh1-shader-test-v3.nro` (270 KB)** | **FH1 真 VS + 2 个手写 PS + 2 VBO + flags 周期切换** | **✅ BUILD PASS** |
| `m3-deko3d-hello-triangle.nro` (270 KB) | 手写 VS + 手写 PS → RGB 渐变三角 | ✅ PASS（reference）|

## 已知坑（v3 复用了 v2 的所有 API 经验）

1. Makefile `%.dksh : %.glsl` implicit rule 不在 sub-make 触发 → build.sh 手动跑 UAM
2. deko3d API：`DkStage` enum（不是 int）、`DkBufExtents` 不是 struct（实际 `{addr, size}`），shader 用 `DkShader`
3. `dkCmdBufBindVtxBuffers` + `dkCmdBufBindVtxAttribState` + `dkCmdBufBindVtxBufferState` 必须分开调用
4. **`dkCmdBufClear(g_cmdbuf)`** 用于每帧重新录 cmdlist（避免 alloc 新 cmd buffer）
5. UBOs 必须 `dkMemBlockFlushCpuCache` 才能让 GPU 看到 CPU memcpy 的内容