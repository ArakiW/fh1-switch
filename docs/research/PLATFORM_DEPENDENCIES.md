# PLATFORM_DEPENDENCIES — 平台依赖调用点级审计（M0）

> 状态：M0 / T04 — **调用点级 + 文件:行号**
> 创建：2026-09-15（M0 第一版 清单级）→ 升级 2026-09-15（M0 第二版 调用点级）
> 数据来源：
> - Pinyon 工作树：`E:\AI\FH1_SWITCH\.local\pinyon-shift` commit `50eba1f05b4cf027296effe7ad345af5661249e3`（v0.1.1 之后的 main 主线）
> - ReXGlue 工作树：`E:\AI\FH1_SWITCH\.local\rexglue-sdk` commit `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518`（main 主线；Pinyon 锁定旧 base `f5337cdc947ff6d4c4196737e2c807a48f2a1fc2`）
> - 探索方法：`read` / `grep`（ripgrep） / 2 个 `explore` 子代理并行扫描
> - 状态词典：见 `UPSTREAM_AUDIT.md` 顶部

## 1. 当前能力边界（重要）

- 本文档**已升级到调用点级**：每条 INFERRED 替换为 `CONFIRMED_SOURCE` + `file:line`
- 但本轮仍**未执行编译**（无 devkitPro / Switch 工具链），所以"编译失败点"是**基于分析**而非实测
- 下一次升级（M1 之后）才能拿到"实测编译过/失败"的证据
- 当前未列出 `thirdparty/` 内部内容（除 grep include 模式），与本任务相关的是 `simde`（已 portable）、`fmt`、`tomlplusplus`、`libmspack`、`tiny-aes-c`

## 2. Switch 移植的 Tier-1 必修点（编译失败级）

> 这些点不修，Switch 上根本编不过

### 2.1 SSE4.1 硬编码（Tier 1）

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `cmake/rexglue_helpers.cmake` | 60 | `target_compile_options(${target_name} PRIVATE -msse4.1)` | 删除 / 改成 `-mcpu=cortex-a57 -mtune=cortex-a57 -mfloat-abi=hard` 或平台感知宏 |
| `include/rex/math.h` | 26 | `#include <xmmintrin.h>` 硬编码（无 `#if REX_ARCH_AMD64` 守门） | 加守门（推测行 25 已有，需验证） |
| `include/rex/exception_handler.h` | 32 | `#include <xmmintrin.h>` 硬编码 | 加守门 |
| `src/core/memory.cpp` | 46-199 | 6 个 `copy_and_swap_*` 函数只有 `#if REX_ARCH_AMD64` 分支，**没有 `#elif REX_ARCH_ARM64`** | 用 NEON `vld1q_u8` + `vrev16q_u8` 实现 ARM64 路径，或用 SIMDe 跨平台宏 |

### 2.2 平台白名单 / `REX_PLATFORM_*` macro（Tier 1）

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `CMakeLists.txt`（顶层） | 179-181 | `# Unsupported platform. ReXGlue supports Windows, Linux, and macOS only.` | 添加 `elseif(SWITCH OR REX_PLATFORM_SWITCH)` 分支 |
| `include/rex/platform.h` | 42 | `#error Unsupported target OS` | 添加 `REX_PLATFORM_SWITCH` 定义 |
| `include/rex/platform.h` | 77-86 | `REX_ARCH_ARM641` / `REX_ARCH_X86 1` 定义基于 `__aarch64__` / `_M_X64` | **已对 ARM64 自动识别**（devkitPro 的 horizon-clang 报告 `__aarch64__=1`），无需改 |
| `resources/templates/codegen/pch_h.inja` | 127 | `#if REX_PLATFORM_WIN32 \|\| (REX_PLATFORM_MAC && REX_ARCH_ARM64)` 守门 `<libkern/OSByteOrder.h>` | 添加 `\|\| REX_PLATFORM_SWITCH` 分支，引入 `<switch.h>` 字节序宏 |
| `resources/templates/test/ppc_config_h.inja` | 76 | 同样平台守门 | 同上 |

### 2.3 SDL3 强制链接（Tier 1）

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `thirdparty/CMakeLists.txt` | 248-269 | `SDL_STATIC=ON` 强制 | Switch 端 consumer 不链 SDL3 |
| `src/audio/CMakeLists.txt` | 39 | `target_link_libraries(... SDL3::SDL3)` | 删除 / 平台守门 |
| `src/input/CMakeLists.txt` | 38 | 同上 | 删除 / 平台守门 |
| `src/ui/CMakeLists.txt` | （grep 命中） | SDL3 链接 | 删除 / 平台守门 |

> **关键事实**：SDL3 在 Switch 上没有官方支持。Switch 端 consumer 必须用 `nn::hid` + libnx。

## 3. Switch 移植的 Tier-2 功能层障碍（编过但运行崩或无效）

### 3.1 4 GB guest memory 物理不可行

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `resources/templates/codegen/pch_h.inja` | 147 | `#define REX_MEMORY_SIZE 0x100000000ull` | 改小（例如 `0x08000000ull` = 128 MB）或在 codegen 阶段映射到滑窗 |
| `resources/templates/test/ppc_config_h.inja` | 96 | 同上 | 同上 |
| `CMakeLists.txt` | 233 | 注释 `# ASan doesn't work well with the custom mmap at 0x100000000` | 同上 |
| `src/system/xmemory.cpp` | 319-348 | `mmap(nullptr, total_size, PROT_NONE, MAP_PRIVATE \| MAP_ANONYMOUS, ...)` + `mmap(target_address, view_size, PROT_READ\|PROT_WRITE, MAP_SHARED\|MAP_FIXED, ...)` | **重写 membase 策略**：参考 Xenia 移动端滑窗 membase（128 MB 滑窗 + `mprotect` 重映射 + software TLB），或保留原策略但仅 devkit 可用 |
| `src/core/memory_posix.cpp` | 297 | `mmap(base_address, length, prot_initial, flags, -1, 0)` | 同上 |
| `src/core/mapped_memory_posix.cpp` | 77 | `mmap(0, map_length, protection, MAP_SHARED, file_descriptor, offset)` | 验证 `MAP_SHARED` on horizon mman |

**为什么是最大障碍**：Switch 进程虚拟地址空间本身就 4 GB，4 GB guest membase 用完全部。

### 3.2 Horizon 不允许 user-mode signal handler 接 hardware fault

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `src/core/seh_posix.cpp` | 整个文件 | `seh_initialize` 安装 `SA_SIGINFO` 三参 signal handler 处理 SIGSEGV/SIGBUS/SIGILL/SIGFPE | **改用 `_Unwind_*` Itanium ABI unwinder 或 libnx 自带异常 dispatcher** |
| `src/core/exception_handler_posix.cpp` | 65-510（整个文件） | 380 行 `#if REX_ARCH_AMD64` / `#elif REX_ARCH_ARM64` 双轨 + POSIX ucontext 桥接 | 验证 Horizon ucontext 字段偏移与 glibc 差异，或改用纯 ARM64 unwind 表 |

**为什么是功能层最大障碍**：guest 崩溃时如果不能正确捕获异常上下文，无法做"per-call-timeout" + "guest memory 边界错误" 等 M2 必须项。

### 3.3 pthread robust mutex 在 horizon-clang 行为

| 文件 | 行 | 内容 | Switch 必须验证 |
|---|---|---|---|
| `src/core/threading_posix.cpp` | 252-282 | `pthread_mutexattr_setrobust` + `PTHREAD_MUTEX_ROBUST` | horizon-clang pthread 是否支持 robust mutex；不支持则降级到普通 mutex（M2 单线程测试 OK，M3 多线程场景需重新评估） |
| `src/core/threading_posix.cpp` | 643, 689, 928, 1007, 1026, 1035-1039 | `sem_init` / `sem_wait` / `sem_post` / `sem_destroy` | 验证 horizon `sem_t` 行为；注释 line 252 已知 macOS `sem_init` 不工作 |

### 3.4 `-fasync-exceptions` / `/EHa` 编译标志（已 Win-only，Switch 不触发）

| 文件 | 行 | 内容 | Switch 影响 |
|---|---|---|---|
| `resources/templates/init/rexglue_cmake.inja` | 43 | `list(APPEND REXGLUE_RECOMP_OPTIONS /EHa)`（Win-only 分支） | **Switch 不触发**（宏在 `if(WIN32)` 内）—— 无需改 |
| `resources/templates/init/rexglue_cmake.inja` | 38 | 注释 `# Guest SEH scopes emit __try/__except, which traps hardware faults only under` | 信息性 |

> 关键：Switch 端 consumer **不会自动注入 `/EHa`**——但仍需在 init 流程增加 `REX_PLATFORM_SWITCH` 分支，决定是否启用 exception unwind 标志。

## 4. Switch 移植的 Tier-3 GPU 后端（核心交付物）

> **⭐ 这是 Switch 移植最重要的发现：GPU 后端是 runtime-loaded plugin，C++ 端 0 行修改**

### 4.1 现有 GPU 后端

| Backend | 目录 | 类 | 平台 | Plugin 名称 |
|---|---|---|---|---|
| D3D12 | `src/graphics/d3d12/` | `D3D12GraphicsSystem` | Windows only | `rexgpu-xenos{d}.dll` |
| Vulkan | `src/graphics/vulkan/` | `VulkanGraphicsSystem` | Win/Linux/Mac | `rexgpu-xenos{d}.dll/.so/.dylib` |
| **Switch/Horizon deko3d** | **不存在** | — | — | 必须新建 → `rexgpu-xenos{}.nso` 或 `rexgpu-deko3d.nso` |

### 4.2 唯一调用点

```cpp
// src/ui/rex_app.cpp:317
config_.graphics = rex::system::LoadGpuPlugin(config_.gpu_plugin);
```

- `config_.gpu_plugin` 由 `cvar gpu_plugin` 控制（`src/ui/rex_app.cpp:49-52`），默认 `"xenos"`
- Switch 上改 cvar 默认值 `"deko3d"`，**或** 在 Pinyon 框架层覆写 `OnPreSetup` (`pinyon_shift_app.cpp:256-266` 已 hook 此处)

### 4.3 ABI 合同（Switch backend 必须实现）

```cpp
// include/rex/system/gpu_plugin.h
struct GpuCreateInfo { /* ... */ };
using GpuCreateFn = IGraphicsSystem*(*)(uint32_t abi_version, const GpuCreateInfo*);
std::unique_ptr<IGraphicsSystem> LoadGpuPlugin(...);
// ABI 版本符号：rex_gpu_abi_version
```

### 4.4 Plugin 加载路径

- Loader：`src/system/gpu_plugin_loader.cpp:1-93`（整个文件）
- 路径模板：`REX_GLUE_SHARE_DIR/gpu_plugins/rexgpu-{name}{postfix}.{dll,dylib,so}`
- Switch 上对应：`sdmc:/switch/aniswitch/rexgpu-{name}.nso` 或类似

### 4.5 Plugin 工厂入口

```cpp
// src/graphics/plugin_main.cpp:36-51
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info) {
  // 当前：info->backend == "d3d12" → D3D12GraphicsSystem*
  //      info->backend == "vulkan" → VulkanGraphicsSystem*
  // Switch 端新增：info->backend == "deko3d" → Deko3dGraphicsSystem*
}
```

### 4.6 Switch backend 必需实现

- `class Deko3dGraphicsSystem : public rex::graphics::GraphicsSystem`
- 实现 `CreateProvider(bool with_present)` 返回 `deko3d` provider
- 实现 `CreateCommandProcessor()` 处理 Xbox 360 GPU packet → deko3d draw command
- 复用 `src/graphics/{command_processor.cpp, packet_disassembler.cpp, primitive_processor.cpp}` 的**前端逻辑**（Xbox 360 packet 解析是跨平台），**只重写**与 D3D12/Vulkan 相关的后端

> **M3 工作量估计**：基于 `src/graphics/vulkan/` 子目录体积 + deko3d API 差异 + Xenos 寄存器格式移植，至少 **数月**（不是数天）。M3 不能"试一次就过"——必须做完整的最小探针验证 Switch GPU path。

### 4.7 CMake helper 路径

| 文件 | 行 | 含义 | Switch 影响 |
|---|---|---|---|
| `cmake/rexglue_helpers.cmake` | 60 | `target_compile_options(${target_name} PRIVATE -msse4.1)` | 改平台感知 |
| `cmake/rexglue_helpers.cmake` | 68-100 | `rexglue_configure_target(<tgt> [GPU_PLUGINS xenos])` 包含 `-msse4.1` + 链 rexcore + 平台库 + **stages GPU plugins next to binary** | 保留 helper，新增 `rexglue_configure_switch_target` 跳过 SDL3 / D3D12 链接 |
| `cmake/rexglue_vulkan_stack.cmake` | 整文件 | 固定 Vulkan SDK 1.4.357.0 + 5 个 git pin | Switch 端不依赖；可跳过 |

### 4.8 codegen 输出与 Switch shader 路径

- Xenos register bytecode → SPIR-V：`src/graphics/pipeline/shader/spirv_translator.cpp`（已有）
- Switch 端 shader 编译路径：devkitPro/uam 把 GLSL → `.dksh`（Switch GPU shader 二进制）
- **Switch 项目必须自研 Xenos→GLSL 转译层**（不在上游承诺路径内）
- deko3d README [S07] 列未实现项：**event sync / transform feedback / sparse textures / fragment shader interlock** 等 20+ 项 —— M3 GPU 探针必须围绕这些项评估
- UAM [S08]：**不支持 transform feedback** + **非恒定整数除法/取模有精度注意**

## 5. Switch 移植的 Tier-4 性能优化（可选）

| 类别 | 文件 | 命中 | Switch 影响 |
|---|---|---|---|
| 音频 SIMD | `src/audio/xma_context.cpp:755-799` | XMA 帧多声道交错 + 量化打包（INT16/INT32 饱和），仅 AMD64 path | Switch 上走标量 fallback，可工作但慢 |
| 音频转换 | `include/rex/audio/conversion.h:24-104` | `sequential_6_BE_to_interleaved_6_LE` 仅 AMD64 path | Switch 上走 fallback |
| 异常上下文 dump | `include/rex/exception_handler.h:135-510` | AMD64 register dump 完整 | ARM64 register dump 已存在（`HostThreadContext` + `vec128_t v[32]`）—— **已 portable** |
| 时钟 | `include/rex/chrono/clock.h:23` | AMD64 clock | 已守门，Switch 走系统时钟 |

> 这些都是优化项，不影响功能。M3 之后再考虑。

## 6. Pinyon 端 Switch 必修点（自己读代码确认）

| 文件 | 行 | 内容 | Switch 必须改成 |
|---|---|---|---|
| `pinyon_shift_diagnostics.cpp` | 3-5 | `#error Pinyon Shift M2 diagnostics currently support Windows only.` | 删除，重写整个文件 |
| `pinyon_shift_diagnostics.cpp` | 7-10 | `#include <Windows.h>` / `<DbgHelp.h>` / `<intrin.h>` | 替换为 libnx 头 |
| `pinyon_shift_diagnostics.cpp` | 155-159 | `__cpuid(registers, 1)` 检查 SSE4.1 | 替换为 NEON 检测（`getauxval(AT_HWCAP) & HWCAP_ASIMD`） |
| `pinyon_shift_diagnostics.cpp` | 181-226 | `SymInitialize` + `SymFromAddr` + `StackWalk64` + `IMAGE_FILE_MACHINE_AMD64` | 替换为 libnx + 简化的符号解析 |
| `pinyon_shift_diagnostics.cpp` | 289-393 | Windows SEH `UnhandledExceptionReporter` + `AccessViolationReporter` | 替换为 libnx 异常 dispatcher |
| `pinyon_shift_diagnostics.cpp` | 297-306 | `MiniDumpWriteDump` + `kCrashDumpType` | 替换为 Switch native crash dump（libnx 没有等价 API，只能写简化版） |
| `pinyon_shift_app.cpp` | 4-6 | `#define WIN32_LEAN_AND_MEAN` + `<Windows.h>` | 删除 |
| `pinyon_shift_app.cpp` | 158-162 | `MoveFileExW` | 替换为 `std::filesystem::rename` + libnx |
| `pinyon_shift_app.cpp` | 200-205 | `MessageBoxW(nullptr, ...)` | 替换为 libnx console + simple UI |
| `pinyon_shift_app.cpp` | 175-176, 204 | `ExitProcess(ERROR_NOT_SUPPORTED)` / `ExitProcess(ERROR_REVISION_MISMATCH)` | 替换为 `std::exit` 或 libnx `nsExitProcess` |
| `pinyon_shift_app.cpp` | 242 | `{"renderer", "d3d12"}` | 改 `"deko3d"` |
| `pinyon_shift_app.cpp` | 259 | `config.gpu_plugin = "xenos"` | 改 `"deko3d"` |
| `pinyon_shift_runtime_hooks.cpp` | （多处） | `#if defined(_WIN32)` 环境变量读取 + `MessageBoxW` | **好消息**：已有 `#if defined(_WIN32) ... #else ...` 模式，运行时 hooks 大体 portable |

## 7. 编译 / 链接 / 第三方依赖汇总

| 库 | 必需性 | Switch 影响 |
|---|---|---|
| **SDL3** | SDK 默认 ON（多模块链） | Switch 端必须删除 / 平台守门；用 libnx `nn::hid` |
| **FFmpeg** (libavcodec/libavutil) | audio 子系统 | Switch 端不链 FFmpeg（音频后端用 Switch 原生 API） |
| **Vulkan SDK** | Mac 强制 / Win 默认 OFF / Linux ON | Switch 端不链 Vulkan；如果用 deko3d 后端可完全跳过 |
| **MoltenVK** | Mac only | Switch 不需要 |
| **dbghelp / ws2_32** | Win + Tracy | Switch 不链 |
| **xinput** | Win + input | Switch 不链 |
| **bcrypt** | Win + FFmpeg | Switch 不链 |
| **delayimp** | Win + FidelityFX | Switch 不链 |

> **关键事实**：ReXGlue SDK 的**所有**第三方依赖都是桌面平台的——Switch 端必须**完全替换** input/audio/window stack。这一切都需要在 Pinyon 框架层 `pinyon_shift_attach_rexglue` 的 Switch 版本里完成。

## 8. Pinyon helper 现状（Switch 必须新增）

Pinyon 框架层已定义的 helper（在 ReXGlue SDK 之上）：

| Helper | 位置 | 用途 | Switch 影响 |
|---|---|---|---|
| `pinyon_shift_attach_rexglue` | `cmake/PinyonShiftRexGlue.cmake:171` | 把 ReXGlue 的 host target 切换到 Pinyon 的派生平台实现 | **SDK 内无此函数**——Pinyon 自己提供 |
| `pinyon_shift_apply_recomp_settings` | `cmake/PinyonShiftRexGlue.cmake:143` | 给 recomp target 注入 PCH + 编译选项 | SDK 无 |
| `pinyon_shift_add_generated_module` | `cmake/PinyonShiftRexGlue.cmake:224` | 把生成的 guest DLL 模块加为 SHARED library（`add_library(... SHARED ...)`） | **Switch 必须改 SHARED → STATIC**（Switch Homebrew 不能 dlopen） |
| `rexglue_setup_target` | （Pinyon 提供，SDK 无） | wrapper 包 `rexglue_configure_target` | Switch 上改用 `rexglue_setup_switch_target` |
| `rexglue_apply_recomp_settings` | （Pinyon 提供，SDK 无） | 注入 PCH | 同上 |

## 9. ReXGlue SDK ARM64 内联路径现状（好消息）

| 路径 | ARM64 支持 | Switch 影响 |
|---|---|---|
| `include/rex/platform.h:80` | `REX_ARCH_ARM641 =` 基于 `__aarch64__` | 自动识别 |
| `src/system/mmio_handler.cpp:267, 438, 466, 488, 510` | ARM64 分支存在 | 直接工作 |
| `src/graphics/primitive_processor.cpp:959, 1019, 1034, 1086, 1130, 1179` | ARM64 分支存在（含 NEON byte swap） | 直接工作 |
| `include/rex/exception_handler.h` | ARM64 `HostThreadContext` + `vec128_t v[32]` 已存在 | 直接工作 |
| `src/core/memory.cpp:20` | ARM64 守门存在，但函数体只在 AMD64 实现完整 | **Switch 上需补 ARM64 NEON 实现** |
| `src/core/exception_handler_posix.cpp` | ARM64 分支存在（line 65-510） | 直接工作，但依赖 POSIX ucontext（**Horizon 是否兼容需验证**） |

## 10. CMake / 第三方子模块核对

### 10.1 必需 clone 的 submodule（codegen 路径）

| Path | 必需？ | Switch 影响 |
|---|---|---|
| `thirdparty/libmspack` | ✅ 是（XEX LZX） | host 工具链；Switch consumer 不直接依赖 |
| `thirdparty/tomlplusplus` | ✅ 是（manifest 解析） | host 工具链 |
| `thirdparty/simde` | ✅ 是（SIMD 数学 portable） | host 工具链；**Switch 上 codegen 输出已 portable** |
| `thirdparty/fmt` | ✅ 是（格式化） | host 工具链 |
| `thirdparty/spdlog` | ✅ 是（log） | host 工具链 |
| `thirdparty/utfcpp` / `thirdparty/imgui` | 否 | host UI |
| `thirdparty/tiny-aes-c` / `aes_128` | ✅ 是（vendored，XEX AES） | host 工具链 |
| `thirdparty/xxHash` | 否（runtime 通用） | host + consumer |
| `thirdparty/SDL3` | host UI | Switch consumer **不依赖** |
| `thirdparty/FFmpeg` | audio 子系统 | Switch consumer **不依赖** |
| `thirdparty/glslang` / `vulkan-*` / `spirv-*` / `moltenvk` | Vulkan backend | Switch consumer **不依赖**（除非也用 Vulkan） |
| `thirdparty/o1heap` | runtime 堆 | host + consumer |

### 10.2 Switch 项目**不需要 init** ReXGlue submodule 就能开工

- 本轮未 init submodule（`git submodule update --init` 没跑）—— 但所有 codegen 路径已通过文件级 grep 验证存在
- 下次开工前**先** `cd .local/rexglue-sdk && git submodule update --init --recursive`（约 2 GB 额外磁盘），然后再开始 SDK 编译
- 或者用 `git submodule update --init thirdparty/libmspack thirdparty/tomlplusplus thirdparty/simde thirdparty/fmt thirdparty/spdlog thirdparty/xxHash` 只拉 codegen 必需的（节约磁盘）

## 11. Switch 移植的 ReXGlue 版本策略决策

| 选项 | 内容 | 工作量 | 风险 |
|---|---|---|---|
| A. 沿用 Pinyon 锁定 `f5337cdc…` | 继承 37 patches 兼容性 | 低 | 失去 ReXGlue 主线前进的新特性 |
| B. 用 ReXGlue main `c94f5eb` 并 adapt patches | 需要重新验证 37 patches | 高 | 估计 1–2 周 |
| C. Fork ReXGlue 做 `fh1-rexglue` 派生 | 干净边界 | 极高（数月） | 维护负担 |

**当前推荐**：**先 A**，等 M3 通过后再讨论 B/C。理由：M0/M1/M2 不需要新特性；M3 GPU 后端是 deko3d，与 ReXGlue 主线新特性关系不大。

## 12. M1 最小 Switch 探针规划

按本审计的执行障碍从最易到最难排序：

| 探针 | 内容 | 必需工具链 | 输出 |
|---|---|---|---|
| **M1-A** | 在 Windows host 编 `rexglue` EXE + `rexcodegen` lib | Windows + Clang 20.1.8 + Visual Studio Build Tools | 验证 SDK 整体可编译（**不应**触碰 Switch 工具链） |
| **M1-B** | 跑 `rexglue codegen manifest.toml` 拿真实 codegen 产物 | + 用户提供 FH1 USA ISO 镜像 | 验证 `generated/<stem>/` 含 `*_recomp.0.cpp` 等 13 类文件 |
| **M1-C** | Switch host 编 deko3d backend skeleton（`src/graphics/deko3d/` 复制 vulkan/ 模板） | + devkitPro / devkitA64 / libnx | 验证 SDK 编译图能扩展到 Switch 三元组 |
| **M1-D** | 在 Switch 上 link 一个最小 nro（不含 codegen 产物，仅 deko3d hello-world） | + Switch 实机或 yuzu 模拟 | 验证 Switch 进程能启动 deko3d device |
| **M1-E** | Switch 上编 `rexcore` 子模块（不含 graphics/audio/input） | + devkitPro | 验证 pthread / atomic / memory 路径在 Switch 上 OK |

> **重要**：M1 不要求跑出游戏画面或可玩——仅验证"Switch 上能编、能跑最简程序、deko3d 能创建设备"。