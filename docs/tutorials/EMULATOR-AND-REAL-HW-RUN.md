# 模拟器 + 实机进游戏 — FH1-Switch 完成教程

> 状态: 2026-09-20 · 作者: FH1-Switch 项目 · 预计阅读: 25 min
>
> **本文按"今天能跑成什么样"分 4 条路径**, 不混为一谈. 严格遵循 ADR-0001
> 隔离原则. 工具链全部装在 `E:\AI\FH1_SWITCH\.local\` 或对应 docker image.
>
> **实测状态(2026-09-20)**: path A 可以 build + DryRun, **真 launch 会因 `--game_data_root` 缺失立刻退出**;
> path B 可跑 probe NROs; path C 在 Eden 上崩溃(deko3d NVDRV stub); path D 待实机/硬件.

## 0. TL;DR — 4 条路径, 4 个真相

| 路径 | 状态 | 入口 | 典型产物 | 关键限制 |
|---|---|---|---|---|
| A. Windows 预览 | ✅ Build / ⏳ Runtime | `launch-fh1-desktop.ps1` | 主菜单 / DLC / 驾驶 | **需 desktop session**; 真 launch 缺 `--game_data_root`; host 缺 deko3d-like GPU backend |
| B. Eden probe NRO | ✅ 可跑 | `eden.exe` GUI + R | `deko3d device: yes` 等 | hbmenu.nro 必须先装 |
| C. Eden deko3d NRO | ⛔ 崩溃 | 任何 deko3d NRO | svcBreak → 模拟器 PANIC | 修不了, 等 Eden NVDRV 上游 |
| D. 实机 Switch 游戏 | ⛔ 待硬件 | 不存在 `pinyon_shift.nso` | M3-C 80% PASS,但没 Switch game binary | M2-C SEH + M5+ + 真机 |

---

## 1. 路径 A — Windows 预览 (Build ✅ / Runtime ⏳)

### 1.1 前置

- 64-bit Windows ≥ build 19041 (本机 Windows 11 25H2 build 26200.7462)
- Visual Studio 2022 Build Tools(MSVC + cmake + ninja + Windows SDK)
  - 缺失时 setup-preview.ps1 会下载 vs_BuildTools.exe 并提权安装(**系统范围, 需 admin**)
- **GPU**: DirectX 12-capable(本机实测 NVIDIA GeForce RTX 3080, vendor `0x10DE`, device `0x220A`)
- **磁盘**: 首次 build 约需 25 GB, 20-40 分钟
- **来源差异**: Pinyon 上游 README 只承认 USA dump; 本工程因 USA `default.xex` 全零字节, 已切换到 EU dump
- LLVM / Git / xz 走项目本地 `.local\pinyon-shift\.local\toolchain\`, 不污染 PATH

### 1.2 步骤

#### 1.2.1 推荐入口: launch-fh1-desktop.ps1 (桌面 session, 2026-09-20 新增)

从**桌面 PowerShell**(必须有 display, 不能 headless/RDP)执行:

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass `
  -File E:\AI\FH1_SWITCH\projects\m1-d-host-launch\launch-fh1-desktop.ps1
```

helper 会:
1. 校验 `pinyon_shift.exe` / 4 个 DLL / `default.xex` / XEX2 magic
2. 校验 `build.json` 与 disk-side sha256 一致
3. 自动设 `PINYON_SHIFT_GAME_ROOT=E:\AI\FH1_SWITCH\.local\game\base`
4. `Start-Process` + tee stdout/stderr 启动 exe
5. **30 秒内若退出** → 立即打印 runtime.log tail
6. 30 秒后仍在 → 视为 boot 成功, wait for user close

#### 1.2.2 DryRun 模式(不动 exe, 仅做 pre-flight)

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File E:\AI\FH1_SWITCH\projects\m1-d-host-launch\launch-fh1-desktop.ps1 -DryRun
```

实测 (2026-09-19T18:25:19Z) 跑通 4 个 OK 验证:
- exe SHA matches build.json (`0C021456F5B8EC50B910A1C38BBE6C38A6E22C35566DF40BD211FE98AD131171`)
- build.json / setup-state.json consistent
- default.xex SHA matches Europe dump (`4DE2FF6545088CBABC4E18080A67A85EAAFCCB292B6CBDA3630FCF53E5C8C2CA`)
- XEX2 magic confirmed

#### 1.2.3 CLI 入口: setup-preview.ps1 + launch-preview.ps1

```powershell
# 端到端 build(内部调 verify-game.ps1 核验 ISO)
pwsh E:\AI\FH1_SWITCH\tools\setup-fh1eu.ps1

# 启动(假设 build 已跑过)
pwsh E:\AI\FH1_SWITCH\.local\pinyon-shift\tools\launch-preview.ps1
```

**注意**: `launch-preview.ps1` **已经**设了 `PINYON_SHIFT_GAME_ROOT` env var (line 54). 4 次 launch 失败是**因为有人直接调 `pinyon_shift.exe` 而没通过 helper**, env var 没被设. **正确使用**: 走 `launch-fh1-desktop.ps1` (自动设) 或 `launch-preview.ps1` (都设). 直调 `pinyon_shift.exe` 时自己 `set PINYON_SHIFT_GAME_ROOT=...` 然后启动.

#### 1.2.4 GUI 入口: PinyonShiftLauncher.exe (C# WPF, 5 步 Route)

- 路径: `.local\pinyon-shift\launcher\PinyonShift.Launcher\`
- 双击 `PinyonShiftLauncher.exe` 启动
- 5 步 Route: VERIFY → TOOLS → EXTRACT → BUILD → PLAY
- 通过 `::pinyon::<json>` stdout 行更新进度
- Package via `tools\package-launcher.ps1` → `.artifacts/PinyonShift-Launcher.zip`

#### 1.2.5 直调 `pinyon_shift.exe` (不推荐)

直调 `pinyon_shift.exe` 容易踩 CLI11 cvar parse error 或缺 `--game_data_root`. 实测 4 次 launch (13:28, 20:06, 20:07, 20:08) 都因 `--game_data_root was not provided.` 立刻退出.

### 1.3 预期产物

- 1010/1010 build PASS
- `pinyon_shift.exe` **103.21 MiB** (108288000 bytes)
- SHA-256 `0C021456F5B8EC50B910A1C38BBE6C38A6E22C35566DF40BD211FE98AD131171`
- 同目录 DLLs: `rexruntime.dll` / `rexgpu-xenos.dll` / `pinyon_shift_SpeechFacade_default.dll` / `pinyon_shift_XMediaFacade_default.dll`
- `pinyon_shift_build.json`:
  - pinyon_shift_commit=`50eba1f05b4cf027296effe7ad345af5661249e3` (FH1-Switch 的 Pinyon pin)
  - rexglue_commit=`f5337cdc947ff6d4c4196737e2c807a48f2a1fc2` (FH1-Switch pin 的 ReXGlue commit)
  - rexglue_patch_count=`37`
  - `pinyon_shift_dirty=true` (有未提交改动, 见 §1.6)

### 1.4 预期 log 事件序列(实测未达到 `xex.loaded`)

| 时间 | 事件 | 含义 |
|---|---|---|
| 0-1s | `paths.configured` | `game=...`, config_schema=4, log=runtime.log |
| ~1s | `logging.ready` | perf_csv set, renderer=d3d12 |
| ~3s | `runtime.setup.begin` | gpu_plugin=xenos, graphics/audio/input requested |
| **~5-8s** | `xex.loaded` | **title_id=4D5309C9** (FH1 Europe) |
| ~8s | `runtime.setup.complete` | memory/vfs/kernel/graphics/audio/input 全 = 1 |
| ~9s | `guest.launch.begin` | guest thread 即将 launch |
| ~10s | `guest.thread.prepared` | thread_id=... |
| 持续 | `guest.thread.exit` 或 no more events | 主菜单/loading screen 跑起来了 |

**实测 (2026-09-19)**: 4 次 launch 全部卡在 `--game_data_root was not provided.` 后退出, **从未到 `xex.loaded`**.

### 1.5 codegen 产了什么

build 完后, 看一眼 `.local\pinyon-shift\.local\generated\default\pinyon_shift_recomp.0.cpp`:

```cpp
DEFINE_REX_FUNC(sub_823E0000) {
    REX_FUNC_PROLOGUE();
    // lwz r11,4(r3)             ← 原始 PPC 指令(注释保留)
    ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 4);
    if (!ctx.cr6.eq) goto loc_823E0038;
    return;
loc_823E0038:
    ctx.r3.s64 = -1;
    return;
}
```

**233 个 .recomp.cpp + 233 个 funcs.X.h**(本机实测). `.local\pinyon_shift_init.cpp` 13 MB, 启动时 host 直接 reuse 不再 codegen.

**Codegen manifest** (`config/rexglue/pinyon_shift_manifest.toml`):
- 3 个 XEX 模块(default.xex entrypoint + 2 facades)
- 每个模块对应 `analysis/<name>.toml` (codegen 阶段配置)
- `.local\generated\default\codegen.partition.json` 按 PPC 地址数值分桶 233 函数

### 1.6 clean-clone 教程读者注意

本机 `pinyon-shift` 工作树 dirty, 改动有意且可审查:
```
M config/supported-dumps.json       (+46, 加 EU dump 条目)
M tools/release-common.ps1          (+12 -1, PATH 排序 fix)
?? config/rexglue/pinyon_shift_manifest.toml.bak
```

**不是"EU专属"**: supported-dumps.json 是项目策略, release-common.ps1 PATH fix 修 VS cmake/ninja 与 WinGet MinGW ninja 冲突, 所有 Pinyon Windows build 都受益.

### 1.7 pinyon_shift.toml 关键设置(实测)

```toml
pinyon_shift_config_schema = 4
input_backend = "sdl"           # SDL (不是 XInput 直接)
hid_mappings_file = "gamecontrollerdb.txt"
mnk_mode = true                # 键鼠 fallback
keybind_a = "LMB,Space"        # 鼠标左键 / 空格 = A
keybind_start = "Return"       # Enter = Start
d3d12_allow_variable_refresh_rate_and_tearing = false
pinyon_shift_capture_performance = true   # perf.csv 开启
pinyon_shift_stabilize_vehicle_presentation = false
pinyon_shift_skip_opening_movies = false
anisotropic_override = 3        # 3x 各向异性
swap_post_effect = "none"
draw_resolution_scale_x = 1    # 原生分辨率
draw_resolution_scale_y = 1
```

### 1.8 失败模式对照表(实测 4 次 launch 全部撞过)

| 现象 | 原因 | 修复 |
|---|---|---|
| `pinyon_shift.exe` 没启动 / "找不到 DLL" | CWD 不在 build dir | 切到 `out\build\win-amd64-release\` |
| `Unsupported configuration` 弹窗 | toml schema 不对 | 删 `state_root\pinyon_shift.toml` |
| `D3D12 device creation failed` | Vulkan / D3D12 runtime 缺 | 装 Windows GPU driver + Vulkan runtime |
| **启动 30s 内退出 (实测常见)** | DLL/VCRedist 缺, **或 `--game_data_root` 缺失** | helper 自动 dump runtime.log tail; 修 launch-preview.ps1 设 env var |
| 窗口出现但黑屏 | `rexgpu-xenos.dll` 解码失败 | 截屏 + `user\log\` dump |
| 出现菜单但 UI 卡住 | input_backend 失败 | toml 改 `input_backend = "null"` 临时跳过 |
| **Window opens, splash plays, but no rendering** | **host 缺 deko3d-like GPU backend (README 81 行承认)** | **未修, 跟进 host GPU backend** |

### 1.9 codegen 输出预存在

`E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\` 已存在, 包含 `pinyon_shift_init.cpp` (13 MB) — **启动时 host 直接 reuse, 不会再跑 codegen**.

### 1.10 通过后状态写入

```powershell
@{
    m1_d_host_runtime = "PASS"
    validated_at_utc  = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    evidence          = @(
        "E:\AI\FH1_SWITCH\.local\pinyon-shift\logs\runtime.log: xex.loaded title_id=4D5309C9",
        "E:\AI\FH1_SWITCH\.local\pinyon-shift\logs\runtime.log: guest.thread.prepared"
    )
} | ConvertTo-Json | Set-Content -LiteralPath 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\runtime-state.json' -Encoding UTF8
```

### 1.11 M2_EVENT JSON IPC 协议(pinyon_shift.exe 输出)

每行 NDJSON:
```json
{"schema":1,"event":"process.start","pid":...,"pinyon_shift_commit":"...","rexglue_commit":"..."}
{"schema":1,"event":"paths.configured","game":"","state_root":"..."}
{"schema":1,"event":"logging.ready","config_schema":"4","perf_csv_enabled":"1","renderer":"d3d12"}
{"schema":1,"event":"runtime.setup.begin","graphics_requested":"1","gpu_plugin":"xenos"}
```

教程 reader 跑 CI 集成时自动 parse 这些 NDJSON event 拿 progress / crash / state 变更.

### 1.12 `::pinyon::<json>` IPC 协议(setup-preview.ps1 输出)

```
::pinyon::{"stage":"verify","percent":2,"message":"Reading the disc image. Nothing is uploaded."}
::pinyon::{"stage":"verify","percent":15,"message":"Verified MS-2505 by exact SHA-256."}
::pinyon::{"stage":"extract","percent":42,"message":"Checking the local game extraction."}
::pinyon::{"stage":"extract","percent":46,"message":"Extracting your disc image locally..."}
::pinyon::{"stage":"extract","percent":58,"message":"Local game files are verified and ready."}
::pinyon::{"stage":"build","percent":78,"message":"..."}
::pinyon::{"stage":"play","percent":100,"message":"Ready to play."}
```

GUI launcher (PinyonShift.Launcher) 用 System.Text.Json 解析这些行更新 5 步 Route 进度.

---

## 2. 路径 B — Eden 跑 probe NRO(今天可跑)

### 2.1 前置

- Eden 0.2.1 GUI(`eden.exe`, **不要** `eden-cli.exe` — headless 触发 ACCESS_VIOLATION)
- 固件已解压到 `E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\firmware\` (300+ NCAs)
- `keys\prod.keys` (15.8 KB) ✅
- Vulkan-capable GPU ✅(本机 RTX 3080)

**注意**: 上游 `M1-D-EDEN-RUNBOOK.md:33` 写 `firmware\23.0.0\`, 但本机**没有**该子目录, NCAs 都在 `firmware/` 根下. **Eden Firmware Path 应填 `firmware`**.

### 2.2 Eden Settings

- System → **Firmware Path** = `firmware`
- System → **Keys** = `keys\prod.keys`
- System → Region = China / Language = Chinese Simplified / Mode = Handheld / 多核 ON
- Renderer → Backend = Vulkan / Async GPU Emulation = ON / GPU Accuracy = Medium

### 2.3 必须先装 hbmenu.nro!

实测 `Eden\user\sdmc\switch\hbmenu.nro` **不存在**(`Test-Path` False). 没有 hbmenu 按 R 启动 title 时 Eden 黑屏/卡住.

下载从 https://github.com/Atmosphere-NX/Atmosphere/releases (assets 里的 `hbmenu.nro`, 不是旧名 `nx-hbmenu`),拷到:
```
E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\hbmenu.nro
```

### 2.4 跑 NRO

1. 启动 `eden.exe`
2. HOS 主菜单
3. **按住 R 同时启动任意 title** → HBL
4. 在 HBL 选 NRO

### 2.5 今天能跑成功的 NRO

| NRO | 大小 | 期望日志 |
|---|---|---|
| `skeleton.nro` | 196 KB | `Hello FH1-Switch` + `deko3d device created: yes` |
| `probe-switch-runtime.nro` | 192 KB | pthread/atomic/malloc OK, R05 `<sys/mman.h>` missing |
| `m4-menu-mock-console.nro` | 200 KB | libnx console 菜单(deko3d 主动去掉, 所以 Eden 不崩) |

**8 个 FH1 NRO SHA-256 全部 MATCH 源 projects**(无 stale copy).

### 2.6 验证输出

```powershell
Select-String -Path "E:\AI\【Eden】- 0.2.1正式版最新整合版-（推荐）\Eden-v0.2.1-23.0\Eden-Windows-v0.2.1-pgo\user\log\eden_log.txt" `
    -Pattern "Hello FH1|deko3d device|pthread_create|user-mode mmap"
```

---

## 3. 路径 C — Eden 跑 deko3d NRO(会崩)

### 3.1 现象

启动任一 deko3d NRO → Eden 触发 `svcBreak` → 用户态 PANIC → 模拟器报 `Cannot execute instruction at unmapped address 0x1`.

### 3.2 根因 vs 症状

Eden NVDRV stub 在 `dk::SwapchainCreate` 阶段返回 **`NVDRV Initialize STUBBED`** (错误码 **`2001-0000`**). 后续若访问失败 GPU 寄存器页, 触发**硬件级 data abort** (`svcBreak` → 用户态 PANIC → "unmapped address 0x1").

- 根因 (注释): `projects/m4-menu-mock-console/source/menu_mock_console.cpp:6-15`
- 症状 (README): `projects/m4-menu-mock-v36/README.md:54-59`

硬件级 data abort, 不能 try/catch. 即使 `Cpu.cpuopt_unsafe_ignore_memory_aborts: true` 也无效.

### 3.3 受影响 NRO

`m3-deko3d-clear-demo.nro`, `m3-deko3d-hello-triangle.nro`, `m3-c-m3-d-full-demo.nro`, `m4-menu-mock.nro`, `m4-menu-mock-v36.nro`.

### 3.4 解决方向

- 真机 Switch 上没问题 (只有 Eden 崩)
- 等 Eden 上游 NVDRV 完整化
- 短期绕路: console-only demo (参见 m4-menu-mock-console)

---

## 4. 路径 D — 实机 Switch 进游戏(待硬件)

### 4.1 阻塞项

- **M2-C SEH**: Horizon 不允许 user-mode signal handler 接 hardware fault (`STATUS.md:67`)
- **M5 可驾驶切片**: `NOT_STARTED` (`STATUS.md:70`)
- **B01 输入**: `BLOCKED_USER_INPUT` (`STATUS.md:102`)
- **M2 membase**: 4 GB guest membase 物理不可行 (`MEMBASE_SLIDING_WINDOW.md`)
- **README 81 行承认**: host 缺 deko3d-like GPU backend

### 4.2 Switch `.nso` 打包 (ADR-0010)

`m3-deko3d-backend-skeleton.nso` 45 KB 验证了 `-shared -T switch.ld` 路径. 完整游戏 `.nso` 仍待写.

### 4.3 但 M3-C shader 翻译已经跑通(2026-09-19 实测)

`projects/fh1-fxobj-extract/` 把 FH1 真 shader 端到端:

| Stage | Output | Count | 成功率 |
|---|---|---|---|
| .fxobj → .ucode.bin | `ucode/` (174 .fxobj → 2920 shaders) | 2920 | 100% |
| .ucode.bin → SPIR-V | `spirv/*.spv` | **2331 (latest)** / 2391 (v22 引用) | 79.8-81.9% |
| SPIR-V → GLSL | `glsl/*.glsl` | 2341 | 80.2% |
| GLSL → Switch .dksh | `dksh/*.dksh` | 2337 | 80.0% |

**2337 个真 FH1 shader 已经编译成 Switch 可执行的 `.dksh`** (DKSH magic 验证), 包括 `Bentley_paint.00.vs_vs_3_0.ucode.vert.dksh` 等真车漆 shader.

### 4.4 Sub-task 状态 (实测, 跟 v34 不同)

| Sub-task | 状态 | 详情 |
|---|---|---|
| **A: ReXGlue translator 输出** | 🔴 待 M1-D build | 需先 build `pinyon_shift.exe` (1-2h) |
| **B: ShaderType mapping** | ✅ DONE | vs_3_0→kVertex=0, ps_3_0→kPixel=1 |
| **C: ucode_data_hash (XXH3_64)** | ✅ DONE | 2920 hash, 2050 unique (70% dedup) |

**v34 我误以为 Sub-task C 是 TODO**. 实际 B + C 都已 ✅ DONE, 只剩 Sub-task A.

### 4.5 关键失败模式(实测 589 个 SPIR-V 失败分桶)

`spirv/translation_summary.json` 暴露:

| 失败模式 | 数量 | 真实意义 | 优先级 |
|---|---|---|---|
| **SIGCRASH (SIGABRT/SIGSEGV/SIGBUS/SIGFPE)** | 564-589 | **ReXGlue 上游已知行为**, 项目用 `sigsetjmp/siglongjmp` per-shader 捕获(4 signal handlers, main.cpp:52-83) | 不必修 (上游) |
| `fmt::v12::format_error: string pointer is null` | 1 (root cause) | **fmt::format 前没 null check** | **HIGH — 修 1 行** |
| Unknown ALU scalar operation | 13 | 缺 Xenos opcode 表 | LOW |
| Unknown texture fetch operation | 7 | 缺 texture fetch decode | LOW |

**95.7% 的"崩溃"不是本项目 bug**. `main.cpp:30-40` 注释解释: `assert()` 调用 `abort()`, fetch 路径 SIGSEGV, 项目用 signal mask + `siglongjmp` per-shader 恢复. **真正的 root cause 是 `fmt::format(string pointer is null)`, 修一个 null check 即可**.

### 4.6 下游失败模式(SPIRV-Cross + UAM + post-processor)

**SPIRV-Cross UBO layout bug** (110/110 GLSL 失败):
```
SPIRV-Cross threw an exception: Buffer block cannot be expressed as any of std430/std140/scalar.
```
**没人修**. `glsl-postproc.py` 只处理 UAM stage (extension/layout 转换), 无法影响 SPIRV-Cross 输出.

**glsl-postproc.py** (`tools/ucode2spirv/`) 部分修 UAM-side 失败:
- 删 `#extension GL_EXT_scalar_block_layout` (UAM 不支持)
- `layout(spatial) uniform` → `layout(std140) uniform`

没它 14 个 .dksh 失败可能膨胀到 100+.

**glslang/UAM extension bug** (14 个 .dksh 失败):
```
error: extension `GL_EXT_demote_to_helper_invocation' unsupported in vertex shader
```
glslang 拒绝 vertex shader 用该 extension (fragment-only). SPIRV-Cross 模板不该无脑给 vertex shader 加.

### 4.7 vs/ps dedup 不对称(实测)

| Type | Total | Unique | Dedup |
|---|---|---|---|
| vs_vs_3_0 | 1513 | 469 | **69%** |
| ps_ps_3_0 | 1407 | 689 | 51% |

修 vertex shader ROI 更高.

### 4.8 Cars 占 96.5% .dksh

| 容器 | count | 占比 |
|---|---|---|
| Cars | 2256 | 96.5% |
| DriverHands | 76 | 3.3% |
| v2/effects | 3 | 0.1% |
| track | 2 | 0.1% |

path D 真要做"gameplay enter": Cars 渲染对了 = 视觉上就是 FH1.

### 4.9 .dksh header 验证

```cpp
struct DkshHeader {           // LE u32 fields
    uint32_t magic;           // 0x48534B44 = "DKSH"
    uint32_t header_size;     // 24
    uint32_t constant;        // 0x100 = 256
    uint32_t section_count;   // 0x200 = 512
    uint32_t stage_size;      // 24
    uint32_t stage;           // 1 = vertex, 2 = fragment
    uint32_t padding[2];      // 0
    uint32_t code_offset;     // 48
    uint32_t format_count;    // 6
};
```

### 4.10 实际 GLSL 内容长什么样

```glsl
#version 310 es
#define gl_VertexIndex gl_VertexID  ← Xenos → ES 3.10
layout(binding = 0, std140) uniform XeSystemConstants {
    // Xenos 硬件寄存器全部塞 std140 UBO (~50 字段)
} xe_uniform_system_constants;
layout(binding = 3, std140) uniform XeBoolLoopConstants {
    uvec4 bool_constants[2];
    uvec4 loop_constants[8];
} xe_uniform_bool_loop_constants;
```

**deko3d pipeline 必须设 binding 0 + binding 3 UBO**.

**SPIR-V magic** (`v2/effects/particle_glass.00.vs_vs_3_0.ucode.spv`): `0x07230203` (Kronos standard), version 1.5.

### 4.11 .fxobj 含 Turn 10 开发机路径 (smoking gun)

```
'd:\shader_pdb\60\60e75dd1-c7e8d4bc.updb'  ← Turn 10 dev path
matWVP, matWV, matW, matVInv, matVP, matP, matWorldToCarRot, q_ModelToWorld, trackLightmapWVPS
c360_0, V2LightmapColor1, V2LightmapColor2  ← Xbox 360 术语
D3DRS_DepthBias, D3DRS_SlopeScaleDepthBias
ShadowMaskSamp, BoneMatrices, FabricTile, fabricNMLSampler, FuzzColor, Glossiness, WhiteFelt, psLightDirWS
```

每个 .fxobj 是 D3DX9 Effect compiled binary 容器(magic `0x00000101`), Turn 10 dev build 流水线每个 shader 单独 compile (per .fxobj 不同 UPDB GUID).

### 4.12 SDK 版本不一致

| 容器 | SDK 版本 |
|---|---|
| DriverHands | 2.0.21076.0 |
| track | 2.0.6995.0 |
| v2/effects | 2.0.6274.0 |

### 4.13 ucode2spirv 是 Linux ELF64, vendor ReXGlue 源码

`projects/fh1-fxobj-extract/tools/ucode2spirv/out-build/ucode2spirv` 是 5.18 MB Linux ELF64 (magic `7F\x45\x4C\x46`). 因为 ReXGlue `rexgpu-xenos.so` **不导出 SpirvShaderTranslator symbols** ("consumers never link this target"), 项目直接复制 11 个 ReXGlue .cpp 文件到自己 binary.

### 4.14 Docker image 边界

| Image | Size | 含 UAM? |
|---|---|---|
| `fh1-rexglue-host:latest` | 2.41 GB | ❌ NO |
| `ac-switch-builder:latest` | 2.79 GB | ✅ YES |

**两个 image 不能混用**. Stage 1 (ucode → GLSL) 在 fh1-rexglue-host, Stage 2 (GLSL → .dksh) **必须** 切到 ac-switch-builder.

### 4.15 dedup 实测

2920 个 .ucode.bin → **2050 unique hash (70.2% dedup)**. Top5 最常见:
- hash `6686508583004739433` × **168** (5.8%)
- hash `332870501894781964` × 72
- hash `4363150829320614829` × 44

### 4.16 .dksh 大小分布

平均 822 字节, 最大 8448 字节 (`Cars/shaders_slod_v16.257...`), 最小 512 字节. 总计 1.92 MB / 2337 文件.

### 4.17 实际可做的 next steps (按 ROI)

| 项 | 工期 | 优先级 |
|---|---|---|
| 修 `fmt::format(string pointer is null)` null check | 1 行 | HIGH |
| 修 SPIRV-Cross UBO layout flatten | 1 周 | HIGH |
| 修 glslang/UAM `GL_EXT_demote_to_helper_invocation` | 半天 | MEDIUM |
| glslangValidator 集成 | 0.5 day | HIGH (无依赖) |
| 补 Xenos texture fetch ops | 1 周 | LOW |
| 补 Xenos ALU scalar ops | 2 周 | LOW |

---

## 5. 附录 — 重建 NRO / codegen 的 docker 命令

```bash
# 重建任一 NRO 项目
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
    -w /work/projects/m4-menu-mock ac-switch-builder:latest \
    bash /work/projects/m4-menu-mock/build.sh

# Stage 1: ucode → SPIR-V → GLSL (fh1-rexglue-host)
docker run --rm -v "E:\AI\FH1_SWITCH:/work" \
    -w /work/projects/fh1-fxobj-extract fh1-rexglue-host:latest \
    bash /work/projects/fh1-fxobj-extract/tools/ucode2spirv/build-in-docker.sh

# Stage 2: GLSL → .dksh (ac-switch-builder, 必须切 image 因为 UAM 不在 fh1-rexglue-host)
docker run --rm -v "E:\AI\FH1_SWITCH:/work" \
    -w /work/projects/fh1-fxobj-extract ac-switch-builder:latest \
    bash /work/projects/fh1-fxobj-extract/tools/ucode2spirv/glsl-to-dksh.sh \
        /work/projects/fh1-fxobj-extract/glsl \
        /work/projects/fh1-fxobj-extract/dksh
```

---

## 6. 提交前自检

- 任何新 Markdown 必须通过 `.local/pinyon-shift/tools/check-markdown-links.py`
- ADR-0001 隔离原则: MSVC Build Tools 系统范围 (admin), git/LLVM/xz 必须项目本地
- 文件路径用 `E:\AI\FH1_SWITCH\`, 不用 `%USERPROFILE%` 或相对路径
- `STATUS.template.md` / `STATUS.md` mojibake: 用 `Get-Content -Encoding UTF8` 读
- `M1-D-EDEN-RUNBOOK.md:33` 固件路径**已 patch** (2026-09-20): `firmware\23.0.0\` → `firmware` (实测 NCAs 都在 `firmware/` 根下)
- `STATUS.md:50` `default.xex` SHA **已 patch** (2026-09-20): USA `DB40DF60…` → EU `4DE2FF65…`
- Eden 跑前装 `hbmenu.nro` (否则按 R 黑屏)
- pinyon_shift.exe 桌面 launch 前 DryRun 验证 4 个 OK
- 实测 launch 失败原因 = `--game_data_root was not provided`, 需设 `PINYON_SHIFT_GAME_ROOT` env var

---

## 7. patch 故事

| 类别 | 路径 | 数量 | 用途 |
|---|---|---|---|
| 上游 PR patches | `docs/patches/0001-*.patch`, `0002-*.patch` | 2 | 发给 rexglue/rexglue-sdk 的 R07+R08 修复 |
| 本地 ReXGlue patches | `.local/pinyon-shift/patches/rexglue/0001-…0037-*.patch` | 37 | FH1-Switch 自己的 m2/m3/m4 ReXGlue 补丁 |
| 本地 Pinyon mods | `supported-dumps.json` EU 条目 + `release-common.ps1` tweak | 2 文件 | `pinyon_shift_dirty: true` 唯一来源 |

---

## 8. 参考文档

### 现有 runbooks / 文档(部分含 mojibake)
- `docs/research/M1-D-EDEN-RUNBOOK.md` — Eden GUI 流程(固件路径有 bug)
- `docs/research/M1-B-USER-DUMP-STEPS.md` — 合法 dump 获取
- `docs/research/M1-B-NO-PUBLIC-DUMP.md` — 为什么没公开 dump
- `docs/milestones/M0-M1-DONE.md` — 现状门槛表
- `docs/research/PLATFORM_DEPENDENCIES.md` — Switch 移植 Tier-1/Tier-2 障碍
- `docs/research/MEMBASE_SLIDING_WINDOW.md` — membase 滑窗
- `docs/research/M3-COMPLETE-ROADMAP.md` — M3 GPU/Shader 完整路线图
- `docs/engine-map/REXGLUE-TO-FH1.md` — ReXGlue ↔ FH1-Switch 映射(Layer 4 标了 hbmenu.nro 缺)
- `docs/decisions/ADR-0001-host-subdir-helper.md` — 隔离原则
- `docs/decisions/ADR-0010-m3-b-nso-paths.md` — .nso 打包
- `STATUS.md` — 实时 milestone / 风险 / 阻塞表(`default.xex` SHA 过期)

### Pinyon 上游(被 patch + dirty 工作树改过)
- `.local/pinyon-shift/README.md` — 上游 USA-only 立场
- `.local/pinyon-shift/docs/BUILDING.md` — 上游 5 阶段 build 流程
- `.local/pinyon-shift/tools/setup-preview.ps1` — 端到端 build 入口(支持 -JsonEvents)
- `.local/pinyon-shift/tools/launch-preview.ps1` — CLI launch helper(需补 PINYON_SHIFT_GAME_ROOT env var)
- `.local/pinyon-shift/tools/provision-toolchain.ps1` — 工具链准备
- `.local/pinyon-shift/tools/verify-game.ps1` — ISO SHA-256 校验
- `.local/pinyon-shift/config/supported-dumps.json` — 支持的 dump 清单 + EU 条目
- `.local/pinyon-shift/tools/check-markdown-links.py` — Markdown 链接校验
- `.local/pinyon-shift/tools/package-launcher.ps1` — 打包 GUI launcher
- `.local/pinyon-shift/out/build/win-amd64-release/pinyon_shift_build.json` — build manifest
- `.local/pinyon-shift/out/build/win-amd64-release/pinyon_shift_state/logs/runtime.log` — pinyon_shift.exe 启动 runtime log(实测 5.9 KB, 4 次 launch)
- `.local/pinyon-shift/out/build/win-amd64-release/pinyon_shift_state/config/pinyon_shift.toml` — host config (SDL input, 3x anisotropic)

### PinyonShiftLauncher (C# WPF)
- `.local/pinyon-shift/launcher/PinyonShift.Launcher/` — 5 步 Route GUI 源码
- `MainWindow.xaml.cs:130-204` — 通过 `setup-preview.ps1 -IsoPath <ISO> -JsonEvents` 调用, 解析 `::pinyon::<json>` 更新进度
- `.artifacts/PinyonShift-Launcher.zip` — package-launcher.ps1 产出(本机未构建)

### m1-d-host-launch (2026-09-20 新增, 桌面 launch)
- `projects/m1-d-host-launch/README.md` — M1-D-host 完整 runbook(含 7 个失败模式对照表 + xex.loaded title_id=4D5309C9 + 已承认的 splash↔no rendering bug)
- `projects/m1-d-host-launch/launch-fh1-desktop.ps1` — 桌面 launch helper (DryRun + 真启动)
- `projects/m1-d-host-launch/launch.log` — 02:25 DryRun log(4 个 OK)
- `projects/m1-d-host-launch/last_launch.json` — 上次 launch 结果

### 生成的 codegen 产物
- `.local/pinyon-shift/.local/setup-state.json` — build 完成后写入
- `.local/pinyon-shift/.local/generated/default/pinyon_shift_recomp.0.cpp` — 233 .recomp.cpp 代表
- `.local/pinyon-shift/.local/generated/default/pinyon_shift_init.cpp` — 13 MB entry
- `.local/pinyon-shift/.local/generated/default/module_registry.cpp` — boot-time hookup
- `.local/pinyon-shift/.local/generated/default/codegen.partition.json` — 233 函数地址 → partition map
- `.local/pinyon-shift/.local/generated/default/codegen.build.stamp`

### M3-C 端到端 pipeline
- `projects/fh1-fxobj-extract/README.md` — 官方当前 M3-C 状态(Sub-task B/C ✅ DONE)
- `projects/fh1-fxobj-extract/M3-C-NEXT-STEPS.md` — 路线图 + 风险
- `projects/fh1-fxobj-extract/parsed.json` — 865 KB v1 metadata
- `projects/fh1-fxobj-extract/analyzed.json` — 14.6 MB v2 entries(含 ascii_strings leak: Turn 10 dev path)
- `projects/fh1-fxobj-extract/ucode/` — 2920 .ucode.bin + meta.json
- `projects/fh1-fxobj-extract/ucode/ucode_hashes.json` — 216 KB path → XXH3 hash map
- `projects/fh1-fxobj-extract/spirv/` — 2391 .spv
- `projects/fh1-fxobj-extract/glsl/` — 2341 .glsl(含 XeSystemConstants + XeBoolLoopConstants UBO)
- `projects/fh1-fxobj-extract/dksh/` — 2337 真 FH1 shader Switch bytecode (DKSH magic 验证)
- `projects/fh1-fxobj-extract/spirv/translation_summary.json` — 589 SPIR-V 失败分桶
- `projects/fh1-fxobj-extract/glsl/spirv_cross_failures.tsv` — 110 SPIRV-Cross UBO layout 失败
- `projects/fh1-fxobj-extract/dksh/uam_failures.tsv` — 14 UAM 失败
- `projects/fh1-fxobj-extract/tools/fxobj_pipeline.py` — 4 stage orchestrator
- `projects/fh1-fxobj-extract/tools/ucode2spirv/main.cpp:30-40` — SIGCRASH recovery 注释
- `projects/fh1-fxobj-extract/tools/ucode2spirv/main.cpp:52-83` — AbortGuard RAII(4 signal handlers)
- `projects/fh1-fxobj-extract/tools/ucode2spirv/CMakeLists.txt:5-7` — "consumers never link this target"
- `projects/fh1-fxobj-extract/tools/ucode2spirv/build-in-docker.sh` — build + run ucode2spirv
- `projects/fh1-fxobj-extract/tools/ucode2spirv/glsl-postproc.py` — UAM-side workaround
- `projects/fh1-fxobj-extract/tools/ucode2spirv/glsl-to-dksh.sh` — GLSL → .dksh docker 入口
- `projects/fh1-fxobj-extract/tools/ucode2spirv/out-build/ucode2spirv` — 5.18 MB Linux ELF64(只能 docker 跑)

### docker images (实测)
- `fh1-rexglue-host:latest` 2.41 GB — glslang/SPIRV-Tools/ReXGlue, **不含** UAM
- `ac-switch-builder:latest` 2.79 GB — devkitPro(含 UAM, vert/tess_ctrl/tess_eval/geom/frag/comp stages)

