# m3-c-fh1-shader-test-v2 — M3 真集成

## Status

| 项 | 状态 | 证据 |
|---|---|---|
| Build | ✅ PASS | `m3-c-fh1-shader-test-v2.nro` 270 336 B（9/20 2026 build） |
| NRO header | ✅ | NRO0 magic @ offset 0x10, HOMEBREW @ offset 0x08 |
| FH1 vert dksh 嵌入 | ✅ | `.rodata.fh1_bentley_paint_vs_dksh` 768 B raw bytes 头 16 B ↔ source vert `44 4B 53 48 18 00 00 00 00 01 00 00 00 02 00 00` 完全一致 |
| 手写 frag dksh 嵌入 | ✅ | `.rodata.color_red_fsh_dksh` 512 B raw bytes 头 16 B ↔ source frag `44 4B 53 48 18 00 00 00 00 01 00 00 00 01 00 00` 完全一致 |
| 真实 Xenos state binding | ✅（cpp 内） | `dkCmdBufBindUniformBuffers(DkStage_Vertex, 0, …)` + `XeSystemConstants` UBO 填 flags=0, ndc_scale=(1,1,1), ndc_offset=(0,0,0) |
| 真实 vertex fetch | ✅（cpp 内） | `dkCmdBufBindVtxBuffers` + `dkCmdBufBindVtxAttribState` (vec4 location 0) + `dkCmdBufBindVtxBufferState` (stride=16, divisor=1) |
| 真在 Switch/Eden 渲染 | ⏳ 待用户在 desktop session 跑 Eden HBL 验证 | 需要 `+ button` 退出 |

## 相对 v1 增量（关键差异）

| 路径 | v1 (m3-c-fh1-shader-test) | v2 (本项目) |
|---|---|---|
| Vertex shader | `Bentley_paint.00.vs_vs_3_0` 嵌入 | 同 v1（SHA `c49a871ecd...`） |
| Fragment shader | `DropShadow.03.ps_ps_3_0`（placeholder，无 fragment output） | `color_red_fsh`（手写 GLSL 4.6，`outColor = vec4(1,0,0,1)`） |
| Vertex buffer | 没绑（`gl_Position` 默认 `(0,0,0,1)`） | 3 顶点 triangle，顶点 `(0, 0.6, 0, 1)`, `(-0.7, -0.4, 0, 1)`, `(0.7, -0.4, 0, 1)` |
| XeSystemConstants UBO | 没绑（flags=0, ndc_scale=0, ndc_offset=0 → 三角形被推到 NDC 边外） | 填 flags=0, ndc_scale=(1,1,1), ndc_offset=(0,0,0)（让 Xenos NDC transform 走 passthrough） |
| 预期画面 | 整屏紫黑（framebuffer = clear color） | **真看到红色三角形**（用 FH1 真 vertex shader） |

## v2 实现细节

### XeSystemConstants UBO

`Bentley_paint.00.vs_vs_3_0` 实际上是个 NDC transform vertex shader，它读 `gl_Position` 然后做：

```glsl
float _110 = (flags & 1024) ? gl_Position.w : 1/gl_Position.w;
vec2  _117 = mix(gl_Position.xy, gl_Position.xy * _110, bvec2(flags & 256));
float _123 = (flags & 512) ? gl_Position.z * _110 : gl_Position.z;
vec3  _134 = _124 * ndc_scale + ndc_offset;
gl_Position = vec4(_134, _110);
```

**flags=0 + ndc_scale=(1,1,1) + ndc_offset=(0,0,0) 路径**：
- `_110 = 1/gl_Position.w = 1/1 = 1`
- `_117 = gl_Position.xy`（flags & 256 == 0）
- `_123 = gl_Position.z`（flags & 512 == 0）
- `gl_Position = (vx, vy, vz, 1) * (1,1,1) + (0,0,0) = (vx, vy, vz, 1)`

**注意**：shader 用 `vec4(_134, _110)` = `vec4(vx, vy, vz, 1/gl_Position.w)`。这会让 z/w 在 perspective 时被 invalidate. flags=1024 会保留 gl_Position.w，但本项目不测。

### vertex buffer

3 顶点 triangle in normalized device coordinates（直接 NDC，因为 flags=0 走 passthrough 路径）：
```c
{ 0.0f,  0.6f, 0.0f, 1.0f },  // top center
{-0.7f, -0.4f, 0.0f, 1.0f },  // bottom left
{ 0.7f, -0.4f, 0.0f, 1.0f },  // bottom right
```

Stride=16 bytes (vec4), divisor=1, attribute location 0 = vec4 float.

## 文件

| 文件 | 用途 | 字节 |
|---|---|---|
| `source/color_red_fsh.glsl` | 手写 GLSL 4.6 red fragment shader | 292 |
| `source/color_red_fsh.dksh` | UAM 编译产物（运行时 bin2c 进 build/） | 512 |
| `source/fh1_bentley_paint.vs.dksh` | FH1 真 Xenos VS（pre-baked from M3-C Sub-task A+B） | 768 |
| `source/fh1_shader_test_v2.cpp` | deko3d pipeline: UBO bind + VBO bind + draw | 13 580 |
| `Makefile` | libnx switch_rules pattern + UAM rule | 4 223 |
| `build.sh` | docker 内 pipeline: UAM + make + elf2nro | 1 976 |
| `verify-embedded.sh` | 验证 vert/frag dksh 嵌入 .o section | 683 |
| `res/Application.nacp` | NRO meta | 52 |
| `res/icon/NintendoLogo.png` | placeholder icon | 248 |

## Build

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/m3-c-fh1-shader-test-v2 \
  ac-switch-builder:latest \
  bash /work/projects/m3-c-fh1-shader-test-v2/build.sh
```

或在 ac-switch-builder docker 内手动：
```bash
cd /work/projects/m3-c-fh1-shader-test-v2
export PATH="/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH"
uam -s frag -o source/color_red_fsh.dksh source/color_red_fsh.glsl
make
```

## Verify embedded dksh

```bash
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/m3-c-fh1-shader-test-v2 \
  ac-switch-builder:latest \
  bash /work/projects/m3-c-fh1-shader-test-v2/verify-embedded.sh
```

输出应该看到：
- vert .o `.rodata.fh1_bentley_paint_vs_dksh` 头 16 B = `444b5348 18000000 00010000 00020000`
- frag .o `.rodata.color_red_fsh_dksh` 头 16 B = `444b5348 18000000 00010000 00010000`

## 已知坑（避免下次重蹈）

1. **Makefile `%.dksh : %.glsl` implicit rule 不在 sub-make 触发**（libnx `switch_rules` 把 .glsl 当 vpath 找，不会自动调 UAM）。解决：把 UAM 调用从 build.sh 手动跑，不要依赖 Makefile rule。
2. **deko3d API 签名实际是**：
   - `dkCmdBufBindUniformBuffers(obj, DkStage, firstId, DkBufExtents[], numBuffers)`
   - `dkCmdBufBindVtxBuffers(obj, firstId, DkBufExtents[], numBuffers)` + `dkCmdBufBindVtxAttribState(obj, attribs[], numAttribs)` + `dkCmdBufBindVtxBufferState(obj, bufStates[], numBuffers)`
   - shader 用 `DkShader`，没有 `DkFragShader` 类型
3. **XeSystemConstants layout**（std140 UBO）：编译期常量，跟 GLSL layout 对齐；用 `static_assert(sizeof(...) <= 1024)` 防止越界。
4. **NRO magic**：`NRO0` 在 offset 0x10，`HOMEBREW` 在 offset 0x08（不是 .nro 头部）。

## 下一步（用户 desktop session）

1. 把 `m3-c-fh1-shader-test-v2.nro` 复制到 `E:\Eden\user\sdmc\switch\`
2. 启动 Eden GUI（需要桌面 session，有 GPU + display）
3. R 键启动 HBL，选 `m3-c-fh1-shader-test-v2.nro`
4. 期望：**真看到红色三角形**（FH1 Bentley_paint vertex shader + 手写 red PS + XeSystemConstants bridge）
5. `+` button 退出
6. 把 `E:\Eden\user\log\eden_log.txt` 截屏或拷贝给我

如果三角形出现 = **M3 真集成 v2 PASS**（Switch 上第一次用 FH1 真 Xenos vertex shader + 完整 Xenos state bridge 渲染）。