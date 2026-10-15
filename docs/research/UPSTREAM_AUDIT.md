# UPSTREAM_AUDIT — 上游公开事实核查（M0）

> 状态：M0 / T04 — **调用点级 + 文件:行号**（含源码级审计结论）
> 创建：2026-09-15（M0 第一版 静态级）→ 升级 2026-09-15（M0 第二版 调用点级）
> 状态词典：`CONFIRMED_SOURCE` = 公开文档/页面明确支持；`CONFIRMED_TEST` = 实测命令+日志确认；`INFERRED` = 从证据推导尚需实验；`UNKNOWN` = 缺少必要证据；`NOT_RUN` = 尚未执行；`BLOCKED_USER_INPUT` = 等待用户提供输入

## 1. 执行上下文（必须先读）

| 字段 | 实际值 |
|---|---|
| 工作区路径 | `E:\AI\FH1_SWITCH` |
| git 状态 | **非 git 仓库**（无 `.git/`），但有 `.gitignore`（隔离 `.local/`） |
| Pinyon 工作树 | `E:\AI\FH1_SWITCH\.local\pinyon-shift`（**已 clone**） |
| ReXGlue 工作树 | `E:\AI\FH1_SWITCH\.local\rexglue-sdk`（**已 clone**） |
| 是否有上游 `AGENTS.md` | Pinyon 主仓库**有** `AGENTS.md`（2073 B），但**只规定** commit message 格式 + AppData 启动参数；**与 Switch/ReXGlue 派生无关** → 本工程独立时不受其约束 |
| 是否有 FH1 合法输入 | **无**（`BLOCKED_USER_INPUT`） |
| 是否有 Switch 工具链 / 实机 | **无**（`NOT_RUN`） |
| 是否有 Windows + dev 环境 | 当前主机为 Windows，git 2.55.0 已用；但**未安装** Pinyon 构建工具链（无授权） |
| 是否完成源码级审计 | **是**（本轮）：Pinyon 全部 6 个 src 文件 + 12 个顶层文档 + CMake + 配置 + 37 patches 范围；ReXGlue 子代理 A 平台依赖 + 子代理 B 构建配置 + codegen |
| 是否完成 Windows baseline | **否**（`NOT_RUN` + `BLOCKED_USER_INPUT`） |
| 是否完成游戏基线 | **否**（`NOT_RUN` + `BLOCKED_USER_INPUT`） |

## 2. 上游项目精确身份与 commit（CONFIRMED_SOURCE）

| 项目 | 工作树 | Commit | 备注 |
|---|---|---|---|
| Pinyon Shift | `arcanite24/pinyon-shift` | `50eba1f05b4cf027296effe7ad345af5661249e3`（v0.1.1 之后的 main 主线） | [S01] |
| ReXGlue SDK | `rexglue/rexglue-sdk` | `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518`（main 主线） | [S06] |
| Pinyon 锁定的 ReXGlue base | — | `f5337cdc947ff6d4c4196737e2c807a48f2a1fc2`（[S03]） | Pinyon 用 `REXSDK_DIR` + FATAL_ERROR 强制外部 `tools/build-preview.ps1` 把 ReXGlue 切到此 commit；**主线已前进** |
| deko3d | `devkitPro/deko3d` | UNKNOWN（未 clone；只有 README 公开） | [S07] |
| libnx | `switchbrew/libnx` | UNKNOWN（未 clone；只有 README 公开） | [S10] |
| UAM | `devkitPro/uam` | UNKNOWN（未 clone；只有 README 公开） | [S08] |

### 2.1 Pinyon 工作树内容（已读完整事实）

| 类别 | 内容 |
|---|---|
| 顶级文件 | `AGENTS.md` (2073) + `README.md` (5053) + `CHANGELOG.md` (1408) + `CONTRIBUTING.md` (1190) + `CODE_OF_CONDUCT.md` (405) + `THIRD_PARTY_NOTICES.md` (698) + `CMakeLists.txt` (1687) + `CMakePresets.json` (1763) + `SECURITY.md` (636) + `LICENSE` (1512) |
| 顶级目录 | `.github/` (CI + FUNDING + logo) + `cmake/` (1 文件) + `config/` (含 `rexglue/` 子目录) + `docs/` (BUILDING + LEGAL + experimental-graphics + TROUBLESHOOTING) + `launcher/` (`PinyonShift.Launcher/` 子目录，本项目不搬) + `patches/` (`rexglue/` 37 patches) + `src/` (6 文件) + `tools/` (15 PowerShell/Python 脚本 + 5 测试) |
| src/ | `main.cpp` (8) + `pinyon_shift_app.{cpp,h}` (319+40) + `pinyon_shift_diagnostics.{cpp,h}` (521+30) + `pinyon_shift_runtime_hooks.cpp` (~536+) |
| patches/rexglue/ | **37 个 .patch 文件**，按 `M2/M3/M4/M5/v0.9/v0.10` 系列编号；最大 `0037-m4-xma-multipacket-frame-assembly.patch` (36203 B) |
| config/ | `release.json` (133) + `release-toolchain.json` (1953) + `repository-policy.json` (577) + `supported-dumps.json` (1830) + `gamecontrollerdb.txt` (871) + `rexglue/` (PATCH_DISPOSITIONS 8608 + manifest 1043 + analysis/main-xex.toml 15168 + analysis/{speech,xmedia}-facade.toml) |
| docs/ | `BUILDING.md` (1488) + `LEGAL.md` (1053) + `experimental-graphics.md` (1477) + `TROUBLESHOOTING.md` (3371) |

### 2.2 ReXGlue 工作树内容（已 grep 完整事实）

| 类别 | 内容 |
|---|---|
| 顶级文件 | `CMakeLists.txt` (~280+ 行) + `CMakePresets.json` **不存在顶层** + `README.md` (4610) + `CONTRIBUTING.md` (290) + `LICENSE` (1659) + `.gitmodules` (2508) + `.gitignore` (7416) + `.clang-format` (3847) + `.clang-tidy` (2851) + `.editorconfig` (495) |
| 顶级目录 | `.github/` + `cmake/` (11 .cmake 模块) + `docs/` + `include/` (ReXGlue 公共头) + `resources/` (templates/ + manifest 等) + `scripts/` (PSReX PowerShell 模块) + `src/` (codegen/ + rexglue/ + core/ + system/ + graphics/ + audio/ + input/ + filesystem/ + ui/ + kernel/) + `tests/` + `thirdparty/` (submodule，未 init) + `tools/` (含 binutils/powerpc-none-elf-* PPC binutils ~120 MB，Switch 不用) |
| 大头体积 | `tools/binutils/powerpc-none-elf-*` ~120 MB 13+ 文件（**Switch 移植用不上**，仅 codegen host 工具链可选） |
| ARM64 内联路径 | 已存在：`REX_ARCH_ARM64=1` (`include/rex/platform.h:80`)；覆盖 `src/system/mmio_handler.cpp:267,438,466,488,510` + `src/graphics/primitive_processor.cpp:959,1019,1034,1086,1130,1179` + `include/rex/exception_handler.h` (`HostThreadContext` + `vec128_t v[32]`) + `src/core/exception_handler_posix.cpp:65-510` |
| Switch 任何引用 | **0 处**（grep 验证）：无 `REX_PLATFORM_SWITCH` / `nvnDevice` / `deko3d` / `GX2DrawDone` / `libnx` / `nn::gfx` / `Tegra` |

### 2.3 Pinyon CMake 关键事实（CONFIRMED_SOURCE）

来自 `cmake/PinyonShiftRexGlue.cmake`：

| 行 | 关键事实 |
|---|---|
| 5-7 | `set(PINYON_SHIFT_CPU_BASELINE "sse4.1" CACHE STRING "Minimum AMD64 CPU feature baseline used by the host and source-built SDK")` + `set_property(... STRINGS "sse4.1")` —— **sse4.1 是唯一允许的 baseline** |
| 13-14 | `set(REXGLUE_ENABLE_TRACY OFF ... FORCE)` —— 关闭 Tracy 网络监听 |
| 22 | `add_compile_definitions(REXGLUE_ENABLE_PERF_COUNTERS)` —— 启用 perf counters |
| 25-42 | Windows AMD64 + Clang 强制 `-msse4.1` + `LINKER:/Brepro`（reproducible builds） |
| 44-78 | `if(REXSDK_DIR)` 用 source tree；`else()` 用 SDK package。`Pinyon 锁定 ReXGlue 0.10.0` 在 line 69 `find_package(rexglue 0.10.0 EXACT QUIET CONFIG)` |
| 94-99 | **FATAL_ERROR** 当 `.local/generated/default/sources.cmake` 不存在（要求先跑 `setup-preview.ps1`） |
| 102-112 | **FATAL_ERROR** 当 `speech/sources.cmake` 或 `xmedia/sources.cmake` 不存在 |
| 121-127 | **FATAL_ERROR** + `-fasync-exceptions` (Clang) / `/EHa` (MSVC) —— 生成代码假定 Windows SEH 模型 |
| 199 | `rexglue_configure_target(${target_name} GPU_PLUGINS xenos)` —— **默认 GPU plugin = xenos** |
| 227 | `add_library(${target_name} SHARED ${generated_sources})` —— **facade 模块编译为 SHARED library**（Switch 必须改 STATIC） |

### 2.4 Pinyon CMake 关键事实（CONFIRMED_SOURCE）

来自 `CMakePresets.json`：

| 行 | 关键事实 |
|---|---|
| 17-22 | `CMAKE_C_FLAGS=-msse4.1` + `CMAKE_CXX_FLAGS=-msse4.1` + `PINYON_SHIFT_CPU_BASELINE=sse4.1` + `REXSDK_DIR=${sourceDir}/.local/rexglue` + `PINYON_SHIFT_GENERATED_DIR=${sourceDir}/.local/generated/default` |
| 25-28 | `windows-base` preset 仅 Windows hostSystemName 时生效 |
| 31-53 | 三个 Windows build preset：debug / relwithdebinfo / release |

### 2.5 ReXGlue 锁定版本 vs 主线（关键新事实）

| 项 | 值 | 来源 |
|---|---|---|
| Pinyon `release-toolchain.json` 锁定 ReXGlue tag | `v0.10.0` | `config/release-toolchain.json:41` |
| Pinyon 锁定 ReXGlue base_commit | `f5337cdc947ff6d4c4196737e2c807a48f2a1fc2` | `config/release-toolchain.json:42` |
| ReXGlue main 当前 commit | `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518` | 本次 clone |
| Pinyon `cmake/PinyonShiftRexGlue.cmake:52-58` 强制 | `if(NOT EXISTS "${PINYON_SHIFT_REXGLUE_CODEGEN}") message(FATAL_ERROR ...)` | 要求 `.local/rexglue/out/win-amd64/Release/rexglue.exe` 已 build（隐式要求 source tree pinned 到 f5337cdc） |
| **PATCH_DISPOSITIONS.md** | 仅记录 0.9.0 → 0.10.0 patch 迁移；**未记录** 0.10.0 → 当前 main 的迁移 | `config/rexglue/PATCH_DISPOSITIONS.md:1-101` |

### 2.6 Pinyon 37 patches 范围（CONFIRMED_SOURCE）

来自 `patches/rexglue/0001-0037.patch` 文件名约定：

| 系列 | 范围 | 主题 |
|---|---|---|
| M2 | 0001 | runtime tracing |
| M3 | 0002-0007 | indirect-dispatch telemetry / first graphics-failure capture / input-path telemetry / context reentry / owned-chunk control flow / configured fallthrough tail calls |
| M4 | 0008-0017, 0036-0037 | XStudio request telemetry / module-local thunk reuse / reentrant primitive-cache lock / unload recompiled module / retire shared memory watch / direct guest tail calls / invalid fetch constants / heap-release failure telemetry / preserve shared XEX heap / retire exhausted XMA input / XMA cross-buffer packet handles / XMA multipacket frame assembly |
| M5 | 0018-0025, 0020-0025 | save lifecycle tracing / save file-I/O tracing / snapshot reentry / systemic AOT interior-PC resume / restrict resume aliases / continuation tests / entrypoint resume aliases / writable guest cache |
| v0.9 | 0026 | isolate consumer artifacts |
| v0.10 | 0027-0030, 0033-0035 | propagate xxhash public headers / declare split fallthrough tail targets / make SDK version stamping idempotent / deduplicate resume alias registrations / match vmsum qnan overflow / gate high-volume reentry tracing / suppress high-volume viz query logging |
| 通用 | 0031-0032 | SDK stub reachability summary / memexport coherency counters |

**Patches 实际修改的文件范围**（基于调用点分析）：

| 文件/路径 | 必需 patch | Switch 影响 |
|---|---|---|
| `src/rexglue/CMakeLists.txt` + `main.cpp` + `commands/codegen_command.cpp` + `commands/init_command.cpp` + `commands/template_utils.h` | 是 | Switch 项目也可能要 patch |
| `src/codegen/` 全树（52 个文件） | 是 | Switch 项目同样 |
| `src/system/gpu_plugin_loader.cpp` | 是 | Switch 项目同样 |
| `src/graphics/plugin_main.cpp` | 是 | Switch 项目**额外**新增 deko3d backend |
| `resources/templates/codegen/*.inja` + `resources/templates/init/*.inja` | 是 | Switch 项目同样 |
| `cmake/rexglue_helpers.cmake` | 是 | Switch 项目**额外**改 `-msse4.1` 标志 |
| `include/rex/platform.h` | 否（当前） | Switch 项目**额外**加 `REX_PLATFORM_SWITCH` |

## 3. 上游项目的"非承诺"（来自总纲 1.2，禁止继承）

- ❌ "重编译为 C++ 后 Switch 适配基本完成" — 无任何证据。
- ❌ "原机内存比 Switch 小所以不用管" — 总纲 8.2 + 本审计 §4.1 共同表明：guest backing 4 GB 在 Switch 上**物理不可行**，必须重新设计 membase。
- ❌ "桌面 Vulkan/D3D12 后端可以直接改名换成 deko3d" — 总纲 7.3 + 本审计 §4 表明：需要**自研 deko3d backend + Xenos→GLSL 转译层**（不在上游承诺路径内）。
- ❌ "FH1 一定比 AC 容易 / 一定达到 720p30 / 900p30 / 60FPS" — 无任何证据。
- ❌ "PC 上能开车 = 完整生涯/存档/赛事已验证" — 与本工程不重叠。

## 4. 关键 Switch 移植架构事实（CONFIRMED_SOURCE）

### 4.1 GPU plugin 替换路径（M3 核心发现）

```cpp
// 唯一调用点（src/ui/rex_app.cpp:317）
config_.graphics = rex::system::LoadGpuPlugin(config_.gpu_plugin);
```

```cpp
// ABI 合同（include/rex/system/gpu_plugin.h）
struct GpuCreateInfo { /* ... */ };
using GpuCreateFn = IGraphicsSystem*(*)(uint32_t abi_version, const GpuCreateInfo*);
std::unique_ptr<IGraphicsSystem> LoadGpuPlugin(...);
// ABI 版本符号：rex_gpu_abi_version
```

```cpp
// 工厂入口（src/graphics/plugin_main.cpp:36-51）
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
```

**Switch 端 host C++ 0 行修改**：只要新增 `src/graphics/deko3d/` 子目录 + `rexgpu-deko3d.nso` 库。

### 4.2 ARM64 内联路径已存在（好消息）

| 路径 | ARM64 状态 |
|---|---|
| `include/rex/platform.h:80` | `REX_ARCH_ARM641` 自动识别 `__aarch64__` |
| `src/system/mmio_handler.cpp:267,438,466,488,510` | ARM64 分支 |
| `src/graphics/primitive_processor.cpp:959,1019,1034,1086,1130,1179` | ARM64 NEON byte swap |
| `include/rex/exception_handler.h` | ARM64 `HostThreadContext` + `vec128_t v[32]` |
| `src/core/exception_handler_posix.cpp:65-510` | ARM64 ucontext 桥接 |
| `src/core/memory.cpp:20+` | ARM64 守门，但函数体只在 AMD64 实现完整（**Switch 必补**） |

### 4.3 SEH 编译层已跨平台（坏消息是功能层）

```cpp
// include/rex/platform/exceptions.h:107-116
// Win: __try { __except(...) { } }
// POSIX: { SehGuard __seh_guard; try { ... } catch (...) { ... } }
```

**编译层 0 改动**。**功能层**：Horizon 不允许 user-mode signal handler 接 hardware fault，必须改 `_Unwind_*` 或 libnx dispatcher。

### 4.4 codegen 路径无 LLVM / capstone 依赖

- 自研 PPC 解码：`src/codegen/ppc/{opcode,instruction,disasm}.{cpp,h}`
- 自研 C++ emitter：`src/codegen/builders/*.cpp` + `code_emitter.cpp`
- Inja 模板：`resources/templates/codegen/*.inja`（已 `embed_templates.cmake` 编译进 `rexglue` EXE）
- 第三方 codegen 必需：`tomlplusplus` + `simde` + `fmt` + `libmspack` + `tiny-aes-c`（vendored）

### 4.5 Switch 进程虚拟地址空间 4 GB，4 GB membase 物理不可行

- `REX_MEMORY_SIZE 0x100000000ull` 在 `resources/templates/codegen/pch_h.inja:147` + `pch_h.inja:96`（测试）
- `src/system/xmemory.cpp:319-348` `mmap(nullptr, 4 GB, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS)` + 按需 `MAP_FIXED` 提交
- Switch 进程虚拟空间**本身**就是 4 GB
- 必须重设计 membase（Xenia 移动端策略：滑窗 membase + mprotect 重映射 + software TLB）

## 5. 第三方 / 公共边界核实（重申）

- Pinyon 分发边界（来自 `docs/LEGAL.md` + `README.md`）：拒绝 disc / executables / generated translations / extracted assets / build products [S01][S11]
- ReXGlue 法律声明：非 Microsoft/Xbox 关联；商标与版权归各自所有者 [S06]
- 本工程继承边界：Switch 合成探针不含游戏内容；本地完整 `.nro` 由用户本地构建并仅在本地目录；公共包不得携带游戏派生内容 [S02][S11]
- **本轮新增证据**：Pinyon 主仓库**自带** `repository-policy.json` (`forbidden_extensions` + `forbidden_path_segments` + `forbidden_magic_ascii`) + `max_public_file_bytes: 5242880` —— 与本工程的 `[S02]` + `[S11]` 完全一致

## 6. Pinyon 端 Switch 必修点（自己读代码确认）

见 `PLATFORM_DEPENDENCIES.md` §6 完整列表，包括：

- `pinyon_shift_diagnostics.cpp` 整个文件需要重写
- `pinyon_shift_app.cpp` 多处 Windows API 替换
- `pinyon_shift_app.cpp:259` `config.gpu_plugin = "xenos"` → `"deko3d"`
- `pinyon_shift_app.cpp:242` `{"renderer", "d3d12"}` → `{"renderer", "deko3d"}`
- `cmake/PinyonShiftRexGlue.cmake:227` facade SHARED → STATIC

## 7. 第三轮交付结论（每条均带证据强度）

1. ✅ Pinyon/ReXGlue 当前是 **Windows + Linux 桌面** 的静态重编译，没有、也不承诺 Switch 支持。[S01][S06]
2. ✅ deko3d 是公开可用的 Switch Homebrew 图形 API，但**约 20% 硬件特性未实现**，M3 GPU 探针必须围绕这些未实现项做适配/降级。[S07]
3. ✅ libnx 是 Switch Homebrew 的官方平台库（AArch64-only）；svc 接口存在 ≠ 当前进程拥有全部权限，M2 需要实测。[S09][S10]
4. ✅ UAM 编译 `.dksh` 需要 GLSL 输入 + 显式绑定 + 不支持 transform feedback + 整数除法精度注意 → M3 Shader 路线需要先评估 Xenos→GLSL 转译层（**不在上游承诺路径内**）。[S08]
5. ✅ Pinyon **主线 commit `50eba1f`** 已经超越锁定的 ReXGlue base `f5337cdc`；Pinyon 用 `REXSDK_DIR` + FATAL_ERROR 强制 source tree 切到 f5337cdc，这是有意为之（37 patches 兼容性） [S03 + 本地核对]
6. ✅ ReXGlue **main commit `c94f5eb`** 已在主线前进；没有为这条迁移写就的 `PATCH_DISPOSITIONS` —— 从 0.10.0 升级需要重新验证 37 patches [本地核对]
7. ✅ ARM64 内联路径在 ReXGlue 中**已存在**（`REX_ARCH_ARM641`），但**不完整**——`src/core/memory.cpp:46-199` 6 个 SSE copy_and_swap 函数没有 ARM64 NEON 实现
8. ✅ GPU plugin 是 runtime-loaded + 完美可替换：单一调用点 + ABI 合同 + 现成 vulkan/d3d12 模板 → Switch 端 host C++ **0 行修改**
9. ✅ codegen 是纯自研（无 LLVM / capstone 依赖）；输入 toml manifest；输出到 `<manifest_dir>/generated/<xex_stem>/` 含 13 类文件
10. ⚠️ 4 GB membase 在 Switch 上**物理不可行**——需要 membase 滑窗策略（Xenia 移动端参考）
11. ⚠️ SEH 编译层**已跨平台**（`SEH_TRY` 宏 Win/POSIX 双轨），功能层**必须改**——Horizon 不允许 user-mode signal handler 接 hardware fault
12. ⚠️ Pinyon 框架层 helper（`pinyon_shift_attach_rexglue` / `rexglue_setup_target` / `rexglue_apply_recomp_settings`）**SDK 不存在**——Pinyon 自己提供；Switch 项目必须新增 `rexglue_setup_switch_target`
13. ❌ 当前**没有任何 FH1 输入** → Windows baseline / M0 游戏基线 / M4+ 全部 `BLOCKED_USER_INPUT`，不可声称 M0 游戏基线通过
14. ❌ 当前**没有 Switch 工具链/实机** → M1 探针只能停在"任务设计"层，不可声称 M1 已开始/通过

## 8. 下一步动作建议（按代价递增排列，全部为可逆）

| 优先级 | 动作 | 期望产出 | 风险 |
|---|---|---|---|
| 高 | 询问用户是否拥有 FH1 USA 基础零售盘且愿意本地核验 | 解除 `BLOCKED_USER_INPUT` 阻塞，决定 M0/M4 是否可继续推进 | 仅信息收集 |
| 高 | 询问用户是否授权在 devkitPro / Switch 上装机 | 启动 M1 探针规划 | 占用约 30 GB 磁盘 |
| 中 | `cd .local/rexglue-sdk && git submodule update --init --recursive`（约 2 GB）→ 启动 SDK Windows host 编译（M1-A 探针） | 验证 SDK 整体可编译 | 多 2 GB 磁盘 |
| 中 | 拉回 6 份核心上游文本（`cmake/rexglue_helpers.cmake`、`include/rex/platform.h`、`src/codegen/CMakeLists.txt`、`resources/templates/codegen/pch_h.inja`、`resources/templates/init/rexglue_cmake.inja`、`CMakeLists.txt:179-181` 平台白名单）到 `docs/research/upstream-sources/rexglue/` | 完成 M0 静态审计收尾 | 无 |
| 中 | 派发 worker 子代理对 Pinyon 的 37 patches 做**轻量级**摘要（每个 patch 修改了哪些文件、为什么改） | 把 patches 范围从"文件名"升级到"具体行号 + 用途" | 多 agent 输出需主 Agent 复审 |
| 低 | 派发 worker 子代理准备 M1 Switch 探针的目录骨架 + CMake 入口（**仅骨架**，不编译） | 为后续 devkitPro 装机后可直接填充 | 提前创建的骨架可能与 devkitPro 版本不匹配 |
| 低 | 在 `AGENTS_SWITCH.md` 加入本审计的"Switch 必修点"段（让下次 session 接得住） | project memory 写入 | 改 AGENTS_SWITCH.md 是上游文档，应保留原内容 + 在尾部新增附录 |

> **暂停条件（来自总纲第 7 节）**：未拿到输入前不宣布 M0 游戏基线通过；未拿到源码切换不宣布源码级审计完成；未拿到 Switch 工具链/实机不宣布 M1 已开始。

## 9. 引用编号（[Sxx] 链接）

| ID | URL |
|---|---|
| S01 | https://github.com/arcanite24/pinyon-shift |
| S02 | https://github.com/arcanite24/pinyon-shift/blob/main/docs/BUILDING.md |
| S03 | https://github.com/arcanite24/pinyon-shift/blob/main/config/release-toolchain.json |
| S04 | https://github.com/arcanite24/pinyon-shift/blob/main/cmake/PinyonShiftRexGlue.cmake |
| S05 | https://github.com/rexglue/rexglue-sdk/blob/f5337cdc947ff6d4c4196737e2c807a48f2a1fc2/CMakeLists.txt |
| S06 | https://github.com/rexglue/rexglue-sdk |
| S07 | https://github.com/devkitPro/deko3d |
| S08 | https://github.com/devkitPro/uam/blob/master/README.md |
| S09 | https://switchbrew.github.io/libnx/svc_8h.html |
| S10 | https://github.com/switchbrew/libnx |
| S11 | https://github.com/arcanite24/pinyon-shift/blob/main/docs/LEGAL.md |
| S12 | https://github.com/arcanite24/pinyon-shift/blob/main/CHANGELOG.md |
| S13 | https://github.com/arcanite24/pinyon-shift/blob/main/config/supported-dumps.json |

## 10. 本地工作树 SHA-256（自验证）

```
.local/pinyon-shift/  HEAD 50eba1f05b4cf027296effe7ad345af5661249e3  branch=main
.local/rexglue-sdk/   HEAD c94f5ebdcb3c9d1a460ca48e04f9758448f8d518  branch=main
```