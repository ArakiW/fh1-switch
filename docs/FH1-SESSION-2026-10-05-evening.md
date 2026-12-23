# FH1 Switch 移植 — 2026-10-05 晚间会话结项

> 主交接文档是 **`FH1-HANDOVER-2026-10-04.md`（106,073 B，GBK/CP936，无 BOM）**。
> **不要用 UTF-8 工具重写它** —— 那会立刻造成混合编码损坏（已实测：按 UTF-8 解码出 9 个
> 替换字符，按 GBK 解码 0 个）。要读就用 GBK 读，要写就新开文件。
>
> 本文件只记录 **2026-10-05 19:00–22:00 这一次会话**的结论，并明确区分
> **【确立】**（有可复跑命令支撑）与 **【作废】**（被本次会话自己推翻，不要当线索用）。
> 它不替代主交接文档；主文档的第 2/3 节（确证的事实 / 已撤回的结论）是总账。

---

## 0. 一句话

**第三堵墙 = 这个 NRO 里没有 Xenos GPU 前端，只有 deko3d 替代品，而替代品也没提交者。**

Xenos 前端**完整地在源码树里**（`src/graphics/CMakeLists.txt` 的 `REXGPU_XENOS_SOURCES`
含 `command_processor.cpp` / `graphics_system.cpp` / `flags.cpp` / `register_file.cpp` /
`registers.cpp` / `format/ucode.cpp` / `sampler_info.cpp` / `util/draw*.cpp` /
`pipeline/shader/shader.cpp` / `plugin_main.cpp`），
它**只被构建过 x86**（`rexgpu-xenos.dll` 2,785,280 B、`librexgpu-xenos.so` 6,615,376 B），
**从来没有 aarch64/Switch 版**，卡上 NRO 旁边也没有任何插件库。
于是 NRO 里唯一在位的图形系统是 deko3d，而它 `presentation=false`、且自己的
`dkQueueCreate` 被 `SKIPPED (headless: no submitters)`。
**没有提交路径 ⇒ 客机画不出东西 ⇒ 不出帧。** 客机那 86% 的临界区自旋，
是在等一个这个构建给不了的设备。

**下一步因此是"一次构建"**：为 aarch64 编出 `librexgpu-xenos.so` 并部署到 NRO 旁边。

### ⚠️ 这条结论我今晚改了三次，见 0d 节；下面是第一次错在哪

- 第一次判"Xenos 不存在"：我用的是**按大小排序、截断到 30 条**的目录列表。
  几百 KB 的生成着色器头文件把 `xenos` 那些源文件挤出了视野，而
  `command_processor.cpp` 我还误判成宿主 D3D12/Vulkan 后端。
- 第二次判"也没有 `xenos.cpp` 的命令处理器、所以是大工程"：只读了
  `xenos.cpp` 那 8 KB（确实只有四个转换函数），**没读 `src/graphics/CMakeLists.txt`**。
  而那 8 KB 之所以小，`src/core/CMakeLists.txt` 一句话就解释了：
  "Xenos data-format layer (stateless)… The GPU emulation consuming it lives in the
  rexgpu-xenos plugin."

**两次都是"用一个有截断的视图下了全局结论"，和今晚前几次是同一个病。**
判据：**要断言"X 不存在"之前，先确认列举 X 的那个列表本身是完整的**
（无排序截断、或有阳性对照证明枚举完整）。

---


## 0b. 支撑这条结论的五条证据（全部可复跑）

| # | 证据 | 复跑方式 |
|---|---|---|
| 1 | 客机 **graphics 族 0 次调用**（45 导出 / 38,370 次） | `python _scratch\import-final.py <run>\fh1_imports.log` |
| 2 | `xboxkrnl` 922 个导出里图形相关只有 **73 个 `Vd*`**（显示/视频信息），XGPU / D3D / draw / texture / vertex / shader **全为 0** | `python _scratch\list-exports.py`（内含阳性对照：Rt 56 / Ke 117 / Nt 58 / Ob 18 / Xe 194 全部非零） |
| 3 | Xenos 前端在源码树里、且以插件形式存在：`xenos.h` 66,122 B、`xenos.cpp` 8,117 B、CMake target `rexgpu-xenos` | `Get-ChildItem …\rexglue\src\graphics -Recurse -Filter 'xenos.*'` |
| 4 | **它只为 x86 构建过**：`out/build/win-amd64-release/rexgpu-xenos.dll` 2,785,280 B；`.local\rexglue-sdk\out\linux-amd64\librexgpu-xenos.so` 6,615,376 B。**全工作区无 aarch64 版** | `Get-ChildItem E:\AI\FH1_SWITCH -Recurse -Filter '*rexgpu*'` |
| 5 | 运行日志显示在位的后端是 deko3d 且 `presentation=false`；deko3d 日志 `dkQueueCreate SKIPPED (headless: no submitters, and the queue's fault poll trips Eden's stubbed GetErrorNotification)` | `Select-String <run>\fh1_trace.log -Pattern 'gpu backend'`；`Get-Content <run>\fh1_deko3d.log` |

**SD 卡上 NRO 旁边只有**：`default.XEX`、`ppc_func_mappings{,_speech,_xmedia}.bin`、
`SpeechFacade_default.xex`、`XMediaFacade_default.xex`、`fh1-switch.nro`
—— **没有任何 `.so` / 插件库**。

---

## 0d. 修正后的收口：两半都在，缺的是接缝

**上一节说"下一步是一次构建"是错的第三次。** `GPU_PLUGINS xenos` 能让 Xenos 前端被编进来，
但它**驱动不了 Switch**，因为它只有两个后端，两个在 Switch 上都不存在。

**完整列举（无排序截断，带阳性对照）** `src/graphics/` 的一级子目录恰好 6 个：

```
d3d12   format   pipeline   shaders   util   vulkan
（对照：vulkan 与 d3d12 都确实存在；deko3d 子目录不存在）
```

| 组件 | 状态 |
|---|---|
| Xenos 前端（`command_processor.cpp` / `graphics_system.cpp` / `flags.cpp` / `register_file.cpp` / `format/ucode.cpp` / `util/draw*.cpp` …） | ✅ 在 `src/graphics/CMakeLists.txt` 的 `REXGPU_XENOS_SOURCES` 里 |
| 它的 `IGraphicsSystem` 后端 | **只有 `vulkan/`（桌面 Vulkan）与 `d3d12/`（Windows）** —— `plugin_main.cpp:17,20,41,46` 分别在 `REX_HAS_D3D12` / `REX_HAS_VULKAN` 下包含 |
| Switch 上有这两个吗 | **都没有**。Eden 的 Vulkan 是模拟器内部的（`Render.Vulkan … RTX 3080`），NRO 链不到桌面 Vulkan；D3D12 是 Windows 的 |
| deko3d | Switch 原生，但**不是 `src/graphics/` 的后端**。它是外部预构建静态库 `projects/m3-deko3d-backend-skeleton/build/libdeko3d_backend.a`（`link-trace.sh:413` 链入，`:420` 再链 `libdeko3d.a`），自己导出 `rex_gpu_create`，**没有任何 Xenos 前端喂给它** |

**⇒ 剩下的活是一件具体的事：写一个 deko3d 后端的 `IGraphicsSystem`，让 Xenos 的
`command_processor` 能驱动它。** 即 `src/graphics/deko3d/graphics_system.cpp` +
`plugin_main.cpp` 增加 deko3d 分支 + Xenos 的 draw / render-target / 格式调用映射到 deko3d。

**这不是一次构建，也不是从零写 GPU 模拟器 —— 两半都在，缺的是接缝。**

**验收判据（先写死）**：`graphics` 族（含 `Vd*`）导出调用数 **0 → >0**；
`rex_gpu_backend_name()` 报 `xenos`；`fh1_deko3d.log` 的
`dkQueueCreate SKIPPED (headless: no submitters)` 消失。

### 0e. 但接缝不是唯一的缺口 —— 项目自己的 PLAN.md 已经把话说完了

`projects/m3-deko3d-backend-skeleton/PLAN.md`（2026-09-29，**早于本次会话**）开头：

> **Status**: M3-B in progress. This document is the executable plan for taking FH1 Switch
> from "**compiles + boots + black screen**" to "**renders something driven by recompiled
> Xenos packet stream**".

里程碑划分：

| 里程碑 | 内容 | 状态 |
|---|---|---|
| **M3-A** | deko3d 能编译/链接/跑出一个三角形（`triangle_vsh.dksh`） | ✅ 已完成 |
| **M3-B** | Switch 侧静态库 `libdeko3d_backend.a` | 进行中（即当前 NRO 链的那个） |
| **M4** | **`CreateCommandProcessor()` —— Xenos 包处理器，"~1500 LOC，参照 `vulkan/command_processor.cpp` 用 deko3d 代替 Vulkan"** | **未开始** |

`deko3d_graphics_system.cpp` 只有 7,296 B，`IGraphicsSystem` 命中 37 次而
`CommandProcessor` 只有 5 次 ⇒ **它实现了宿主侧接口，没有实现 `CommandProcessor`**，
与 M4 未开始完全一致。

### 0f. 最锋利的一条：客机静态"引用"了 Vd\*，运行期一次都没"调用"

PLAN.md 列的"客机今天真正驱动的 5 个 Vd\* 导入"是用 **`nm -u obj-aarch64`** 数出来的
**静态引用**：

```
VdEnableDisableClockGating   VdInitializeEngines   VdInitializeRingBuffer
VdQueryVideoFlags            VdSetGraphicsInterruptCallback
```

**运行期普查里这 5 个的 `TOTAL` 全部缺失，且没有任何 `Vd*` 的 TOTAL > 0**
（`import-final.py`，并逐名 grep 复核过 8 个名字——含 `VdSwap` / `VdGetGraphicsAsicID` /
`VdQueryVideoMode`，全为 0）。
**所以 `graphics = 0` 不是族过滤器的假象。**

⇒ **客机在"OS 初始化完成"与"该调 `VdInitializeEngines`"之间就停住了，从没走到那一步。**
PLAN.md 表格第 2 行 `SetupGuestGpu` 写的正是
"Install Xenos MMIO at 0x7FC80000; spin up `CommandProcessor` thread" —— **这一栏从未发生。**

**⇒ 出帧需要两件事同时成立：**
1. **客机得走到并调用 `VdInitializeEngines`** —— 上游那 86% 临界区自旋就卡在这之前（**定位**问题）
2. **得有 `CommandProcessor` 消费 Xenos 包流** —— = M4，~1500 LOC，未开始（**实现**问题）

**今晚只可能推进第 1 件。** 第 2 件是 M4，是计划里本来就排在那里的下一格。

### 0g. 客机图形启动链：从导出一路走到函数指针边界

`_scratch\find-vd-callsites.py` → `_scratch\find-graphics-callers.py` →
`_scratch\walk-graphics-chain.py`，三个脚本都带通过的阳性对照
（`NtAllocateVirtualMemory` 13 个调用点 / 运行期 12 次；直接调用形态在全树命中 265,505 处）。

**五个 `Vd*` 的调用点全部落在客机 `0x829EE7B8`–`0x829FD3B0` 这 12 KB 带内，且全是直接调用
（间接入口 0 处）**：

```
sub_829FD808 ─┬─▶ sub_829FD1D8 ─┬─▶ VdInitializeEngines
              │                 └─▶ VdSetGraphicsInterruptCallback
              └─▶ sub_829EE7B8 ────▶ VdInitializeRingBuffer
sub_829FD3B0  ──▶ sub_829EE7B8 ────▶ VdInitializeRingBuffer
sub_829FA850  ──▶ sub_829F27C0 ────▶ VdEnableDisableClockGating
sub_829FAC90 / sub_829FC630 ─▶ sub_829FAAF0 ─▶ VdQueryVideoFlags
sub_82460720  ──▶ sub_829FD3B0 ────▶ VdSetGraphicsInterruptCallback
```

**`sub_829FD1D8` 一个函数里握着两个（`VdInitializeEngines` + `VdSetGraphicsInterruptCallback`）
⇒ 它是客机自己的图形 bring-up。** 向上走：

| 层 | 函数 | 直接调用者 |
|---:|---|---|
| 1 | `sub_829FD808` | **1** |
| 2 | `sub_829F0AA0` | 8（共享分发层） |
| 3 | 那 8 个各自 | 各 1 |
| 4 | **`sub_82DCEC28`** | **0 ← 函数指针入口，静态到此为止** |

⇒ **墙 = 客机从没走到 `sub_829FD808`。** 链子在 `sub_82DCEC28` 变成动态的，
它的地址只被放进过函数指针表，从没被直接调用。

### 0h. 收掉最后这个边界：一次运行期测量（不是新的插桩，是复用已有钩子）

`pinyon_shift_pch.h` 的 `fh1_watch::Count(target)` **已经在每一次间接派发上被调用**，
并且 `fh1_watch::kTargets[]` 就是一张"被监视的间接调用目标"名单。
**把 `0x829FD808` / `0x829FD1D8` / `0x829EE7B8` / `0x82DCEC28` 四个地址加进那张名单**
（一行改动，机制已验证过），跑一轮带探针的构建，就能回答：

- 这几个地址**有没有被间接调用过**（`hits>0` ⇒ 客机确实走到了那里，是更上游的东西挡住了）
- 还是**一次都没被调**（`hits=0` ⇒ 客机连函数指针都没取出来，停在更早）

**判据（先写死）**：`CALL-CENSUS` 里这四条 `hits>0` ⇒ 静态链的边界可越过，
下一步是把 `sub_82DCEC28` 的函数指针表找出来；全 0 ⇒ 墙还在 `sub_82DCEC28` 之前，
静态手段已尽，必须全程动态。

### 0i. GFX-BAND 测量结果：**inband = 0**，墙严格在图形带之前

`verify-gfx-band.ps1`，宿主轮（未碰 PCH，无 234 TU 重建）。全部构建与回归判据通过：
`GFX-BAND` 串进 NRO、运行发出 89 次报告、14/14 MARK、预提交三条无 FAILED、卡上哈希 == 构建哈希。

```
GFX-BAND inband=0   band=829E0000-82A00000   fnptr=82DCEC28
GFX 829FD808 hits=0    GFX 829FD1D8 hits=0
GFX 829EE7B8 hits=0    GFX 82DCEC28 hits=0
CALL-CENSUS all_indirect=35281        OOR-IMAGE total=0
```

**35,281 次间接派发里，一次都没落在 `0x829E0000–0x82A00000`。**
再用客机冻结后的 PC 环（1024 行 / 67 distinct）交叉验证：**图形链 12 个函数全部 `ring hits=0`**。

⇒ **客机从未进入图形带，连"靠近"都没有。** 而图形代码本身完好、整条静态链逐跳可证、
`Vd*` 导出齐备。**缺的不是一次调用，是客机"决定去调"的那一步 —— 而那一步不是间接调用，
所以它也不在 `all_indirect` 里。**

**⇒ 静态手段到此为止。** 不是因为链断了，而是因为**墙是一个客机从不发出的调用**，
静态分析只能证明"某处没被调用"，不能证明"为什么没被调用"。下一步必须全程动态。

### 0j. 客机最后卡在哪：三条独立证据一致

冻结 PC 环里最热的真函数（1024 采样，`fn` 列经 `ring-fn-semantics.py` 验证
**67/67 全是真实 `DEFINE_REX_FUNC` 名字**，所以这一列确实是函数名）：

| 函数 | 环中命中 | 定义位置 | 是什么 |
|---|---:|---|---|
| **`sub_8240A9D8`** | **58** | recomp.166.cpp:218 | 一次性初始化器（`base-92` 处一个"已做"标志） |
| `sub_8240A7E8` | 39 | recomp.190.cpp:200 | 同族 |
| **`sub_8240A2F0`** | **39** | recomp.86.cpp:147 | **只有三条指令：`lbz r3,268(r13); blr`** |
| `sub_824090B0` | 36 | recomp.75.cpp:215 | — |
| **`sub_82410630`** | **21** | recomp.137.cpp:250 | 主线程 `lr` 指向的函数：下标 ×40 + 基址 +4 → 每条记录自带临界区，空槽哨兵 `0xFFFF` |

**⇒ 客机最终热路径 = `sub_8240A9D8` → `sub_8240A2F0` → `sub_82410630`，图形链完全不在其中。**

三条独立证据指向同一处：(1) 冻结 PC 环的热点；(2) 线程转储里主线程的真实 `lr`；
(3) `graphics = 0` 且 `inband = 0`。

### 0k-1. ⚠️ 修正：那张表**不是** 65,536 项，最多 256 项

我先前把"掩到 16 位"当成了可达范围。**索引的来源是 `sub_8240A2F0` 里的 `lbz` ——
一个字节。** 所以：

```c
sub_8240A2F0:  return *(u8*)(r13 + 268);      // 0..255
sub_82410630:  r30 = idx & 0xFFFF;  r31 = base + r30*40 + 4;  RtlEnterCriticalSection(r31);
```

**⇒ 可达记录数 ≤ 256，而 19,683 次进入落在它们上面 ⇒ 每条记录平均被进入约 77 次。**
"占 65,536 项表的 30.03%"这个数是**错的，作废**。

**真正成立的是**：客机从一个**不前进的下标**（TLS 偏移 268 的那一个字节）反复进出
同一条记录的临界区，98% 的这些临界区从未初始化。

**下一个问题也因此变得非常具体：那个字节为什么不前进？** 它是 TLS 里的一个游标，
而 TLS 在 `r13` 指向的区域 —— **而 `r13` 是宿主提供的线程局部存储，其内容取决于
我们对 `ObTlsSetValue` / `RtlAllocateHeap` 等 TLS 路径的实现。**

### 0l. TLS 线索：**不确定**，不算结论

查下来：

- `KeTlsAlloc / KeTlsGetValue / KeTlsSetValue`（`xboxkrnl_threading.cpp:451/474/486`）
  是**索引式**的：`AllocateTLS()` 给一个 slot，值存在 `XThread` 的每线程数组里。
- 而 `sub_8240A2F0` 读的是 `*(u8*)(r13 + 268)`，**直接按偏移读 `r13` 指向的块，
  不走 `KeTlsGetValue`** —— 那是客机自己编译器的 TLS 布局。
  **两套机制，不是同一个东西。**
- rexglue 里**没有任何地方给 `r13` 赋值**。但这**不是缺陷**：`r13` 本来就该由客机自己的
  启动代码设置（360 的 CRT 分配 TLS 块后把 `r13` 指过去），而客机确实调了 35 次
  `NtAllocateVirtualMemory`。

**⇒ 这条线索既没被证实也没被证伪。不作为结论使用。**

**⚠️ 附带一个方法事故**：搜 `r13` 时命中几乎全是
`src/graphics/shaders/bytecode/d3d12_5_1/*.h` 里的 HLSL 寄存器名 `r13.xyz`，
与 PPC 毫无关系。**只按关键词搜、不排除无关子树，就会被生成代码的噪声淹没** ——
这是今晚同一形状的第十一次。**给"某符号存在吗/在哪里"下结论之前，
先把与该符号同名的无关子树排除掉。**


### 0k. 墙的定量形状：不前进的下标，98% 的临界区从未初始化

> ⚠️ 本节的表规模说法已被 **0k-1** 修正（≤256 项，不是 65,536）。下面只有
> **98.0%** 这个比例和"下标不前进"这个结论是成立的；"占表 30.03%"作废。

`critsec-ratio.py`，取同一次运行（`gfx-20261005-225442`）的最终累计值：

```
RtlEnterCriticalSection                  19,683
RtlLeaveCriticalSection                 19,682    ← 此刻正持有 1 个
RtlInitializeCriticalSectionAndSpinCount     373
RtlInitializeCriticalSection                18    ← 全程只初始化过 391 个
```

| 量 | 值 | 占可达的 ≤256 条记录 |
|---|---:|---:|
| 进入次数 | 19,683 | **每条约 77 次** |
| 初始化次数 | 391 | 与 19,683 同一量级的 2% |
| **进入时落在从未初始化的记录上** | **19,292** | **占全部进入的 98.0%** |

同轮其它：`KeSetEvent` **0**、`KeReleaseSemaphore` **0**、
`ExCreateThread` 3、`NtCreateSemaphore` 6、`NtCreateEvent` 5、
`NtWaitForSingleObjectEx` 3、`NtAllocateVirtualMemory` 35。

**⇒ 完整的墙**：客机分配 35 块内存、建 3 线程 11 个同步对象，然后从一个**不前进的
下标**（TLS 偏移 268 的一个字节）反复进出同一条记录自带的临界区，**98% 的这些临界区
从未初始化**。它不进入图形，也从不唤醒任何东西。

**注意它为什么没有在第一条就死锁**：`RtlEnterCriticalSection_entry`
（`xboxkrnl_rtl.cpp:538`）的 `state.cv.wait(lock, [&]{ return state.owner == 0; })`
在 `owner == 0` 时**总是立即通过**，所以一个从未初始化的临界区在我们的实现里表现为
"无锁"而不是死锁 —— 客机因此得以一路走 30%。

**这留下一个真正的岔路，下一步必须分辨：**
- **(A) 客机侧**：它自己在表初始化那一趟没跑完（所以记录有数据、临界区却没初始化）——
  那么要问"什么挡住了那趟初始化"。
- **(B) 宿主侧**：初始化调用到了、但被我们丢弃/失败 —— 那么 391 这个数应该远大于 19,683 的
  某个小分母，而实际它是 1.98%，所以 (A) 更可能，但**这一条尚未验证**。

**⇒ 下一步：查那趟"记录初始化"由谁发起。** `sub_8240A2F0`（39/1024 采样，
`sub_82410630` 的第一句就调它）返回 16 位下标；**那个下标是谁给的**，
以及**给它下标的那个函数有没有为那条记录做初始化**。

### 今晚在这个结论上改了三次，每次的错误形状都一样

1. "Xenos 不存在" —— 用了**按大小排序、截断到 30 条**的目录列表；
   `command_processor.cpp` 被我误判成宿主后端。
2. "也没有命令处理器、所以是大工程" —— 只读了 `xenos.cpp` 那 8 KB，
   **没读 `src/graphics/CMakeLists.txt`**；而 8 KB 之所以小，
   `src/core/CMakeLists.txt` 一句话就解释了（格式层在 rexcore，模拟在插件里）。
3. "下一步是一次构建" —— 忘了**后端可不可用**和**前端在不在**是两个独立问题。

**共同的病：用一个有截断或只覆盖一层的视图，对"整体"下结论。**
判据：**要断言"X 不存在/存在"，先确认列举 X 的那个视图本身是完整的**
（无排序截断，或有阳性对照证明枚举完整），**并且区分"实现存在"与"在目标平台上可用"**。

---


`projects/nro-slimming/src/fh1_switch_main_extdata.cpp:75-83` 原文：

```
// The deko3d backend is linked IN, not loaded from disk.
// src/core/dynlib_switch.cpp:5-9: a Switch homebrew cannot dlopen an
// NSO; the Newbrew model is one NRO statically linked against libnx
// and deko3d.  gpu_plugin.h declares the GpuCreateFn typedef; the
// symbol itself is the backend's export.
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info);
extern "C" uint32_t rex_gpu_abi_version(void);
extern "C" const char* rex_gpu_backend_name(void);
```

**所以 `GPU_PLUGINS xenos` 不是"再加一个插件"，而是"把 deko3d 换掉"** ——
整个 NRO 只能有一个 `rex_gpu_create`。树里同时存在两条互斥的图形策略
（deko3d 替代品 / 真 Xenos 前端），而这个 NRO 接的是替代品那条。
`plugin_main.cpp:51` 也会在后端名不匹配时报
`"requested backend '{}' is not compiled into this plugin"`。

**但换过去也不能用 —— 这条我下一节修正。**

---


- **SD 卡被备份文件撑爆**：`.keep-*` 的 NRO 有 **24 份**（97 MB – 164 MB 不等），
  加上 3 个映射文件各 24 份，合计约 **3 GB**。这些是历次部署留下的。
  Eden 每次启动会扫这个目录。**该清，只保留最近 2–3 份。**
- `gpu backend='deko3d (name unavailable: backend object predates the accessor)'`
  里那个括号说明 **deko3d 后端对象没有实现 `name()` 访问器**，
  所以运行日志里看不出它到底是哪个后端。这是个小的可观测性缺口。

---


## 1. 【确立】可直接复跑

### 1.1 启动链完全正常（推翻"客机没启动"）

`fh1_trace.log` 全部 **14 条 MARK**，实测连续两次运行都是 14/14，客机主线程
`0.32–0.38 s` 启动，`Runtime::Setup` 用时 261–350 ms 返回。

```
0.000 main entered          0.300 Setup ok -> LoadXexImage
0.002 dispatch table loaded 0.320 LoadXexImage returned
0.003 facade tables ready   0.324 XEX loaded -> LaunchModule
0.004 deko3d backend created 0.324 GUEST MAIN THREAD LAUNCHED
0.004 entering Runtime::Setup 0.324 entering heartbeat loop
```

映像确实装载了：`MMAN place-INSIDE addr=0x183620000 want=0x1c40000 got=0x1c40000 rc=0`、
`Function table initialized ... image=82000000-83620000`、
`Registered 419524 recompiled functions (0 duplicates, 0 rejected)`。

### 1.2 客机从不进入图形

100 s 运行里 **45 个不同内核导出、38,370 次调用**：
`graphics/XGPU 族 0 次`、`io/file 53`、`memory 53`、`object 25`、`thread/sync 22`、
**`critsec 38,172（99.5%）`**，其中 `RtlEnterCriticalSection 18,892` /
`RtlLeaveCriticalSection 18,891`。同步侧：`NtCreateSemaphore 6`、`NtCreateEvent 5`、
`ExCreateThread 3`、`NtWaitForSingleObjectEx 2`，**`KeSetEvent` / `KeReleaseSemaphore`
一次都没调**。复跑：`python eden-test\_scratch\import-final.py <run>\fh1_imports.log`

### 1.3 客机在 5 秒左右停止取函数入口

`fh1_call_census.log` 的 73 个 PC-SAMPLE 快照：采样计数 **549,879 从快照 6 起 67 次
心跳全部 +0**，且环内 1024 行、317 个 distinct、top-1 与 memset 占比 **逐位相同**。
同时所有 `__imp__` 累计计数在第 8 块收敛后同样全平。复跑：
`python eden-test\_scratch\progression.py <run>\fh1_call_census.log`

### 1.4 真正的故障源：NULL 相对寻址遍历

无探针对照轮（`noprobe-20261005-210556`）里 **23,298 次未映射访存，全部在 NULL 页**，
偏移分布（两个独立构建给出同一签名）：

| 偏移 | 无探针 | 带探针 |
|---|---:|---:|
| `+0x40 +0x48 +0x50 +0x58` | **各 5,784** | 各 142 |
| `+0x20 +0x28 +0x30 +0x38` | 各 30 | 65/44/44/44 |
| `+0x0 +0x8 +0x10 +0x18` | 各 8 | 58/79/61/40 |

四个连续 64 位字段、32 字节步长 ⇒ **从基址 0 开始遍历一个 32 字节节点**。
复跑：`python eden-test\_scratch\null-offsets.py <run> <run>`

### 1.5 预提交扩展有效（唯一被推动的可复现量）

`{0x08000000, 0x14000000}`（192 MiB）加进 `kPreCommitRanges` 之后，
带内未映射 **102 → 10**。此前 7 次运行每次都恰好 102、7 个不同地址。
无探针对照轮独立复现 10（页 `0x10D0D6000`）。预算 2+80+192+16 = 290 MiB
（共 972 MiB，已用 139 MiB）。

### 1.6 `ARENA GATE` 倒置（真 bug，已修）

`xmemory.cpp` 曾把 `physical_membase_ + 0x1FFFFFFF` 当 `membase_end` 传给
`MMIOHandler::Install`。`0x1FFFFFFF` 是 32 位时代的**大小**（2 GiB−1），而
`physical_membase_` 已迁到 `0x200000000` ⇒ `memory_end_ = 0x3FFFFFFF` **小于**
`virtual_membase_ = 0x100000000` ⇒ `mmio_handler.cpp:382` 的门对**任意地址**为真
⇒ `Memory::AccessViolationCallback` 在构造上不可达。已改为
`physical_membase_ + 0x100000000ull`。单 TU 验证 `check-phys-probe-tu.sh`。

### 1.7 命名通道四条全封闭（各有机制）

| 通道 | 为什么封闭 |
|---|---|
| `Memory::AccessViolationCallback` | `exception_handler_switch.cpp` 是**有据可查的空实现**（devkitA64 newlib 无 `<ucontext.h>`，Switch `mmap` 无保护位）⇒ 无宿主异常 ⇒ `MMIOHandler` 不跑 |
| `REX_LOAD_U32` / `REX_MM_LOAD_U32` | `pinyon_shift_pch.h:331-336` 记载两个都插过桩、**都 0 命中**，"The reads come from neither macro" |
| Eden 内存异常回溯 | 需 gdbstub；`cpuopt_ignore_memory_aborts=false` 写进 ini 且运行期生效，仍 **0 条回溯** |
| Eden 故障日志 | 只打地址，不打代码 |

### 1.8 间接派发被证伪

`fh1_watch::Count`（每次间接派发都调）加 32 条"目标在映像外"环形，
73 次心跳 `OOR-IMAGE indirect targets: total=0`，而 `all_indirect=34,547`
⇒ **没有一次间接调用跳到 `image=82000000-83620000` 之外**。

### 1.9 活线程转储：只有寄存器可信，`STACK:` 行不是回溯

**⚠️ 必须先读这条再读 1.9 的数字。**
`fh1_switch_main_extdata.cpp:947` 里 `dump_guest_stack` 的注释原文：
"a return address into recompiled code is always in the main image's code range, so
**anything outside it is skipped**. Printing every stack word would bury the answer in a
hundred lines per thread."
**它是"扫栈内存、挑出落在映像代码范围内的字"，不是回溯。**
所以 `STACK:` 那几行里的地址**可能是返回地址、也可能是存下来的函数指针或 vtable 项**，
顺序与帧结构都不保证。

- 【作废】"线程 1 在 `sub_82A7C890` 里"、"线程 2 在 `sub_8240AA48` ⇄ `sub_8240ACB0`
  互相递归" —— **这两条都是把启发式输出当成了结构事实。**
- 【确立】`lr` / `r30` / `r31` 是真实寄存器，**可信**：

```
线程1  F8000374 guest=3001C018  lr=82465EF8  r30=00000000  r31=F8000370
线程2  F8000014 guest=30012018  lr=82410698  r30=2E00FF40  r31=832DF4FC
```

`lr` 解析：线程 1 = `sub_82465EC0+52`（recomp.24.cpp:823）；
线程 2 = `sub_82410630+100`（recomp.137.cpp:250）。**后者是主客机线程。**

### 1.10 主客机线程在做什么：一条 40 字节步长的记录数组，**索引是一个字节**

`sub_82410630`（recomp.137.cpp:250）：

```c
r31 = r3;                                  // 数组基址（线程 r31 = 0x832DF4FC）
sub_8240A2F0(ctx, base);                   // → 见下，这是索引的唯一来源
r30 = r3 & 0xFFFF;                         // clrlwi r30,r3,16
r11 = (int16)r30 * 40;                     // mulli  40 字节步长
r11 = r11 + r31;  r31 = r11 + 4;
__imp__RtlEnterCriticalSection(r31);        // 每条记录自带临界区（+4）
r10 = REX_LOAD_U32(r31 + 32);
if (r10 != 65535) ...                      // 0xFFFF = 空槽哨兵
```

而索引的来源，`sub_8240A2F0`（**recomp.86.cpp:147**）只有三条指令：

```c
DEFINE_REX_FUNC(sub_8240A2F0) {
  ctx.r3.u64 = REX_LOAD_U8(ctx.r13.u32 + 268);   // lbz r3,268(r13)  —— 一个字节
  return;                                        // blr
}
```

**⚠️ 因此可达记录数 ≤ 256，而不是 65,536。** `clrlwi` 掩到 16 位只是把 8 位的值原样带过去，
它不扩展取值域。我先前据"掩到 16 位"推出 65,536 项，是错的。

**修正后的结构事实**：一条 40 字节步长、每条自带临界区、空槽哨兵 `0xFFFF` 的记录数组，
**下标取自 `r13`（PPC 线程局部存储基址）偏移 268 处的单个字节**。
19,683 次进入落在 ≤256 条记录上 ⇒ 每条平均约 77 次 ⇒ **下标不前进**。

**这和那 67 次/秒的 `+0x40..+0x58` 读取仍然对不上**：40 字节记录的 `+0x40` 已越过记录边界。
所以那组 NULL 相对读取**属于另一个结构**，不是这张数组 —— **这一点尚未判定。**

---


## 2. 【作废】不要当线索用

### 2.0 "用 NULL 偏移签名定位到函数" —— 不成立（319 个候选，等于没有定位）

`find-null-walker.py` 扫全部 76,265 个函数，找**同时**发
`REX_LOAD_U64(+0x40/+0x48/+0x50/+0x58)` 的：**319 个**（0.4%）。
扫描器本身有效（阳性对照：32 位 `+0x00/+0x04/+0x08/+0x0C` 命中 2,315 个，含 memset
`sub_82A7F140`）。**所以偏移签名不是指纹，不能用来点名函数。**

更重要的排除：**那两个被转储的线程，按真实 `lr` 定位，都不在那 319 个里**
（线程 1 = `sub_82465EC0`，线程 2 = `sub_82410630`，见 1.9）。
**转储只列了 2 个线程，而客机 `ExCreateThread` 调了 3 次** ——
`SnapshotThreads` 走 `threads_by_id_`、会列出每个非空线程（kernel_state.cpp:1260），
所以第三次 `ExCreateThread` 发生在**最后一个数据块**（导入计数 blk 8），
也就是**客机冻结的那一刻**，它还没来得及注册就被冻住了。
**第三个线程就是最可能的遍历者，而它根本没进转储。**

### 2.0b "用 `STACK:` 行判断线程在哪个函数里" —— 不成立

见 1.9。`dump_guest_stack` 是**按映像代码范围过滤的栈内存扫描**，不是回溯。
它自己的注释就写着这点，而我把它读成了调用链。**寄存器（`lr`/`r30`/`r31`）可信，
`STACK:` 行不可信。**

### 2.0c "第三个线程是遍历者" —— 同样不成立

建立在"客机 `ExCreateThread` 调了 3 次、转储只列 2 个"之上。
但**无探针的 `guard` 轮里 `ExCreateThread` 计数是 1，不是 3**（3 那个数来自带探针的
`oor` 轮）。两个构建行为不同 ⇒ "有第三个线程没进转储"没有依据。

而且 `ExCreateThread_entry`（`xboxkrnl_threading.cpp:134`）开头的
`REXKRNL_IMPORT_TRACE("ExCreateThread", "... start={:#x} context={:#x} ...")`
**在日志里根本没有出现**（只有 `IMP` / `TOTAL` 普查行），线程入口地址也拿不到。

### 2.0d 本次会话的元问题（写给下一个人，也写给我自己）

**我产出假设的速度超过了验证它们的速度，而且每个未验证的都被当成进展报出去了。**
今晚被数据推翻的假设有七条：野指针风暴是墙的成因 / Setup 不返回 / 数据段未装载 /
间接派发越界 / sub_82A7C890 是遍历者 / NULL 偏移签名能定位函数 / STACK 行是调用链 /
第三个线程是遍历者。

共同的失败形状只有一个：**先下结论，再找支撑**。
今晚唯一没有失败的推理链（192 MiB 预提交 102 → 10），
是**先写下判据数字、再去测**的那一条。

**Apply when（这是本文件最重要的一条）**
- ⚠️ **写下你要测的数字，再去看数据。** 判据先于观测。
  没有判据的观测只能产生故事，不能产生结论。
- ⚠️ 一条推论如果**连续两次**接触数据就散掉，不要修补它 —— 换判据。
- ⚠️ 收口时明确写"这一条没有验证"，不要把它并进"已确立"。

### 2.1 野指针风暴 —— 是我自己的探针造的

`0x21E06B3xxx` / `0x21F4C1Dxxx` / `0x21FD133xxx` / `0x21FD839xxx` / `0x21E5045xxx`
这些页集合，以及由此推出的"风暴""风暴与推进正相关""200× 降速"，**全部作废**。
**无探针对照轮里它们是 0** —— 是 1 Hz 宿主心跳调用的探针在解引用客机从未初始化的结构。
主文档第 3 节里凡是引用这些页集合的地方都应一并作废。

推论：**"缺页风暴拖慢客机"这个整晚主线不成立。** 缺页风暴的 95 s 是仪表在抖。

### 2.2 "Setup 不返回 / 主线程未启动 / 数据段未装载" —— 全错

见 1.1。这条错误链的成因见 3.1。

### 2.3 `sub_82A7C890` 的 `head==0` 早退补丁 —— 干净地打进去了，但**没修掉墙**

补丁（已回退，`recomp.32.cpp.probe-orig-20261005-2115` 保留原件）：
```c
-    if (ctx.cr6.eq) goto loc_82A7C8E8;
+    if (ctx.cr6.eq || ctx.r11.u32 == 0u) goto loc_82A7C8E8;
```
判据结果：`+0x40..+0x58` 从各 5,784(100 s) 变成各 **8,044(120 s)**，折算
58/s → 67/s，**没变**。该补丁修的缺陷**真实存在**（链表头 `0x83296E3C` 确实
从未被写，`map-8329-block.py` 确认全二进制只有 `sub_82A7C890` / `sub_82A7C8F8`
碰那一对、都不初始化），**但它不是那场遍历的来源**。已回退，因为它改生成代码而
不换来任何东西。

### 2.4 `NtDuplicateObject(-2, …)` 必然失败 —— 不成立

`xboxkrnl_ob.cpp:233` 注释明写 `-2` 是当前线程伪句柄、**刻意支持**，
`object_table.cpp:184` 走 `TranslateHandle`。

---

## 3. 工具陷阱（每一条都造成过假结论）

### 3.1 截断读不能证明"不存在" —— 代价是两整轮报告作废

`Get-Content -TotalCount 12` 让我看到 172 KB 日志的头 12 行、8 条 MARK，
据此断言"后面的 MARK 没出现"，并推出"`GUEST MAIN THREAD LAUNCHED` 没出现 ⇒
主线程从未启动 ⇒ 数据段从未装载"。**实际 14 条全在。**
**报"某行不存在"之前必须打全量计数**（`Select-String … | Measure-Object`）。
`-First 30` / `-Tail 6` / `TotalCount` 只能证明"我看到了这些"。

### 3.2 查错文件和截断读是同一类错误的两个面

census / `WatchEmit` 的输出在 **`fh1_call_census.log`**，不是 `fh1_trace.log`。
我在 `fh1_trace.log` 里找不到、报了"没有 OOR-IMAGE 行"，而那次运行发了 73 条。
**先确认这个事实由哪个文件写出来，再去读那个文件。**

### 3.3 选错仪表 ⇒ 假 0

"覆盖 `0x83290000` 的授权 0 条、最高只到 `0x80040000`"——因为我只数了
`AR grant` 行；**映像放置走的是 `MMAN place-INSIDE`**。
选错仪表得到的 0 是关于仪表的，不是关于系统的。

### 3.4 十六进制/十进制手算，这一晚错了五次

`28220` 转 hex 错了三次（`0x6E6C` → `0x6E5C` → 才是 `0x6E3C`）；
`lis` 基址又差点被"纠正"成 `0x83280000`（正确是 `0x83290000`）；
最后 `resolve-stack.py` 报告的名字与行号指向不同函数。
**解法不是"下次小心"，是让脚本从源码把立即数导出来** ——
`check-listguard.sh` 和 `map-8329-block.py` 都已经改成这么做，并且不一致就拒绝构建。

### 3.5 PowerShell 十六进制超过 Int32 会溢出成负数

`0x200000000` / `0x10F000000` 这类界在 PS 里变负数，判据算出
`physical arena: 0` 而实际有 37,683 次。**地址算术一律放 Python。**

### 3.6 改编译标志不会触发重编译

`build-all-aarch64.sh` 的 stale 判据是 `[ "$o" -ot "$GEN/$unit" ]`，
**只比 `.o` 与 `.cpp` 的 mtime**，既不看 PCH 也不看 flags。
只翻 `-DFH1_CALL_CENSUS` 就链接 ⇒
`undefined reference to fh1_sweep_probe(unsigned int)`。
`link-trace.sh:123` 用的是**相对路径** `ls obj-aarch64/*.o`（靠 `cd "$GEN"` 解析），
**没有 `OBJ=` 变量**，按 `^OBJ=` 写的 sed 一条都不匹配 —— 而"检查那行在不在"会默认通过。

### 3.7 `task_stop` 杀不掉它 spawn 的 docker 容器

只杀 PowerShell 包装进程。20 分钟后发现两个容器同时在写同一个 `out/fh1-trace/`。
按**镜像名**过滤 `docker ps`（`docker run --rm` 的容器名是随机 hex）。

### 3.8 无条件的探针让对照实验做不成

`xboxkrnl_rtl.cpp` 的 critsec 探针是**硬编码**的，五个 `FH1_*` 宏一个都管不到它，
所以"关掉全部探针"的对照构建一直做不出来。已加 `FH1_CRITSEC_PROBE` 开关
（只关日志，**计数器照常更新** —— `g_cs_blocked` 是区分"自旋"与"被锁挡住"的关键读数）。

### 3.9 把"停止位置"当成"原因"

`Enter−Leave = 1` 看起来像"线程握着未释放的锁"，但 `xboxkrnl_rtl.cpp:455-462`
早就写明专用判据 **`blocked` 读 0 ⇒ 宿主锁不是原因**，客机是**自旋**。
差 1 只说明执行停在临界区机制**中间**。

### 3.10 一个已经写得很好的代码注释，比我的推断值钱

`xboxkrnl_rtl.cpp:455-462` 与 `pinyon_shift_pch.h:90-110`、`331-336`
**都预先写着答案**。每次我要下结论前，先把这几个文件的相关段读一遍。
今晚至少两次我是重新发现了它们已经记录过的事。

### 3.11 今晚这十一次的共同形状

| # | 错误 | 病根 |
|---|---|---|
| 1 | 用 `TotalCount 12` 断言 172 KB 日志里的 MARK"不存在" | 截断读当证据 |
| 2 | 只数 `AR grant` 就说映像没装载 | 选错仪表（实际走 `MMAN place-INSIDE`） |
| 3 | 在 `fh1_trace.log` 里找 census 输出 | 查错文件（实际在 `fh1_call_census.log`） |
| 4 | 十进制↔十六进制手算错 5 次 | 手算而非从源码导出 |
| 5 | `0x200000000` 在 PowerShell 里溢出成负数 ⇒ 假 0 | 用错语言做地址算术 |
| 6 | 把 `dump_guest_stack` 的栈扫描当回溯 | 把启发式输出当结构事实（**注释里就写着**） |
| 7 | 按大小排序、截断 30 条的目录列表 ⇒ 判"Xenos 不存在" | 截断视图当全集 |
| 8 | 只读 `xenos.cpp` 8 KB ⇒ 判"也没有命令处理器" | 只看一层就下全局结论 |
| 9 | 忘了"后端存在"与"在目标平台可用"是两个问题 | 缺一个维度 |
| 10 | 把**函数名**当返回地址喂给 `resolve-stack.py` | 工具输入类型错（工具本身有两条不变量且正确） |
| 11 | 搜 `r13` 没排除 HLSL 着色器子树 | 同名噪声淹没结果 |

**十一次里没有一次是"系统比我想的复杂"。全部是"我的观测比我想的窄"。**

**⇒ 这条比任何单条技术结论都更值得留给下一个人：**
**先证明你的观测窗口是完整的（无截断、无错文件、排除同名噪声、正负两种偏移都搜、
每个数字都有阳性对照），再解释你观测到的东西。**

---

## 4. 下一步（按优先级）

0. **按 0d 节：写 deko3d 后端的 `IGraphicsSystem`，接上 Xenos 的 `command_processor`。**
   这是唯一的真正修复。判据：`graphics` 族 0 → >0；`rex_gpu_backend_name()` 报 xenos；
   `dkQueueCreate SKIPPED` 消失。
   起手第一步（便宜、纯读代码）：读 `include/rex/system/interfaces/graphics.h` 的
   `IGraphicsSystem` 纯虚接口清单，再读 `projects/m3-deko3d-backend-skeleton/`
   里 deko3d 那份 `IGraphicsSystem` 已经实现了哪些 —— **两边的差集就是工作量。**
1. `graphics` 族 0 次调用是最上游的不变量，任何图形侧改动都要用它当验收。
2. 不要用 NULL 偏移签名做定位（319 个候选，见 2.0）。
3. 待收尾：`MM 路径探针` 是死代码（NRO +2.1 MB、hits=0）应回退；
   deko3d 后端缺 `name()` 访问器；`REIMPLEMENTED REGION` 五处缺口待补；
   **SD 卡 `.keep-*` 备份约 3 GB，Eden 每次启动都扫该目录，应清到 2–3 份。**

1. **先把线程转储补全。** 客机建了 3 个线程，`fh1_crash.log` 只列 2 个；
   而这两个里没有一个在做 `+0x40..+0x58` 那组读取。
   **第三个线程很可能就是遍历者。** 查 `KernelState::SnapshotThreads`
   （`rexglue/src/system/kernel_state.cpp`）为什么漏一个 —— 是链表遍历断了、
   还是只枚举了部分线程。这是唯一能把"319 个候选"变成"一个函数"的办法，
   而且**不需要重建**就能先读代码判断。
2. **顺带确认 `r30=0x2E00FF40`**（线程 2，落在 `AR grant base=2E000000 size=02000000`
   客机自申请的 32 MiB 内）里的客机结构是否未初始化。这条和第 1 点可以一起看。
3. **`graphics` 族 0 次调用仍然是最上层的不变量。** 只要客机还在 NULL 遍历里，
   帧就无从谈起；任何图形侧的改动在这之前都无法验证。
4. **不要再指望偏移签名做定位**（见 2.0）。要定位就必须拿到"发这组读取时的客机 PC"，
   而能拿到它的通道只有活线程转储 / PC 环，而这两个目前都指向不了遍历者。
5. 待收尾：`MM 路径探针` 是死代码（NRO +2.1 MB、hits=0）应回退；
   `REIMPLEMENTED REGION` 五处缺口待补。

---

## 5. 本次会话留下的脚本（全部在 `eden-test\_scratch\`）

| 脚本 | 作用 |
|---|---|
| `unmapped-hist.py` | 未映射访存按页直方图 + MMIO 窗口可达性分区 |
| `breakdown.py` | 八次运行 band/virt/phys/null/wild 分桶（**地址算术在 Python**） |
| `null-offsets.py` | NULL 相对寻址偏移直方图 = 结构形状 |
| `import-final.py` | 导入普查按族分组（`TOTAL` 取每名最大值，不是最后一行） |
| `progression.py` | 判定"在推进"还是"在重做" |
| `counter-growth.py` | 累计计数器增长曲线 |
| `resolve-stack.py` | 客机地址 → 包含它的重编译函数（两条不变量） |
| `map-8329-block.py` | `0x8329xxxx` 数据块邻域图（立即数从源码读） |
| `find-critsec-users.py` | 临界区 → 客机函数定位 |
| `name-guest-addr.py` | 客机地址 → 函数名 + 源码位置 + NRO 符号（UTF-16 陷阱已修） |
| `build-noprobe.sh` | **无探针对照构建**（含 234 TU 全量重建、独立 obj 目录、双向 sed 检查） |
| `verify-noprobe-run.ps1` | 无探针对照运行（判据只有一个数） |
| `check-listguard.sh` | 补丁检查：地址从源码导出并与注释断言一致、查残留 `#` 指令 |
| `check-phys-probe-tu.sh` | `xmemory.cpp` 单 TU（INC 从 link-trace.sh 抽取） |
| `check-pch-arena-tu.sh` | PCH 单 TU（INC 从 link-trace.sh 抽取，含续行符处理） |
| `check-extdata-oor.sh` | 越界环形单 TU |
| `fix-guard-comment.py` | 按行号改注释（大段手抄进 `edit` 反复匹配失败后的做法） |


---

## 追加：工作区清理 + 一条「已确证」结论被探针自身推翻

### 1. 工作区清理

盘点并清除了被复制进来的**外项目残留**，以及历次实验的过期产物。
全部进回收站（可恢复），**磁盘空间需清空回收站才真正释放**。

工作区 **49.8 GB → 40.6 GB，净释放 9.2 GB**。

| 类别 | 内容 | 体积 |
|---|---|---|
| 外项目运行时数据 | `sdmc/switch/aniswitch/` + `.nro` + `.nacp`（ani-switch 番剧流，含 OAuth 凭据与 929 MB 视频缓存） | **1.09 GB** |
| 外项目源码树 | `eden-test/_refs/` 五个完整 clone：`reVC_nx`(GTA VC) / `re3_nx`(GTA III) / `project8-sw`(Tony Hawk) / `simpsons-nx` / `gtalcs_nx_upstream`，mtime 全落在 2026-10-03 20:31–20:38 | 149.3 MB |
| 外项目产物 | `ac_switch_v23.nro`、`rr3-native-rehost.guest-view.log`、2 份 `m3-acswitch.nro`、`shot-5-ac_switch_v23.png` | 2.2 MB |
| 过期构建快照 | `out/fh1-trace.control-*` ×5、`out/obj-aarch64.backup-*` ×3 | 1338 MB |
| 临时文件 | 顶层 206 个 `.tmp_*`、`reb_*`/`sc_*` 6 目录、`eden-test/run2-8`、`__pycache__`、`run-eden*.ps1` 8 个无引用迭代版 | ~0.2 MB |
| 按用户拍板 | SD 卡 `.keep-*` 备份删 22 份（23 份哈希去重后 22 份内容各不相同，保留最近 3 份）、`llvm-18.1.8.tar.xz`、`eden-test/runs` 225 份、`out/` 除 `fh1-trace` 外 13 个老目录、逐字节相同（SHA-256 已验）的重复 `default.xex` | ~9.0 GB |

**保留集已单独验活**：`eden-test/runs` 16 份（文档引用 7 + `hotglobal` 9）、
`out/fh1-trace`（活构建）、`sdmc/switch/fh1`（活部署 10.2 GB）、
3 份 NRO 备份、`.local`、`.local/generated/obj-aarch64`（233 个 recomp 对象）。

**删除 `_refs` 前的依赖确认**：构建链 24 个 include 全部枚举过，零指向 `_refs`；
唯一 4 处「引用」是假阳性（`h264_refs.c`、PowerShell 的 `$refs` 变量、JSON 的 `updb_refs` 键名）。

**前提校正**：本项目 **FH1 = Forza Horizon 1**（Turn 10），不是 Codemasters 的 F1 2011。
证据：`STATUS.md:1`「Forza Horizon 1 → Switch」、title_id `4D5309C9`、
`tools/fh1_eu_iso/` 的欧洲版 ISO、`.local/game/base2/media/tracks/` 唯一赛道 `colorado`、
`default.xex` 20,856,832 B 与 `STATUS.md:110` 记录一致。
由此排除一个误判：`.local/game/base2` 的 "base2" 看着像 GTA 逆向社区代号，
实际就是 FH1 原始 XEX 数据本体，7.2 GB 必须保留。

### 2. 推翻：「客机把未提交地址交给解析器」是探针自己的 bug

**这条曾被记为「已确证·三轮一致」，12 条 lane 建立在此之上。全部作废。**

`fh1_str_probe` 的签名是 `const std::uint32_t* p`，客机侧
`pinyon_shift_recomp.15.cpp:27656` 传的是

```cpp
fh1_str_probe(reinterpret_cast<const std::uint32_t*>(ctx.r3.u32), 48u, ...);
```

即 **r3，一个真实的客机字符串指针**。但宿主侧探针写的是

```cpp
s.addr = *p;                                              // ← 字符串头 4 字节
s.at_call_mapped = mem->TranslateVirtual(*p) ? 1u : 0u;   // ← 问字符串内容
if (auto* heap = mem->LookupHeap(*p)) { ... QueryRegionInfo(*p, &info) ... }
```

⇒ 后面每一行 `LookupHeap` / `QueryRegionInfo` / `region=` 都在问
**一个从来不是地址的 32 位数**。

**它伪造出的证据长这样**（当时看着极硬）：

```
STR[242] 97A5038D: 8D 03 A5 97 60 C2 40 B9 len=26 site=82C06AF8  IN-HEAP UNCOMMITTED NOT-READABLE
```

- `8D 03 A5 97` = LE(`0x97A5038D`) ⇒ **首 4 字节恒等于 `s.addr`**。
  这是**恒等式**：`s.addr` 刚由 `*p` 赋值，紧接着读的就是 `sp[0..3]`。
  当时差点把「自指」当成「客机在写自指针结构」的重大线索。
- 全量统计：186 个 distinct 值，散布在 `0x0B000020`..`0xF9408002`，
  **0 个**落进 9 个 `view[]`（`0x100000000` 起）或 29 个 `place[]`。
  看着像「客机在够一块从没分配的内存」。实际是字符串内容——
  字符串没有理由聚簇，所以必然「散布」。

**已修**（`fh1_switch_main_extdata.cpp`）：

1. `s.addr` 改为 `reinterpret_cast<std::uint32_t>(p)`（真指针）
2. 新增独立字段 `head_dword` 存字符串头 4 字节——两者含义不同，不能互相顶替
3. AT-CALL 块内 `TranslateVirtual` / `LookupHeap` / `QueryRegionInfo` 三处同样改问 `s.addr`
4. 日志打 `ptr=%08X d0=%08X` 两个带标字段，使两者不可能再被读成一个

单 TU 语法检查 `exit=0`，对象 541,184 B，仅既存 `-Wunused-variable` 警告。
全量构建完成后重测；**在此之前，「未提交地址由谁算出」不可回答**。

### 3. 教训

- **打印成 `ADDR:` 的字段，先回去看赋值语句有没有 `*`。** 有 `*` 就不是指针。
- **「读回来的字节等于读地址本身」默认是自指，不是线索。** 先证它是恒等式。
- **「三轮一致」不是证据强度。** 三轮跑的是同一个错字段，一致性只说明错得很稳定。

### 4. 重测结果：「未提交内存」这条线整个是伪线索

修正后的探针跑了一轮（`eden-test/runs/ptrfix-20261006-20261006-133647`，
120 s 满跑，10,138 行 STR），同一份分析脚本对修正前/后：

| 量 | 修正前（错的） | 修正后（对的） |
|---|---|---|
| STR 行数 | 21,504 | 10,138 |
| distinct「地址」 | 186 | **51** |
| **committed + readable** | **0 / 21,504（0%）** | **10,138 / 10,138（100%）** |
| IN-HEAP | 无意义 | 100% |
| 落点 | 散布 0x0B000020..0xF9408002 | **51/51 全在 XEX 映像 0x82000000..0x83620000 内** |

样例行：
```
STR[0] ptr=820062E4 d0=1E22C3FF FF C3 22 1E 7F DA 00 FD len=6 site=82C06AF8
      IN-HEAP committed readable state=00000003 protect=00000001
```

**判决：客机把字符串指针交给解析器这件事完全正常。**
51 个指针全在 `0x82005D7C..0x820DC960`（约 880 KB 一段），
即**编译进游戏的静态字符串字面量**，全部 committed + readable + in-heap。
`state=3` / `protect=1` 就是正常已提交可读。

唯一调用点仍是 `82C06AF8`（在 `sub_82C06AD8` 内），单点。

⇒ **「客机把未提交地址交给解析器」及其全部下游推理（12 条 lane、
三轮一致、place/view 交叉验证）一并作废。内存管理器在这条线上是清白的。**
⇒ 「不出帧」的根因不在这里。原先挂着的
「那些未提交地址由谁算出」这个问题**前提不成立**，不是难，是问错了。

### 5. 「不出帧」根因定位：客机的第三个线程从未进入调度器

**前提更正**：deko3d 队列**不是**墙。用 `sdmc:/fh1_deko3d.cfg` 写 `headless=0`
（纯运行时开关，无需 45 min 重建）实测：

```
DEKO3D fh1_deko3d.cfg -> headless=0
DEKO3D nwindowGetDefault -> 0x87dbfd00     ← nwindow 确实存在
DEKO3D swapchain=0x2107e11e60              ← 建成
DEKO3D step7: dkQueueCreate
DEKO3D renderQueue=0x2109547010            ← 队列建成，非空
DEKO3D Init OK headless=0 fb=1280x720 x2
```

⇒ `deko3d_init.cpp:303-345` 写的「队列因 fault poll 建不出来」**是假的**；
headless 是**遗漏**而非必需。注释里担心的 33 位未映射写本次 **0 次**，
`LibnxError` / `BadGfxInit` 也 0 次。
（配置已撤销：开着进程会在 ~6 s 猝死，比 headless 的 120 s 更早。）

**真正的墙**（`runs/ptrfix-20261006-20261006-133647`，headless=1，跑满 120 s）：

| 句柄 | 类型 | 客机 TCB | 活线程表出现次数（共 91 次心跳） |
|---|---|---|---|
| `F8000014` | Thread(12) | — | **91**（每次都在，主线程） |
| `F8000374` | Thread(12) | — | **78**（drainer） |
| **`F8000378`** | **Thread(12)** | **`guest=3001C018`** | **0 ← 从未出现** |

- 句柄发放**停在 seq=223 之后不再增长**；`SUMMARY alloc=237 rel=0`（零释放）。
- 主线程 `F8000014` 对同一内核对象 `host=0x832df4fc` 自旋 **858 次**
  （`flink=0x52455800`、`blink=0xf8000088` = X360 KOBJECT 哨兵），
  热 `lr` 聚在 `82CFC6B4/82CFC6C4/82CFC6A4`（`sub_82CFC530` 字符串散列区）。
- drainer `F8000374` 冻结在 wait（句柄 `F8000370`），**75 次心跳值完全不变**。
- 环形缓冲：`RING-COUNT` 第 13 拍由 0 变 1，此后 **156 次心跳恒为 1，从未回 0**；
  `SLOT[0] job=00000002 len=F8000378` **156 次逐字节相同**；
  `SPIN-FLAG` 169 次全为 0（生产者从未被阻塞）。

**判别「线程不存在」vs「只是枚举器没列出来」**：
两者观测上都是「F8000378 出现 0 次」，靠枚举本身无法分辨。
用**独立可观测量**分辨——**它该干的活干了没有**：那个唤醒它的 job
156 次心跳原封不动 ⇒ 线程没有在消费队列 ⇒ 它确实不可调度。
（这条与已记的「采样窗口只能证在、不能证不在」同族：阴性观测必须配
一个独立的阳性可观测量才成立。）

**已排除**：
- 入队闸门 `busy@0x833165B0` **不是**卡死——转储明写 `=00000000`
  且页面 committed+readable，是真零。我一开始猜它非零，查值后自己推翻。
- `0x83316590` 作业队列全零**是正常空闲态**（自旋锁/事件/busy 皆 0），
  不能拿「不再全零」当判据——`xmemory.cpp:1769-1782` 那次回退用的正是这个判据，
  该判据很可能本身就错。

**因果链（已闭合）**：
`ExCreateThread`/`NtResumeThread` 产生了句柄 F8000378 ⇒ 但线程未进调度器
⇒ 唤醒它的 job 永远不被消费 ⇒ drainer 永远等事件 F8000370 ⇒ 主线程空转
⇒ 零释放、句柄停止增长 ⇒ 没有任何 worker 执行 ⇒ **永不出帧**。

**下一刀**：查 rexglue 的线程注册路径——为什么线程 12 型句柄分配成功，
却不进 ready list。

### 6. 发现第三个「仪表失灵」：整族 kernel import trace 被 cvar 挡死

**现象**：`runs/ptrfix-...` 的全部日志里 `REXKRNL` **一次都没出现**；
用 `-LogFilter '*:Debug'` 重跑（`kfilter-20261006-20261006-135550`，
日志 35.5 KB → 910.5 KB，过滤器确实生效），
`ExCreateThread` / `KeSetEvent` / `KeWaitForSingleObject` / `NtResumeThread`
**仍全是 0 次**。

**根因链**（逐层查到）：

```
REXKRNL_IMPORT_TRACE(name,...)   kernel_state.h:56
  -> REXKRNL_NOISY_TRACE          macros.h:125
  -> REXLOG_CAT_NOISY_TRACE       macros.h:45
  -> REX_LOG_NOISY_IMPL          macros.h:25
       if (!REXCVAR_GET(log_noisy)) break;      <-- 门在这里
REXCVAR_DEFINE_BOOL(log_noisy, false, "Log", ...)   logging.cpp:45
```

**默认 `false`，而且本项目从未打开过。** ⇒ 凡是走 `*_NOISY_*` 的宏
（`REXKRNL_IMPORT_TRACE` / `REXKRNL_IMPORT_RESULT` / `REXKRNL_IMPORT_WARN`、
`REXSYS_NOISY_*`、`REXGPU_NOISY_*`、`REXFS_NOISY_*`）**一条都不会落盘**。

⇒ **「客机调了哪个 kernel import、传了什么参数、返回了什么」这一整类问题，
在本项目里从来不可观测。** 之前所有关于 kernel 层调用链的推断都是在没有这层
证据的情况下做的。

**能不能免费打开？不能。** cvar 三个来源（`cvar.h:144-150`）：
`kDefault` / `kConfig`(TOML) / `kEnvironment`(`REX_*`) / `kCommandLine` / `kRuntime`。
- `LoadConfig()` **生产代码从不调用**，只在 `tests/unit/core/cvar_test.cpp` 里出现；
- `ApplyEnvironment()` 只在 `src/ui/windowed_app_main_sdl.cpp:41`
  和 `src/rexglue/main.cpp:79` 调用——
  **Switch NRO 这条路（`projects/nro-slimming/src/`）一个都没调**。

⇒ 打开 `log_noisy` **必须改代码 + 重建**。

**这是今天发现的第三个「仪器自己坏掉」类缺陷**：
1. `build-verify.sh` 的 nm 只出 1 行（长期 `CHECKER BROKEN`，已修）
2. `syntax-check-one.sh` 漏传 `FH1_CALL_CENSUS` ⇒ `#if` 内 1150 行从未被编译（已修）
3. **`log_noisy` cvar 默认关 ⇒ 整族 kernel import trace 从未落盘（本条）**

三个的共同形状：**不是「没测」，是「以为测了」。**

**下一刀（一行诊断构建）**：强制 `log_noisy = true`，一次性解锁
`ExCreateThread` / `KeWaitForSingleObject` / `KeSetEvent` 的真实调用与返回值，
直接判定 `F8000378` 到底是 guest 调 `ExCreateThread` 建的、还是走了别的路径
（当前证据倾向于后者——`ExCreateThread` 在 import 表里只被引用 1 次，
而句柄表里 Thread(12) 有 3 个，其中 `F8000374` 与 `F8000378`
共用同一个宿主指针 `00000021273FE360`）。

### 7. 解锁 log_noisy 后拿到最终判决：客机等的是一个「被宿主凭空造出来」的事件

改动：`fh1_switch_main_extdata.cpp` 的 `main()` 开头加一行
`::rex::cvar::SetFlagByName("log_noisy", "true");`（诊断构建）。
单 TU 验证：负控在 `nc-lognosy-tmp.cpp:2507:49: error: expected ')'`
**正确失败在被我破坏的那一行**，正控 `rc=0`。
构建 `rc=0` / `link rc=0` / 31 TU / 233 guest 对象全带钩子。
部署跑 60 s（`runs/noisy-20261006-20261006-142928`）。

**解锁效果（`fh1_trace.log` 165 KB → 233.2 KB）：**

| 关键字 | 解锁前 | 解锁后 |
|---|---|---|
| `KeSetEvent` | 0 | **243** |
| `KeWaitForSingleObject` | 0 | **5** |
| `ExCreateThread` | 0 | **1** |

**三个决定性事实：**

```
[ExCreateThread] Guest is creating a system thread!          ← 全程只调 1 次，且是系统线程
KeWaitForSingleObject: guest=0x833165a0 host=0x833165a0 timeout=-1 alertable=0
XOBJ PRE  host=0x833165a0 as_type=-1 type=1 signal=0x0
            flink=0x833165a8 blink=0x833165a8 branch=enter  resolved=0
XOBJ POST host=0x833165a0 as_type=1  type=1 signal=0x0
            flink=0x52455800 blink=0xf800044c branch=create resolved=1
```

1. **`guest=0x833165a0` 就是作业队列转储里 `+16` 那个「drainer event,
   KeSetEvent target」**，也是崩溃日志标注的
   `STUCK-STRUCT 83316594 … 833165A0 = 0 <-- the object the guest waits on`。
   三处独立记录指向同一个地址。
2. **`host=` 与 `guest=` 数值相同** ⇒ 客机内存就映射在客机 VA 上。
3. **`branch=create`：`xobject.cpp:681` 判 `header->wait_list_flink ==
   kXObjSignature` 不成立**（实测 `flink=0x833165a8`，是客机自己的数据+8，
   不是魔数）⇒ 走 `else` 分支**现场 new 一个 `XEvent`**（`type=1`
   = `EventSynchronizationObject`），盖魔数 `0x52455800`，句柄写进
   `blink=0xf800044c`。

**⇒ 判决：客机等的是客机内存里的一个真事件（Xbox 360 的 KOBJECT 本来就
住在客机内存，句柄只是带标签的指针），这是客机的正确用法。错的是宿主
模型：它按「只认句柄表」处理，于是在第一次见到这个地址时凭空造了个
影子事件。**

**而这个影子事件永远不会被唤醒：**

- `signal_state` 前后都是 `0x0`；
- `KeSetEvent` 调了 **243 次**，目标分布为
  `0x83296e20`×5、`0x8343991c`×4、`0x832e08xx`/`0x832e09xx` 各 1，
  **`0x833165a0` 命中 0 次**；
- 生产者侧 `sub_82A74820` 的闸门 `busy@0x833165B0` 实测 `=00000000`
  （真零，页面 committed+readable）⇒ **闸门是通的，不是被 busy 卡住的**。

**这一条同时推翻了上一轮的两处推断：**
- 客机**没有**用 `ExCreateThread` 建那个 worker（全程只调 1 次，
  还是系统线程）；`F8000378` 的来历另有出处。
- drainer 并不是「等句柄 `F8000370`」——`handle=F8000370` 来自
  冻结线程的 r31 读数；**真正永不返回的等待是 `0x833165A0` 这个
  客机内存地址**。

**因果链（最终版，已闭合）**：
`busy=0` 生产者闸门通 ⇒ 但 `sub_82A74820` 的 `KeSetEvent(0x833165A0)`
从未发生 ⇒ 客机在 `0x833165A0` 上无限等待（`timeout=-1`）⇒
drainer 永不消费 ⇒ 环形缓冲里 `job=2 (wake F8000378)` 156 次心跳原封不动 ⇒
主线程空转、句柄停在 seq=223、零释放 ⇒ **永不出帧**。

**下一刀**：查 `sub_82A74820` 为什么没被走到——是调用方没跑，
还是它的 `KeSetEvent` 走了别的分支。

### 8. 客机在忙，但忙在完全不同的地方：作业队列整段是冷的

**客机 import 的真实调用只有 5 条**（`noisy` 轮，全部来自主线程 `thread_seq=1`）：

```
KeSetEvent   guest=0x83296940 lr=0x82a7a368
KeResetEvent guest=0x83296940 lr=0x82a7a8c4
KeSetEvent   guest=0x83296930 lr=0x82a7a128
KeSetEvent   guest=0x83296940 lr=0x82a7a3d4
KeResetEvent guest=0x83296940 lr=0x82a7a150
```

`KeSetEvent` 共 243 次中 **240 次 `origin=host-internal`、3 次 `origin=guest-import`**。
⇒ 客机自己只调了 3 次。

**决定性的不对称——客机等的和客机发的是两个不同的地址：**

| 地址 | 位置 | 客机等它 | 客机 signal 它 |
|---|---|---|---|
| `0x83296930` / `0x83296940` | XEX 映像内（静态内核对象） | ✅ | ✅ |
| **`0x833165A0`** | 作业队列 `base+16` | ✅ | ❌ **0 次** |

**作业队列整段是冷的（两个独立量，都带阳性对照）：**

```
CALL-CENSUS all_indirect=70403        ← 阳性对照：计数器活着，记了 7 万次间接调用
  82A74820  hits=0   dispatch primitive (enqueue + KeSetEvent 0x833165A0)
  82A73840  hits=0   second KeSetEvent 0x833165A0 caller
  82A746F8  hits=0   drainer thread entry (waits on 0x833165A0)
  82A75328  hits=0   near-busy writer (materialises 0x833165B4)
  watched_total=0
GFX-BAND inband=0
  829FD808 / 829FD1D8 / 829EE7B8 / 82DCEC28  hits=0   ← 图形初始化四个全 0

PC-SAMPLE  entries=1073520 samples=1073520 stride=1 ring=1024
  滤掉 __savegprlr_*/__restgprlr_* 桩后，非桩采样 680/1024
  作业队列区段 sub_82A73*/82A74*/82A75* 命中 0
  实际热点：
    sub_82C002F0  53      sub_82A88F78  49
    sub_8240A9D8  42      sub_82411478  36      sub_824090B0  28
    sub_8240A2F0  27      sub_8240A7E8  27      ← 0x8240Axxx/0x8241xxxx 一簇共 160（24%）
    sub_82A6F590  16      sub_82A7C560  16
```

**⇒ 判决（比上一轮更硬）**：
- `GFX-BAND inband=0`，图形 bring-up 四个函数（`829FD808` / `829FD1D8` /
  `829EE7B8` / `82DCEC28`）**全部零命中** ⇒ **客机从来没走到图形初始化**。
  这与 deko3d 队列能否创建**完全无关**——队列那侧已经证明能建。
- 客机不是「卡在等 drainer」，而是**根本没走到作业队列这一层**。
  `0x833165A0` 上那个无限等待发生在更早的位置，作业队列代码从未被触及。
- 客机 24% 的时间在 `0x8240Axxx`–`0x8241xxxx` 一簇里，
  这才是当前真正的热点，需要单独判定它在干什么。

**下一次下刀的方向变了**：不再是「drainer 为什么不消费」，
而是 **「客机为什么在走到作业队列之前就停下了 / 卡在 0x833165A0 上」**。
`0x833165A0` 是 `base+16`，而 `base=0x83316590` 由
`sub_82A74820`（`r31 = 0x83310000 + 0x26000`）算出——
**但 `sub_82A74820` 本身零命中，所以那个 `base` 是宿主侧探针推导出来的，
不是客机算出来的。** 这是下一处必须核实的假设。

### 9. 【根因】「不出帧」= 客机调进了没有编译体的函数，而缺口只占 XEX 的两个 64 KiB 区段

**先撤回我自己在第 8 节的过度解读**：那一节说客机「停在 `0x833165A0` 的无限等待上」，
**不成立**——trace 显示那次 `KeWaitForSingleObject` 之后主线程继续执行，
后面还发了 5 条 import。第 8 节末尾那个「作业队列是冷的」观察是对的，
但对它的解释错了。

**决定性的两个量（300 秒轮 `long300-20261006-20261006-144107`）：**

```
PC-SAMPLE entries   734 → 752 → 770 → … → 1073520 → 1073520 → 1073520   ← 冻结
all_indirect        7   → 7   → …    → 70403   → 70403   → 70403      ← 冻结
```

计数器是 `std::atomic<std::uint32_t>`（上限 42 亿），**没有饱和**。
⇒ **客机在 300 秒内跑完 1,073,520 次函数进入后，彻底停止执行任何重编译函数**，
而宿主心跳照常继续 227 次。这就是「不出帧」的一句话版本。

**PC 环是 1024 槽环形缓冲，`i=1023` 就是它停止前最后一条：**

```
i=1020 fn=sub_8240A2F0
i=1021 fn=sub_823F9478
i=1022 fn=sub_82CBCC58      ← 最后一个有名函数
i=1023 fn=__savegprlr_29    ← 落在某个函数的序言里，再没返回
```

`sub_82CBCC58`（`recomp.64.cpp`）的**第一条指令**就是：

```cpp
// mflr r12
ctx.r12.u64 = ctx.lr;
// bl 0x82a7de0c             ← 客机最后的执行动作
ctx.lr = 0x82CBCC60;
__savegprlr_29(ctx, base);
```

**⇒ 客机挂在对 `0x82A7DE0C` 的调用上。** 而 `0x82A7xxxx` 正是源码注释里
点名的 wild-pointer region（`Count()` 对高 16 位非 `0x82A7` 的目标直接 return，
所以这个区的间接调用**从来没被计数过**——这也是它一直隐身的原因）。

**全量普查（`eden-test/_scratch/missing-funcs-worklist.py` → `missing-funcs.tsv`）：**

| | |
|---|---|
| `DEFINE_REX_FUNC` 总数 | **76,502** |
| `bl` 调用目标（distinct） | **39,862** |
| **没有编译体的目标** | **383（0.96%）** |
| 受影响的调用点总数 | **30,665** |

```
region 0x831E0000..0x831EFFFF   299 targets    5,769 sites
region 0x82A70000..0x82A7FFFF    84 targets   24,896 sites
```

**383 个缺失函数只落在两个连续的 64 KiB 区段里**——这不是随机遗漏，
是重编译的选择逻辑**整段跳过了 XEX 里的这两块**。

**排名第一位的就是客机撞上的那个：**
```
0x82A7DE0C   7522 处调用   ← 客机就死在这里
0x82A7DE08   5360
0x82A7DE04   2823
0x831ECE7C   2210
0x831ECE6C   2063
```

**测量方法上的一个自纠**：第一版正则用 `b[a-z]{1,3}`，把 `beq`/`blt`/`ba`
跳**函数内标签**（如 `sub_82C002F0` 的 `// blt cr6,0x82c00304`）也算成调用，
报出「69,588 个缺失」，完全是这个测量自身的 bug。**只有 `bl` 是跨函数调用。**
修正后是 383。

**⇒ 根因判决**：
端口在函数层面已完成 99.0%（39,862 个调用目标里 383 个无实现），
**但客机启动路径必然经过 `0x82A7DE0C`，那里没有代码可执行**。
内存、deko3d 队列、作业队列、drainer——全部与根因无关。

**下一步（有界且可执行）**：重编译这 383 个函数，优先 `0x82A7DE0C`。
清单在 `eden-test/_scratch/missing-funcs.tsv`（含每个目标的调用者）。
需要先查明重编译选择逻辑为什么跳过 `0x82A7xxxx` 与 `0x831Exxxx` 这两段。

### 10. 缺口的真实形状：两个 ~6 KiB 的**数据表**，不是 383 个散落的函数

第 9 节把两个缺口写成「两个连续的 64 KiB 区段」——**那个说法是错的，是按
64 KiB 对齐的桶统计出来的假象。** 精确范围是：

```
region 0x82A7xxxx  84 targets  实际范围 0x82A7DDD0..0x82A7F6EC  跨度 6428 B (6.28 KiB)
region 0x831Exxxx 299 targets  实际范围 0x831ECE0C..0x831EE5EC  跨度 6112 B (5.97 KiB)
```

**地址间距结构（这是决定性证据）：**

```
0x82A7xxxx   间距全部是 4 的倍数：4 字节 x43、8 字节 x26、16 字节 x4 …
             前 16 个地址完全连续：
               DDD0 DDD4 DDD8 DDDC DDE0 DDE4 DDE8 DDEC
               DDF0 DDF4 DDF8 DDFC DE00 DE04 DE08 DE0C
0x831Exxxx   299 个间隔中 276 个恰好 16 字节，平均间距 20.5 B
             CE0C CE1C CE2C CE3C CE4C CE5C CE6C CE7C CE8C CE9C …
```

**100% 的间隔都是 4 的倍数，且是完美等差数列。**
**这是数据表的形状，不是函数体的形状。**

**⇒ 判决（比第 9 节更精确）**
客机执行的是 `bl 0x82A7DE0C`，而 `0x82A7DDD0..0x82A7DE0C` 是**一张 4 字节步长的
函数指针表**。ReXGlue 扫描到这一段时判定它是 **embedded data**
（SDK 默认 `data_region_threshold = 16`：「连续 16 条非法指令即标记为内嵌数据」，
`max_jump_extension = 65536`），于是**没有为表内的条目生成任何函数体**——
这是正确行为，问题是客机的 `bl` 真的跳进了表里。

**高概率机制（PROBABLE，未证伪）**：这些 `bl` 是**被误解码的间接调用**。
原指令应是 `lwz`（从表里取指针）+ `blr`，ReXGlue 在这些调用点没有套用
跳转表，就把它当成直接 `bl <表项地址>` 发射了出来。`config/rexglue/analysis/main-xex.toml`
里没有任何 `0x82A7` / `0x831E` 的手工覆盖，确认排除项不来自本项目配置。

**修法方向（SDK 文档已给的两条路）**：
1. `[analysis] data_region_threshold` 调大 / `max_jump_extension` 调整，让扫描器
   不要把这 ~6 KiB 判成 data；
2. `[functions]` 段用手工覆盖强制声明边界
   （`0x82A7DDD0 = { size = 0x1A40 }` 之类），README 明确支持
   `name` / `size` / `end` / `parent` 四个字段。

**旁证**：`codegen.log` 里 `Function 0x8241A370 is 2535568 bytes, exceeds
max_file_size_bytes (1048576)` —— 另一个「太大写不出去」的函数，
`0x8241A370` 正好落在之前观测到的 24% 热点簇里。同一类边界问题的另一个面。
另：`Codegen summary: 0 written, 615 unchanged` ⇒ 生成树是旧产物，
补完函数后需要重跑 codegen 才生效。

### 11. 【重大更正 + 真正的死因】不是「缺函数」，是客机拿到 NULL 后陷入无界内存扫描

**本节作废第 9、10 两节的核心结论。** 更正链条如下，这也是本项目里
「测量判据自身出错」的第三例（前两例：`s.addr = *p`、单 TU 漏传宏）。

**（1）第 10 节的「数据表」推断是错的，且依据本身是恒真的。**
我说「100% 的间距是 4 的倍数 ⇒ 是数据表」。**PPC 指令本来就 4 字节对齐，
任何一组客机代码地址都满足这一条**——它不携带任何信息。
真正有信息量的只有「0x831E 簇 276/299 个间隔恰为 16 字节」这一条。

**（2）第 9 节的「383 个函数没有编译体」是纯误报。**
`missing-funcs.py:60-65` 把每个 `bl` 目标一律映射成 `sub_<地址>` 再查
`DEFINE_REX_FUNC` 集合。凡是**绑定符号名不是 `sub_<addr>`** 的目标都会误判。
权威派发表 `pinyon_shift_register.cpp`（20.9 MB）里这 383 个**全部有实现**：

```
registrar->SetFunction(0x82A7DE04, __savegprlr_27);
registrar->SetFunction(0x82A7DE08, __savegprlr_28);
registrar->SetFunction(0x82A7DE0C, __savegprlr_29);      ← 客机的死点
```
- 299 个（全部 0x831Exxxx）→ `__imp__RtlEnterCriticalSection` 等 XDK/kernel thunk
- 84 个（全部 0x82A7xxxx）→ `__savegprlr_29` / `__savefpr_15` / `__savevmx_124` 等 CRT 桩
- **`sub_*` 一个都没有**
且这些符号都有 `DEFINE_REX_FUNC`（如 `__savegprlr_29` 在 `recomp.72.cpp:18928`，
只有 5 条指令就 `blr`）。**`0x82A7DE0C` 就是 `__savegprlr_29` 本身。**

**（3）`missing-funcs.tsv` 这份工作表作废**，不要照它施工。

**（4）工具陷阱（务必记住）**：
**ripgrep 在目录级搜索会静默跳过那 236 个 ~1.1 MB 的 `pinyon_shift_recomp.*.cpp`。**
我据此得出「`DEFINE_REX_FUNC(sub_82A7DE0C)` = 0」的错误结论，并把它当成重大发现。
必须用 `.NET [System.IO.File]::ReadLines()` 逐文件全量扫才能拿到真值
（`DEFINE_REX_FUNC` 实际 76,502 个，与 census 吻合）。

---

**【真正的死因】** 客机拿到一个 NULL 基址，掉进无界正向扫描：

```
[t= 43.466873] Unmapped Read8 @ 0x0000000000000001
[t= 43.468448] Unmapped Read8 @ 0x0000000000000002
[t= 43.470225] Unmapped Read8 @ 0x0000000000000003
   … 每秒约 3 次，一直持续到
[t=300.290296] Unmapped Read8 @ 0x0000000000000010   ← 整轮结束
```

**从地址 1 开始、每次 +1、逐字节、无限进行，扫了 257 秒。**
这是 `for (p = base; *p; p++)` 而 `base == 0` 的形状——
**对一个 NULL 指针做 NUL 终止字符串/数组遍历。**

**时间线完全自洽：**

| 时刻 | 事件 |
|---|---|
| 0 – ~40 s | 客机正常初始化，执行 1,073,520 次函数进入、70,403 次间接调用 |
| 第 26/227 个采样段 | `PC-SAMPLE entries` **停止增长**（1,073,520 冻结） |
| t=43.47 s | 开始从地址 1 逐字节上扫，**此后永不停止** |
| t=43 – 300 s | 宿主 217 个 `alive` 心跳照常，客机零进展 |

**为什么函数入口级 PC 环看不见它**：扫描循环体不调用任何新函数，
所以既不增加 `entries` 也不增加 `all_indirect`。
**「计数器冻结」在这里不是仪表故障，而是「客机不再进入新函数」的真实读数。**

**`sub_82CBCC58`（客机最后进入的有名函数）不是元凶**：
它是顶点/图元处理（`lhz` 读 r6 结构的 u16 字段、`mulli 40` 40 字节步长、
`sth` 写回 r6、`divwu`），且在 `__savegprlr_29` 返回后继续正常往下执行。
扫描是 Read8（字节），而它做的是 Read16。

**⇒ 修的目标变得很具体**：**找出在 t≈40 s 时把一个 NULL 指针交给客机的那一处。**
现在需要的探针是**访存级**的（`REX_LOAD_*` / `REX_STORE_*` 的地址与发起函数），
而不是函数入口环——入口环结构上就看不见循环体内的死。

**清理**：`eden-test/_scratch/missing-funcs.tsv` 与
`missing-funcs.py` 应删除或标注作废，避免下一次有人照它施工。

### 12. 【再次更正】客机其实**走到了**作业队列——我从 3 个函数推广到整个区段是错的

第 8 节写「作业队列整段（`0x82A73/74/75xxx`）在 70,403 次间接调用和
1,024 个 PC 采样里命中 0 ⇒ 客机根本还没走到作业队列这一层」。

**崩溃日志的线程现场直接反驳了它。** `long300` 轮最后一次心跳
（227 段中的最后一段）：

```
F-handle=F8000440  guest=3006D018  run lr=82A74744  r30=83316594  r31=00000000
F-handle=F800043C  guest=30065018  run lr=82A7A388  r30=00000000  r31=833165F8
F-handle=F8000420  guest=30057018  run lr=82CBCC60  r30=832E9104  r31=00000000
    STACK: 8240A9BC 824496C4 824114BC 824092CC 8240A91C 82C7CD94 82DE7360 …
F-handle=F80003FC  guest=30041018  run lr=82465EF8  r31=F80003F8
    STACK: 82C010E4 82C07088 82A7C8E0 82C07068 82A7D44C
F-handle=F80003E4  guest=30032018  run lr=82465EF8  r31=F8000404
```

三个事实：

1. **`lr=82A74744` 就在 `0x82A74xxx` 区段内**——那个我说「整段是冷的」的区段
   **正在执行**。`r30=83316594` 正是作业队列的自旋锁地址
   （`STUCK-STRUCT 83316594` 在更早的轮次里出现过同一个地址）。
   ⇒ **客机走到了作业队列，并且它在 `0x82A7xxxx` 里也活着**
   （`82A7A388`、`82A7C8E0`、`82A7D44C` 三个返回地址都在栈上）。
2. **客机建出了 5 个活线程**（对比 `ptrfix` 60 秒轮只有 2 个）。
   `F8000420` 停在 `lr=82CBCC60`——正是 `sub_82CBCC58` 里
   `__savegprlr_29` 返回后的那个 `loc_82CBCC60`，与 PC 环
   `i=1022 fn=sub_82CBCC58` 完全对上。
3. **两个线程的 `r31=0x00000000`**（`F8000440` / `F8000420`）。

**⇒ 我的错在于：从「3 个函数 hits=0」推广成「整个区段是冷的」。**
`82A74820` / `82A746F8` / `82A75328` 三个函数零命中是**真的**，
但它们不能代表整个 `0x82A7xxxx` 区段没被执行。
**这与「阴性结果不能外推」是同一族错误，我今天已经犯第三次了。**

**同时说明第 8/9 节基于 60 秒轮的「客机还没走到那一层」也作废**：
300 秒轮里客机走得更远（建出 worker 线程、进入作业队列）。
时间预算本身就是变量。

**仍然成立的核心事实**（来自 Eden 的访存错误，独立于上述任何推断）：
```
[t= 43.466873] Unmapped Read8 @ 0x1
[t= 43.468448] Unmapped Read8 @ 0x2 …  每秒约 3 次
[t=300.290296] Unmapped Read8 @ 0x10   ← 整轮结束仍在扫
```
**从地址 1 逐字节 +1 无界扫描 257 秒。** 而这份线程现场是在此之后拍的，
所以**做这个扫描的是上面 5 个线程中的某一个**——下一步就是分辨是哪一个
（需要在 `Unmapped Read8 @ 0x1` 首次出现时记录发起线程与 PC，
现有 THREADS 心跳是 227 拍的整体快照，不含访存级归因）。

### 13. 探针已就位：`FH1_SWEEP` 加低地址窗口 + `REX_LOAD_U8` 挂钩

**为什么只需要两行。** PCH 里 `pinyon_shift_pch.h:85-93` 的注释表明
**上一条 lane 已经找到并插桩了同一类现象**：

> "a 300 s run performs ~110,000 unmapped reads, a strict +4 forward sweep
> starting at guest **0x30024000** and climbing with no observed end (61,443 reads
> at 228/s and 19,526 at 225/s in two independent runs, same rate)."

且基础设施全在：`fh1_sweep_probe()` 已经在记 `(addr, fn)`，
`g_cur_guest_fn` 是 **`thread_local`**（`fh1_switch_main_extdata.cpp:505`），
由 `DEFINE_REX_FUNC`（`pinyon_shift_pch.h:188` 的 `FH1_PC_SAMPLE(#name, base)`）
在函数入口设置。**「哪个函数在扫」这件事本来就能回答，只是门没开。**

**我一度加了一个多余的 `fh1_note_entry` 挂钩**（以为序言里没有函数名），
核对 `pinyon_shift_pch.h:188` 后确认重复，已撤回。序言热路径上多一次
`thread_local` 写入是纯浪费。

**真正的两处改动（`pinyon_shift_pch.h`）：**

1. `FH1_SWEEP` 的门加一条**低地址分支**（独立的 `||` 臂，
   不是把第一个窗口放宽——注释里记着放宽会让「已提交区的常规读」
   在扫描开始前就把 64 条环形预算花光）：
```c
#define FH1_SWEEP(x)                                                          \
  (((static_cast<std::uint32_t>(x) - 0x30024000u) < 0x0005C000u) ||           \
   (static_cast<std::uint32_t>(x) < 0x00010000u)                              \
       ? fh1_sweep_probe(static_cast<std::uint32_t>(x))                       \
       : static_cast<void>(0))
```
2. `REX_LOAD_U8` 挂上同一个钩子：
```c
#define REX_LOAD_U8(x) (FH1_SWEEP(x), *(volatile u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
```
   **只挂 U32 不够**——NULL 走的是**字节**扫描（Eden 记的是 `Unmapped Read8`），
   原来的钩子在 `REX_LOAD_U32` 上，结构上看不见它。

**低地址不是移动靶。** 注释里「固定窗口抓不住移动目标」的正确，
但这次的目标固定在 `0x00000000-0x0000FFFF`
（t=43.466873s 从 `0x1` 开始，每 ~3 ms +1，直到 t=300.29），
用一个窄门就能稳定抓住。

**代价与已验证的部分**：改 PCH ⇒ 236 个 guest TU 必须全部重建
（`build-all-aarch64.sh` 的 `compile_one()` 每次都无条件重跑编译器，
并用「`.o` 必须比 `.cpp` 新」三连断言校验，所以跑一次就是真全量重建，
不是那个曾经「报了 234 ok 却把 .o 写到容器根目录」的空转）。
已核对：PCH 预处理配平（`#if=11 == #endif=11`）、
`fh1_note_entry` 残留 0 处、两处改动在位。

**这一跑要回答的问题**：低地址环形里 `SWEEP seq=N fn=... addr=...` 的
`fn=` 是哪一个函数。有了函数名，才能去查是谁把 NULL 交给它。

### 14. 低地址探针第一轮**抓错了目标**——这正是 PCH 注释预言的失败

**改动（PCH，两处）已按第 13 节落地并验证进包**：
- `FH1_SWEEP` 加低地址臂（`x < 0x10000`）
- `REX_LOAD_U8` 挂上 `FH1_SWEEP`

**代价与验收**：
- 236 个 guest TU 全量重建（`build-all-aarch64.sh`，`compile_one()` 每次无条件重编，
  不会像它自己注释里记的那个空转）。三连断言自查：
  `233/233 非空`、`0 个 .err 含 error:`、`0 个过期对象`。最新对象 15:35:59。
- 宿主链接 `backend build rc=0` / `link rc=0` / 31 TU 全新 / 233 对象全带钩子。
- **NRO 从 127,930,424 B 涨到 132,943,928 B，+5,013,504 B** ——
  这正是加到每个 `REX_LOAD_U8` 上的 `FH1_SWEEP` 调用 × 76,502 个函数，
  证明 U8 钩子**真的进了客机代码**，而不只是宿主侧。

**第一轮结果（`lowaddr-20261006-20261006-160335`）——抓错了：**
```
SWEEP seq=1  fn=sub_82441690 addr=30039100
SWEEP seq=2  fn=sub_82441690 addr=30032164
SWEEP seq=3  fn=sub_82453098 addr=30039150
...
SWEEP seq=16 fn=sub_8240A2F0 addr=3003910C
```

**64 条环形预算在 NULL 扫描开始（t=43.5 s）之前，就被 `0x30024xxx` 窗口的
常规堆读花光了。** 一个 `SWEEP-LOW` 都没有。

**这正是 PCH 注释里早就写下的失败模式**：
> "The old wide window also caught 5 ordinary reads in the COMMITTED region
> … against a 64-entry budget those are spent before the sweep begins."

**我加了第二条臂，却没给它独立预算**——于是第一个臂照旧吃预算，
第二臂形同虚设。**加窗口不等于加观测能力。**

**修法（宿主侧，1 个 TU，不需重编 236 个 guest）**：
- `kLowAddrCeiling = 0x10000`；低地址走**自己的计数器 + 自己的 64 槽环形**，
  与 `g_sweep_hits` / `g_sweep_ring` 完全分离
- 热路径形状不变：一次 relaxed load + 一次比较，无原子写、无 I/O
- 报告新增 `SWEEP-LOW total=` 与 `SWEEP-LOW seq= fn= addr=`，
  **与堆窗口分开打印**——因为「扫描从没触发」和「扫描触发了且我知道是哪个函数」
  这两个答案在混在一起时长得一样

**单 TU 验证（带负控）**：
负控在 `nc-sweeplow-tmp.cpp:577:86: error: no match for 'operator+'` 正确失败，
正控 `REAL FILE rc=0`。

**这一轮要回答的问题**：`SWEEP-LOW` 里 `fn=` 是哪一个函数。
有了函数名才能去查是谁把 NULL 交给它。

### 15. 【第三次更正】「NULL 扫描是客机的死因」也不成立——它是宿主侧读的

第 11 节的判决是「客机拿到 NULL 后陷入无界扫描」。**探针装上后，这个判决被自己的数据推翻了。**

**探针这一轮抓到的（`sweeplow-20261006-20261006-163911`）：**
```
SWEEP-LOW total=0 ring=64      （前 16 拍）
SWEEP-LOW total=2 ring=64      （之后每拍）
SWEEP-LOW seq=1 fn=__savegprlr_25 addr=00000000
SWEEP-LOW seq=2 fn=__savegprlr_25 addr=00000004
```

**整个 120 秒只有 2 次低地址读**（0x0 与 0x4，4 字节步长，来自一个 CRT 存寄存器桩）。
而 Eden 记的是从 `0x1` 开始、每 1.6 ms +1、持续 257 秒的连续字节读。
**两者对不上。**

**再加上 PCH 里 2026-10-05 就写下的那条实测记录**：
> "with BOTH macros instrumented the probe still reported hits=0 while the guest was
> demonstrably reading inside the window. **The reads come from neither macro.**
> Keeping it cost 2.1 MB of NRO for nothing, so it was removed."

⇒ **那个扫读既不走 `REX_LOAD_U8`，也不走 `REX_MM_LOAD_U8`，连上一条 lane 已经试过的两个 U32 宏也不是。**
**它是宿主侧发起的读**——某段代码经 Eden 的 `Memory` 模型按客机地址读，从 0 往上走。

**日志里的 +1 是抽样，不是真实步长。** Eden 的 `log_filter` 默认是
`*:Info,HW.Memory:Critical`，只有关键级的内存事件落盘；
从 `0x1` 到 `0x10` 走了 257 秒，真实步进比日志密得多
（PCH 注释记的上一次同类扫读是 **228 次/秒**）。

**也排除了我自己的探针**：`fh1_guest_gap` 扫的是
`FH1_GUEST_GAP_LO..HI`、`a += 4096`（`fh1_guest_gap_probe.cpp:245`），
那是 `0x3002xxxx` 区段，步长 4096，不是 `0x1`、不是 +1。

**⇒ 作废第 11 节的「根因」判决。** 仍然成立的事实只有：
- 客机在 ~40 s 内完成 1,073,520 次函数进入、70,403 次间接调用、**建出 5 个线程**
- 从 t=43.47 s 起有一个**宿主侧**的读者在按客机地址从 0 往上逐字节读，持续到轮次结束
- `PC-SAMPLE entries` / `all_indirect` 在第 26/227 拍停止增长
- 图形 bring-up 四个函数（`829FD808`/`829FD1D8`/`829EE7B8`/`82DCEC28`）全程 0 命中

**「客机为什么停在那里」这个问题目前仍然没有答案**，
而且现在多了一条明确的负结论：**别再往 `REX_LOAD_*` / `REX_MM_LOAD_*` 上加探针了，
那条路已经被实测走死。**

**下一步该往哪查**：那个宿主侧读者是谁。
`Unmapped Read` 来自 Eden 的 `core/memory.cpp:624`，调用方是
rexglue 的 `Memory`（`xmemory.cpp:267` 的 `AccessViolationCallback` 与
`mmio_handler.cpp:382`），**不是**重编译客机的宏。
⇒ 需要在**宿主侧**沿 `Memory::Read*` 反查调用方，
而不是继续在重编译客机的访存宏上加窗口。

### 16. 【可复现的最终定位】客机确定性地停在 `sub_82CBCC58` 内部的 `loc_82CBCC60`

**先划清责任范围。** 上一节那条「+1 低地址扫读」经查**不可复现**：

| 运行 | 低地址 Read8 | 全部 Unmapped |
|---|---|---|
| `hotglobal-004346`（00:43，**我改任何东西之前**） | **0** | 37,751 |
| `hotglobal-112653`（11:26，改动前） | **0** | 40,474 |
| `long300`（14:41） | 6,720 | 15,443 |
| `sweeplow`（16:39，探针最全） | **0** | 3,832 |

**五轮里只出现一轮**，且不出现于改动前的四轮 ⇒ 那是 `long300` 的孤例，
**不是客机行为**。第 15 节已经作废，第 11 节更早的「根因」判决随之作废。
（`all Unmapped` 本身在 3.8k–40k 间大幅浮动，印证日志是抽样。）

---

**但「客机停止」这件事是确定的，而且完全可复现：**

| 运行 | 采样段数 | 末值 entries | 冻结段数 | 末值 all_indirect |
|---|---|---|---|---|
| `hotglobal-112653`（旧构建，60 s） | 85 | 574,038 | 0 | — |
| `long300`（300 s） | 227 | **1,073,520** | 201 | **70,403** |
| `sweeplow`（120 s） | 85 | **1,073,520** | 68 | **70,403** |

**两轮独立运行停在完全相同的 `entries=1,073,520` 与 `all_indirect=70,403`。**
⇒ **客机是确定性的，每次都停在同一个指令。**（旧构建 60 s 轮只到 574,038
且 0 冻结——那一轮是超时结束的，还没走到停止点，不是另一种行为。）

**停止点由两个独立仪器互相印证：**

```
仪器一（PC 环，函数入口级）
  i=1018 fn=sub_82449608
  i=1019 fn=__savegprlr_25
  i=1020 fn=sub_8240A2F0
  i=1021 fn=sub_823F9478
  i=1022 fn=sub_82CBCC58     ← 最后一个有名函数
  i=1023 fn=__savegprlr_29   ← 末条采样

仪器二（线程快照，寄存器级）
  F-handle=F8000420  guest=30057018  run lr=82CBCC60
      STACK: 8240A9BC 824496C4 824114BC 824092CC …
```

`0x82CBCC60` 正是 `sub_82CBCC58` 里那条 `bl 0x82A7DE0C` 之后的 `loc_82CBCC60`
（`recomp.64.cpp`）：

```cpp
DEFINE_REX_FUNC(sub_82CBCC58) {
    // mflr r12
    ctx.r12.u64 = ctx.lr;
    // bl 0x82A7de0c
    ctx.lr = 0x82CBCC60;
    __savegprlr_29(ctx, base);
loc_82CBCC60:
    // stwu r1,-112(r1)
    // lhz r11,4(r6)        ← 返回后第一条访存，用 r6
    // lis r9,-31926
    // lhz r7,6(r6)   / sth r4,6(r6)   / sth r9,4(r6)   / lwz r10,40(r10) / divwu
```

`0x82A7DE0C` 就是 `__savegprlr_29`（`pinyon_shift_register.cpp:274050`
`SetFunction(0x82A7DE0C, __savegprlr_29)`），而它只有 5 条指令就 `blr`：

```cpp
DEFINE_REX_FUNC(__savegprlr_29) {      // recomp.72.cpp:18928
    REX_FUNC_PROLOGUE();
    ctx.dispatch_address = 0;
    REX_STORE_U64(ctx.r1.u32 + -32, ctx.r29.u64);
    REX_STORE_U64(ctx.r1.u32 + -24, ctx.r30.u64);
    REX_STORE_U64(ctx.r1.u32 + -16, ctx.r31.u64);
    REX_STORE_U32(ctx.r1.u32 +  -8, ctx.r12.u32);
    // blr
    return;
}
```

**⇒ 它不可能「卡在桩里」。** 桩 5 条指令就返回。
**客机是在它返回之后停在 `sub_82CBCC58` 内部的 `loc_82CBCC60` 之后的某处**
——在那里它不再调用任何新的重编译函数（所以 `entries` 与 `all_indirect`
同时冻结），也就不再能被**函数入口级**的 PC 环看见。

**`sub_82CBCC58` 的画像**：40 字节步长的结构体遍历
（`lhz` 读 u16 字段、`mulli r8,r8,40`、`sth` 写回 `r6`、末尾 `divwu`），
第一处访存就是 `REX_LOAD_U16(ctx.r6.u32 + 4)`。**`r6` 是首要嫌疑。**

**仍然成立的事实**：
- 客机 ~40 s 内完成 1,073,520 次函数进入、70,403 次间接调用、**建出 5 个线程**
- 走到了作业队列（`lr=82A74744`、`r30=83316594` 即队列自旋锁）
- 图形 bring-up 四个函数全程 **0 命中**
- **确定性停在 `sub_82CBCC58` 内**，两轮逐字节一致

**下一刀**：要么在 `sub_82CBCC58` 内部加探针（`r6` 的值 + 它访问的每个地址），
要么在宿主侧查 `r6` 是怎么来的——它来自调用方，
而调用方的寄存器在崩溃日志的 `STACK` 行里有回溯地址可追。
**函数入口级探针在这个问题上已经用尽了，必须换成函数内/寄存器级。**

### 17. 换仪器：`sub_82CBCC58` 寄存器级探针已就位

函数入口级探针在这个问题上**已经用尽**（它在循环体内看不见任何东西）。
改成函数内/寄存器级——只改**两个 TU**：

**guest 侧（`pinyon_shift_recomp.64.cpp`，1 个 TU）**，在 `bl 0x82A7DE0C` 的
**前后各插一次**：

```cpp
#if FH1_CALL_CENSUS
extern "C" void fh1_cbcc58_probe(std::uint32_t stage, std::uint32_t r1,
                                 std::uint32_t r3, std::uint32_t r4,
                                 std::uint32_t r6, std::uint32_t r7,
                                 std::uint32_t r8, std::uint32_t r11,
                                 std::uint32_t lr);
    // stage 0 = 调用前
    // stage 1 = loc_82CBCC60（返回后第一条访存之前）
#endif
```

**宿主侧（`fh1_switch_main_extdata.cpp`）**：`fh1_cbcc58_probe` + 32 槽环形 +
心跳打印 `CBCC58 seq= stage= r1= r3= r4= r6= r7= r8= r11= lr=`。
门控照旧把热路径成本压成一次比较：**前 32 次全记，之后每 4096 次记一次**
（客机若卡在这个函数的紧循环里，32 条已经够看了）。

**`r6` 是首要嫌疑**：返回后第一条就是 `lhz r11,4(r6)`，而整个函数
（`lhz` 读 u16 字段 / `mulli r8,r8,40` / `sth` 写回 `r6` / 末尾 `divwu`）
是一次 **40 字节步长的结构体遍历**。

---

**验证过程里我自己栽了三次，值得记：**

1. **负控的 sed 是空操作。** 我按「调用点」的文本去破坏，而
   `fh1_cbcc58_probe(0u, ctx.r1.u32, …` 在 **guest** 文件里，host 文件里没有。
   副本与原文件相同 → 编译通过 → 我的脚本正确地判成
   `NEGATIVE CONTROL INVALID` 并退 22。
   **⇒ 脚本现在先 `cmp -s` 断言 sed 真的改了东西**，否则直接判负控无效。
   *（这也是为什么「负控失败」和「负控无效」必须分开报。）*
2. **手搓 guest 的 `-I` 列表连栽两次**：`rc=127`（PATH 里没编译器）、
   `rc=1`（缺 `fmt/format.h`）。改成从真实脚本里抽 `INC` 后仍然缺 `rex/ppc.h`。
   **⇒ 停止重造，直接跑 `build-all-aarch64.sh`。** 真实构建脚本**就是**
   guest 侧的检查；重造它的 flag 永远比跑它差。验证脚本已砍回只做宿主负控。
3. **宿主侧最终验证通过**：负控在 `nc-cbcc58-tmp.cpp:641:38:
   error: expected primary-expression before ')' token` **正确失败**，
   正控 `HOST REAL rc=0`。

---

**这一跑要回答的问题**：`CBCC58` 环里 `stage=0`（调用前）与 `stage=1`（返回后）
的 `r1` / `r6` / `lr` 是什么值，以及两次调用之间发生了什么。
拿到它才知道「客机为什么停在这里」——前面六轮都停在这一步之前，
因为量错了东西或者量错了层级。
### 18. 【寄存器级读数到手】`sub_82CBCC58` 完全正常——卡点不在这条 `bl` 上

`cbcc58-20261006-20261006-180256`（首轮寄存器探针，`ptr=00000000` 门控已修、
guest 233 TU 全量重建 + 宿主链接全绿、NRO 132,943,928 B，探针格式串已验在包里）：

```
CBCC58 seq=9  stage=0 r1=7001F450 r3=832DF2E8 r4=2E004000 r6=834879A8
             r7=00000001 r8=00000030 r11=00000001 lr=82449688
CBCC58 seq=10 stage=1 r1=7001F450 r3=832DF2E8 r4=2E004000 r6=834879A8
             r7=00000001 r8=00000030 r11=00000001 lr=82CBCC60
   …（seq 11-32 同样成对）
```

**三个事实，每一个都否掉一个假设：**

1. **每一个 `stage=0` 后面都紧跟一个 `stage=1`，寄存器除 `lr` 外完全相同。**
   ⇒ `bl 0x82A7DE0C` → `__savegprlr_29` → **每一次都干净返回**到 `0x82CBCC60`。
   **那条 `bl` 不是卡点**，`__savegprlr_29` 从来没有卡住过。
2. **`r6` 完全正常**：`0x834879A8` / `0x8348799C` / `0x83487990`，
   全在 XEX 映像 `0x82000000..0x83620000` 内。**不是 NULL，不是野指针。**
   第一条嫌疑（`lhz r11,4(r6)` 的 `r6`）排除。
3. **`r8 = 0x30 / 0x24 / 0x18`** 正是 `mulli r8,r8,40` 的产物（48 / 36 / 24
   = 12 / 9 / 6 个 40 字节元素）⇒ 这个函数在**正常遍历一个 40 字节步长的数组**，
   被调用了无数次（紧循环）。

**⇒ `sub_82CBCC58` 不是客机停止的地方。** 它只是恰好是「最后一个有名函数」，
于是被我当成了凶手——**又一次把「最后一个出现的」读成「出问题的」。**

---

**这一轮真正的教训：我记的是窗口的「开头」，而要看的是「结尾」。**

环形探针的门控是「前 32 次全记，之后每 4096 次记一次」
（理由写的是「客机若卡在紧循环里，32 条已经够看」）。
**但客机不是卡在这里，而是正常跑了很久才停**，
所以那 32 条全是**中段健康运行**的采样。门控选错了窗口。

**改为覆盖式环形**：每次调用都写（一次比较 + 一次存储，开销不变），
跑完之后环里留下的是**最后 32 次调用**——也就是 entry 1073520 附近的邻域。
`total=` 计数器同时回答「这个循环到底会不会终止」：
若收尾时还在涨，就是死循环。

**这个改动只在宿主 TU（`fh1_switch_main_extdata.cpp`），
guest 的调用点已经进包了，所以不需要再重编 233 个 guest TU。**

**顺带又一次负控生效**：改完后负控脚本的 sed 指向 `fh1_cbcc::kStride`——
那个常量正好被我删掉了，于是 sed 成了空操作、副本与原文件相同、编译通过。
脚本报 `NEGATIVE CONTROL INVALID` 并退 22，**而不是假装通过**。
（这已经是「负控自证」第二次救场：`cmp -s` 断言是这条防线本身。）
### 19. 【第一个可执行的具体地址】客机末尾反复等待 `0x40100618`，该事件永不被 signal

`lastwin-20261007-20261007-123225`（覆盖式环形版；宿主 `rc=0`、
`link rc=0`、31 TU 全新、233 对象全带钩子、NRO 132,943,928 B，
标题串 `CBCC58 … window=LAST %u calls` 已验在包里）。

## 一、`sub_82CBCC58` 完全正常，停止点再往前推一层

```
CBCC58 total=17886 ring=32 window=LAST 32 calls
seq=17885 stage=0  r6=834879B4 r7=00000400 r8=0000003C  lr=824496C4
seq=17886 stage=1  r6=834879B4 r7=00000400 r8=0000003C  lr=82CBCC60
```

1. **`total=17886` 有限** ⇒ 这个循环**会终止**，不是死循环。
2. **每次 `stage=0` 都有配对的 `stage=1`** ⇒ 函数每次正常跑完。
3. **最后一次调用与其余全不同**：`r3=832DF100`、`**r7=00000400`（1024，其余全 1）**、
   `r8=0000003C`、**`lr=824496C4`（其余全 `82449688`）**。

**`lr=824496C4` 落在 `sub_82449608` 里**（`recomp.82.cpp:381`
`case 0x824496C4: goto loc_824496C4;`）。于是链条是：

```
sub_82449608 @ 0x824496C4
  → sub_82CBCC58            （正常返回，见上）
  → loc_824496C4:  b 0x82449710
  → loc_82449710: 可能 bl 0x831ECE7C  __imp__RtlLeaveCriticalSection
  → REX_TAIL_CALL(__restgprlr_25)     ← 函数结束
```

## 二、真正停在哪：反复等一个永不被 signal 的对象

冻结前 `fh1_trace.log` 最后一批非心跳行，全部是 XOBJ 探针：

```
XOBJ PRE/POST host=0x40100618 type=1 signal=0x0 flink=0x52455800
                     blink=0xf80003b8 branch=reuse      ← 同一个对象，循环往复
   …
XOBJ PRE/POST host=0x40100618 … branch=reuse
XOBJ PRE/POST host=0x40100618 … branch=reuse      （末条）

紧邻其前：
XOBJ PRE  host=0x8348683c type=0 signal=0x1c0e00 flink=0x1b9f3f branch=enter
XOBJ POST host=0x8348683c type=0 signal=0x1c0e00 flink=0x52455800 blink=0xf8000468
            branch=create
```

**⇒ 客机的最后一个动作是对 guest VA `0x40100618` 的等待对象的反复等待，
`signal=0x0`，永远不会被唤醒。** 这就是「不出帧」的落点。

**`0x40100618` 与其它一切地址都不同族**：XEX 映像是 `0x82000000..0x83620000`，
作业队列在 `0x8331xxxx`，而它在 **0x40100618**（4 亿零 100 万）。
`REX_IS_MMIO_ADDR` 的门是 `0x7F000000..0x80000000`，不覆盖它。

**同时注意紧邻那一步的形状**：`0x8348683c` 是 `type=0`
（EventNotificationObject）且 **`signal=0x1c0e00`——它已经被 signal 过**，
但宿主因为 `flink=0x1b9f3f != kXObjSignature` 而判成「未初始化」，
**`branch=create` 造了一个全新的包装**。
这与第 15 节注意到的是同一类：`xobject.cpp` 用**客机自有字段里的魔数**
当「这个对象是不是我的」判据，客机数据一旦不撞魔数就被当成新对象。
本例里 signal 状态被 PRE/POST 都显示为 `0x1c0e00`（保住了），
所以**这一处还没有丢状态**——但它确实多造了一个壳，
多出来的 `handle:F8000468` 也不是客机原先持有的。

## 三、下一步

1. **`0x40100618` 是什么。** 它在 0x4 亿段，与 XEX、作业队列都不同族；
   要先确认它在宿主内存模型里被归成哪一类（view / heap / MMIO / 未映射），
   以及客机为什么要等一个 `signal` 恒为 0 的对象。
2. **`xobject.cpp:681` 的魔数判据要复核。** 用客机自有字段当「是不是我的」
   标记，在客机数据不撞魔数时会**重复造壳**。本例 signal 没丢，但
   「壳」与「客机持有的句柄」已经分家，值得单独查。

**这一节之前的所有「停在 X」都已被数据推翻；`0x40100618` 是第一个
有地址、有类型、有 signal 值、且两轮可复现的落点。**
### 20. 【综合】客机在客机虚拟堆里成批建事件，然后等其中一个，等一辈子

## 一、`0x40100618` 是什么（已确证）

`xmemory.cpp:77-79` 声明客机虚拟堆布局：

```
0x00000000 - 0x3FFFFFFF (1024mb) - virtual 4k pages
0x40000000 - 0x7FFFFFFF (1024mb) - virtual 64k pages    ← 0x40100618 落在这里
0x80000000 - 0x8BFFFFFF ( 192mb) - xex 64k pages
```

`xmemory.cpp:217-219`：
```cpp
heaps_.v40000000.Initialize(this, virtual_membase_, memory::HeapType::kGuestVirtual,
                            0x40000000, 0x40000000 - 0x01000000, 64 * 1024);
```

**⇒ `0x40100618` 是一个合法、已后备的客机虚拟堆对象，不是野地址、不是未映射。**
（它在客机代码里也**不是字面量**——精确扫完 236 个 TU，`40100618` 命中 **0** 次，
**它由运行时算出**。）

## 二、它属于一整批 Event

宿主句柄 `blink=0xf80003b8` ⇒ `F80003B8`，句柄普查：

```
ALLOC seq=233 handle=F80003A4 kind=Event(2) host=…28433000
ALLOC seq=234 handle=F80003A8 kind=Event(2) host=…284331A0
ALLOC seq=235 handle=F80003AC kind=Event(2) host=…28433340
ALLOC seq=236 handle=F80003B0 kind=Event(2) host=…284334E0
ALLOC seq=237 handle=F80003B4 kind=Event(2) host=…28433680
ALLOC seq=238 handle=F80003B8 kind=Event(2) host=…28433880   ← 0x40100618
ALLOC seq=239 handle=F80003BC kind=Event(2) host=…28433A20
```

**连续 7 个 Event，宿主对象间隔恰好 0x1A0（416 字节）。**
客机在客机虚拟堆里**成批**建事件对象，交给一个等待方。

## 三、判决

- 客机 import 的 `KeSetEvent` 全程只有 **3 次**，目标全是 `0x83296930`/`0x83296940`。
  **`0x40100618` 一次都没被 signal。**
- 客机末态是对它的反复等待（`fh1_trace.log` 末条全是它，`signal=0x0`）。
- `sub_82CBCC58` 正常跑完 17886 次后终止；`sub_82449608` 以
  `REX_TAIL_CALL(__restgprlr_25)` 收尾；两者都不是卡点。
- 作业队列区段 `0x82A74xxx` **确实在执行**（`lr=82A74744`、
  `r30=83316594` 即队列自旋锁），但三个被盯函数
  `82A74820` / `82A73840` / `82A746F8` 全 0 命中。

**⇒ 综合判决：客机建好一批事件并进入等待，但负责 signal 的那条路径从未跑通。**
这是本项目至今第一条**有地址、有类型、有分配序列、有 signal 值、两轮可复现**
的落点；在此之前的八个「停在 X」全部被数据推翻。

**还没有回答的**：这批事件是谁建的、交给谁、谁本该 signal 它。
`0x40100618` 的创建者要靠 `KeInitializeEvent` 的 import trace 或
`sub_82449608` 之后的调用者回溯才能钉死——
**这需要一轮带 import 调用者栈的探针，不是再猜一轮。**

## 四、待复核的机制（与本轮相邻的发现）

`xobject.cpp:681` 用客机自有字段 `wait_list_flink == kXObjSignature`
当「这个对象是不是我的」判据。客机数据不撞魔数时**会重复造壳**：
本轮 `0x8348683c`（`type=0`、`signal=0x1c0e00`、**已被 signal**）
被宿主判成未初始化、`branch=create` 多造了一个壳（多出 `handle:F8000468`）。
signal 状态这次没丢，但壳与客机原先持有的句柄已分家。
### 21. 【根因·完整闭合】「不出帧」= `XEvent::Set` 只写宿主侧，客机可见的 signal 字段从不更新

**每一环都有日志行。** 这是本项目至今第一条完整的因果链。

## 证据（`lastwin-20261007-20261007-123225`）

```
1936  XOBJ PRE  host=0x40100618 as_type=-1 type=1 signal=0x0 flink=0x0     blink=0x0
                                        branch=enter  resolved=0
1939  XOBJ POST host=0x40100618 as_type=1  type=1 signal=0x0 flink=0x52455800
                                        blink=0xf80003b8 branch=create resolved=1
1941  KeSetEvent: origin=host-internal hostptr=0x40100618 increment=1 wait=0
                 lr=0x824713fc thread_seq=2 total=231
2301  XOBJ PRE  host=0x40100618 … signal=0x0 branch=enter
2302  XOBJ POST host=0x40100618 … signal=0x0 blink=0xf80003b8 branch=reuse
2781/2782, 3309/3310, 3311/3312   … 全部 signal=0x0 branch=reuse
```

**只有 1 次 `create`、4 次 `reuse` ⇒ 只有一个壳，不是重复造壳导致的丢唤醒。
顺序也正确：create（1939）→ signal（1941），信号就在造壳之后 2 行。
但 `signal_state` 从头到尾是 `0x0`。**

## 缺陷本体

`xevent.cpp:76-79`：
```cpp
int32_t XEvent::Set(uint32_t priority_increment, bool wait) {
  event_->Set();      // ← 只写宿主侧的 event 对象
  return 1;           // ← 无条件返回成功
}
```

`xeKeSetEvent` 的最后一行就是 `return ev->Set(increment, !!wait);`
（`xboxkrnl_threading.cpp:595-633`）。
**`XEvent::Set` 从不写客机头 `X_DISPATCH_HEADER::signal_state`，
而 `Pulse`（81-84）、`Reset`（86-89）、`Clear`（91-93）全都一样。**

## 为什么客机看得见这个字段

**实证**：同一份日志里 `0x8348683c` 是客机自己维护的 `type=0` 事件，
带着 **`signal=0x1c0e00`（非零）**。
**⇒ 客机确实直接读写客机内存里的 signal 字段**
（Xbox 360 的 KOBJECT 本来就住在客机内存，句柄只是带标签的指针）。

**⇒ 宿主维护私有副本却从不镜像回去，等于两边对「事件是否已置位」各说各话。**

## 完整因果链

1. 客机在客机虚拟堆 `0x40000000..0x7FFFFFFF`（`xmemory.cpp:77-79`）建事件对象
2. 宿主首次见到它时**凭空造一个 `XEvent` 壳**（`xobject.cpp:699` 的 `else` 分支，
   因为 `flink != kXObjSignature`），盖魔数、塞句柄 `F80003B8`
3. worker（`thread_seq=2`）从客机 `0x824713FC` 调 `KeSetEvent(0x40100618)`
4. `XEvent::Set` 只写**宿主侧** `event_`，并 `return 1` 报成功
5. 客机可见的 `header->signal_state` **始终 `0x0`**
6. 客机按客机内存里的字段判断/等待 ⇒ **永远等不到** ⇒ 不出帧

**修法（一处）**：`XEvent::Set` / `Pulse` / `Reset` / `Clear`
在写宿主侧对象的同时，**同步写回 `header->signal_state`**；
`Set` 不应无条件 `return 1`。

**同族**：第 19/20 节记的「`xobject.cpp:681` 用客机自有字段当身份判据」
是另一个问题（重复造壳），**与本条不同**：那一条是「谁造了壳」，
本条是「壳的状态从不回写客机」。两条都要修，但本条是出帧的直接原因。
### 22. 【撤回第 21 节】「XEvent::Set 不镜像」不是根因，是既定设计

第 21 节把「`XEvent::Set` 只写宿主侧 `event_`、不写客机可见的
`header->signal_state`」判成根因。**该判断作废**，理由是代码库自己写明了相反的设计。

## 反证（同一文件里）

`xevent.cpp:64-69`（`XEvent::Query`）：
```cpp
// Query the live host event, not the stale guest header
auto result = rex::thread::Wait(event_.get(), false, std::chrono::milliseconds(0));
if (result == rex::thread::WaitResult::kSuccess) { *out_state = 1; … event_->Set(); }
```

**维护者明确知道客机头会陈旧（「the stale guest header」），并刻意读宿主侧。**
所以「不回写」是**既定设计**，不是漏掉。

`xthread.cpp:713-721` 确实两边都写（`header.signal_state = 1` **且** `exit_event_->Set()`），
但那段注释同时说明了为什么要两边：
> "Setting the guest-visible header.signal_state above **does NOT wake a host-side wait** —
>  they are different objects, and only this one is what Wait() actually blocks on."

**⇒ 两套状态本来就分开；`XThread::Exit` 写两遍是为了让客机也能看见退出状态，
不是因为「必须写两遍才能唤醒」。**

## 于是真正的分水岭是一个可以判决的问题

**重编译客机到底是「直接读客机内存里的 signal 字段」，
还是「一律走内核 API（KeWaitForSingleEvent / Query）」？**

- 若**直接读字段** ⇒ 第 21 节的修法成立（`XEvent::Set` 也要镜像）
- 若**一律走 API** ⇒ 宿主侧的 `event_` 就是唯一真相，**问题在别处**：
  为什么 `event_->Set()`（line 1941，total=231）没有唤醒那个等待方

**现有证据偏向后者**：`0x40100618` 在日志里被 `GetNativeObject` 访问了 5 次
（line 1936/2301/2781/3309/3311）——**那是 API 路径，不是字段轮询**。
若走 API，宿主侧等待本该被 `event_->Set()` 唤醒，而它没有。

## 下一步：判决实验（不猜）

1. **在 `XEvent::Wait` 上加一条 trace**，记录进入/返回与
   `rex::thread::Wait` 的结果。判据：
   - 进入过且从未返回 ⇒ 等待方在这，`Set` 没唤醒它 ⇒ 查 `event_` 的类型/自动复位语义
   - 进入并返回了 ⇒ 等待已成功，问题在**之后**的代码，不是这里
2. 同时记录 `0x40100618` 的 `manual_reset_`（type=1 ⇒ 自动复位）
   与同一时刻的 `event_` 状态，核对 `KeSetEvent` 与消费是否配对。

**⇒ 在拿到第 1 步的读数之前，不要改 `xevent.cpp`。**
第 21 节那句「修法（一处）」同样作废。
### 23. 【答案】「不出帧」= 6 个客机线程全部无限期卡在内核对象等待上，没有一个被 signal

**这条链每一环都有日志行，而且它一直在日志里——只是我从来没去读
`switch_stall_report` 那个探针。**

## 直接证据

`F800044C` 在**整份日志中只出现 3 行**：
```
3118: Added handle:F800044C for N3rex6system7XObjectE            ← 壳被造出来
3120: WAIT in  obj=2949D140 handle=F800044C lr=0x82a74744
              ctx=yes timeout_ms=9223372036854775807 alertable=0  ← INT64_MAX = 无限
3226: stall: guest thread 7 still waiting after 3s on handle F800044C type 2
```

**没有任何 `KeSetEvent` 落在 `F800044C` 上。**
`obj=2949D140` 与句柄普查 `F800044C … host=000000212949D140` **逐位一致**
⇒ 等待方与对象表是同一个东西，不是「壳与壳」问题。

## 不是一个，是六个

```
stall: guest thread 2  still waiting after 3s on handle F8000370 type 2
stall: guest thread 1  still waiting after 3s on handle F80003C4 type 8   ← TimerNotification
stall: guest thread 4  still waiting after 3s on handle F80003F8 type 2
stall: guest thread 3  still waiting after 3s on handle F8000404 type 8   ← TimerNotification
stall: guest thread 7  still waiting after 3s on handle F800044C type 2
stall: guest thread 6  still waiting after 3s on handle F8000458 type 2
```

**6 个客机线程，6 个不同的内核对象，`timeout_ms` 全是 `INT64_MAX`（无限），
6 个都没有等到 signal。其中 2 个卡在 `type 8` = `TimerNotificationObject`
（永不到期的定时器）。**

两个等待点（`lr`）：
- `0x82A74744`（线程 7）——**作业队列区段**，与线程快照
  `F-handle=F8000440 run lr=82A74744 r30=83316594`（`r30` 即队列自旋锁）对上
- `0x82465EF8`（线程 1/2/4/5）——公共等待辅助
- `0x82A7A148` / `0x82A7A8BC`（线程 6）

## 与之前所有观测的关系

- 第 16/18/19 节追的 `0x40100618` **不是**卡住的那个：
  它**被 signal 过**（`lr=0x824713fc thread_seq=2 total=231`），
  `GetNativeObject` 访问它 5 次。**它不是墙。**
- 第 21 节的「`XEvent::Set` 不镜像」已在第 22 节撤回。
- 「客机停止执行重编译函数」（`entries` 冻结在 1,073,520）现在有了解释：
  **6 个线程都阻塞在宿主侧的 `rex::thread::Wait` 里，那里不执行任何重编译代码，
  也不进任何函数入口环。** 入口环看不到它是对的。

## 判决

**客机启动了 6 个工作线程、建好了它们要等的事件/定时器，
然后全部进入无限期等待；而负责 signal 的那条路径从未送达。**

下一刀不再是「哪个函数停了」，而是：
1. **谁本该 signal 这 6 个对象**（`0x82A74744` 那条作业队列路径是首要嫌疑）
2. **两个 `type 8` 定时器为什么永不到期**——`0x82465EF8` 是公共等待辅助，
   定时器不触发通常是宿主 tick 没有接上，而不是客机错

**教训**：`XObject::Wait` 里的 `switch_stall_report` 探针
（`xobject.cpp:399-406`，打印 `WAIT in obj= handle= lr= ctx= timeout_ms=`）
**早就把答案写在脸上了**，只是它默认门控，而我一路在用 PC 环、句柄普查、
XOBJ 探针绕远路。**先列出所有已有探针，再决定要不要新写一个。**
### 24. 最后一跳：线程 7 是被一条 `bctr` 间接跳转送进内核等待的

`0x82A74744` 落在 `sub_82A746F8`（`pinyon_shift_recomp.196.cpp`）里，
而那不是一个等待点——**它是一条无条件跳转的落点，是「从内核等待返回到这里」的返回地址。**

```cpp
loc_82A74744:
	// b 0x82a74778
	goto loc_82A74778;
loc_82A74748:
	// lwz r11,26036(r28)
	// addi r11,r11+1 / stw r11,26036(r28)    ← 累加并写回一个计数器
	// lbz r11,0(r10)                        ← 取一个字节
	// lwz r10,20(r10)
	// rotlwi r11,r11,2                       ← ×4（32 位指针）
	// lwz r3,24(r10)
	// lwzx r11,r11,r27                       ← 基址 r27 + 偏移
	// mtctr r11                              ← ←← bctr 的目标
```

**这是一个 `bctr` 间接跳转分发器，目标在运行时算出，静态没有任何目标。**

⇒ 线程 7 是被这条 `bctr` 送进某个内核 import，
该 import 进入 `XObject::Wait`（`timeout=INT64_MAX`）后永不返回。
`WAIT in … lr=0x82a74744` 记的正是「返回到这里」。

**这也解释了一个一直悬着的疑点**：
`fh1_watch::Count()` **对高 16 位不是 `0x82A7` 的间接目标直接 return**
（`fh1_switch_main_extdata.cpp:354-355` 的注释），
所以那 `all_indirect=70403` 全部是 `0x82A7xxxx` 段内的目标，
**`bctr` 从这里跳出去的 import 一次都没被计数。**
`CALL-CENSUS` 里被盯的 `82A74820` / `82A73840` / `82A746F8` 全 0 命中，
正是这个原因——**客机没走进那几个函数，而是从 `sub_82A746F8` 的 `bctr` 跳走了。**

## 定时器是后果不是原因

`xtimer.cpp:66-77`：定时器回调不是直接执行，而是
```cpp
callback_thread_->EnqueueApc(callback_routine_, ...);
```
**只往请求线程投一个 APC。** 那个线程自己卡在无限等待里 ⇒ APC 永远不被
`RundownAPCs()` 消费 ⇒ 两个 `type 8` 定时器永不生效。
**⇒ 两个永不到期的定时器，是 6 线程卡死的下游后果，不是独立原因。**

## 下一刀（很小、很具体）

在 `sub_82A746F8` 的 `mtctr` 之前加一个探针，记录
**`ctr`（= 跳转目标）、`r27`（基址）、`r10`（表项指针）**。

判据：
- `ctr` 落在 import thunk 区间（`__imp__*`）⇒ 客机按设计跳进内核，只是那个 import 卡住了
- `ctr` 落在 XEX 映像内的其它函数 ⇒ 跳表目标算对了，是那个函数的问题
- `ctr` 是垃圾（不在任何已知区间）⇒ **跳表目标算错**（表未初始化 / 索引越界 / `lbz` 取到脏数据）
  ⇒ 这就是根因，且与「第 21/22 节查的 signal 镜像」完全无关

**三问的答案只差这一个数。**
### 25. 【再撤回】「客机被 `bctr` 送进内核等待」不成立

第 24 节把 `0x82A74744` 读成「`bctr` 间接跳转的落点」，并推出
「`Count()` 对非 `0x82A7` 目标直接 return，所以那 70,403 次全是段内的、
客机跳出去的 import 一次没被计」。**两条都不成立。**

## 反证

`pinyon_shift_pch.h:482-492`：
```cpp
#define REX_CALL_INDIRECT_FUNC(x)                            \
  uint32_t rex_indirect_target_ = (uint32_t)(x);             \
  fh1_watch::Count(rex_indirect_target_);   /* ← 无条件计数 */  \
  if ((uint32_t)(rex_indirect_target_ - REX_CODE_BASE) <      \
      REX_CODE_SIZE + REX_THUNK_RESERVE_SIZE) [[likely]] {   \
    rex_indirect_func_ = REX_LOOKUP_FUNC(base, …);           \
  } else { rex_indirect_func_ = nullptr; }
```

**每个 `bctr` 目标都无条件过 `Count()`。** 「只数 `0x82A7` 段」是错的。

而普查的实际读数更强：
```
CALL-CENSUS all_indirect=70403
OOR-IMAGE indirect targets: total=0   image=82000000-83620000
GFX-BAND  inband=0
```
**⇒ 70,403 次间接跳转全部落在 XEX 映像内：没有一次跳到 import thunk，
没有一次跳到映像外（垃圾），也没有一次进 GFX 带。**

**⇒ 「客机是从 `bctr` 跳进内核等待的」作废。**
`WAIT in … lr=0x82a74744` 里的 `lr` 是**一次直接 `bl` 的返回地址**
（`REX_CALL_INDIRECT_FUNC` 在派发前也会设 `ctx.lr`，两者都会产生这种形态），
它只说明「等待是从 0x82A74744 之后的代码返回的」，
**不能区分那次调用是 `bl` 还是 `bctrl`。**

## 目前真正站得住的（全部有日志行）

1. **6 个客机线程无限期卡在内核对象等待上**，`timeout_ms = INT64_MAX`，
   无一被 signal（`switch_stall_report` 的 stall 行直接点名了 6 个线程/句柄）。
2. **两个 `type 8`（TimerNotificationObject）永不到期**，且这是**后果**：
   `xtimer.cpp:66-77` 的回调只投 `EnqueueApc` 给请求线程，
   而那个线程自己卡着 ⇒ APC 永不被 `RundownAPCs()` 消费。
3. `0x40100618` **被 signal 过**（`lr=0x824713fc thread_seq=2`），**不是墙**。
4. `XEvent::Set` 不镜像客机 `signal_state` 是**既定设计**（第 22 节）。
5. 70,403 次间接跳转**全部落在 XEX 映像内**，既没跳 import 也没跳垃圾。
6. 客机停止执行重编译函数（`entries` 冻结在 1,073,520，两轮一致）：
   6 个线程都阻塞在**宿主侧** `rex::thread::Wait` 里，
   那里既不执行重编译代码、也不进函数入口环 —— **入口环看不到它是对的。**

## 还没回答的（不要在这一条上继续推）

**谁本该 signal 那 6 个对象。** 现有证据不足以区分：
- (a) 客机按设计在某处 signal，但那条 import 从未被调（需要 import 调用者栈）
- (b) 宿主侧的 `event_` 与客机看到的句柄不是同一个（需要句柄↔wait_handle 映射）
- (c) 客机确实漏调（那就是客机语义问题，不是移植 bug）

**⇒ 判决实验应该是「在 `XObject::Wait` 里记录 guest 地址 ↔ host wait_handle ↔
object 指针 ↔ 句柄」四元组，并同时记录 `XEvent::Set` 的同一组**，
一次跑完就能区分 (a)/(b)/(c)。不要再用只带一个键的探针。
### 26. 判决实验落地：`WAIT in` 加上客机地址

**改动只有一处**（`xobject.cpp:399-406`，宿主 `system_xobject` TU）：

```cpp
- KS_TRACEF("WAIT in  obj=%08X handle=%08X lr=%s ctx=%s timeout_ms=%lld alertable=%u", …);
+ KS_TRACEF("WAIT in  obj=%08X handle=%08X guest=%08X lr=%s ctx=%s timeout_ms=%lld alertable=%u",
+           …, handle(), guest_object(), …);
```

`guest_object()`（`xobject.h:162`，返回 `guest_object_ptr_`）**本来就在对象里**，
探针一直没打它。拿到之后，`WAIT in guest=…` 就能和
`KeSetEvent … hostptr=…`（客机 `X_KEVENT*` 地址）**在同一量纲上取交**
——这正是第 11 节用现有日志做失败的那次比较（当时拿客机 VA 比宿主 `this`）。

**判据：**
- **交非空** ⇒ 唤醒路径坏了：那些对象**确实被 signal 过**，但等待方没被唤醒
  ⇒ 问题在宿主 `event_` 与实际等待机制之间
- **交为空** ⇒ 信号路径**根本没送到**那 6 个对象
  ⇒ 客机漏调，或客机等错了句柄

**两种结果都直接指向修法，不再需要猜。**

---

**这一节顺带记一次方法学失败**：为这一处改动写独立编译检查时，
我**连续三次**用手搓的 include 列表失败——
`command not found` → `fmt/format.h: No such file` → （早前一次）`rex/ppc.h`。
三次全是我的参数重建不对，**不是代码问题**。
`check-guest64.sh` 能通过，是因为它 `sed` 了真实脚本里的 `$INC`；
我在这里没有照做，等于把已经解决过的问题又犯了一遍。

**⇒ 规则（写下来，下次照做）**：
新增/修改一个 TU 后的验证，**要么从真实构建脚本抽 `$INC`**，
**要么直接跑真实构建**。
**中间态（自己拼一份 flag）永远比这两个差**，
而它的失败模式与代码的真实失败模式**不可区分**——
这正是它危险的地方。
### 27. 【判决落地】6 个等待里，3 个卡在**没有客机地址**的宿主侧对象上

`guestaddr-20261007-20261007-132304`（`WAIT in` 加上 `guest=%08X` 后的第一次运行）：

```
WAIT in obj=26FFED20 handle=F8000370 guest=3001A018 lr=0x82465EF8 timeout_ms=INT64_MAX
WAIT in obj=28033D00 handle=F80003C4 guest=30024018 lr=0x82465EF8 timeout_ms=INT64_MAX
WAIT in obj=28099F40 handle=F80003F8 guest=3003F018 lr=0x82465EF8 timeout_ms=INT64_MAX
WAIT in obj=29328080 handle=F8000404 guest=30049018 lr=0x82465EF8 timeout_ms=INT64_MAX
WAIT in obj=2909D320 handle=F8000444 guest=00000000 lr=0x82a7a8bc timeout_ms=INT64_MAX  ← ←
WAIT in obj=29195320 handle=F800044C guest=00000000 lr=0x82a74744 timeout_ms=INT64_MAX  ← ←
WAIT in obj=291A64C0 handle=F8000458 guest=00000000 lr=0x82a7a388 timeout_ms=INT64_MAX  ← ←
```

## 分界干净得不像巧合

| | 客机地址 | 等待发起处 |
|---|---|---|
| 4 个（`F8000370/03C4/03F8/0404`） | `0x3001A018` / `0x30024018` / `0x3003F018` / `0x30049018` —— 都在 0x3 段客机堆里，`+0x18` 是整齐的字段偏移 | 全部 `0x82465EF8`（公共等待辅助） |
| **3 个（`F8000444/044C/0458`）** | **`0x00000000`** | 全部 `0x82A7xxx`（作业队列区段） |

**⇒ `guest=00000000` 的三个对象根本不存在客机对应物，
因此不存在任何「用客机地址 signal 它们」的途径。**
而它们恰好是**从作业队列那侧发起等待**的那三个。

`xobject.cpp:558-561` 指名了这类宿主侧同步原语：
> "`xeKeSetEvent` 是三条 set 路径的唯一漏斗（客机 import 入口、
>  **ERW 锁的 `writer_event`**、**临界区的 dispatch header**）"

**⇒ 这三个对象极可能就是 ERW 锁的 `writer_event` / 临界区 dispatch header。**

## 判决

**三个客机线程阻塞在宿主侧的同步原语上**（无客机地址 ⇒ 客机无法 signal 它们），
另外三个卡在真实客机事件上（`0x3001A018` 等，尚未 signal）。
**这就是「不出帧」的落点：客机永远等不到宿主不会替它发出的信号。**

## 下一步（问题已缩到一个）

**为什么客机会等上宿主侧的 ERW 锁 / 临界区事件？**
两条候选：
- (a) 客机传入的句柄被宿主解析成了宿主对象（`GetNativeObject` 的地址解析问题）
- (b) 客机本来就在等一个客机事件，但宿主把 dispatch header 换成了自己的
      （`xboxkrnl_rtl.cpp:634` 附近的临界区 dispatch header）

**判决方法**：`F8000444/044C/0458` 这三个句柄是**谁**插入对象表的
（`Added handle:… for …XObjectE` 那行带类名，`XEvent` 还是 `XMutant`/`XObject`），
以及它们被 `KeWaitForSingleObject` 传入时**客机给的原始地址是什么**。
—— 前者日志里已经有线索，后者需要在 wait 侧再打一个字段（宿主收到的入参地址）。

**⇒ 这是本项目至今最短的一条链：6 线程卡死 → 3 个等在无客机地址的宿主对象上
→ 定位到 ERW 锁 / 临界区这一层。**
### 28. 补充：七个体全部是基类 `XObject`，类名区分不了

```
guest=0 的三个：  Added handle:F8000444/044C/0458 for N3rex6system7XObjectE
有客机地址的四个： Added handle:F8000370/03C4/03F8/0404 for N3rex6system7XObjectE
```

**七个都是 `rex::system::XObject` 基类**（`N3rex6system7XObjectE`），
**不是** `XEvent` / `XMutant` / `XTimer`。

⇒ **「客机地址为 0」与「类名」是两个正交维度**：
guest 地址区分得开（0 vs 非 0），类名区分不开。
这排除了「这三个是某类特定内核对象（如 Timer）的宿主替身」这一猜测；
它们是**以基类形态创建的宿主对象**。

⇒ 剩下的问题收得更窄了：**这三个基类 `XObject` 是在哪条代码路径上、
以什么地址被创建并挂进对象表的**（`guest_object_ptr_` 为 0 ⇒
创建时没走 `SetNativePointer` / `InitializeNative`）。
这条线索在 `xobject.cpp` 里 `Added handle:` 那行所在的对象插入点，
判据是「插入前 `guest_object_ptr_` 是否为 0」。
### 29. 【判决加固】`guest=0` 在插入时刻无意义，在等待时刻才有意义

两个探针都打印 `object->guest_object()`，但读的**时刻**不同：

| 探针 | 位置 | 读的时刻 |
|---|---|---|
| 句柄普查 | `object_table.cpp:165` | **对象插入对象表的那一刻** |
| WAIT 探针 | `xobject.cpp:399` | **真正进入等待的那一刻** |

`probe-consistency.py` 的交叉核对（`guestaddr-20261007-20261007-132304`）：

```
handle     census@插入   wait@等待   判定
F8000370   00000000      3001A018   不同
F80003C4   00000000      30024018   不同
F80003F8   00000000      3003F018   不同
F8000404   00000000      30049018   不同
F8000444   00000000      00000000   相同
F800044C   00000000      00000000   相同
F8000458   00000000      00000000   相同

census ALLOC 行共解析 282 条 —— 全部 guest=0
```

**⇒ 一、普查那一列完全没有信息量。** `guest_object_ptr_` 在插入时恒为 0，
`SetNativePointer` 是**之后**才被调用的。
（本次同时纠正了一个我自己可能踩的坑：**不能拿普查的 `guest=` 下结论**。）

**⇒ 二、WAIT 那一列才有意义，而且它站得住：**
`F8000370/03C4/03F8/0404` 在等待时**有**客机地址
（`0x3001A018` / `0x30024018` / `0x3003F018` / `0x30049018`），
而 `F8000444/044C/0458` **到等待那一刻仍然是 0**。

**⇒ 三、判决（加固版）**：
`F8000444/044C/0458` 这三个对象**被插进了对象表，却从未被 `SetNativePointer`
赋过客机地址**。客机线程等在它们上面，而它们**没有任何客机地址可用**，
因此不存在「用客机地址 signal 它们」的途径。

**⇒ 四、下一步（一个问题，一次 grep）**：
**哪条代码路径会创建一个 `XObject` 并直接插入对象表、
却不调用 `SetNativePointer` / `InitializeNative`？**
判据：在 `object_table.cpp` 的 `Insert` 处打印
「插入时 `guest_object_ptr_`」与「本对象是否走过 `SetNativePointer`」的成对标记；
凡是从未被赋值就在插入后补一行，就直接锁定了那三个对象的来源。

**（本节是本项目第一次「两个已有探针交叉核对出一个新结论」——
比新写探针便宜，而且结论可复算。）**
### 30. 【三条更正 + 一条新观察】kind / 类型 / slot 复用

`obj-kind-compare.py` 把两组对象在同一批字段上对齐：

```
handle     seq   slot  kind             census.host   wait.guest
F8000370   220   220   Event(2)         00000021…     3001A018
F80003C4   241   241   Semaphore(8)     00000021…     30024018
F80003F8   268   254   Event(2)         00000021…     3003F018
F8000404   271   257   Semaphore(8)     00000021…     30049018
F8000444   309   273   Event(2)         00000021…     00000000
F800044C   311   275   Event(2)         00000021…     00000000
F8000458   314   278   Event(2)         00000021…     00000000
```

## 更正一：`Added handle … for XObjectE` 这个类名没有区分力

第 28 节据它说「七个都是基类 XObject，类名区分不了」——**结论对，理由错**。
`object_table.cpp:169` 打的是 `typeid(*object).name()`，
而 `object` 在那个位置是**基类指针**，所以**永远**打印 `XObject`，
不管实际是 `XEvent` 还是 `XSemaphore`。
**⇒ 那行日志对「对象是什么类型」零信息量。**
真正有类型的是**句柄普查的 `kind=` 字段**（它调 `object->type()`）。

## 更正二：那两个「type 8 定时器」不是定时器

我第 23 节写「2 个卡在 `type 8` = `TimerNotificationObject`，永不到期」。
**错。** `kind=Semaphore(8)`，是**信号量**，不是 `XTimer`。
`xtimer.cpp` 那一整段推断（APC 投递给卡死的线程所以定时器不触发）**与本现象无关**，作废。

## 更正三：`slot != seq` 与 `rel=0` 自相矛盾

`F80003F8` 是 `seq=268 / slot=254`，`F800044C` 是 `seq=311 / slot=275`。
**若一句柄都没释放（普查自己报 `alloc=237 rel=0`），槽位应当按首次适配等于 seq。**
⇒ **要么槽位分配不是首次适配（可能是散列/随机），要么普查的释放计数是坏的。**
这一条需要单独核，但**不影响上面三条**。

## 新观察（这条最有用）

**三个 `guest=0` 的对象全是被后创建的一批：**

```
有客机地址的四个：  seq = 220 / 241 / 268 / 271
guest=0 的三个：     seq = 309 / 311 / 314      ← 明显更晚
```

**⇒ 客机先建了 220~271 这一批（宿主正常赋了客机地址），
后来又建了 309~314 这一批 `Event(2)`，而这一批宿主从头到尾没赋客机地址。**
**⇒ 不是「所有对象都没地址」，是「后来的那一批没有」**，
这比「三个对象特殊」更具体，也更像一个**有起点的事件**（某个时刻之后，
创建路径换了）。

**⇒ 下一刀因此变得很具体：找出 seq≈309 前后客机做了什么，
以及那条「建 Event 但不赋客机地址」的创建路径是谁。**
### 31. 【根因闭合】`KeCreateEvent` 往 out-param 里写的是宿主句柄，不是客机 KEVENT 地址

`xboxkrnl_threading.cpp:747-757`：

```cpp
auto ev = object_ref<XEvent>(new XEvent(REX_KERNEL_STATE()));
ev->Initialize(!event_type, !!initial_state);        // 宿主版 Initialize，不是 InitializeNative
if (obj_attributes_ptr) { ev->SetAttributes(…); }
if (handle_ptr) { *handle_ptr = ev->handle(); }      // ← 写的是宿主句柄 F8000xxx
```

**`SetNativePointer` 全项目只有一个调用点**（`xobject.cpp:545`，在
`GetNativeObject` 的客机分派路径里）。而 `XEvent` 有四处构造：

| 位置 | 形态 | 是否赋客机地址 |
|---|---|---|
| `xobject.cpp:708` | `GetNativeObject<T>` 客机分派 | ✅ |
| `xevent.cpp:121` | `new XEvent(nullptr)`（Restore） | ❌ |
| **`xboxkrnl_threading.cpp:747`** | **`KeCreateEvent`** | ❌ |
| `xam_net.cpp:380` | 网络路径 | ❌ |

**⇒ `KeCreateEvent` 造出的每一个事件，`guest_object_ptr_` 都是 0。**
**⇒ 它们照样进了对象表、照样拿到 `F8000xxx` 句柄，
但客机没有任何地址可以指向它们。**

## 正确的 Xbox 360 语义

真机上 `KeCreateEvent(&out, …)` 往 out-param 里写的是
**客机内存中那个 `KEVENT` 的指针**（客机随后拿它去做
`KeInitializeEvent` / `KeSetEvent` / `KeWaitForSingleObject`）。

**这里写的是宿主句柄。客机把它当地址用，宿主再按句柄解析回来，
得到一个 `guest_object_ptr_ == 0` 的宿主对象。**

## 完整因果链（每一环都有代码或日志）

```
客机调 KeCreateEvent(&out, …)
  → xboxkrnl_threading.cpp:756  *handle_ptr = ev->handle()   ← 回填宿主句柄，不是客机地址
  → 客机拿这个 F8000xxx 去 KeWaitForSingleObject
  → 宿主按句柄解析 ⇒ 得到 guest_object_ptr_==0 的宿主 XEvent
  → 不存在任何用客机地址 signal 它的途径
  → 线程永久阻塞（stall 探针：still waiting after 3s，timeout=INT64_MAX）
  → 客机不再执行重编译代码（entries 冻结在 1,073,520，两轮一致）
  → 永不出帧
```

**为什么有 4 个对象是有客机地址的**：那 4 个不是 `KeCreateEvent` 造的，
是客机自己已经有地址、宿主走 `GetNativeObject` 首次触达时包的壳。
**⇒ 分界不是「对象特殊」，是「创建路径不同」**，
与 seq 分界（220/241/268/271 vs 309/311/314）完全吻合。

## 修法（一处，但要先写判据）

`KeCreateEvent` 必须在客机内存里分配一个 `X_KEVENT`、
写好 header、`SetNativePointer(客机地址)`，再把**客机地址**回填给客机；
宿主侧的 `ev` 只作为该客机对象的背面实现（`XObject` 的
`GetNativeObject` 已经支持按客机地址反查，可复用）。

**验收判据（改之前写死）**：
1. `WAIT in … guest=` 对**所有**被等的对象都非 0
2. `stall:` 行数归 0（没有线程再无限等待）
3. `CP-SAMPLE entries` 不再冻结在 1,073,520
4. `GFX-BAND` 那四个函数出现 `hits>0`

**⇒ 四条同时满足才算修好；只满足 1 不算**
（因为「有客机地址」与「能被 signal」是两件事，
第 22 节已经栽过一次「客机可见字段不镜像是既定设计」的坑）。
### 32. 【最终版·修正 §31】根因 = 一个客机线程进临界区后没出来

**先修正 §31。** §31 说「`KeCreateEvent` 回填宿主句柄导致客机无法 signal」。
**那个推断解释不了本现象**，因为——
`xboxkrnl_threading.cpp:1116-1124` 的 `KeWaitForSingleObject_entry`
**本来就打印原始入参**，而本轮日志里它只有 3 条：

```
KeWaitForSingleObject: guest=0x83296940 host=0x83296940 timeout=-1
KeWaitForSingleObject: guest=0x833165a0 host=0x833165a0 timeout=-1
KeWaitForSingleObject: guest=0x83296930 host=0x83296930 timeout=-1
```

**⇒ 那 6 个 stall 的等待根本没有走 `KeWaitForSingleObject_entry`。**
**⇒ 它们不是客机的等待调用，是宿主内部的等待。**
（三条都 `guest == host`，是裸客机地址 + 裸解引用，与宿主内部那六个是两回事。）

## 真正的落点：临界区

`fh1_imports.log` 的 TOTAL 计数：

```
TOTAL 36674  __imp__RtlEnterCriticalSection
TOTAL 36673  __imp__RtlLeaveCriticalSection      ← 少 1
TOTAL   482  __imp__RtlInitializeCriticalSectionAndSpinCount
```

**⇒ 有一个客机线程进了临界区却从未离开。**

它卡住的地方与全部既有证据吻合：

| 证据 | 内容 |
|---|---|
| `WAIT in … lr=0x82a7a8bc / 0x82a74744 / 0x82a7a388` | 作业队列区段（三个 `guest=0` 的等待全从这里发起） |
| `xobject.cpp:605` | 点名「critical section 的 dispatch header」与 ERW 锁的 `writer_event` 同为宿主内部 set 路径 |
| `guest=0` | 临界区的锁事件**没有客机地址**，宿主不会替客机 signal 它 |
| `timeout=INT64_MAX` | 无限等待 |
| `RtlEnter` 比 `RtlLeave` 多 1 | 这一把锁从未被释放 |

## 因果链（最终版）

```
客机在 0x82A7xxx（作业队列）调 RtlEnterCriticalSection
  → 该临界区的锁是宿主侧 ERW 锁，writer_event 是没有客机地址的对象（guest=0）
  → 线程阻塞其上，timeout=INT64_MAX，永不返回
  → RtlLeaveCriticalSection 少 1 次 ⇒ 这一把锁永久未释放
  → 后续需要同一把锁的线程排队卡死（另外几个 stall）
  → 客机不再执行重编译代码（entries 冻结在 1,073,520，两轮一致）
  → 永不出帧
```

## 修法方向

**不是 `KeCreateEvent`，而是 ERW 锁 / 临界区的实现**：
宿主侧的 `writer_event` 应当能被**持有该临界区的客机线程**释放
（客机 release 时会走一条 import），且这 6 个线程卡住时
**持锁者是谁**必须先定位。

**下一刀**：找 `RtlEnterCriticalSection` 之后**没有**对应
`RtlLeaveCriticalSection` 的那一次，打出它的 `lr` 与临界区地址。
`xobject.cpp:558-561` 已经把 `xeKeSetEvent` 作为三条 set 路径的唯一漏斗；
wait/release 侧需要一个同构的探针。

## 方法学补充（今天的第三课形态）

**我为「拿到 `KeWaitForSingleObject` 原始入参」准备加探针，
结果发现那个字段两轮前就一直在打**（`xboxkrnl_threading.cpp:1121`）。
我一路读的是 `xobject.cpp` 的 `WAIT in`，没先列出现有探针。

⇒ 与第 23 节的教训同源，且今天已经犯第三次：
**动手加探针之前，先把「这个量现在从哪来」问一遍。**

---

## 2026-10-07 追记 · 第四轮：从「作业队列死锁」到「超时重试环空转」

来源运行：`eden-test/runs/guestaddr-20261007-20261007-132304/`
交叉对照：`eden-test/runs/lastwin-20261007-20261007-123225/`

### 0. 本轮先推翻自己两条

**推翻·第十四条：「客机走到了作业队列」——错。**
`fh1_call_census.log` 的 CALL-CENSUS 段：

```
  82A74820  hits=0   dispatch primitive (enqueue + KeSetEvent 0x833165A0)
  82A73840  hits=0
  82A746F8  hits=0   drainer thread entry
  82A75328  hits=0
  watched_total=0
```

四个被盯的作业队列函数**一个都没执行**。之前「客机走到作业队列」的判断来自 stall 报告里的 `lr=0x82a74744`——那是**返回地址（link register）**，不是执行点。由 `lr` 反推「走到过某函数」是无效推理。

**自我纠正：「只有一个客机线程、它还在动」——也错。**
我只读了 `fh1_crash.log` 的前 40 行，那只是**第一次心跳**。全量 533 条线程记录 / 86 次心跳：**7 个客机线程，全部永久冻结**，`delta=0` 连续 70+ 次心跳。教训：**抽样窗口只能证「在」，不能证「不在」；心跳序列的第 1 帧不能代表稳态。**

### 1. 真实冻结态（fh1_crash.log 全量）

```
guest=30012018 fh=F8000014 lr=82465EF8 r30=00000000 r31=F80003C4   <- 主线程
guest=3001C018 fh=F8000374 lr=82465EF8 r30=00000000 r31=F8000370
guest=30032018 fh=F80003E4 lr=82465EF8 r30=00000000 r31=F8000404
guest=30041018 fh=F80003FC lr=82465EF8 r30=00000000 r31=F80003F8
guest=3006D018 fh=F8000440 lr=82A74744 r30=83316594 r31=00000000
guest=30065018 fh=F800043C lr=82A7A388 r30=00000000 r31=833165F8
guest=30057018 fh=F8000420 lr=82CBCC60 r30=832E9104 r31=00000000
```

字段普查：`lr` distinct=14（`82465EF8`×304、`82A74744`×71、`82A7A388`×71、`82CBCC60`×71、`82CBB560`×6，另有 8 个启动期单例）；`disp` 531/533 为 0；`indir` 533/533 为 0。

**注意 `0x82A74744` 落在 `sub_82A746F8` 的区间内，而该函数 watchpoint 却 hits=0。** 裁决：watchpoint 只统计**函数入口派发**，会漏掉内部入口（如 `0x82A74744` 这个第 3 内部入口）。**hits=0 不等于代码没跑。**

### 2. 根因收敛：`NtWaitForSingleObjectEx` 的超时重试环

`0x82465EF8` = `sub_82465EC0`（`pinyon_shift_recomp.24.cpp:823`）的**第 4 个内部入口**。向前读，`recomp.24.cpp:871-873`：

```
	// bl 0x831ecefc
	ctx.lr = 0x82465EF8;
	__imp__NtWaitForSingleObjectEx(ctx, base);
loc_82465EF8:
	// cmpwi r3,0
	// blt 0x82465f14
	// cmpwi cr6,r28,0
	// beq cr6,0x82465f1c
	// cmpwi cr6,r3,257
	// beq cr6,0x82465ee4      <-- STATUS_TIMEOUT 就回去重等
```

调用点实参（`recomp.24.cpp:848-873`）：`r3 = r31 = 句柄`、`r4 = 1`（Alertable，硬编码）、`r5 = (第5参) & 0xFF`（超时）、`r6 = r30 = 0`（Mutant）。与快照 `r30=0 / r31=句柄` **完全对上**。

⇒ **四个线程不是在阻塞等待，而是在「等超时→拿 257→再等」的无界重试环里空转。** 四个调用方里**三个传 `r5=1`**（≈100 ns 轮询）。

`sub_82465EC0` 有 4 个调用点（`recomp.2:19809`、`recomp.37:20436`、`recomp.81:22942`、`recomp.84:23970`），`__imp__NtWaitForSingleObjectEx` 全项目 13 个调用点——**4 个调用点 ↔ 4 个冻结线程**。

这也解释了此前两个「异常」：`KeWaitForSingleObject_entry` 只记 3 条、`__imp__KeWaitForSingleObject` 客机总计仅 5 次——**因为这四条线程走的是另一个 import**。

第五个线程（`guest=3006D018`）不同：`lr=82A74744` 是 `sub_82A746F8` 的第 3 内部入口，`recomp.196.cpp:19571-19573` 处 `ctx.lr = 0x82A74744; __imp__KeWaitForSingleObject(...)`，参数 `handle = this+16`（即 `0x833165A0`，队列 drainer 事件）、`Alertable=0`、**`Timeout=0`（无限阻塞）**。

**根因链（当前最强解释）：**

```
4 个工作线程在 sub_82465EC0 的 STATUS_TIMEOUT 重试环里空转
 → 4 个对象（F8000370 Event / F80003C4 Semaphore / F80003F8 Event / F8000404 Semaphore）永远没人 signal
drainer 线程 (3006D018) 以 Timeout=0 永久阻塞在 0x833165A0
 → 而唯一会给 0x833165A0 发信号的生产者 sub_82A74820 从未执行
 ⇒ 7 线程全停 ⇒ entries 冻结在 1,073,520 ⇒ 永不出帧
```

四个被等句柄**都真实存在**（`ALLOC seq=220/241/268/271`，slot 220/241/254/257，kind Event/Semaphore/Event/Semaphore）。

### 3. 客机最后一个动作（import 时间序列）

`fh1_imports.log` 的 `IMPORTS total=N tail` 段是**按调用顺序**的最近 N 次 import。最后 256 条的末尾：

```
  252  __imp__RtlCompareMemoryUlong
  253  __imp__RtlLeaveCriticalSection
  254  __imp__RtlEnterCriticalSection
  255  __imp__RtlLeaveCriticalSection
  256  __imp__RtlTryEnterCriticalSection      <- 全程唯一一次（TOTAL 1）
```

紧接着 imports 计数永久停在 **74,345**，`entries` 停在 **1,073,520**，两者**同一时刻**。⇒ **客机死在这一句 import 里。**

### 4. 推翻·第十六条：`guest=00000000` 是无效证据

句柄普查的 `ALLOC ... guest=` 字段是在**对象表插入时刻**读的，那时 `guest_object_ptr_` 还没赋值——**301 条 ALLOC 全为 0**，该字段**零信息量**。

因此此前基于「seq 分界（220/241/268/271 有客机地址 vs 309/311/314 为 0）」得出的「两条创建路径」印证**作废**。这是本项目已记过的「同一字段在不同时刻读」教训，**本轮又踩了一次**。

同理 `CS SAMPLE` 的 `owner=00000000` **也不是 bug**：`CsNote("SAMPLE", ...)` 只在 `state.owner == 0` 的**无竞争分支**（`xboxkrnl_rtl.cpp:587`）被调用，**owner=0 正是这条 note 的定义条件**。

### 5. 推翻·第十七条：临界区不是死锁原因

`RtlEnterCriticalSection_entry:566-574` 的竞争分支会 `CsNote("BLOCKED", ...)`（仅记第一次）；`RtlTryEnterCriticalSection_entry:610-616` 的失败分支**无条件** `CsNote("TRY-FAIL", ...)`。

**全 run 目录搜索：`TRY-FAIL` 0 次、`BLOCKED` 0 次。** 且 `CsNote` 通道本身是通的（同一 `CsLogf` 路径产出了 18 条 `CS SAMPLE`，全部 `blocked=0 tryfail=0`）。

⇒ **本轮没有任何线程在临界区上阻塞过；那唯一一次 `RtlTryEnterCriticalSection` 也没失败——它是成功拿到锁。**

残留一点：`RtlTryEnterCriticalSection_entry:617-620` 成功后不再 `g_cs_enter`（对比 `:594`），因此它**不进入 enter/leave 计数**；若客机此后再无配对 Leave，`enter - leave = 1` 仍可解释。但**这不是死锁**，只是计数不对称。

**同时作废**：`xboxkrnl_rtl.cpp:635` 的 `RtlLeaveCriticalSection: NOT HELD` 告警 0 次**不是**证据——它在 `state.owner != me` 时才触发（含 `owner == 0`），0 次说明**每一次 leave 都配上了持有的 section，是健康结果**。

### 6. 两个「像仪表故障、其实是仪表正确」的点

**(a) 1,073,520 不是探针上限。** `PC-SAMPLE` 报 `samples=1073520 stride=1`，采样与计数一一对应，无抽稀；`0x1063A0` 不是任何整数边界；本轮与 `lastwin` 两轮独立运行**精确冻结在同一数字**（lastwin 有 62 次心跳停在该值）。

⇒ 这是**确定性死锁**：客机每次都走到完全相同的那一步再卡住。**推论：任何修复都会立刻反映在这个数字上，干预实验是安全的，且不会有「假阴性」。**

**(b) 3,709 次 `Unmapped Read` 不是客机行为。** `xboxkrnl_rtl.cpp:525-533` 已由上一轮 session 记录：心跳探针会读**从未初始化**的客机结构，在客机停手后仍持续产生约 95 s。其中 3,681 次是 NULL+偏移（`0x40/0x48/0x50/0x58` 各 **768** 次，t=4.098→40.517）。同理 `/fh1_trace.log` 被 stat **1,627** 次（占 4,105 次 stat 的 39.6%）也是探针自身产物。**不得当作客机行为证据。**

### 7. 主线程死前的行踪（自洽验证）

`lr=82CBB560` = `sub_82CBB520`（`recomp.37.cpp:27834`）第 4 内部入口，`lr` 写在 `__imp__RtlLeaveCriticalSection` 之前。该函数：`r31 = r3+36`、`r30 = 0x0000FFFF`、**6 次有界循环**（`r29=6`、`r31 += 40`）做 `RtlEnterCriticalSection(r31-32)` / 写 `0xFFFF` / `RtlLeaveCriticalSection`。`r30=0xFFFF` 与快照一致。

其唯一调用者 `sub_82CC6478`（`recomp.201.cpp:27345`）遍历一个 **35 条 × 244 字节**的静态记录数组。观测到的 r31 步长：

```
832DF544 → 832DFAFC = 1464 = 6 × 244   （分毫不差）
```

`1464 = 6 × 244` 正是「6 次子循环 × 244 字节记录步长」，**步长与结构完全吻合**。该 walk 停在第 ~29–32 条（循环 3 共 32 次），未跑完。

### 8. 待办（按优先级）

1. **查 `NtWaitForSingleObjectEx` 的宿主实现**：超时单位是否为 360 ABI 的 100 ns？`timeout & 0xFF` 这个掩码是在生成码里还是宿主里？`255` 在本实现里等于 25.5 µs 还是别的？——若客机传的是 `-1`（无限），被 `&0xFF` 截成 255，就会从「永久阻塞」退化成「25 µs 轮询空转」。
2. **找 `0x833165A0` 的 signal 方**：为什么生产者 `sub_82A74820` 从未执行？谁本该在 `sub_82CC6478` 的 init walk 之后调用它？
3. **重写验收判据**（原四条建立在已被推翻的链上）：
   - `entries` 是否越过 1,073,520（**最硬的单一数字**）
   - 是否出现 `TRY-FAIL` / `BLOCKED`
   - 7 个冻结线程的 `lr` 是否变化
   - `sub_82A74820` 的 watchpoint 是否 `hits>0`（须先修 watchpoint 只认函数入口的漏检）

---

## 2026-10-07 追记 · 第四轮续 · 三条独立审计 lane 的裁定（覆盖上一节的错误）

上一节里我有**四条说法被推翻**，其中两条方向性错误。逐条记账。

审计报告：`eden-test/_scratch/laneA-freeze-point.md`、`laneB-timeline-report.md`、`laneC-attack.md`、`laneD-critsec-audit.md`

### 更正 1（方向性）：四条线程是「阻塞」不是「空转」

上一节写「在超时重试环里空转」。**错。** 那是**代码形状**（确实存在 `cmpwi r3,257` 的重试分支），但**运行状态是阻塞**：

- 客机给 `sub_82A7C200` 传 `r4 == -1`（`recomp.91.cpp:19155-19162`）⇒ 该 thunk 返回 `r3 = 0`
- `mr r30,r3`（`recomp.24.cpp:859`）⇒ **`r30 = 0`**
- `mr r6,r30`（`:864`）⇒ 传入 **NULL timeout 指针**
- 宿主 `xobject.cpp:338`：`opt_timeout == nullptr` ⇒ `timeout_ms = ms::max()` = **INT64_MAX**

这与 stall 报告里的 `timeout_ms=9223372036854775807` **完全吻合**。

⇒ **`r30=00000000` 不是损坏，恰恰是「无限等待」的编码。** 而无限等待**永不返回 257**，所以那个 STATUS_TIMEOUT 重试分支**根本没被触发**。

### 更正 2：`& 0xFF` 掩码作用在 `alertable` 上，不是 timeout

我推测「`-1` 被 `&0xFF` 截成 255 ⇒ 退化成 25.5 µs 轮询」。**错。**

`recomp.24.cpp:860-861` `clrlwi r29,r28,24` 取的是 r28 的第 4 个字节，随后 `:865-866` `mr r5,r29` 把它作为**第 5 参 `alertable`** 传入（宿主签名 `xboxkrnl_threading.cpp:1138` 的第 3 参）。timeout 走的是 `r28` 本身经 thunk 转换，**未被截断**。`clrlwi ...,24` 是 PPC 取字节的常规写法，同函数族 `sub_82A6D8B8`（`recomp.26.cpp:20138-20139`）也是同一形状。

### 更正 3（方向性）：`KeCreateEvent` 写宿主句柄 —— **不是 bug**（原结论 FALSIFIED）

原结论「`guest_object_ptr_` 恒为 0 ⇒ 客机永远无法 signal」三条子命题全错：

1. `NtCreateEvent_entry(mapped_u32 handle_ptr, ...)`（`xboxkrnl_threading.cpp:708, 755-757`）——
   `handle_ptr` 是**句柄型 out-param**，`mapped_u32` 类型本身就说明它要装的是句柄不是指针。
2. 客机用 **`lwz r3,80(r1)`**（`recomp.26.cpp:20167-20168`）把句柄**标量取回**。
   PPC 上 `lwz` 不可能产生解引用（解引用需要带索引寄存器的 `lwzx`）。**客机从不把它当指针用。**
3. `guest_object_ptr_` **并非恒为 0**。句柄普查的**后段** pass（`fh1_handle_census.log` L400 起）显示
   `F80003F8 ... guest=3003F018`、`F8000404 ... guest=30049018`；
   `WAIT in` 行也带 4 个非零客机地址（`3001A018 / 30024018 / 3003F018 / 30049018`）。
   ⇒ **上一节更正 4 的「插入时刻字段无信息量」成立，但「客机无地址」不成立。** 两者不要混为一谈。

完整链路已闭合：`NtCreateEvent: MADE handle=0xf8000370` → 客机 `lwz` 取回 → `NTWAIT ENTER handle=0xf8000370 lr=0x82465ef8` → `WAIT in obj=26FFED20 handle=F8000370` → 宿主按句柄表 `LookupObject<XObject>(handle)` 反查。**四个句柄全部对上，类型正确（Event/Semaphore/Event/Semaphore）。**

`xevent.cpp:64-69` 的 `Query` 注释「not the stale guest header」是**既定设计**：宿主 `event_` 是信号状态唯一真源，`Query` 现场读它；因为 0 ms 等会**消耗**自动复位事件的信号，所以读完重新 `Set()` 一次。自洽。

### 更正 4：硬证据 —— 「released from」= 0

`xobject.cpp:404-418`：等待超过 3 s 就打 `stall:`（`:414`），改用无限等待重等（`:416`），**只有等待真的返回**才打 `released from handle`（`:417`）。

```
stall:            6
released from     0
```

**同一条代码路径、同一个日志、带内证明：6 个 stall 一次都没返回。** 这比「心跳 70 次 lr 不变」的推理硬得多。旁证：`WAIT in = 7`、`WAIT out = 2`。

### 更正 5：`enter - leave = 1` 不是稳定不变量，是**读序竞态**

我在上一节把「差 1」当作跨三个快照一致的证据。**错。** 全量解析 86 个快照：

```
guestaddr:  diff ∈ {-2, 0, 1, 2, 3}，其中 9 次为 0
lastwin:    diff ∈ {-5, -1, 0, 1, 2}，含 -5
```

**出现负值本身就是答案。** `dump_import_totals()`（`fh1_switch_main_extdata.cpp:1691-1708`）是逐个 `snprintf`、**无锁、无原子、无屏障**地读 `g_import_counts[]`；注册顺序让 **E 严格先于 L 被读**。于是一对在 E 与 L 读取之间完成的 Enter/Leave，**计进 L 却计不进 E** ⇒ `diff = -1`；两对 ⇒ `-2`。

⇒ **那个差值不是「当前持有的临界区数」，是一个符号取决于读取顺序的竞态窗口测量。** 且从日志第 4865 行起，全部 64 个计数器**连续 70 个快照逐位相同**，所谓终值 `36674/36673` 是**已停止进程的冻结快照**——此刻没有任何代码在执行，「持有」这个词无从谈起。

**另注：两轮运行不是独立佐证。** 两份 `fh1_critsec.log` **逐字节相同**（SHA-1 `d6fd3459b4cfc845`），64/64 个符号终值全同。那是**同一条确定性轨迹被观测 86 次**，不是 86 次独立采样。

### 更正 6（自我撤回）：「客机死在 `RtlTryEnterCriticalSection` 里」结构上不成立

我曾据「最后一个 import 是它 + 两个计数器同时冻结」推出客机卡死在该调用内。**撤回。** 读 `xboxkrnl_rtl.cpp` 的四条路径（`:561` Enter、`:602` TryEnter、`:633` Leave、`:397` Reset）都在返回前释放 `state.mutex`；`state.cv.wait(lock, …)`（`:590`）等待期间也释放。且 `CriticalSectionFor`（`:380-389`）用的是 `unordered_map<uint32_t, unique_ptr<GuestCriticalSection>>`——指向堆对象，**rehash 不会让已取出的引用失效**（我一度怀疑的失效式 bug 不成立）。

⇒ **TryEnter 无法永久阻塞。** 两个计数器同时冻结只是「进程整体停摆」的共同表现，不能定位到某个调用。

### 新增：信号侧的真实缺口

```
KeSetEvent（fh1_trace.log 全量）      251 次，覆盖 237 个不同 hostptr
其中 hostptr == 0x833165a0 的          0 次
被卡四对象 {26FFED20,28033D00,28099F40,29328080} 作为 KeSetEvent 目标   0 次
ReleaseSemaphore 在 fh1_trace.log 出现  0 次   ← release 路径没有任何逐次日志
```

⇒ **形状是「缺生产者」而不是「消费者坏了」**：信号机制本身是好的（251 次都落到了 237 个对象上），但**该设置这四个对象的那一侧从未运行**。

⚠️ 但「零次 signal」只能支持「它没有参与」（命题 b），**永远推不出「它就是缺失的那一环」（命题 c）**。要拿到 (c)，需要**不设上限、不按线程去重**的 `Set`/`Release` 逐次探针，把「被 signal 集」与「被卡集」直接做 diff。

### 顺带发现的潜在缺陷（待修，未验证影响）

`xobject.cpp:281-285` `TimeoutTicksToMs`：对**正值**（绝对时间）超时命中 `assert_always()` 并**返回 0**，
⇒ **绝对时间超时静默退化为 0 ms**（立即超时）。本次 4 条线程走的是无限路径，未触发；但只要客机有地方用绝对时间超时，这就是一个静默的错误行为。

### 旧工具审计结论（Lane D）

| 脚本 | 裁定 |
|---|---|
| `_scratch/critsec-ratio.py` | **不成立**。核心量 `E - I` 是「调用次数」减「曾初始化过的对象个数」——**量纲不同**；另有假阳性对照（先打 `CONTROL FAILED` 下一行立刻打 `CONTROL OK` 并 exit 0）、用 `max()` 抹掉快照历史、默认路径指向过期 run。 |
| `_scratch/find-critsec-users.py` | **方法可用，目标已过期**。提取器逻辑与阳性对照是诚实的（对照 `0x83440000` 命中 1,297 处）。但它分析的是**另一轮**日志里的地址，且本次实测被 O(emits × functions) 的嵌套函数搜索卡死 7 分钟。 |
| `ladder-facade/derisk-critsec.sh` | **从来就不是证据**。它是编译闸门，只会说「能编、四个符号在」。头部注释还在描述**旧设计**，不能引用。 |

⚠️ **陷阱**：`.local/rexglue-sdk/` 下有一份**过期副本**（`xboxkrnl_rtl.cpp` 25,644 B，2026/9/15），`glob` 会优先命中它。**权威树是 `.local/pinyon-shift/.local/rexglue/`**（约 26 KB+ 的当前版）。

### 结论（当前状态）

**死锁是真的，但原定的两个原因都错了。** 现状：

- **CONFIRMED**：7 个客机线程永久阻塞；4 条在 `sub_82465EC0` 的**无限等待**上（`lr=0x82465EF8`），1 条在 `KeWaitForSingleObject(Timeout=0)` 上（`lr=0x82A74744`）；`released from` = 0；临界区零竞争；`KeCreateEvent` 是正确的句柄式设计；作业队列与图形初始化从未开始；客机确定性冻结在 `entries=1,073,520` / `imports=74,345`。
- **UNKNOWN**：**该设置那四个对象的生产者是谁、为何没跑。** 这是唯一还没闭合的一环，也是下一刀要切的地方。

---

## 2026-10-07 追记 · 第四轮三续 · 「静态不可达」是假阴性，以及两个自己探针里的真 bug

### 1. Lane E 的结论，以及我对它的反驳

Lane E 在全图 233 个 TU 上普查后报告：`sub_82A74820`（唯一能给作业队列 drainer 事件
`0x833165A0` 发 `KeSetEvent` 的函数）**五个入口的外部引用全为 0**，因而判定「静态不可达、
作业队列是孤儿子系统」。它自己在报告末尾把「为什么控制流到不了那里」标成了 UNKNOWN——
这个克制是对的。

**但「零引用 ⇒ 不可达」是假阴性，而且反例就写在仓库里。**
`projects/nro-slimming/src/fh1_waiter_search.cpp:117-121` 已经记录：

> 整个 `0x82A7xxx` worker/job 家族是 **vtable 派发**的：`sub_82A746F8`、
> `sub_82A7A280`、`sub_82A74820` **全部零直接调用点**，所以再多静态分析也连不起来。
> 它们的 **vtable 活在 XEX 的压缩数据段里**——这件事因此被判为不可赢，卡了好几个星期。

**为什么文本普查必然看不到**：`.local/pinyon-shift/.local/rexglue/resources/templates/codegen/_indirect_call.inja`
第 19–39 行，`REX_CALL_INDIRECT_FUNC` 是这样分发的：

```c
#define REX_LOOKUP_FUNC(x, y) (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))
// 目标先按 [REX_CODE_BASE, REX_CODE_BASE + REX_CODE_SIZE + REX_THUNK_RESERVE_SIZE) 做边界检查，
// 命中就查模块运行时分发表；槽位为空再退回
// rex::runtime::ResolveIndirectFunction(target) —— 它查的是全局 FunctionDispatcher，
// 也就是 register.cpp 里所有 SetFunction(...) 注册过的地址。
```

**间接调用的目标地址在寄存器里**（`bctr` 的 CTR，或从客机内存的函数指针表装载），
**字面量不出现在任何生成的 `.cpp` 文本里**。`sub_82A74820` 的五个入口
（`0x82A74820/A0/AC/D4/E4`）全部在 `register.cpp:273161-273165` 注册过，
**因此任何 `bctr` 命中它们都能调进去**。

⇒ **Lane E 的阳性对照（`sub_82465EC0` 命中 6 处）只证明了工具能读那些 `.cpp`，
并没有证明它能看见函数指针表里的引用。这是两件事。**

⇒ `hits=0` **仍然不能证明** `sub_82A74820` 没跑。CALL-CENSUS 的 watchpoint 是否覆盖
「间接派发命中入口 0」这件事，**至今未验证**。

### 2. 本项目自己的 vtable 探针，533 次心跳全是垃圾

`fh1_waiter_search.log` 里有 **533** 行 `WORKER-VTABLE`，**每一行完全相同**：

```
WORKER-VTABLE (F8000014) thread=30012018 object=06000000 field0=876A6578 SFCI
```

七个不同线程（`30012018 / 3001C018 / 30032018 / 30041018 / 30057018 / 30065018 / 3006D018`）
报出同一个 `object` 和同一个 `field0`。**真实读数不可能是常量——这就是它哑了的证据。**

根因：`fh1_waiter_search.cpp:246` 的格式串有 **6 个转换符，只传了 5 个参数**：

```
"WORKER-VTABLE %s(%08X) thread=%08X object=%08X field0=%08X %s\n"
             1    2         3          4         5       6
传入: entry_name, thread_id, guest_obj, vt, <三元字符串>   ← 只有 5 个
```

实际错位情况：

| 转换符 | 实际打印 | 真正对应 |
|---|---|---|
| `%s` | `""` | entry_name（空） |
| `(%08X)` | `F8000014` | thread_id |
| `thread=%08X` | `30012018` | **guest_obj** —— 标签在说谎 |
| `object=%08X` | `06000000` | **vt** —— 标签在说谎 |
| `field0=%08X` | `876A6578` | 那个 `const char*` 指针被当十六进制打印 |
| `%s` | `SFCI` | **缺参数**，读的是调用栈上方的垃圾 |

**最讽刺的是：该行正上方的注释写着「Six conversions, six arguments. The previous version
passed five...」——诊断写下来了，代码从来没改，于是下一个读者相信它已经修好了。**

**已修**：改为 5 个转换符 / 5 个参数，并把两个说谎的标签改成它们真正打印的值
（`thread_handle=` / `guest_obj=`）。注释里保留了完整的错位对照表。

### 3. 顺带查出第二个真 bug：`say()` 不是 printf 风格

`fh1_switch_main_extdata.cpp:2189`（修前）：

```cpp
tracef("fh1-extdata: %s bad magic 0x%08X (want 0x%08X)", path, hdr.magic, kMagic);  // 参数齐全
say("ERR %s bad magic 0x%08X (want 0x%08X)");                                       // 一个都没传
```

`say(const char* text)` 的实现是 `std::fputs(text, stdout)` + `trace(text)`，**根本不做格式化**，
所以这条错误路径一直原样打印 `%s` 和 `%08X`。作者写了正确的 `tracef`，抄格式串给 `say` 时忘了带参数。

**已修**：`say` 改为 printf 风格（照抄同文件下方 `tracef` 的写法），并补上三个参数；
同时加 `__attribute__((format(printf, 1, 2)))`，让编译器在**下次**当场报错而不是让日志静默说谎。
其余 19 处 `say(...)` 调用全部只传单个字符串，源码级兼容，不受影响。

### 4. 新增可复用的检查工具

`eden-test/_scratch/fmtarg-audit.py`：**直接读真实源码**（不是抄一份副本——副本正是会漂移的东西），
剥掉注释、正确拼接 C++ 相邻字符串字面量、机械地数转换符与参数。

**这个工具自己先栽了一次**：第一版不认相邻字面量，把 10 处多行消息全误报成不匹配。
一个专门抓 varargs 错误的工具不能自己产假阳性，否则会被忽略，比没有更糟——修好后
**87 个调用点、0 处不匹配、PASS**。

（同样的错误我当场也犯了一次：第一版诊断脚本里有一行 `%-12s -> F800EE748 (%08X)` 只给了一个参数，
运行时直接 `TypeError`。这大概就是它容易发生的原因。）

### 5. 当前判决

**「缺生产者」这个结论方向仍然成立，但它现在挂在一个未验证的支点上。**

| 命题 | 状态 |
|---|---|
| 7 个客机线程永久阻塞 | **CONFIRMED**（`released from`=0 vs `stall:`=6） |
| 4 条在 `sub_82465EC0` 的**无限等待**上 | **CONFIRMED**（`r30=0` 是无限编码，与 `timeout_ms=INT64_MAX` 吻合） |
| 1 条在 `KeWaitForSingleObject(Timeout=0)` 上等 `0x833165A0` | **CONFIRMED** |
| 临界区无辜（`blocked`=0、无 `TRY-FAIL`/`BLOCKED`） | **CONFIRMED** |
| `KeCreateEvent` 写宿主句柄是正确的句柄式设计 | **CONFIRMED**（Lane C FALSIFIED 该旧结论） |
| 全图唯一的 `NtReleaseSemaphore` 调用点是 `sub_82474F98` | **CONFIRMED**（Lane E 全图普查） |
| **`sub_82A74820` 静态不可达 / 作业队列是孤儿** | **FALSIFIED** —— 该族是 vtable 派发，文本普查看不见 |
| `sub_82A74820` 到底有没有跑过 | **UNKNOWN**，且现有 watchpoint 无法判定 |
| 那四个对象该由谁 signal | **UNKNOWN**（句柄是运行时标量，静态连不起来） |

⇒ **下一刀不再是「加信号探针」，而是先修好判据**：让 CALL-CENSUS 的 watchpoint
覆盖**全部五个入口**，并覆盖**间接派发命中**这条路径。否则再多的阴性观测都只是在测一把坏尺子。

---

## 2026-10-07 追记 · 第四轮四续 · 四处格式串缺陷全部修完并经编译器验证

### 用真实工具链验证（不是「我觉得能编」）

`eden-test/syntax-check-one.sh` 需要容器内有 `/work` 和 `aarch64-none-elf-g++`。踩了两次：

1. 常驻容器（`v73b` / `v88_ladder_140805`）**挂的是 csgo-psv 的 `/proj` 和 `/csgo_src`，没有 `/work`**——
   Lane D 的判断正确。
2. `vitasdk` 镜像里**根本没有 `/opt/devkitpro`**；查了常驻容器才发现它只有
   **`arm-vita-eabi-*`（PSVita ARM32 工具链）**，不是 Switch 的 aarch64。

正确镜像是 **`devkitpro/devkita64:latest`**（本机镜像列表里有，2.79 GB）：

```
docker run --rm -v "E:\AI\FH1_SWITCH:/work" -w /work devkitpro/devkita64:latest \
  bash /work/eden-test/syntax-check-one.sh /work/projects/nro-slimming/src/<file>.cpp
```

这是本项目认可的第二条验证路径（「从真实构建脚本取参数」的那个脚本本身），
**几秒钟对一个 TU，不是 45 分钟全量构建**。

### 四处缺陷与验证结果

| # | 位置 | 缺陷 | 修法 |
|---|---|---|---|
| 1 | `fh1_waiter_search.cpp:246` | 格式串 **6 个转换符 vs 5 个参数**，且 `thread=`/`object=` 两个标签在说谎 | 改 5v5，标签改成真正打印的值 |
| 2 | `fh1_switch_main_extdata.cpp:2189` | `say()` 不是 printf 风格，调用却写了 3 个转换符 **0 个参数** ⇒ 错误路径原样打印 `%s`/`%08X` | `say` 改变参 + `format(printf,1,2)`，补齐参数 |
| 3 | `fh1_trace.h:213` | `spdlog::level::to_string_view()` 返回 `{ptr,len}` 结构体传给 `%s` ⇒ **aarch64 变参传结构体与传指针寄存器约定不同，真 UB**，只因首字是指针才碰巧能用 | 加 `.data()` |
| 4 | `fh1_switch_main_extdata.cpp:2373` | `sayf(..., "ERR open(%s) failed: %s", blob)` **两个 `%s` 只给一个参数** | 去掉多余的 `%s` |

验证输出：

```
fh1_waiter_search.cpp       : rc=0  diagnostics=4291 B   error: 0   format warnings: 0
fh1_switch_main_extdata.cpp : rc=0  diagnostics=11949 B  error: 0   format warnings: 0
```

### 为什么第 3、4 条是编译器抓的，不是我的审计抓的

`fmtarg-audit.py` 数的是**个数**；编译器数的是**个数 + 类型**。第 3 条参数个数是对的
（`string_view_t` 顶 `%s`），第 4 条参数个数不对但类型层面表现成「期待 `char*` 却拿不到下一个」。
**两者互补，不能互相替代。**

**阳性对照**：`sayf` 早就带 `format(printf,3,4)`（`:2154-2155`），所以第 4 条在编译期就被抓住了；
给 `say` 补上同名属性后，**其余 18 处 `say(...)` 调用一条告警都没有**——这证明属性机制在这个
文件里确实生效，也证明那 18 处本来就是对的。

⇒ **`-Wformat=` 是这套探针代码的现成、免费、且已经在工作的静态检查。**
把它接进构建当门禁，比任何事后脚本都便宜。

### 当前判决（未变）

| 命题 | 状态 |
|---|---|
| 7 个客机线程永久阻塞 | **CONFIRMED** |
| 4 条在 `sub_82465EC0` 的无限等待上 + 1 条在作业队列事件上 | **CONFIRMED** |
| 临界区无辜、`KeCreateEvent` 设计正确 | **CONFIRMED** |
| 全图唯一 `NtReleaseSemaphore` 调用点 = `sub_82474F98` | **CONFIRMED** |
| **`sub_82A74820` 静态不可达** | **FALSIFIED**——vtable 派发，文本普查看不见 |
| 那四个对象该由谁 signal | **UNKNOWN** |

⇒ **下一步仍然是修判据，不是加探针**：CALL-CENSUS 的 watchpoint 必须覆盖
`sub_82A74820` 的**全部五个入口**（`0x82A74820/A0/AC/D4/E4`）**并覆盖间接派发命中路径**。
在这之前，所有「`hits=0`」都只是在用一把已知不准的尺子量。

---

## 2026-10-07 追记 · 第四轮五续 · 判据缺陷定位，并补上唯一缺失的那个测量

### 1. `hits=0` 的两种失效方式，两种都被实测证实

本项目里回答「函数 X 跑过没有」的仪器有两套，**两套都会给出没有意义的 0**。

**（一）PC 采样环是滚动窗口。** `g_ring_fn[1024]`，`kPcSampleStride = 1`。
实测：86 次心跳，但**只有 16 块内容互不相同**（第 15–85 块是冻结后的重复），
独立观测 **14,908 次**函数进入，而客机总进入数是 **1,073,520** ⇒ **覆盖率 1.39%**，
共见到 791 个不同函数名。

一个在 107 万次里只被调几次的函数，落在 1.39% 的窗口之外是**算术结果，不是事实**。

**这个仪表还自相矛盾，而矛盾本身就是证据：**
线程 `3006D018` 停在 `lr=0x82A74744`——那是 `sub_82A746F8` 的**内部入口**，
说明它确实进过这个函数；而环里 `sub_82A746F8` 出现 **0** 次。
两者不是矛盾，是**同因**：那次进入事件不在任何保留下来的窗口里。

⚠️ 我自己在这个地方又差点犯一次：先报了「86,588 个样本」当证据量，
再去重发现只有 14,908 独立观测。**「样本数」不是「覆盖量」，重��的快照不增加信息。**

**（二）`fh1_watch::Count()` 只看间接派发，而且每个函数只列第一个入口。**
`fh1_switch_main_extdata.cpp:442` 的早退 `if ((target >> 16) != 0x82A7u) return;`
把匹配限制在 `0x82A7` 窗口；而 `kTargets[]` 每项只有一个地址。
`sub_82A74820` 注册了**五个**入口（`0x82A74820/A0/AC/D4/E4`），
`sub_82A746F8` 注册了**十个**。从第 2 到第 5 个入口到达都**不会被计数**。
另外它挂在 `REX_CALL_INDIRECT_FUNC` 上，**直接调用根本到不了这里**。

### 2. 为什么函数级采样器是正确位置

`pinyon_shift_pch.h:174-191`，`DEFINE_REX_FUNC` 生成的弱前向器：

```cpp
extern "C" void name(PPCContext& ctx, uint8_t* base) {
  FH1_PC_SAMPLE(#name, base);      // 编译期名字字符串
  return __imp__##name(ctx, base); // 真正函数体
}
```

`__imp__##name` 内部按 `ctx.dispatch_address`（`rex/ppc/context.h:281-286`：
「Guest address requested by table-based dispatch ... can resume inside its owning
AOT function」）选 `case`。**所以一个多入口函数的任何一个入口被派发时，
走的是同一个前向器指针，`FH1_PC_SAMPLE` 照样被调用。**

⇒ **一次函数级计数就同时覆盖了直接调用、间接调用、以及多入口函数的内部入口**——
这正是上面两套仪器各自缺的覆盖。

### 3. 已加：`FN-WATCH` 累计按名计数器

`fh1_switch_main_extdata.cpp`，在 `fh1_pc_sample` 里：

```cpp
for (int i = 0; i < kFnWatchCount; ++i) {
  if (std::strcmp(fn, kFnWatch[i].name) == 0) {
    g_fn_watch_hits[i].fetch_add(1u, std::memory_order_relaxed);
    break;
  }
}
```

盯 14 个函数：`sub_82A74820`（作业队列生产者，5 入口）、`sub_82A746F8`（drainer，10 入口）、
`sub_82A73840`、`sub_82A75328`、`sub_82A7A280`、`sub_82465EC0`（等待助手）、
`sub_82A6C940`/`82AED388`/`82C204B8`/`82A65D38`（四个调用方）、以及四个图形函数。

报告在 `fh1_watch_report()` 里输出为 `FN-WATCH` 块，随心跳打印。

**成本**：每次进入做 14 次短 strcmp。107 万次进入 ≈ 1500 万次字节比较，
在 40 秒的运行里是毫秒级；且**只有命中时才碰原子量**，热路径上无 cache line 争用
（与本文件既有的设计约定一致）。

**验证**：
```
fmtarg-audit.py : 88 个调用点，0 处不匹配，PASS
syntax-check    : rc=0   error: 0   format warnings: 0   object: 593712 B
```

**这次 0 的含义变了**：不是「窗口里没看见」，而是「这个增量从未执行过」。

### 4. 这一刀之后能回答什么

跑完一轮后，`FN-WATCH` 里 `sub_82A74820` 的 `entries=`：

- `> 0` ⇒ 生产者**确实跑了**，Lane E 的「孤儿子系统」和我的「生产者从未执行」**双双作废**，
  问题变成「它跑了但 `KeSetEvent(0x833165A0)` 没生效」——那是完全不同的修法。
- `= 0` ⇒ 生产者**真的**从未进入，这时「vtable 派发 + 静态不可见」这条推理才第一次
  有资格成立，而要解释的是**为什么客机从不通过 vtable 调它**。

⇒ **在此之前，本文档里所有「`hits=0` ⇒ 没跑」的句子都应视为无效证据。**

---

## 2026-10-07 追记 · 第四轮六续 · 新计数器自身的名字校验，以及旧 watch 清单的覆盖率实测

### 为什么必须先校验名字

本项目的记忆里有一条硬教训：`sub_<addr>` **经常不是真名**（`0x82A7DE0C` 实为 `__savegprlr_29`）。
今天已经栽了四次「探针看起来在工作、实际是哑的」：`fh1_str_probe` 存 `*p`、
`log_noisy` 默认 false、`WORKER-VTABLE` 格式串 6v5、`Count()` 只盯入口 0。

**如果 `kFnWatch` 里的名字对不上真实符号，我刚加的 FN-WATCH 就会是第五个哑探针，
而且照样输出 0。** 所以在跑构建之前先机械校验，不靠「应该没问题」。

工具：`eden-test/_scratch/fnwatch-name-check.py`，直读
`.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp`（20.9 MB）。

### 校验结果

解析 **419,524** 条 `SetFunction(...)` 注册、**76,885** 个不同符号名。

对照：
- 阳性（必须找到）：`__savegprlr_29` ✓、`__restgprlr_27` ✓、`__imp__RtlEnterCriticalSection` ✓
- 阴性（必须缺席）：`sub_DEADBEEF` ✓ 缺席、`sub_00000000` ✓ 缺席

**14 个 watch 名字全部为真：`VERDICT: PASS`。**

### 但入口计数把旧 watch 清单的问题量化得非常刺眼

| 函数 | 注册入口数 | 旧 `kTargets[]` 盯了几个 |
|---|---|---|
| `sub_82A6C940` | **30** | 1 |
| `sub_82DCEC28` | **30** | 1 |
| `sub_829FD808` | **28** | 1 |
| `sub_82A7A280` | **25** | 1 |
| `sub_82AED388` | 19 | 1 |
| `sub_829EE7B8` | 18 | 1 |
| `sub_82A6C940` 系列 / `sub_82C204B8` | 8 | 1 |
| `sub_82A746F8` | **10** | 1 |
| `sub_82A75328` | 6 | 1 |
| `sub_829FD1D8` | 6 | 1 |
| `sub_82A73840` | 4 | 1 |
| `sub_82A65D38` | 2 | 1 |
| `sub_82A74820` | **5** | 1 |
| `sub_82465EC0` | 5（含 `0x82465EF8` ✓） | 1 |

**旧清单对 `sub_82A6C940` 只覆盖了 30 个可能到达地址中的 1 个，对 `sub_82A7A280`
只覆盖 25 个中的 1 个。** 加上 `Count()` 只挂在 `REX_CALL_INDIRECT_FUNC` 上（直接调用不可见），
那些 `hits=0` 基本上**没有在测量任何东西**。

⇒ 文档里所有形如「`82A7xxxx hits=0` ⇒ 客机没走到作业队列 / 图形初始化」的句子，
**在 FN-WATCH 读数出来之前一律降级为「未知」。**

### 一个顺带的确认

`sub_82465EC0` 的 5 个入口是 `0x82465EC0 / EC8 / EDC / **EF8** / F18`——
`0x82465EF8` 正是那 4 个冻结线程的 `lr` 所在，**在列表内**。
所以「4 条线程阻塞在这个函数里」这个结论不受 watch 缺陷影响，是稳的。
被 watch 缺陷污染的是「哪些函数**没**被走到」这一类否定命题。

### 下一步

全量构建已在容器里跑起来（`link-trace.sh`，`devkitpro/devkita64`，日志
`.local/logs/link-trace-20261007.log`）。构建完成后部署并跑一轮，读 `FN-WATCH` 块。

---

## 2026-10-07 追记 · 判决轮 FN-WATCH 实测：竞态暴露，宿主指针泄漏

运行：`eden-test/runs/fnwatch-20261007-150118/`（NRO 132,948,024 B，构建 rc=0，
`out/fh1-trace/link-trace-20261007.log`）。本节含两个结果，一个是探针自身的缺陷，
一个是比死锁更根本的真 bug。

### 0. 先修自己的探针：FN-WATCH 块被截断

`fh1_watch_report()` 里新加的 FN-WATCH 块用了一个 1024 字节的 `char fw[]`，但 14 行
`%-14s entries=%-9u <长注释>` 远超 1024 字节。实测输出**在 `sub_82465EC0 entri` 处被齐腰截断**，
后面直接接 OOR-IMAGE 段——**恰恰是该函数注释里警告过的「报告看起来完整其实被截断」那个失败模式**，
我第一天刚记录过它，今天又自己犯了一次。

⇒ 待修：FN-WATCH 与 OOR-IMAGE 一样要**独立缓冲 + 独立 emit**，且行数固定后要断言未截断。

### 1. 判决性读数（截断前的可见部分）

```
FN-WATCH cumulative entries (never forgets, all entry paths):
  sub_82A74820   entries=0    job-queue producer (5 entries)
  sub_82A746F8   entries=0    drainer thread entry (10 entries)
  sub_82A73840   entries=0
  sub_82A75328   entries=0
  sub_82A7A280   entries=0
  sub_82465EC0   entri[截断]
```

**但这一轮不能拿来判决 `sub_82A74820`**——因为客机这一轮压根没走到作业队列（见下），
`entries=0` 是「客机还没执行到这里」，不是「执行了但没计数」。
**没有拿到阳性对照（`sub_82465EC0` 该非 0 却被截断），按项目规矩这一轮读数不可采信。**

### 2. 真正的新发现：宿主指针泄漏进客机内存（比死锁更根本）

这一轮客机的行为和前两轮**完全不同**，而且不是「我的改动引入的回归」——是**竞态**：

| | guestaddr（前两轮，逐字节相同） | fnwatch（本轮） |
|---|---|---|
| entries 终值 | 1,073,520（冻结） | 15,548（**仍在爬**，~1300/s） |
| 线程 | 7 个全冻结 | 2 个，还在动 |
| 临界区进入 | 36,674 | 9 |
| Unmapped **写**故障 | 全程 5 次 | **22,043 次** |

⇒ **「确定性死锁」被推翻。** 同一份源码、同一个客机，换个构建就在完全不同的地方、
以完全不同的方式坏掉。这是**竞态 / 非确定性初始化顺序**，前两轮「逐字节相同」只是那一组
线程时序恰好复现，不是必然。

**风暴的形态（新，t=21.09s 起）**：

```
[21.090384] Unmapped Read64  @ 0x00000021E0B3BFE0
[21.096507] Unmapped Write64 @ 0x00000021E0B3BFE0 = 0x000000212288ABB0
```

- 全部落在 `0x21E0B3BFE0`–`0x21E0B3C028`，一个**连续的宿主结构体字段区**。
- `0x21E0B3BFE0` = `0x2_1E0B3BFE0`，**33 位，远超客机内存上界 0x9FFFFFFF**，
  它本身就是**一个宿主指针被当作客机地址解引用**。
- 写进去的值是**又一个宿主指针**（`0x87821698`、`0x87768800`、`0x21288ABB0`…）。
  客机正沿着一个**宿主结构体的链表**走，每一步 trap、每一步把下一个宿主指针写回去。

**这是 ReXGlue 的 `XObject`/宿主结构把裸宿主指针暴露给了客机的经典形态**，和
`fh1_hostptr_scan` 一直在追的「host pointer present」是同一件事。`fh1_hostptr_scan.log`
里 `HOST POINTERS PRESENT: 8 this pass`、`LEAK 3000E028 = ...` 等行一直在报告它。

⇒ **这条比死锁更可操作**：死锁是症状，宿主指针泄漏是病根之一。客机一旦沿着泄漏的
宿主结构走岔，就永远回不到能 signal 那些对象的代码路径。

### 3. 结论修正

- ❌「确定性死锁，两轮逐字节相同」——**作废**，是竞态。
- ✅「7 线程永久阻塞、临界区无辜、`KeCreateEvent` 是正确句柄设计」——**仍成立**，
  这些是 `released from=0 vs stall:=6` 带内证据支撑的，不受本轮竞态影响。
- 🆕 **新病根候选：宿主指针泄漏进客机可解引用区**（`0x21E0B3BFxx` 字段链），t=21s 起。
- ⏳ FN-WATCH 判决**本轮无效**（客机没到目标 + 块被截断），需修截断后再跑。

### 4. 下一步（按优先级）

1. **修 FN-WATCH 截断**（独立缓冲 + 断言），否则下次读数仍不可信。
2. **追宿主指针泄漏**：`0x21E0B3BFE0` 那个宿主结构体是**谁**、**什么字段**把裸指针
   给了客机？`XObject` 写客机 header 时是否泄漏了 `native_ptr`（对比
   `xobject.cpp` 的 `SetNativePointer` / `StashHandle`）？这是比死锁更靠前的病根。
3. 两者都收敛后，再回头看 `sub_82A74820` 的 FN-WATCH（此时客机若能走到作业队列，读数才有效）。

---

## 2026-10-07 追记 · 判决轮续 · 修 FN-WATCH/CALL-CENSUS 截断（自己的探针，又一次）

### 病根：snprintf 返回「应写入长度」而非「实写入长度」

判决轮 `FN-WATCH` 块在 `sub_82465EC0 entri` 处齐腰断掉，后面接 OOR-IMAGE 段。
不是「注释写太长」，是**累积到单缓冲的写法 + snprintf 语义**共同作用：

- `snprintf` 返回**假如空间够就会写入的长度**。往 `char fw[1024]` 累积时，
  即使实写被截到 1000，`off` 仍按「应写长度」累加，很快冲过 `sizeof(fw)`。
- 一旦 `off >= cap`，`if (off < sizeof(fw))` 的守卫**把 TOTAL 行整条跳过**。
- 于是这个块同时丢掉尾部和总计，而下一段紧接着开始——**看起来像一个完整的报告**。

独立复现（`eden-test/_scratch/verify-truncation.py`，不依赖真实构建，纯 C 语义建模）：
```
14 行 + total = 1535 B 内容
OLD (char fw[1024]): 第 9..13 行中途截断；TOTAL 行 printed=False；off 冲到 1070
   实发尾部: '...note for function 9 with a'      <- 与观察到的半行同形
NEW (每行独立 emit): 14/14 完整；TOTAL 存活
阳性对照: 一条 402 B 的超宽行被明确拒绝(报 needs N bytes)，而不是静默截断
```

### 修法（两个块都改了）

`fh1_switch_main_extdata.cpp` 的 `fh1_watch_report()`：
- `FN-WATCH` 与 `CALL-CENSUS` 都改成**每行一次 `WatchEmit`**，任何一行都截断不了另一行。
- 每行 `snprintf` 后检查返回值：`rn < 0 || rn >= sizeof(row)` 时**不发出半行**，
  改发一条 `*** ... NEEDS %d B, BUF IS %d B ***` 的显式告警——宁可报「行放不下」，
  也不发一个看起来正常的半行。
- 总计行独立 emit，不再受任何行宽影响。

### 又一次「诊断写进注释、代码没改」

这个失败模式本轮第二次现身：上一节我刚把「FN-WATCH 被截断」写进文档，**同一个块
的同款截断还留在 CALL-CENSUS 里没修**。现在两个一起修，且都加了「放不下就报警」的断言。

### 验证

```
verify-truncation.py : 旧写法复现缺陷=True，新写法无截断=True，超宽行被拒=True  -> OVERALL PASS
fmtarg-audit.py      : 93 个调用点，0 处不匹配，PASS（比上轮 88 多了新 emit 行）
syntax-check         : rc=0   error=0   format warnings=0
```

### 状态

- ✅ 截断已修，下一轮 `FN-WATCH` 读数**不会再被自身截断**吞掉 `sub_82465EC0` 这个阳性对照。
- ⏳ 但本轮判决仍**不算数**：客机这一轮压根没走到作业队列（宿主指针泄漏让它更早崩了），
  `sub_82A74820 entries=0` 是「还没执行到」。**泄漏修好 + 截断修好，两者齐备后重跑，FN-WATCH 才有效。**
- 🎯 当前唯一最高优先：**追 `0x21E0B3BFE0` 宿主指针泄漏**（已派 verifier lane 深挖）。

---

## 2026-10-07 追记 · Lane F 复核：观察成立，但证明它的那把尺子是坏的

`eden-test/_scratch/laneF-hostptr.md`。Lane F 是一路**专门去推翻我**的 verifier。
它推翻了一半，救回了另一半。

### 它推翻的（我错在仪器，不在观察）

**① 我引用的「ground truth」根本无效。** `fh1_hostptr_scan.cpp:263`：

```cpp
bool is_host_pointer(std::uint64_t v) {
  return v >= 0x0000'1000'0000'0000ull && v < 0x0000'8000'0000'0000ull;
}
```

下界 = **281,474,976,710,656（281 TB）**。而本轮所有真实宿主地址在 **132–135 GB**，
**比门槛低约 2000 倍**。实测：**685 个宿主带地址，`is_host_pointer` 接受 0 个、拒绝 685 个。**

⇒ **`>>> HOST POINTERS PRESENT: 8` 的含义是「8 个字落在了 281–2252 TB 带」，
不是「找到 8 个泄漏的宿主指针」。** 那些 `LEAK 3000E028` 行是 `is_suspicious` 命中
（截断的客机地址形状），源码 `:266-269` 自己就称之为「另一个 bug」。
**本轮没有任何有效测量表明客机内存里有宿主指针——我一直引用的正是这个无效测量。**

**② `XObject` 头方案被直接推翻**：`StashHandle`（`include/rex/system/xobject.h:224-227`）
是 `wait_list_flink/blink` 的**唯一活跃写入者**（普查：全树只匹配它 + 一个 `.bak`），
写的是签名 `REX\0` + 句柄，不是宿主指针；成员是 `guest_object_ptr_`（客机 uint32），
`SetNativePointer` 在 `xobject.cpp:566` 做了转换。运行证据也一致：667 条 POST 行
`flink=0x52455800`（即 `kXObjSignature`）无一例外。**候选 (a) 不成立。**

**③ 探针不是元凶**：5 个探针里零个 `Read64`/`Write<`，`scan_pages` 按宿主指针走页、
`note_hit` 只记录不追踪指针。**候选 (c) 不成立。** 并且 `GetFileTimeStampRaw`
**不是我们的探针**（它没有 `fh1_` 前缀，是 Eden 的 HLE FS 服务），我此前把它当成探针也是错的。

**④ 我补给它的字段步长推断也是错的**：实测宿主结构上的偏移是
**+0x00, +0x10, +0x18, +0x28, +0x30, +0x38, +0x40, +0x48**；
`+0x08` 与 `+0x20` **在宿主结构上从未被访问过**（尽管它们在 NULL 基址上被访问）。
**任何基于我那个步长的布局论证都是错的。**

**⑤ Lane F 的首要建议在本项目不可行**：它主张在 `core/memory.cpp:624/645`
给模拟器缺页处理加插桩以取得 guest PC。但 **Eden 是纯二进制发行版**
（工作区只有 `eden.exe`/`eden-cli.exe`，无源码；那里的 `core/memory.cpp` 是 ReXGlue 自己的
316 行、零个 "Unmapped"）。**重编模拟器远超本项目范围。**

### 它救回来的（观察独立成立）

**不依赖那个坏探针，直接拿模拟器自己打印的对象地址当参照带：**

| 来源 | 地址 | 量级 |
|---|---|---|
| 模拟器自己的宿主对象（`fh1_deko3d.log`） | `0x21084036F0` – `0x2108432FA0` | ~132 GB |
| **客机解引用**的故障地址 | `0x21E0B3BFE0` – `0x21E0B3C028` | ~135 GB |
| 客机**写入**的值 | `0x2122850D20`、`0x212288ABB0` … | ~132 GB |

**三者落在同一条 ~132–135 GB 宿主带内**（`eden-test/_scratch/hostband.py` 可复算）。
**⇒ 客机确实把宿主指针当客机地址解引用了。**

**Lane F 的反驳对「探针」成立、对「观察」不成立：死的不是现象，是那把尺子。**

### 已修：让尺子自校准

`fh1_hostptr_scan.cpp`：
- 下界从硬编码 `0x1000000000000`（281 TB）改为 `0x0000'0020'0000'0000`（128 GB），
  **与它自己上方注释里早已写明的正确带（`0x21xxxxxxxxxx`）对齐**——
  **又一次「注释里的诊断是对的、代码没跟上」，而这次差 2000 倍。**
- 新增**运行时自校准**：以 `&g_fd`（本进程真实拥有的宿主对象）为锚点下取整，
  分配器换位置时探针不会再次静默失明。
- 新增 `HOSTPTR-CALIB` 日志行，打印 `anchor / host_floor / host_ceiling / (runtime|fallback)`，
  **让这把尺子自己报出它在对什么比较**，而不是让人相信一个魔数。

验证：`rc=0   error=0   format warnings=0`；`fmtarg-audit.py` 93 个调用点 0 处不匹配。

### 仍未闭合

- **泄漏的写入点未知**：谁把裸宿主指针放进客机可解引用区，仍未定位。
  Lane F 排除了 (a) `XObject` 头、(c) 探针；剩下最可能的一族是
  **(b) 客机可见容器被塞了宿主元素**，但它没找到那个容器。
- **Lane F 挖出的真实不对称（最有价值的一条）**：
  `GetNativeObject` 对参数做 `reinterpret_cast` **而没有 `TranslateVirtual`**（`xobject.cpp:671`），
  而 `SetNativePointer` 在 `:566` 做了转换。
  **⇒ 一个上游的坏客机地址会静默变成野宿主指针，而不是被 translate 检查捕获。**
  这正是「任何坏指针变成这种特征」的确切机制，值得单独深挖。
- `XObject::CreateNative` 返回宿主指针（`xobject.cpp:557`）；是否有调用方把它持久化进客机内存，
  **调用方普查未完成**。

---

## 2026-10-07 追记 · Lane G 收口：`GetNativeObject` 调用方普查，**否定结论**

`eden-test/_scratch/laneG-getnative.md`。这一路专门去回答一个 yes/no 问题，
答案是**否**，而且是一个**有证据的否定结论**——它把这条线关掉了。

### 问题

**有没有 `GetNativeObject` 的调用方传了「客机地址」而不是「已翻译的宿主指针」？**

### 结论：**没有。16 个存活调用点全部传已翻译的宿主指针。**

普查口径（`project/…/rexglue/`，排除 `*.bak*`/`.pch`/`.obj`/`.lib`/`.def`）：
宽松普查得到 24 行 = **16 个调用** + 1 个定义（`xobject.cpp:656`）+ 2 个声明
（`xobject.h:200/203`）+ 1 个模板体（`:377`）+ 4 处注释/trace 字符串。
分布在两个文件：`xboxkrnl_threading.cpp`（13）、`xboxkrnl_ob.cpp`（3）。

**为什么 16 个都是宿主指针——两条机制覆盖全树：**
- `MappedPtr<T>::operator T*()`（`include/rex/types.h:181`）与 `MappedPtr<void>::operator void*()`（`:247`）
  都返回 `host_ptr_`；`ppc_ptr_t`=`MappedPtr<T>`（`:420`）、`mapped_void`=`MappedPtr<void>`（`:408`）。
  **翻译发生在包装类构造时**，隐式转换交出的就是宿主那一半。
- 显式 `TranslateVirtual`，返回宿主地址（`xmemory.h:399-406`：`virtual_membase_ + guest_address`）。

**永远不会触发的陷阱**：`explicit operator u32()`（`types.h:195/250`）给的是**客机**地址——
**全树没有任何一处 cast 成它**。这是最关键的一条：唯一的「拿到客机地址」的入口没有任何调用者使用。

**最高风险形状（结构体字段）已逐个核实**：`threading.cpp:1209` 从客机内存读 `objects_ptr[n]`
并**确实**做了翻译；`threading.cpp:1565-1568/1587/1620/1659/1672` 用 `&lock_ptr->member`，
而 `lock_ptr` 是 `ppc_ptr_t<X_ERWLOCK>`（`:1559`），`operator->`（`types.h:183`）给出宿主映射。
跨 TU 调用方 `xboxkrnl_rtl.cpp:653` 传 `cs.host_address()`——显式宿主。
`ob.cpp:157,173` 的参数是**裸客机 u32**（正是肇事形状），但在 `ob.cpp:164-165/192-193` 先翻译了。

### Lane G 的阳性对照（它自己差点也交了个假零）

- 同一轮 10,555 文件普查里 `SetNativePointer`=3、`TranslateVirtual`=220 ⇒ 工具确实活着。
- 233 个 `pinyon_shift_recomp.*.cpp`（约 271 MB）**在 rexglue 树之外**，位于
  `.local/pinyon-shift/.local/generated/default/`；对照 `DEFINE_REX_FUNC`=76,502、
  `REX_LOAD_U32`=491,008 证明确实读到了，而 `GetNativeObject`=0（另 6 个内核符号也 0）——
  **CONFIRMED ZERO**（生成层是客机重编译函数，零内核 API 命中属正常）。
- ⚠️ 它**第一次普查给出了一个假零**：把 `A|B` 传给了 `-SimpleMatch`（当字面量搜），自己发现后重跑。
  **又一次「仪器坏了，数字却长得完全合理」——同一个坑今天已经犯到第四次。**

### 这一轮最重要的判决

> **`0x21E0B3BFxx` 是 40 位，不可能是 32 位客机地址（客机 RAM 上界 0x9FFFFFFF）。它是一个宿主地址。**

⇒ 我上一节设想的「坏客机地址静默变野宿主指针」**在这棵树上没有实际发生**。
`xobject.cpp:671` 的不对称是**潜在隐患**（`GetNativeObject` 对参数零来源校验，
唯一的检查是 `assert_not_null` at `:658`），**不是活的 bug**。将来任何新调用方传客机地址都会复现
「永远走首次创建分支、客机结构永不被标记初始化」。

### 搜索空间已收窄到一处

| 路径 | 状态 |
|---|---|
| `XObject` 客机结构头方案 | **排除**（Lane F） |
| `GetNativeObject` 调用方 | **排除**（Lane G，16/16 合规） |
| `CreateNative` / `object_type_ptr` | **排除**（我；`SystemHeapAlloc` 返回 `uint32_t`） |
| 五个探针自身 | **排除**（Lane F） |
| Eden 自身 | **无源码可改**，不在本项目范围（Lane F） |
| **GPU / deko3d / NVDRV 路径** | **← 唯一还没人查过的** |

⇒ 客机手里那个宿主地址（`0x21E0B3BFxx`）**来自 GPU/deko3d 子系统**是当前最强假设：
`fh1_deko3d.log` 里 `device=0x21084036F0`、`fbMemBlock=`、`codeMemBlock=`、`cmdbuf=`
全在同一 ~132 GB 宿主带。已派 Lane H 专查「谁把宿主指针写进客机可读的位置」。

### 方法记要

- 「阴性结论」需要和阳性结论同等严格的证据。Lane G 的 16/16 之所以可信，
  是因为它同时给了**调用方清单 + 两种翻译机制的源码位置 + 阳性对照 + 假零自查**。
- **一个普查给出 0 之前，先证明工具活着**（`SetNativePointer`=3 / `TranslateVirtual`=220）。
- `-SimpleMatch` 传 `A|B` 是**字面量匹配**，不是或——今天第四个「仪器坏了数字却合理」的实例。

---

## 2026-10-07 追记 · Lane H 判决：**那 30,962 次「风暴」是我们自己的宿主代码，不是客机**

`eden-test/_scratch/laneH-gpuptr.md`。**这一节推翻上一节的核心判断，必须记在最显眼处。**

### 载荷事实（自己复核过，`eden-test/_scratch/bitwidth.py`）

```
0x0021E0B3BFE0  bits=38  fits_u32=False   (135.5 GB)
0x0021E0B3C010  bits=38  fits_u32=False
0x0021E0B3C018  bits=38  fits_u32=False
0x0021E0B3C028  bits=38  fits_u32=False
0x002122850D20  bits=38  fits_u32=False   (132.5 GB)
0x00212288ABB0  bits=38  fits_u32=False
```

**32 位 PowerPC 客机寄存器装不下 38 位地址。** 客机 RAM 上界是 `0x9FFFFFFF`。

⇒ **触发 `Unmapped` 的不是重编译的客机代码，是我们自己的 aarch64 NRO 宿主代码**，
Eden 的 MMU 把它的访问记成了「未映射」。

⇒ **那 30,962 次访问全是探针自己制造的。**
连 `NULL+0x8/0x10/0x20` 那 1,995 次**也是宿主侧的，不是客机**。
**客机从头到尾没做过这些访问。**

### 这同时解释了 170 倍减速

判决轮客机只有 ~1,300 次/秒（对比前两轮 ~26,800 次/秒），
**原因不是客机变慢了，是我们自己的探针在做 30,962 次会触发 Eden 访问违例路径的内存访问**。

**⇒ 这是本项目早就写下的纪律被自己违反：**
> 「探针不能改变被测行为；绝不在热路径写 SD（曾打死运行）」

以及 `xobject.cpp:694-695` 里上一位 session 留下的同款警告：
> 「a probe that can starve the thing it measures is worse than none」

**⇒ 在把这批探针关掉之前，判决轮的 guest 侧数字（entries 15,548、速率 ~1,300/s）
全部不可信——尺子自己把被测物压垮了。**

### 故障带的形状

```
跨度 0x21E0B3BFE0..0x21E0B3C028 = 73 字节 = 9 个 8 字节槽
在我们自己的 deko3d 宿主带上方 3.4 GB
每 ~150-160 ms 一轮（与我先前测到的 NULL/宿主指针交替节奏吻合）
```

**⇒ 这是一条 9 个指针大小成员的小结构体，被某条 ~150 ms 的宿主线程周期性地走一遍。**
它不是「泄漏进客机内存的字段」，**是宿主侧一次结构体遍历**。

### GPU/deko3d 路径：干净否定

Lane H 排除了我指定的最后一个方向，三条独立闭合：

1. `deko3d_graphics_system.cpp:80-89` `SetupGuestGpu`（唯一向客机注册 GPU 服务的钩子）
   是**完全的空实现**：`(void)function_dispatcher; (void)kernel_state;`。**没有任何 `dk*` 句柄被交出去。**
2. 我们只覆盖 4 个方法；`InitializeRingBuffer` / `SetInterruptCallback` /
   `EnableReadPointerWriteBack` 保持默认空实现（`interfaces/graphics.h:61-72`）——**环形缓冲根本没建立**，
   所以不存在「宿主环形缓冲地址被送给客机」这回事。
3. `deko3d_init.cpp:394-398`：`dkMemBlockGetCpuAddr()` 全树只出现一次，
   是 shader 代码 memcpy 的**目的**地址，**从不作为值被存下**。

附带排除：Xenos `src/graphics` 的命令处理器**根本不在二进制里**
（`link-trace.sh:52` 丢 `graphics_plugin_main.o`、`:119` 丢 `xboxkrnl_video.o`，
`out/fh1-trace/` 里没有任何 `graphics_*.o`）；NVDRV 包装器从不运行
（`fh1_deko3d.log:36` `dkQueueCreate SKIPPED (headless)`）。

### 方法论记要（本轮最值钱的一条）

> **「某条日志说客机在干 X」之前，先问：X 的地址放得进客机寄存器吗？**

我今天先后用两个坏仪器（`is_host_pointer` 分类器、`snprintf` 截断）得出结论，
最后又被**一次位宽检查**推翻整节。**地址位宽是最便宜的证伪工具，却排最后才做。**

⇒ **纪律：拿到一个「客机在访问地址 A」的读数，第一步算 `A.bit_length()`
和客机地址空间上界。超过 32 位就说明这是宿主侧活动，立刻停止「泄漏进客机内存」的叙事。**

### 下一步

已派 Lane I：定位到底是哪个探针/心跳线程在走那个 9 槽结构体，
以及各自的关闭开关（`FH1_*` 宏 / 环境变量 / cfg），
以便做一次「逐个关掉探针」的控制组跑轮，把被污染的测量恢复成可信的。

---

## 2026-10-07 追记 · Lane I 判决：**我上一条的「位宽」论证本身是错的**

`eden-test/_scratch/laneI-whofaults.md`。**这是本次会话最重要的一次自我纠正，优先级高于我此前任何一条结论。**

### 我上一节写错了什么

我上一节用「地址是 38 位，32 位 PPC 寄存器装不下」推出：
> **触发故障的不是重编译的客机代码，是我们自己的 aarch64 NRO 宿主代码。**

**这个推理是错的。** Lane I 指出：重编译器的寄存器字段是 **`ctx.rX.s64`——64 位**，
发射的加法**从不截断**。

### 自己复核（`eden-test/_scratch/trunc-check.py`）

```
recomp TUs found: 233                     <- 阳性对照：确实读到了
  143,350  负 64 位基址装载                <- 与 Lane I 数字完全一致
  416,229  64 位寄存器加法                 <- 与 Lane I 数字完全一致
        0  ctx.rN.s64 -> u32/int32 的显式截断
  233/233  文件同时含负基址与加法
```

（顺带说明：我脚本里那个「233,330 个 `static_cast<u32>`」是**宽松字符串计数**，
包含访存转换，**不是寄存器截断**；精确模式给出 0。**又一次「普查正则要求裸形式会给出总体错觉」。**）

**⇒ `ctx.rN.s64` 是 64 位、算术不收窄 ⇒ 客机寄存器确实能持有 `0x21E0B3BFE0`。**
**⇒ 那些访问是客机代码发出的。我上一节的结论作废。**

### 我为什么会在连续三节里把同一条风暴讲错三次

| 节 | 我的结论 | 被谁推翻 | 真实情况 |
|---|---|---|---|
| 上一节之前 | 宿主指针泄漏进客机内存，客机沿宿主链表走 | Lane H | 部分成立（确实有宿主指针），但**故障是宿主侧** |
| 上一节 | 38 位 ⇒ 装不进客机寄存器 ⇒ **是我们的宿主探针** | Lane I | **完全错误**：寄存器是 64 位不收窄 |
| 本节 | **是客机代码**，根因是重编译寄存器算术缺 32 位截断 | — | Lane I 的 INFERRED（强）结论 |

**⇒ 纪律：「地址 38 位所以不是客机」这种论证，必须先去读寄存器字段的声明再下。**
**我在没读 `rex/ppc/context.h` 的情况下用了一个听起来严谨的位宽论证。**
**位宽是最便宜的证伪工具——但只在确认了字段宽度之后才成立。**

### Lane I 对「宿主探针」论的三个证伪（都 CONFIRMED）

1. **记录者不是我们的**：`core/memory.cpp:624/645` 在我们树里**不存在**——
   `rexglue/src/core/memory.cpp` 只有 **380 行**，且全树零个 "Unmapped"。
   它在 Eden 二进制里。
2. **我们的探针够不到会记录日志的 MMU**：所有客机访存都经 `TranslateVirtual()`
   （`xmemory.h:399-406`，就是 `virtual_membase_ + guest_address` 的裸算术）；
   探针树与整个 include 树里 `ReadVirtual`/`WriteVirtual`/`Read64`/`Write64` **均为 0**
   （`TranslateVirtual` 作阳性对照）。
3. **我们的探针从不写客机内存**：20 处写形状匹配全是 `std::atomic::store` 写我们自己的全局量
   （`fh1_handle_census.cpp:571,615`）或 `*p` 扫 cfg。
   **而这条流是 22,710 次写 / 8,252 次读，单一地址 16,323 次命中——只读探针做不到。**

### 节奏也对不上心跳

665 个周期 ÷ **71** 次心跳 = **9.50，非整数** ⇒ **不由心跳驱动**。
故障是 t=21.317 s 起**平坦 ~400/秒**，而心跳是 1 Hz。
我先前说的「每 150–160 ms」是**周期间隔**，不是心跳——**我把两者搞混了。**

### 但那个 9 槽结构体是真的，而且它是客机的

663/665 个周期共享同一组偏移：`+0x00,+0x10,+0x28,+0x30,+0x38,+0x40,+0x48`，
加上 NULL 基址读 `0x8/0x10/0x20`（**恰好每周期 3 次**）
⇒ **9 个 8 字节成员，`+0x18` 处有个洞。**

每周期的形状：
`+0x10 = 1`（像是一把锁）→ 走表头 → 从 **NULL 基址**读 `base+8/+0x10/+0x20` →
一个宿主指针进三个槽 → 然后把 **7–9 个客机函数地址**（`0x8776_`、`0x8781_`）写到 `+0x00`。

**⇒ 这是一个 freelist 的 push/pop，基址是 NULL 或错的。**
配合「寄存器 64 位不收窄」，最自然的解释是：
**客机算出地址时高位没有被截断，于是 `TranslateVirtual` 拿到一个错的值，
返回 null，而调用方没检查就继续用。**

**评级（Lane I）**：
1. **INFERRED（强）**——重编译客机代码因缺 32 位截断而以 NULL/错误基址做 freelist 操作。符合全部实测。
2. **UNKNOWN**——具体是哪个客机函数。需要故障时刻的 PC/BBID，日志里没有回溯。
3. **RULED OUT**——六个探针全部。

### 探针开关（供负面控制用，不是修复）

`FH1_HOSTPTR_SCAN` / `FH1_HANDLE_CENSUS` / `FH1_GUEST_GAP` / `FH1_WAITER_SEARCH` /
`FH1_CALL_CENSUS`，全是 `-D` 宏、默认 0。
**关掉它们不会消除这条故障流**——值得跑一次作为**负面对照**，
用来证明这条流与探针无关（而不是当成修复）。

### 会定案的下一步

需要**故障时刻的客机 PC / BBID**。仓库里已有相关工具：
`eden-test/probe-sweep-pc.ps1`、`final-pc-ring.py`、`test-faultlogcost.ps1`。
⚠️ 但这些捕获路径上曾有过**同步写盘打死运行**（t=32.7 s）的前科——
`xobject.cpp:530-535` 记着「第一个版本在 `REX_LOAD_U32` 里内联 `WatchEmit`，它杀死了那一轮」。
**任何新的故障时刻捕获必须先证明它不会饿死被测物。**

---

## 2026-10-07 追记 · 根因定位到重编译器的寄存器模型：**`lis`/`addi` 不收窄**

`eden-test/_scratch/memapi2.py`、`lisi.py`（均带**文件内**阳性对照）。

### 载荷事实

```
IN-FILE POSITIVE CONTROL : DEFINE_REX_FUNC = 76,502   （实读 259.1 MB / 233 TU）
ctx.rN.u32 出现次数      : 1,748,830
ctx.rN.s64 赋值           :   809,177
static_cast               :    17,328
reinterpret_cast          :     1,123

lis   以 ctx.rN.s64 发射   :   138,872
addi  以 ctx.rN.s64 发射   :   408,239
```

**⇒ `lis` 与 `addi`——构造每一个客机地址的两条指令——按 64 位建模，完全不收窄。**

样本：
```cpp
// lis r11,-31954    ctx.r11.s64 = ...
// addi r31,r11,20  ctx.r31.s64 = ctx.r11.s64 + ...
// addi r31,r31,4   ctx.r31.s64 = ctx.r31.s64 + ...
```

### 而字操作**是**收窄的

```cpp
// mullw r10,r8,r10 → ctx.r10.s64 = int64_t(ctx.r8.s32) * int64_t(ctx.r10.s32);   <- 收窄了
// divw  r8,r9,r10  → ctx.r8.u64  = uint32_t(ctx.r10.u32 ? ctx.r9.u32 / ctx.r10.u32 : 0);  <- 收窄了
```

**⇒ 重编译器的寄存器模型自相矛盾：`mullw`/`divw` 显式取 `.u32`/`.s32`，
而 `lis`/`addi` 直接在 `.s64` 上做加减。缺的恰恰是构造地址的那部分。**

### 另一条干净的否定：`TranslateVirtual` 边界是安全的

`include/rex/system/xmemory.h:399`：
```cpp
inline T TranslateVirtual(uint32_t guest_address) const;
```

**签名收 `uint32_t`。** 任何调用方传 `ctx.rX.s64` 都会被 C++ **隐式收窄**。
**⇒ 凡走 `TranslateVirtual` 的路径都安全，bug 不在这个边界上。**
（Lane I 报的 `mem->` / `Translate*` / `load_and_swap` 全为 0，是因为生成码根本不用这些名字——
**又一次「全零」必须配文件内对照才可信**，我的第一版脚本就是栽在这里。）

### 后果与仍未闭合的部分

**⇒ 结论（CONFIRMED 结构事实 + INFERRED 后果）**：地址构造路径不收窄，
使客机寄存器可以持有超出 32 位范围的地址值；这解释了
Lane I 的 INFERRED 根因——「客机算出地址时高位没被截断，`TranslateVirtual` 拿到错的值返回 null，
调用方没检查就继续用」。

**仍未闭合**：不收窄如何**具体**变成 `0x21E0B3BFE0` 这样一个正的 38 位值。
`lis` 的负立即数产生的是符号扩展（`0xFFFF____` 形状），与观测到的正的 `0x21E0____` 不符。
**⇒ 缺的那一步是：哪条路径把 `.s64` 原样交给了访存、绕过了 `TranslateVirtual` 的 uint32 收窄。**
生成码的访存 API 名字尚未普查到（本轮所有候选模式全 0，需带对照重做）。

### 这一轮的两次工具事故（都要记）

1. **第一版访存普查「全零」**：只验证了 `glob` 找到 233 个文件，**没有验证能在文件内部匹配**。
   加了文件内对照（`DEFINE_REX_FUNC` = 76,502）才拿到真实数据。
   **⇒ 「N 个文件」不是阳性对照，「文件里能搜到已知字符串」才是。**
2. **我自己脚本里的宽松计数误导**：`static_cast<u32>` 数出 233,330，
   但那包含访存转换，**不是寄存器截断**；精确模式给出 0。
   **⇒ 普查正则要求裸形式时会给出一个看起来像结论的总体错觉。**

### 方法论：位宽论证的正确用法

我上一节用「38 位装不进 32 位寄存器」否定了「客机代码」，**错在没先读字段声明**。
正确顺序是：
1. 先读**字段/变量的声明**（`ctx.rX.s64` 是 64 位），
2. 再看**算术是否收窄**（`lis`/`addi` 不收窄），
3. 最后才用位宽说话。

**位宽是最便宜的证伪工具——但只在确认了字段宽度之后才成立。**

---

## 2026-10-07 追记 · 判决轮最终定案：**那 30,962 次故障是客机读 NULL 页，`0x21E0B3BFE0` 只是 `base` 本身**

`eden-test/_scratch/baseproof.py`。**这是整场调查的收口。**

### 关键的一行代码

`generated/default/pinyon_shift_pch.h:258,265,272`：

```c
#define REX_RAW_ADDR(x) (base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
#define REX_LOAD_U32(x)  (FH1_SWEEP(x), __builtin_bswap32(*(volatile u32*)(base + (u32)(x) + ...)))
#define REX_STORE_U32(x, y) (*(volatile u32*)(base + (u32)(x) + ...) = __builtin_bswap32(y))
```

**每个访存的最终地址都是 `base + (u32)(x)`。`base` 是 Eden 里被模拟内存映射的宿主基址。**

**⇒ Eden 日志里那行 `Unmapped @ 0x00000021E0B3BFE0`，字面含义是「客机读了客机地址 0x00」。**
**它长得像宿主指针，只因为它就是 `base` 本身。**

### 验证：把最密集的故障地址当作 base，其余全部命中

```
0x21E0B3BFE0  16985  ->  base + 0x00
0x21E0B3BFF0   1330  ->  base + 0x10
0x21E0B3BFF8      1  ->  base + 0x18
0x21E0B3C008   1330  ->  base + 0x28
0x21E0B3C010   3325  ->  base + 0x30
0x21E0B3C018   2660  ->  base + 0x38
0x21E0B3C020   1330  ->  base + 0x40
0x21E0B3C028   1995  ->  base + 0x48
全部落在客机空间最前面 0x50 字节内 : True
```

**⇒ 这是一条 9 槽结构体的 freelist push/pop，基址是 NULL（或近 NULL）。**
与 Lane I 独立得到的偏移集 `+0x00,+0x10,+0x28,+0x30,+0x38,+0x40,+0x48`（+0x18 空洞）
**逐项吻合**——两路独立方法（他看日志地址结构，我读访存宏）收敛到同一个结论。

### 三条叙事就此判定

| 叙事 | 判决 |
|---|---|
| 「宿主指针泄漏进客机内存」 | **作废**。那个「宿主地址」是 `base`，不是泄漏的指针。 |
| 「38 位装不进客机寄存器 ⇒ 是我们的探针」 | **作废**（Lane I）。`ctx.rX.s64` 是 64 位；但**结论也不需要它**。 |
| **「客机以 NULL 基址做 freelist 操作」** | **CONFIRMED**（结构事实 + 两路独立收敛） |

### 同时确认：`REX_LOAD_*` 全部收窄，之前那条担忧不成立

`REX_LOAD_U8/U16/U32/U64`、`REX_STORE_U8..U64`、`REX_LOAD_STRING`
**无一例外都有 `(u32)(x)`**。
真实发射形态也一致：
```cpp
// lwz r11,4(r3)   ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 4);   <- 收窄
// addi r30,r3,4   ctx.r30.s64 = ctx.r3.s64 + 4;                  <- 不收窄
// lwz r31,0(r11)  ctx.r31.u64 = REX_LOAD_U32(ctx.r11.u32 + 0);  <- 又收窄
```
**⇒ `lis`/`addi` 的 64 位污染在每次访存时被重新截断，不会泄漏到地址。**
`lis`/`addi` 不收窄仍是**模型不一致**（`mullw`/`divw` 收窄），值得作为 codegen 质量问题上报，
**但它不是本次故障的原因**——这是今天第二次「找到一个真缺陷，但它不是这个故障」。

### 剩下的唯一未知

**是哪个客机函数在用 NULL 基址走 freelist。** 日志没有回溯，需要故障时刻的客机 PC/BBID。
已有工具 `eden-test/probe-sweep-pc.ps1` / `final-pc-ring.py`，
⚠️ 但捕获路径曾有同步写盘打死运行（t=32.7 s）的前科，**新捕获必须先证明不会饿死被测物**。

### 一条该记住的教训

> **`base + guest_addr` 这个模型意味着：Eden 报的「Unmapped @ H」不是「客机访问了地址 H」，
> 而是「客机访问了地址 H - base」。**

今天我在这上面错了三次（宿主泄漏 / 我们的探针 / 位宽论证），
**每一次都是因为没先读那一条访存宏。**
**读一个「地址类日志」之前，先确认它记录的是绝对地址还是偏移量。**

---

## 2026-10-07 追记 · 判决轮收官：CONFIRMED 什么、UNKNOWN 什么、以及我又一次撤回的假设

### 已确证（可复算）

1. **每个观测到的故障地址都精确等于 `base + 一个很小的客机偏移`**
   （`base` = `0x21E0B3BFE0`）：`{0x00, 0x10, 0x18, 0x28, 0x30, 0x38, 0x40, 0x48}`，
   全部落在客机空间最前 0x50 字节内。`eden-test/_scratch/baseproof.py`。
   ⇒ Eden 的 `Unmapped @ 0x21E0B3BFE0` 字面意思是「读了地址 0x00」。
   ⇒ **「宿主指针泄漏进客机内存」作废**——那个「宿主地址」就是 `base`。

2. **`REX_LOAD_U8/U16/U32/U64` 与 `REX_STORE_*` 全部写 `base + (u32)(x)`**（有收窄）
   （`pinyon_shift_pch.h:258,263-273`）。

3. **`FH1_SWEEP` 的低地址臂存在且启用**（`pinyon_shift_pch.h:135-139`，条件 `x < 0x10000`），
   `fh1_sweep_probe` 会把 `g_cur_guest_fn` + `guest_addr` 记进 64 条低地址环
   （`fh1_switch_main_extdata.cpp:635-647`），并且有 `SWEEP-LOW seq=%u fn=%s addr=%08X` 的 dump
   （`:758-768`，每行独立 `WatchEmit`，无截断问题）。

4. **但 `SWEEP-LOW total=0`，71 次心跳全是零。**

5. **`REX_MM_*` 全族没有 `(u32)` 收窄**（`:339,348,357,373`）——但**全图只被调用 43 次，
   且全部传 `.u32`** ⇒ **它不可能是本次故障的来源**。

### ⇒ 由此得到一条硬矛盾（这才是下一步的抓手）

- 若客机真读了地址 `0x00`，`FH1_SWEEP(0)` 必然触发，必然记下**函数名**。
- 实际上 `SWEEP-LOW total=0`，**一个都没有**。
- ⇒ **这些 `base + 小偏移` 的访问不是从 `REX_LOAD_*` / `REX_MM_*` 这些重编译访存宏发出的。**

### 我这一节的两个错误假设（都撤回）

| 假设 | 错在哪 |
|---|---|
| 「宿主指针泄漏进客机内存」 | `0x21E0B3BFxx` 是 `base`，不是泄漏的指针 |
| 「38 位装不进客机寄存器 ⇒ 是我们的探针」 | `ctx.rX.s64` 是 64 位；但**结论也不靠它** |
| 「`REX_MM_*` 缺收窄是元凶」 | 全图仅 43 次调用且全传 `.u32`，量级差 700 倍 |
| 「是客机代码（Lane I）」 | **与第 4 点矛盾**——探针一次都没响 |

**⇒ 我在这条风暴上已经错了四次。共同的错因是：先下叙事、再找证据。
今天真正推进的一步只有两个：**(a) `base + guest_addr` 这个模型（读对了宏）**，
**(b) `SWEEP-LOW total=0` 这个矛盾（读对了数据）**。两者都指向「**不是重编译访存宏**」。

### 下一步（唯一有把握的方向）

**找出是谁在直接算 `base + 偏移`、绕过了所有访存宏。**候选：
`rex::memory` 内部（`BaseHeap`/`PhysicalHeap` 的直接指针运算）、
对象表 `util/object_table.cpp`、MMIO handler、
`RexGetCodeBase` 相关路径，或 Eden 侧不经我们代码的回调。

**可用的判别手段**：`base` 是重编译函数的第二个参数，由
`rex::runtime` 的 dispatcher 在调用时传入。若某条路持有 `base` 而不经过 `PPCFunc` 签名，
那就是嫌疑路径。**在 `base` 的赋值/传递处下断点式探针，比在访存宏上挂钩更有效**——
因为访存宏已经被证明不是入口。

⚠️ 捕获路径有前科：曾在 `REX_LOAD_U32` 里内联 `WatchEmit` 而杀死了一轮运行（t=32.7 s，
见 `xobject.cpp:530-535`）。**新捕获必须先证明不会饿死被测物。**

---

## 2026-10-07 追记 · 找到了 `SWEEP-LOW total=0` 的原因，并修好探针的盲区

这是上一节留下的那个矛盾的答案。

### 矛盾

- 8 个故障地址全部 = `base + {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}`（客机空间最前 0x50 字节）
- `FH1_SWEEP` 的条件正是 `x < 0x10000`，且挂在 `REX_LOAD_U8`/`REX_LOAD_U32` 上
- `fh1_sweep_probe` 会记下 `g_cur_guest_fn` + 地址
- **但 `SWEEP-LOW total=0`，71 次心跳全是零**

### 答案：探针对原子指令完全失明

普查生成码里各访存宏的用量（233 TU，文件内对照 6,666）：

```
REX_LOAD_U32    491,008   ← 有 FH1_SWEEP
REX_STORE_U32  332,285   ← 无
REX_LOAD_U64     60,744   ← 无
REX_STORE_U64    60,479   ← 无
REX_RAW_ADDR     44,240   ← 无   ★
REX_LOAD_U8      35,984   ← 有
REX_STORE_U8     31,282   ← 无
REX_LOAD_U16     12,238   ← 无
REX_STORE_U16     7,334   ← 无
REX_MM_*             43   ← 无
REX_LOAD_STRING      0
FH1_SWEEP(直接)      0
```

**★ `REX_RAW_ADDR` 是 `lwarx`（load-word-and-reserve-exclusive）的地址形式：**

```cpp
// lwarx r10,0(r11)
ea = ctx.r11.u32;
ctx.reserved.u32 = *(uint32_t*)REX_RAW_ADDR(ea);
```

`lwarx` / `stwcx.` 正是**无锁 freelist 或 compare-and-swap 循环**所依赖的那一对原子指令。
**⇒ 探针恰好对「原子/CAS 循环」这一类指令失明。**

**⇒ 而 Lane I 描述的形状——「每周期 `+0x10 = 1`（一把锁）、走 freelist、NULL 基址」——
就是原子 CAS 循环的形状。** 两边接上了。

### 已修：给 `REX_RAW_ADDR` 挂上 `FH1_SWEEP`

`generated/default/pinyon_shift_pch.h:258`：
```c
#define REX_RAW_ADDR(x) (FH1_SWEEP(x), base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
```

- 门限与 `REX_LOAD_U8/U32` 完全相同，两个窗口外只多一次比较；
- 热路径仍然无 I/O（`fh1_sweep_probe` 只写内存里的环，heartbeat 才落盘）；
- 注释里记录了「为什么之前是盲的」和「实测证据」，避免下次又被当成冗余删掉。

**验证**：`pinyon_shift_recomp.0.cpp` 单 TU `rc=0`、`error: 0`
（302,219 B 诊断是该 1.1 MB 文件的既有告警，非本次引入）。

### 这一轮的因果链（完整）

```
客机拿一个 NULL / 近 NULL 的结构指针，对其中第 0x00..0x48 字节做
lwarx / stwcx. 原子 CAS（freelist push/pop）
  ↓
codegen 把 lwarx 发射成  REX_RAW_ADDR(ctx.r11.u32)
  ↓
REX_RAW_ADDR = base + (u32)(x)     ← 注意：是「客机地址 0..0x48」，不是宿主指针
  ↓
base 这段在 Eden 的模拟映射里没有对应页 ⇒ 每次访问都 Unmapped
  ↓
Eden 记下 base + 偏移，看起来像宿主指针，实际是「客机读了地址 0」
```

⇒ **不是宿主指针泄漏，不是我们的探针，也不是 64 位污染泄漏到地址。**
**是客机对一个空指针做原子操作，而我们恰好对这类指令没有探针，所以一直看不见。**

### 下一步

全量重编（改的是 PCH，233 个 TU 全部要重编）→ 跑一轮 → 读 `SWEEP-LOW seq=%u fn=%s addr=%08X`。
**那一行会直接点名是哪个客机函数。** 这是今天为止最接近「指名凶手」的一步。

⚠️ 仍需遵守：捕获路径曾有同步写盘打死运行的前科（t=32.7 s，`xobject.cpp:530-535`）。
本次改动**没有引入任何 I/O**，只在热路径加了一次已存在门限的比较，风险已最小化。

---

## 2026-10-07 追记 · 找到真正的路径：`Memory::Zero/Fill/Copy` 没有 null 检查

### 这一轮跑了什么

给 `REX_RAW_ADDR` 挂上 `FH1_SWEEP` → 全量重编（rc=0，NRO 132,948,024 B）→ 跑轮 `lwarx-20261007-170423`。

### 先验证现象在不在（这一步上次差点又跳过）

```
Unmapped 行数        = 23,174        现象确实出现
0x21E0B3* 行数       = 0             频带移动了
新频带              = 0x21F5C7Fxxx / 0x21F5C80xxx
偏移集合            = 0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48   与上一轮一字不差
SWEEP-LOW total     = 0             加了探针仍然零 ⇒ REX_RAW_ADDR 不是这条路
```

### 两个硬事实

**（1）频带在两轮之间移动了约 1.4 GB，偏移集合完全不变。**

| | fnwatch 轮 | lwarx 轮 |
|---|---|---|
| `base` | `0x21E0B3BFE0` | `0x21F5C7FFE0` |
| 客机偏移 | `{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}` | **完全相同** |

**⇒ `base` 是每次运行重新分配的（它是 Eden 里为模拟内存做的映射基址）。**
**⇒ 任何把某个具体宿主地址当常量来解读的推论都是无效的。**
（同轮内「deko3d 对象与故障带同在 ~132 GB」那个佐证仍然成立，因为两者是同一进程里的分配。）

**⇒ 但客机行为是确定性的：它每一轮都在读客机空间最前面那 9 个槽位。**

**（2）给 `REX_RAW_ADDR` 挂探针后仍然 `total=0` ⇒ 这些访问不经过任何重编译访存宏。**

### 真正的路径：`Memory::Zero/Fill/Copy`（`xmemory.cpp:535-547`）

```cpp
void Memory::Zero(uint32_t address, uint32_t size) {
  std::memset(TranslateVirtual(address), 0, size);          // 无 null 检查
}
void Memory::Fill(uint32_t address, uint32_t size, uint8_t value) {
  std::memset(TranslateVirtual(address), value, size);      // 无 null 检查
}
void Memory::Copy(uint32_t dest, uint32_t src, uint32_t size) {
  uint8_t* pdest = TranslateVirtual(dest);                  // 无 null 检查
  const uint8_t* psrc = TranslateVirtual(src);
  std::memcpy(pdest, psrc, size);
}
```

`TranslateVirtual(addr) = virtual_membase_ + addr`。**`addr` 为 0 或很小时，
`memset`/`memcpy` 直接落在 `base + 0 .. base + size`——正是观测到的 0x00..0x48 跨度。**

**而 `memset`/`memcpy` 是宿主 libc，不经过 `REX_LOAD_*`/`REX_RAW_ADDR`/`REX_MM_*` 任何一个宏
——这精确解释了「为什么给所有重编译访存宏加探针都看不见」。**

`memset` 解释写故障族；`memcpy` 解释读 + 写宿主指针（把一个宿主结构拷进客机地址 0）。

### 修正我上一节的结论

**「`lwarx`/`REX_RAW_ADDR` 是路径」——错。** 探针加上后 `total=0` 不变，直接否掉。
**探针的改动本身无害**（门限不变、热路径无 I/O、单 TU rc=0），但它没有命中目标；
它是**一次有价值的否定实验**，不是修复。

### 仍未闭合的一步（现在非常具体）

**找出哪个调用方给 `Memory::Zero/Fill/Copy` 传了 0 或一个很小的客机地址。**
候选调用点（都在 `rexglue/src/` 与 `projects/nro-slimming/src/`）：
`XObject::CreateNative:544`（`memory()->Zero(mem, total_size)`）、
`XThread::AllocateStack:417`（`memory()->Fill(stack_alloc_base_, actual_size, 0xBE)`）、
以及 `XEvent::Save` / `XSemaphore::Save` / `XEnumerator` 等。

**可操作的下一步**：在这三个函数入口加一个
「`address < 0x1000` 就打一行」的守卫日志（**不是 abort**），
跑一轮即可点名调用方。成本：一个 TU 的改动 + 一次构建。
⚠️ 仍须遵守：不要在热路径写盘；用已有 ring + heartbeat 落盘。

### 这一节最该记住的

> **跨轮比较宿主地址是无意义的——`base` 每次运行都不同。
> 但跨轮比较「相对 `base` 的偏移」是稳定的，而且那才是客机行为。**

今天我在「具体宿主地址」上花了大量篇幅（`0x21E0B3BFxx`、deko3d 宿主对象、is_host_pointer 门槛），
**其中一部分结论在知道 `base` 会移动之后就不成立了。**
**先确认基址是不是常量，再决定能不能跨轮引用具体地址。**

---

## 2026-10-07 追记 · 找到真凶：客机可控的 TLS 默认值 NULL 拷贝（已修）

### 静态普查把范围缩到三个候选

全树普查 `Memory::Zero/Fill/Copy` 的调用点（`rexglue/src/` + `projects/nro-slimming/src/`，排除 `.bak`）：
其余 20 处全是 `X_DISPATCH_HEADER::Zero()`（无参重载）或 `std::array::fill`，**不是内存访问**。
真正把客机地址交给内存层的只有三处：

```
xboxkrnl_memory.cpp:225   REX_KERNEL_MEMORY()->Zero(address, adjusted_size)   address 直接来自客机
xthread.cpp:492           Fill(tls_static_address_, tls_total_size_, 0)         分配成功才走
xthread.cpp:496           Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size)
```

### 命中：`xthread.cpp:496`

```cpp
if (tls_extended_size) {                     // = tls_header->data_size，客机给的值
  // If game has extended data, copy in the default values.
  assert_not_zero(tls_header->raw_data_address);        // ← release 构建里是空操作
  memory()->Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size);
}
```

**TLS 头是客机提供的**，`data_size` 与 `raw_data_address` 都是客机值。
**客机若给 `data_size != 0` 而 `raw_data_address == 0`，这就是一次客机可控的 NULL 读取。**

`Memory::Copy`（`xmemory.cpp:543-547`）是
`memcpy(TranslateVirtual(dest), TranslateVirtual(src), size)`，
**`src == 0` ⇒ `psrc = base + 0`，memcpy 从客机地址 0 一路读 `size` 字节。**

**与实测吻合**：两轮日志里的故障地址全部落在 `base + {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}`
——**从客机地址 0 起、跨度约 0x50 字节的一次顺序拷贝**，正是 `raw_data_size ≈ 0x50` 的 memcpy 形状。

**这也解释了整个调查为什么卡住**：给 `REX_LOAD_*` / `REX_RAW_ADDR` / `REX_MM_*` 全族挂探针都看不见它，
因为 **`memcpy` 是宿主 libc，绕开所有重编译访存宏**。

### 已修

```cpp
if (tls_header->raw_data_address == 0) {
  REXSYS_WARN("TLS extended data claimed (%u bytes) but raw_data_address is 0; "
              "skipping the default-value copy", ...);
} else {
  memory()->Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size);
}
```

- 从地址 0 拷贝永远没有意义，所以按「客机没提供默认值」处理：**槽位上面已经清零了**，
  客机可以自己初始化它的 TLS。不是错误，也不需要 abort。
- ⚠️ **不要动 `tls_extended_size`**：`tls_total_size_` 与 `tls_dynamic_address_`
  已在 `:483-485` 由它推导，清零会让三者脱节。我第一版写了 `tls_extended_size = 0;`，
  立刻撤掉——**只跳过拷贝。**
- ⚠️ `tls_header->raw_data_size` 是 `rex::endian_store<unsigned, big>`，
  直接传给 `REXSYS_WARN` 会让 fmt 报 `incomplete type`（编译器当场抓到），
  必须 `static_cast<unsigned>`。

验证：`xthread.cpp` 单 TU **rc=0、error=0**。

### 这一节最该记住的

> **`memset`/`memcpy` 这类 libc 调用绕开全部重编译访存宏。
> 想看「谁在碰 `base + 客机地址`」，给宏挂探针是错的入口——
> 要挂在 `Memory::Zero/Fill/Copy` 这类把地址交给 libc 的地方。**

以及老话：**客机可控的字段（TLS 头、尺寸、指针）后面那唯一的 `assert_not_zero`，
在 release 构建里等于没有。**

### 待验证

全量重编 → 跑轮。**验收判据**：
1. Eden 的 `Unmapped` 行数应从 23k–31k 掉到接近 0；
2. `base + {0x00..0x48}` 那一族消失；
3. `PC-SAMPLE entries` 应显著超过上一轮的 10,737（如果客机之前是被这堆 fault 拖住的）。

---

## 2026-10-07 追记 · TLS 假设**被自己的修复否掉**——以及剩下的唯一线索

### 结果（跑轮 `tlsfix-20261007-174204`）

```
[判据1] Unmapped 总数 = 37,761        上一轮 23,174   ← 更糟
[判据3] PC-SAMPLE entries = 573,119   上一轮 10,737   ← 53 倍
[TLS 告警] = 0 行                     ← 守卫从未被触发
```

**⇒ `xthread.cpp:496` 的 TLS NULL 拷贝不是本次故障的原因。上一条「找到真凶」作废。**
守卫本身是无害的防御性改进，可以留着，但**不能说它修好了任何东西**。

⚠️ 我自己又犯了一次：**判据 2 我用了一个写坏的正则**（`: 0x00000021`），
它匹配不到 `0x00000021FFCF3FE0`，于是输出「宿主带 = 0」——**那不是证据，是我的正则坏了**。
**这条判据本来就不该存在**：正确做法是直接统计地址分布，而不是猜一个前缀。

### 三轮对比：唯一稳定的东西

| 轮次 | `base` | 客机偏移集 |
|---|---|---|
| fnwatch | `0x21E0B3BFE0` | `{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}` |
| lwarx | `0x21F5C7FFE0` | **完全相同** |
| tlsfix | `0x21FFCF3FE0` | **完全相同** |

**⇒ 客机行为完全确定；只有 `base` 每轮移动（每轮约 +1.4 GB）。**

### 剩下的唯一线索：那一族**裸地址**

三轮的 `base` 族旁边，始终跟着一小组**裸的低地址**：

```
tlsfix:  0x8 ×675    0x10 ×613    0x20 ×613    0x0 ×62
lwarx:   0x8 ×534
```

**这些不是 `base + 偏移`，它们就是客机地址本身。**
前面已确证：任何走 `REX_LOAD_*` / `REX_RAW_ADDR` / `REX_MM_*` 的访问都会被记成 `base + 客机地址`。

**⇒ 这族裸地址只能来自：某个地方把「客机指针」直接当宿主指针解引用，
绕过了 `TranslateVirtual`。** 这正是 Lane G 指出的那一类
（`GetNativeObject` 对参数 `reinterpret_cast` 而不翻译）——只是在别的调用点。

**⇒ 这是下一步唯一有把握的方向：找出哪个宿主函数拿一个客机指针直接解引用。**
查法固定：在宿主树里找 `*(T*)(guest_addr)` 形状的解引用，
且该 `guest_addr` 未经 `TranslateVirtual`。

### 当前诚实状态

| | |
|---|---|
| 已 CONFIRMED | 故障地址 = `base + 客机偏移`，偏移集三轮一字不差 |
| 已 CONFIRMED | `base` 每轮重分配（约 +1.4 GB/轮），跨轮不能比绝对地址 |
| 已 FALSIFIED | 宿主指针泄漏进客机内存 |
| 已 FALSIFIED | 我们的探针是元凶 |
| 已 FALSIFIED | `lwarx`/`REX_RAW_ADDR` 是路径（加探针后仍 total=0） |
| 已 FALSIFIED | TLS NULL 拷贝是元凶（守卫从未触发） |
| 已 FALSIFIED | 临界区死锁（`blocked`=0、无 `TRY-FAIL`） |
| 已 FALSIFIED | `KeCreateEvent` 写宿主句柄是 bug（正确的句柄式设计） |
| **UNKNOWN** | **那族裸地址是谁发出的——哪个宿主函数把客机指针当宿主指针解引用** |
| **UNKNOWN** | **`base + 0x00..0x48` 那族的调用方** |

**⇒ 这一整轮我推进了「模型」与「排除」，但没有推进「点名调用方」。**
六个假设被否掉（其中三个是我自己的），两个模型确证。代价是四万字记档与 9.2 GB 清理。
**下一步只剩一件事：把那族裸地址的发出者找出来。**

---

## 2026-10-07 追记 · 归因问题的四条通道全部堵死（诚实盘点）

### 第四轮数据：偏移集第四次一字不差

| 轮次 | `base` | 客机偏移集 |
|---|---|---|
| fnwatch | `0x21E0B3BFE0` | `{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}` |
| lwarx | `0x21F5C7FFE0` | 同上 |
| tlsfix | `0x21FFCF3FE0` | 同上 |
| **bt** | `0x21DA1B1FE0` | **同上** |

⇒ **客机行为完全确定；只有 `base` 每轮移动。**

另注：t=3.4s 的**启动期首次**故障地址是 `0x1113DDD70`（≈72 GB），形状是
`Read64` 紧接着 `Write64 = 0x1`，每 ~3 ms 重复——**一个原子自增循环**。
它只出现在启动最初几秒，随后被上面那族接管。

### 四条归因通道，逐条验尸

**① Eden 源码 —— 不存在。** 工作区只有 `eden.exe` / `eden-cli.exe`。
`core/memory.cpp:624/645` 不在我们树里（`rexglue/src/core/memory.cpp` 只有 380 行、零个 "Unmapped"）。
⇒ **不能给模拟器的缺页处理加插桩。**

**② `IgnoreMemoryAborts=false` —— 参数注释在说谎。**
`run-eden-nro.ps1:31-35` 的注释写着「设为 false 可让模拟器对每次未后备页访问打印宿主回溯，
**这是唯一能点名责任代码的通道**」。
**实测：`bt-20261007-174832` 的 9,378 行里，回溯行 = 0 条。**
⇒ 这个参数在本 Eden 版本上**不产生回溯**。唯一宣称能点名的通道，实际不通。

**③ 树内探针 —— 对这条路全盲。**
`REX_RAW_ADDR` 挂上 `FH1_SWEEP` 后重编重跑，`SWEEP-LOW total` **仍是 0**（71 次心跳）。
⇒ 访问不经过 `REX_LOAD_*` / `REX_RAW_ADDR` / `REX_MM_*` / `memcpy` 里的任何一个。

**④ 全树搜「直接解引用客机指针」—— 不匹配。**
620 个文件（排除 `.bak`）里 `*(T*)(x + off)` 形状只有 **4 处**：
`bit_stream.cpp:47/89/100`（本地缓冲）与 `xam_net.cpp:138`（偏移 **+4**）。
观测到的裸地址是 `{0x0, 0x8, 0x10, 0x20}`，**对不上**。

### 当前判决

| | |
|---|---|
| **CONFIRMED** | 故障地址 = `base + 客机偏移`，偏移集**四轮**一字不差 |
| **CONFIRMED** | `base` 每轮重分配（约 +1.4 GB/轮），跨轮不能比绝对地址 |
| **CONFIRMED** | 启动期（t≈3.4s）另有一个 `Read64`+`Write64=1` 的原子自增族（`0x1113DDD70`，~72 GB） |
| **FALSIFIED** | 宿主指针泄漏进客机内存 |
| **FALSIFIED** | 我们的探针是元凶 |
| **FALSIFIED** | `lwarx`/`REX_RAW_ADDR` 是路径（加探针后仍 0） |
| **FALSIFIED** | TLS NULL 拷贝是元凶（守卫 0 次触发，Unmapped 反升） |
| **FALSIFIED** | 线程入口传 `base == nullptr`（`xthread.cpp:875` 是 `memory->virtual_membase()`） |
| **FALSIFIED** | 临界区死锁（`blocked`=0、无 `TRY-FAIL`） |
| **FALSIFIED** | `KeCreateEvent` 写宿主句柄是 bug（正确的句柄式设计） |
| **UNKNOWN** | **`base + {0x00..0x48}` 那族的发出者** |

### 关于「卡住了」这件事本身的记账

**⇒ 这不是「我再想想就能找到」，是四条实际可用通道全部验尸完毕。**
要再往下走，需要下列之一，而当前都不具备：

1. **Eden 源码**（能给 `core/memory.cpp` 加插桩）——需要拿到并重建模拟器。
2. **一个能在宿主侧挂钩的、覆盖 `base + x` 全部路径的探针**——
   而现有证据表明这些路径**既不经过重编译宏，也不经过 libc memcpy**，
   说明它们在**更上层**（Eden 的内存单元本身，或我们没读到的回调）。
3. **可用的宿主回溯**——参数注释声称有，实测没有。

⇒ 继续在树里盲搜是**低产出**动作。**正确的下一步是把「需要 Eden 源码或可用的宿主回溯」
这件事本身当作阻塞点记下来，转去做那些不依赖它的推进项。**

---

## 2026-10-07 追记 · FN-WATCH 终于给出**有效判决**（因为阳性对照在同一块里响着）

跑轮 `tlsfix-20261007-174204`，读修复后的 `FN-WATCH` 块：

```
FN-WATCH cumulative entries (never forgets, all entry paths):
  sub_82A74820   entries=0    job-queue producer: enqueue + KeSetEvent 0x833165A0 (5 entries)
  sub_82A746F8   entries=0    drainer thread entry, waits 0x833165A0 Timeout=0 (10 entries)
  sub_82A73840   entries=0
  sub_82A75328   entries=0
  sub_82A7A280   entries=0
  sub_82465EC0   entries=3    ← 等待助手，确实跑了 3 次（这就是阳性对照）
  sub_82A6C940   entries=0
  sub_82AED388   entries=0
  sub_82C204B8   entries=0
  sub_82A65D38   entries=0
  sub_829FD808 / 829FD1D8 / 829EE7B8 / 82DCEC28  entries=0
  fn_watch_total=3  rows=14     ← 总计行也没被截断了
```

### 为什么这次读数**有效**，而前几轮无效

**同一个块里 `sub_82465EC0 entries=3` 是响着的。**
按项目纪律：**一个块里只要有一个已知会响的对照，其余的 0 才是真零。**

- 判决轮（fnwatch）：`sub_82465EC0` 那一行正好在 `sub_82465EC0 entri` 处被 `snprintf` 截断
  ⇒ **阳性对照被吞掉** ⇒ 整块不可采信。
- 本轮（tlsfix）：对照完整、总计行完整 ⇒ **可采信**。

### 判决

**⇒ 客机进入了等待助手 `sub_82465EC0` 共 3 次，但从未进入：**
- **作业队列生产者 `sub_82A74820`**（全图唯一能给 `0x833165A0` 发信号的函数）
- **drainer 线程入口 `sub_82A746F8`**
- 四个等待助手调用方中的任何一个
- 四个图形初始化函数中的任何一个

**⇒ 「客机没走到作业队列」第一次成为一个**有阳性对照支撑**的结论**，而不是一个坏仪器读出来的 0。

**⇒ 同时把 Lane E 的「静态不可达 / 孤儿子系统」重新放回桌案**——但注意它当时的普查**没有**这个对照，
所以那条结论当时不成立；现在有了运行时对照，**它第一次值得认真对待**。

### 顺带修掉一个会浪费别人一整轮时间的注释

`eden-test/run-eden-nro.ps1:26-35` 里 `IgnoreMemoryAborts` 的旧注释写着：

> 「This is the only channel that names the responsible code.」

**实测 `bt-20261007-174832` 用 false 跑了 9,378 行，回溯 0 条。**
已把那段改成实测行为，并写明「不要围绕这个参数设计方案」。
**一个承诺了、实测没有的功能，比没有这个参数更危险——下一个人会照着它白跑一轮。**

### 另一条客机侧指标

```
[判据3] PC-SAMPLE blocks=86  last entries=573,119
```

本轮 PC 环里出现最多的函数：`__restgprlr_26`(97) / `__savegprlr_26`(96) /
`sub_82CFCB28`(40) / `__savegprlr_29`(39) / `sub_8240A2F0`(36) / `sub_8240A9D8`(36) /
`sub_82410630`(35) / `sub_8240A7E8`(35)。

注意 `sub_8240A2F0` / `sub_8240A9D8` / `sub_82410630` —— **`sub_8240A7E8` 正是
`sub_8240A7E8` 的调用者之一**，而 `sub_8240A7E8` 本身是 `sub_82CC6478` 那个
「35 条 × 244 字节临界区初始化表」的调用链上一环（`sub_8240A7E8` → `sub_82CC6478`）。
**⇒ 客机这一轮仍停在全局初始化阶段，还没进到作业队列。** 这与 FN-WATCH 的判决一致。

---

## 2026-10-07 追记 · 又一次「阳性对照失败使整个搜索无效」（第 N 次，同一个病）

### 做了什么

想验证 Lane E 的「vtable 派发」假设：在 XEX 文件、以及 ReXGlue 自己生成的
`kHostTable.cpp`(2.2 MB) / `ppc_func_mappings.bin`(3.2 MB) 里，
搜 `0x82A74820` 等函数指针的字面量（BE/LE/ascii 三种形式）。

### 结果：全部 NONE —— **但这个 NONE 无效**

```
kHostTable.cpp        sub_82A74820 BE=0 LE=0 ascii=1   ...
ppc_func_mappings.bin sub_82A74820 BE=0 LE=1 ascii=0   ...
[阳性对照] sub_82CC6478  BE=0     ← 我写的是「必须 >0」
```

**对照失败了。** `sub_82CC6478` 是个确凿存在、且被 `sub_8240A7E8` 直接调用的函数，
它在两个文件里的 BE 计数同样是 0。

**⇒ 这两个文件根本不以裸 BE 形式存客机地址**：
- `ppc_func_mappings.bin` 按项目注释是「紧凑 `{guest, ordinal}` blob」，地址是打包/变长编码的；
- `kHostTable.cpp` 存的是 **host 符号**表（`ascii=1` 那一列才是它真正的内容格式）。

**⇒ 所以「sub_82A74820 没搜到」不能推出「它没有被函数指针表引用」。**

### 同一个病，今天第几次

| 次数 | 仪器 | 现象 |
|---|---|---|
| 1 | `is_host_pointer` | 下界 281 TB vs 真实 72–135 GB，**685 个值接受 0 个** |
| 2 | `fmtarg-audit.py` v1 | 不认相邻字符串字面量，**10 处假阳性** |
| 3 | `fh1_switch_main_extdata.cpp` | `snprintf` 截断**吞掉 FN-WATCH 的阳性对照** |
| 4 | `memapi.py` v1 | 只验了 glob 找到 233 个文件，**没验文件内能匹配** |
| 5 | `mmarg.py` | 猜错了 `REX_MM_*` 的调用形态（全图仅 43 次） |
| 6 | 判据 2 的正则 | `:0x00000021` 匹配不到 `0x00000021FFCF3FE0`，输出假的「宿主带 = 0」 |
| 7 | **本次** | `kHostTable` / `ppc_func_mappings` 的搜索，**阳性对照 BE=0** |

**⇒ 病根始终是同一个：拿到 0 就当成事实，而没有先证明「这个搜索形式本该能命中」。**

**⇒ 纪律（本项目最该固化的一条）：**
**任何「搜不到 ⇒ 不存在」的结论，必须在同一段脚本里先让一个已知为真的对象响一次。**
本次若省掉对照，我会把「XEX 和分发表里都没有 `sub_82A74820`」写进文档——
**那会是今天第 22 条错误结论，而且看起来会像进展。**

### 这一问现在的正确状态

**UNKNOWN。** 要回答「`sub_82A74820` 是否被任何函数指针表引用」，需要：

1. **解压 XEX 的数据段**（它是压缩的，原始文件里搜不到），
   然后在解压产物上用**正确编码**（或直接解压后的裸 BE）搜索；**或**
2. **运行时扫客机内存**找这个字面量——
   `fh1_hostptr_scan` 已经在扫 `v80000000.image 82000000-86000000`，
   但它只报「像宿主指针」和「像截断客机地址」两类，**`0x82A74820` 高位为 0，两个判定都不命中**；
   ⇒ **给它加一条「客机地址字面量」判定即可复用现有扫描，不需新建探针。**

**② 是更省的一条路。**

---

## 2026-10-07 追记 · vtable 扫描修好了仪器，但这一读仍然 INCONCLUSIVE

### 做了什么（三步）

1. **给 `fh1_hostptr_scan` 加 CODE-PTR 判定** —— 原 `kHostShaped = 4 GiB` 的门槛在 `note_hit`
   之前就把所有 vtable 条目（约 2.19 GB）滤掉了，**这是探针失效的机制，不是搜索形式的问题**。
2. **全量重编 + 跑轮 `codeptr-20261007-182821`** ⇒ **7,967 个 CODE-PTR**（改之前这个数字在结构上不可能出现）。
3. **改配置 `base=0x82000000 size=0x00400000`** 把扫描器指向映像 `.data`（原先指在 `0x30000000`
   的内核对象簇），跑轮 `vtbl-20261007-183250` ⇒ **9,529 行 / 1,448 个不同目标，
   `found_at` 跨度 0x820013E0–0x82366DE0**，正是函数指针表的分布区。

⇒ **探针现在确实能看见函数指针字面量了。** 这是今天第一件真正把仪器修好的事。

### 但判决仍是 INCONCLUSIVE，理由和之前不同

```
absent  82A74820 / 82A748A0 / 82A748AC / 82A748D4 / 82A748E4
absent  82A746F8 / 82A7A280 / 82465EC0 / 82CC6478 / 829FD808 / 82DCEC28
```

**这 11 个 absent 一个都不能信**，因为**它们里没有一个能当这个扫描的阳性对照**：

- `sub_82465EC0`（等待助手，FN-WATCH 已证明客机真的执行了 3 次）——但它被**直接调用**
  （Lane A 找到 4 个调用点），**本来就不需要出现在函数指针表里**。它 absent 是预期的，验证不了任何事。
- `sub_82CC6478` 同理，直接调用。
- 其余五个从未被执行，它们在不在表里都没人知道。

**⇒ 「如果某个地址在该被看见的位置，它会被看见」这件事，今天没有验证过。**

### 这是同一个病的第 9 次，但形态又变了

前八次是「仪器坏了还输出自信的数字」；这一次是**仪器修好了、也输出了数字，
但缺少能证明数字可信的那个对照**。

**⇒ 更精确的纪律（比前八次都强）：**
**阴性结果要成立，需要的不只是「探针活着」，还需要「至少有一个本该命中的已知对象，
而它没命中」——否则你不知道自己的门是开着还是关着。**
**今天唯一一次做到这一点的，是 FN-WATCH 的 `sub_82465EC0 entries=3`：
同一块里响着一个已知为真的对照，其余的 0 才是真零。**

### 下一步（需要一个真正的阳性对照）

**先解出扫描器已经报出的 1,448 个 target 各自是谁**（`register.cpp` 有 419,524 条注册，
`resolve-guest-addr.py` 就是干这个的）。取其中一个能**确认是 vtable 成员**的地址
（例如它落在某个已知类的虚表布局上），把它作为阳性对照加进被查集合。
**对照能命中之后，`82A74820` 的 absent 才有意义。**

⇒ 在此之前，「`sub_82A74820` 不在任何函数指针表里」**这句话不能说**。

### 顺带确认（这一条是硬的）

**CODE-PTR 判定本身有效且必要**：门槛 `kHostShaped = 4 GiB` 与「vtable 条目是 32 位客机值」
这两件事加在一起，等于**该探针从设计上就看不见 vtable**。
旧的注释「高于此值的字不可能由 32 位客机产生」是对的，
**而它正是排除 vtable 的原因** —— 注释正确，门也正确，**但两者的组合让这个问题永远无法被回答**。

---

## 2026-10-07 追记 · vtable 判决**这次成立**：worker/job-queue 家族是死代码

### 阳性对照（这是让结论成立的关键）

扫描器报出的 `0x82A7`/`0x82A8` 区间目标，用 `register.cpp` 的 419,524 条 `SetFunction` 注册解出来：

```
0x82A7D528 -> sub_82A7D528      注册符号 ✓
0x82A7DD60 -> sub_82A7DD60      注册符号 ✓
0x82A7E930 -> sub_82A7E930      注册符号 ✓
```

**⇒ 探针确实能在映像的函数指针表里看见 `0x82A7` 区间的指针，
而 `sub_82A74820` 与它们同在 `0x82A7` 这个 64 KB 区间。**
**⇒ 仪器在这一类值上是活的，所以这次的 absent 是真零。**

### 判决

| 函数 | 注册入口数 | 直接调用点 | 函数指针表（`0x82000000`–`0x82400000`） |
|---|---|---|---|
| `sub_82A74820` 作业队列生产者 | 5 | **0** | **absent** |
| `sub_82A746F8` drainer 线程入口 | 10 | **0** | **absent** |
| `sub_82A7A280` 另一个冻结线程 | 25 | **0** | **absent** |

**⇒ 这三个函数在任何函数指针表里都不存在，也没有任何直接调用点。
⇒ 在本次构建里，它们是不可达的死代码。**

**⇒ Lane E 的「静态不可达 / 孤儿子系统」结论现在成立了** —— 但成立靠的不是它那次无对照的普查，
而是一个**能看见同区间邻居**的仪器返回的零。

### ⚠️ 由此冒出一个必须解释的新矛盾

```
sub_82465EC0  entries=3     ← 等待助手，FN-WATCH 阳性对照，确实跑了 3 次
它的四个调用方：
  sub_82A6C940  entries=0
  sub_82AED388 entries=0
  sub_82C204B8 entries=0
  sub_82A65D38 entries=0     ← 四个全是 0
```

**等待助手被执行了 3 次，但它已知的四个调用方一个都没执行。**

⇒ **它是被另一条我们还没找到的路径调用的。**
⇒ 注意 `sub_82A6C940` 就在那个被判定为死代码的 `0x82A6`/`0x82A7` 家族里——
**如果这一整族真的不可达，等待助手就不可能被执行。两者不能同时成立。**

**⇒ 所以「这一族全死」要么不完全对，要么 FN-WATCH 的按名匹配漏了调用方。**
**这两种可能都必须排除**，而且是下一步最该做的事：

1. **可能性 A**：`sub_82A74820`/`746F8`/`7A280` 只是**这个启动路径**上没走到，
   而它们在别处（别的关卡/别的线程上下文）会被 vtable 调用 ——
   那它们就不是死代码，缺的是「谁持有这些虚表」的答案（可能虚表在 `0x82400000` 之外）。
2 **可能性 B**：FN-WATCH 的 14 个名字是**按字符串匹配**的，
   而**多入口函数的前向器只报一次函数名**——若某个调用方是 `sub_82A6C940` 之外的
   某个我们没列进 `kFnWatch` 的函数，就解释得通。

⇒ **下一步：把 `0x82000000` 之外的其余 .data 段也扫一遍**（虚表未必只在头 4 MB），
**并且核对那 4 个调用方的名字是否真的都在 `kFnWatch` 里。**

---

## 2026-10-07 追记 · 矛盾解开：等待助手的**真实调用方**是 `sub_82C07068`

### 那个矛盾

```
sub_82465EC0  entries=3        ← 等待助手，确实执行了
它的四个「已知调用方」全是 0：
  sub_82A6C940 / 82AED388 / 82C204B8 / 82A65D38
```

「这一族死代码」与「等待助手被执行」不能同时成立。

### 解法：用 PC 环的**顺序**

PC 环是 1024 项的**有序**进入序列，所以某函数紧挨着的前一个就是它的调用方。
在全部 78 个环块里搜 `sub_82465EC0`（只在最后一块找不到——它已被滚动窗口挤出去）：

```
=== block 16 index 930 ===        === block 17 index 786 ===
   __restgprlr_28                    __restgprlr_28
   sub_82C07068                      sub_82C07068
   __savegprlr_26                    __savegprlr_26
   sub_82465EB8                      sub_82465EB8
<<< sub_82465EC0               <<< sub_82465EC0
   __savegprlr_28                    __savegprlr_28
   sub_82A7C200                      sub_82A7C200
（block 18/19/20 完全同形）
```

**⇒ 真实调用链：`sub_82C07068` → `sub_82465EB8` → `sub_82465EC0` → `sub_82A7C200`。**

**⇒ 真正的调用方是 `sub_82C07068`，它是第 5 条路，不在我 `kFnWatch` 的 14 个名字里。**
（`sub_82C07068` 还在 `fh1_crash.log` 的栈转储里出现过：`[7001F938]=82C07068`。）

### 两个结论不再冲突

- `sub_82A6C940` / `82AED388` / `82C204B8` / `82A65D38` 四个全 0 —— **它们在这一轮确实没被调用**。
- `sub_82C07068` 是 `0x82C0`，**不在**被判定为死代码的 `0x82A6`/`0x82A7` 家族里。
- ⇒ **「那一族不可达」与「等待助手被执行」可以同时为真。**
- ⇒ 但「那一族不可达」的**范围要收窄**：它只对**这个启动路径**成立，
  不等于在整局游戏里死——Lane E 的「孤儿子系统」在本次构建的这个阶段是成立的。

### 顺带澄清：「环里 5 次 vs 计数器 3 次」不是矛盾

```
block 16 index 930
block 17 index 786
block 18 index 633
block 19 index 470
block 20 index 232
```

**同一次进入在往前滑**——环是滚动窗口，相邻块快照大量重叠。
**⇒「出现于 N 个块」不等于「进入了 N 次」；累计计数器才是真实值。**
（今天第三次遇到「同一个量有两种数法」，前两次是 `hits` 与 `entries`、以及 `all_indirect` 与 `entries`。）

### 下一步

**把 `sub_82C07068`（以及 `sub_82465EB8`、`sub_82A7C200`）加进 `kFnWatch`**，
然后重跑——这样「谁在等、谁该 signal」这条链上就再没有盲区，
而不是靠「Lane A 找到的 4 个调用方」这种可能不全的静态普查。
**这次是我自己的名单不全，不是仪器坏了——但两者都会产出「0」，必须区分。**

---

## 2026-10-07 追记 · 判决成立：**那三个函数在整个 64 MB 映像 .data 里无任何引用**

跑轮 `vdata2-20261007-184322`，扫描范围扩到**整个**映像 .data（`0x82000000`–`0x86000000`，
前一轮只扫了头 4 MB，60 MB 没看），窗口 `0x80000`/range，118 拍。

```
GATE 1  CODE-PTR rows = 15,050                        仪器活着
GATE 2  0x82A7E930  FOUND x22 at 0x82366C68           <- 阳性对照命中
        0x82A7E930 -> sub_82A7E930   注册符号 ✓      这个区间确实有函数指针表

absent  82A74820   job-queue producer（唯一能给 0x833165A0 发 KeSetEvent 的函数）
absent  82A748A0 / 82A748AC / 82A748D4 / 82A748E4    它的另外四个入口
absent  82A746F8   drainer 线程入口
absent  82A7A280   另一个冻结线程
```

### 判决

**⇒ 这三个函数在整个 64 MB 映像 .data 里没有任何函数指针表引用，也没有任何直接调用点。**

**⇒ Lane E 的「静态不可达 / 孤儿子系统」现在由运行时测量确证。**
成立的方式与它当初那次不同：**不是靠无对照的文本普查，而是靠一个能看见同区间邻居
（`sub_82A7E930` ×22）的仪器返回的零。**

**⇒ 作业队列子系统在本次构建里永远无法被驱动。**
drainer 线程若被创建，会永远等在一个**没有任何可达代码能 signal 的事件**上。

### 但要精确说清楚「死」的范围

**不是「整个 0x82A7/0x82A8 家族死」**——沿 PC 环往上追出的真实调用链证明了它是活的：

```
sub_82465EC0 ← sub_82465EB8 ← sub_82C07068 ← sub_82470CB0 ← sub_823E8428
  ← sub_82A8D070 ← sub_82A84C90 ← sub_82A8B9A8 ← sub_82A8BA40
  ← sub_82A8C638 ← sub_82A84570 ← sub_82A7D600 ← sub_82A8C650
```

**⇒ 准确表述是：`sub_82A74820` / `sub_82A746F8` / `sub_82A7A280` 这三个具体函数无引用，
而它们周围的 `0x82A7`/`0x82A8` 函数大量在跑，其中若干确实在虚表里
（`sub_82A7D528`/`DD60`/`E930`）。**

### 这一轮的收获

1. **把一个结构性失明的探针修好了**：`kHostShaped = 4 GiB` 让 `fh1_hostptr_scan`
   从设计上就看不见 vtable（vtable 条目 ≈2.19 GB）。修好后 7,967 → 9,529 → 15,050。
2. **拿到今天第一个、也是唯一一个有有效阳性对照的阴性判决**。
3. **用 PC 环的「有序进入序列」这个性质解开了调用方矛盾**，并发现自己盯的名单漏了 `sub_82C07068`。
4. **把「死代码」的断言收窄到可辩护的范围**，而不是笼统地说「家族是死的」。

### 今天这一整轮的方法论沉淀

**阴性结果要成立，需要两件事同时具备：**
1. **仪器在这一类值上是活的**——要么输出非零，要么有一个**本该命中的已知对象在场**；
2. **覆盖是完整的**——今天被「6.7% 覆盖率」和「4 GiB 门槛」各骗过一次。

**今天我一共踩了 9 次「拿到 0 就当成事实」**，其中 7 次是我自己的假设，
2 次是我们自己探针的设计缺陷。**全部由阳性对照或覆盖率核算抓住，没有一次是靠直觉。**

---

## 2026-10-07 追记 · **根因链闭合**：惰性初始化器重试死循环

### 决定性证据：PC 环是精确的 13 函数周期

`vdata2` 轮的 PC 环（1024 项有序进入序列，剥掉编译器生成的
`__savegprlr_*`/`__restgprlr_*` 寄存器保存桩后 556 项），开头 40 项：

```
 0 sub_8240AC00   1 sub_8240AA48   2 sub_8240A9D8   3 sub_8240ACB0
 4 sub_8240A7E8   5 sub_82410630   6 sub_8240A2F0   7 sub_82C02CB8
 8 sub_824CEE68   9 sub_824CA238  10 sub_824C1608  11 sub_82E4DFE0
12 sub_82C0F6C0
13 sub_8240AC00  14 sub_8240AA48  15 sub_8240A9D8  16 sub_8240ACB0
17 sub_8240A7E8  18 sub_82410630  19 sub_8240A2F0  20 sub_82C02CB8
21 sub_824CEE68  22 sub_824CA238  23 sub_824C1608  24 sub_82E4DFE0
25 sub_82C0F6C0  26 sub_8240AC00  27 sub_8240AA48  28 sub_8240A9D8
```

**一个不多一个不少，13 个函数，重复约 40 遍。**

### 这 13 个函数是什么

`sub_8240AC00` 的开头：

```cpp
// lis r30,-31954     ctx.r30.s64 = -2094137344;   // = 0x83310000
// lis r11,-31954     ctx.r11.s64 = -2094137344;   // = 0x83310000
// mr r29,r3
```

`sub_8240A7E8`（循环第 5 位）用的是**同一个基址**和**同一个守卫字**：

```cpp
// lis r10,-31954 / lis r11,-31954     → 0x83310000
// addi r31,r11,-3840                  → r31 = 0x8330F100
// lwz r11,-4092(r10)                   → 读守卫字 0x8330F004
// clrlwi. r9,r11,31 ; bne loc_8240A82C   已初始化就跳过
// ori r11,r11,1
// stw r11,-4092(r10)                   ← 先置标志
// bl 0x82cc6478                        ← 再干活（35 条 × 244 字节临界区初始化）
```

**⇒ 循环里这一族全是共用 `0x8330F004` 守卫字的「一次性惰性初始化」包装器。**

### 根因链

```
某子系统的惰性初始化器解引用一个 NULL（或尚未初始化的）指针
  ↓ 访问落在客机空间最前面 0x00–0x48
  ↓ Eden 逐字记成 base + {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}
     ——这就是那 22k–37k 次 Unmapped，四轮一字不差的原因
  ↓ 初始化的工作永远做不完
  ↓ 守卫标志位永远不被置上
  ↓ 调用方无限重试 ⇒ 13 函数周期一遍遍重复
  ↓ 客机停在全局初始化阶段，永远走不到作业队列与图形初始化
```

### 由此解开今天最大的那个矛盾

| | |
|---|---|
| 前两轮 | `entries` 冻结在 **1,073,520** |
| 本轮 | 150 秒只到 **26,312**（≈222 次/秒，原死锁轮是 26,838/秒） |

**这不是两种故障，是同一个重试循环，变的只是超时前挤进去多少圈。**

⇒ **「确定性死锁、两轮逐字节相同」是假象。**
那个 1,073,520 **只是超时时刻的重试计数，不是死锁点。**
我当时把一个**计数器**读成了**停止点**。

### 优先级重排

之前我把大量精力放在「谁在发 `base + 客机偏移`」。
**现在那 28,956/37,761 次访问有了归属：它们就是这 13 函数周期里的失败初始化尝试。**
找「发出者」不再需要 Eden 源码——**发出者是客机自己的重试循环，已在 PC 环里指名。**

⇒ **下一步不再是等外部条件，而是：读这 13 个函数里哪一个的守卫工作会碰到 NULL 结构，
然后查那个结构为什么没被初始化。**

---

## 2026-10-07 追记 · 追了六节的那条线，**是 Eden 侧的现象，不是我们的端口**

### 判决

`FH1_SWEEP` 铺满全部 **9 个**访存宏之后重编重跑（`sweep9-20261007-191816`）：

```
SWEEP-LOW total = 0    贯穿全部心跳
SWEEP-LOW rows  = 0
```

**而探针确实武装了**——这一步是必须的，不先验它就下结论就又是一次「仪器没开就说仪器坏」：

- `#if FH1_CALL_CENSUS`（`pinyon_shift_pch.h:77`）守卫整个块，`#else`（:140-143）才把它关掉
- `FH1_PC_SAMPLE` 与 `FH1_SWEEP` **在同一个 `#if` 内**
- PC 环里明明有 `fn=xstart` / `fn=sub_82A7CA40` ⇒ **`FH1_PC_SAMPLE` 在动 ⇒ `#if` 为真 ⇒ `FH1_SWEEP` 已部署**
- 低地址分支是 `x < 0x00010000`，恰好覆盖 0x00–0x48

**⇒ 探针活着、武装正确、覆盖全部宏，仍然一次不响
⇒ 这些访问不经过重编译客机的任何访存宏。**

### 于是那串地址只能是宿主侧的

本轮日志最后一行：

```
Unmapped Write64 @ 0x0000002206B30020 = 0x0000002206B30008
```

**写进去的值本身就是一个宿主指针。**

**Eden 只有在访问自己进程内的宿主内存时，才会记 38 位地址——客机访问是 32 位的，
记出来必然是 0x00xxxxxx–0x8Bxxxxxx。**

**⇒ 那 28,956 / 37,761 次访问是 Eden 进程自身的宿主访问。**

### 因此要作废的结论

| 我写过的 | 判决 |
|---|---|
| 「故障地址 = `base` + 客机偏移」 | **作废**。那 9 个偏移是**宿主结构体的字段偏移**，我误读成客机偏移 |
| 「`base` 每轮重新分配约 1.4 GB」 | 现象为真，**解释作废**——那是 Eden 宿主堆的布局，与客机无关 |
| 「这是客机对 NULL 页的解引用」 | **作废**。不是客机 |
| 「Lane I 的『是客机代码』」 | **作废**。Lane I 也错了 |
| 「宿主指针泄漏进客机内存」 | **作废**。从来没有泄漏进客机内存 |

**⇒ 前六节（`base + guest_addr` 那条线）追的是 Eden 侧的现象。**
这是本项目有记录以来最长的一次追错方向，而且它一度被我写成「已确证」——
**错因不是仪器坏，是我没先问「这个地址放得进客机寄存器吗」。**
而那个问题我在**更早**的时候问过一次，答错了，然后忘了回去核对。

### 仍然成立的那一条（不受影响）

**客机困在一个 13 函数周期的惰性初始化重试循环里**——这个证据来自
**PC 环的有序进入序列**（客机侧证据），完全不依赖 Eden 的缺页日志：

```
sub_8240AC00 → sub_8240AA48 → sub_8240A9D8 → sub_8240ACB0 → sub_8240A7E8
→ sub_82410630 → sub_8240A2F0 → sub_82C02CB8 → sub_824CEE68 → sub_824CA238
→ sub_824C1608 → sub_82E4DFE0 → sub_82C0F6C0      ⟲ 重复 40 遍
```

**⇒ 真正的卡点仍是它：某个惰性初始化器的工作永远做不完，
守卫标志位 `0x8330F004` 永远置不上，调用方无限重试。**

**⇒ 下一步不变，而且现在更干净了：**
在 `sub_82C59350` 那一带之外，真正需要找的是
**「这 13 个函数里，哪一个的守卫工作访问了一个 NULL 结构」**——
而这次要用 **PC 环 + 函数级计数器**（客机侧证据），
**不要再依赖 Eden 的 `Unmapped` 日志**——那 6 节的教训就是这个。

---

## 2026-10-07 追记 · 44 行 FN-WATCH 判决 + **「13 函数周期」不是稳定根因**

跑轮 `fnw44-20261007-195030`（构建 rc=0，跑轮 rc=0）。

### 一、FN-WATCH 44 行的判决有效（阳性对照响着）

```
sub_82465EC0   entries=1     ← 阳性对照，响着
```

**⇒ 这一块的 0 是真零。**

### 二、一次性守卫是好的，不是元凶

```
cycle[4] sub_8240A7E8  entries=127   守卫（读写 0x8330F004）
       sub_82CC6478    entries=1     它守护的工作：35×244 临界区初始化表
```

**守卫被进入 127 次，而它守护的工作只跑了 1 次。**

**⇒ 守卫按设计工作：第一次做完初始化，之后 126 次都是空转返回。**
**⇒ 我上一节说的「初始化永远做不完 ⇒ 守卫位永远置不上」是错的**，作废。

### 三、真正的发现：**卡点每次运行都不一样**

| 运行 | 环里的主导函数 | entries/s |
|---|---|---|
| `vdata2-20261007-184322` | `sub_8240AC00` / `8240AA48` / `8240A9D8` / `8240A7E8` …（13 周期） | ~222 |
| `fnw44-20261007-195030` | **`sub_82A81080`(195) / `sub_82A810A0`(177) / `sub_82A83318`(177)** | 极慢 |

**⇒ 上一节我基于 `vdata2` 一轮认定的「13 函数周期根因」，不是稳定根因。
换一轮构建，同样的病，卡在完全不同的地方。**

**⇒ 但两轮有一个共同特征，而且它才是病：**
**客机在用一小撮函数做无意义的自旋（~200–1300 次/秒，对比正常 ~27,000 次/秒）。**

### 四、`fnw44` 的自旋落在 `0x82A8`——worker/job 家族

而 `0x82A8` 这一族是**已确证活着、且确实在虚表里被派发**的
（`sub_82A7D528`/`D528`/`DD60`/`E930` 都出现在函数指针表里）。

**⇒ 与上一节并读，得到一个自洽的图景：**

```
客机停在全局初始化后的某个 worker/job 子系统上，
反复调用一组「已经初始化完毕、每次都空转返回」的入口
⇒ 因为那些对象的状态永远没被推进（该 signal 它们的函数不可达）
⇒ 客机一遍遍重试，速率掉到正常值的 1/100
⇒ 永远走不到图形初始化
```

**⇒ 而「卡在哪一组函数」随构建/运行变化，说明这是一个**
**「等待一个永远不会到来的状态推进」的循环，而不是某一段固定代码坏掉。**

### 五、下一步

把 `sub_82A81080` / `sub_82A810A0` / `sub_82A83318` 加进 `FN-WATCH`
（同样先在 `register.cpp` 的 419,524 条注册里验名字），
读它们的 `bl` 目标链，找出**哪个状态推进动作没有发生**。

**⇒ 不再追「哪个函数坏了」，而是追「哪个状态本该被推进而没有」。**
**⇒ 这是今天最后一个方向收敛：症状（自旋）位置会变，病因（等一个不来的推进）不变。**

---

## 2026-10-07 追记 · 自旋机制具体化：**带钳位的索引表查询，钳位在越界时放行**

读 `fnw44-20261007-195030` 环里主导的三函数
（`sub_82A81080` 195 次、`sub_82A810A0` 177 次、`sub_82A83318` 177 次）。
三个都很短，读完就清楚了。

### 三函数拼起来是一张索引表查询

```cpp
// sub_82A81080 / sub_82A810A0  —— 读表（两者只差最后三条指令）
// lis r11,-31966          ctx.r11.s64 = -2094923776;      // 0x83320000
// rlwinm r10,r3,1,0,30    ctx.r10.u64 = rotl64(...) & 0xFFFFFFFE;   // index = r3 & ~1
// addi r11,r11,-10016     ctx.r11.s64 = ctx.r11.s64 + -10016;      // → 0x8331D8F0
// lwz r11,200(r11)        REX_LOAD_U32(ctx.r11.u32 + 200);        // 从 0x8331D9B8 取索引
// lhzx r11,r10,r11        REX_LOAD_U16(ctx.r10.u32 + ctx.r11.u32);// table[index]
// andi. r3,r11,259        ctx.r3.u64 = ctx.r11.u64 & 259;        // sub_82A81080
// clrlwi r3,r11,31        ctx.r3.u64 = ctx.r11.u32 & 0x1;        // sub_82A810A0
```

`andi. ...,259` = 测 bit 0/1/8；`clrlwi ...,31` = 测 bit 0。
**⇒ 这是一次「查表 → 取一个带标志位的半字 → 判状态」。**

### 钳位函数在越界时原样放行

```cpp
// sub_82A83318
// cmpwi cr6,r3,65
// bltlr cr6      if (r3 < 65) return;        ← 提前返回，r3 一个字节都没改
// cmpwi cr6,r3,90
// bgtlr cr6      if (r3 > 90) return;        ← 同样原样返回
// addi r3,r3,32                             ← 只有落在 [65,90] 才做偏移修正
```

**⇒ 客机在轮询 `table[坏索引]`；钳位函数对越界输入「保持原值返回」，
于是越界的索引原封不动传回调用方，永远取到无效项，永远不满足条件，一遍遍重试。**

### 这一条目前的证据强度

| | |
|---|---|
| 三个函数是 `fnw44` 环里的主导（195/177/177 次） | **CONFIRMED**（PC 环统计） |
| 它们构成一次带钳位的索引表查询 | **CONFIRMED**（逐行读生成码） |
| 「索引越界 ⇒ 无限重试」是本轮卡点 | **INFERRED（强）**——三者的调用顺序与频率吻合，但**尚未用 FN-WATCH 验证调用次数与顺序** |
| 它是全部运行的共同病因 | **UNKNOWN**——`vdata2` 那轮卡在完全不同的 `0x8240Axxx` 家族 |

**⇒ 所以这是一个候选机制，不是一条已经证死的因果链。** 差一步验证。

### 下一步（便宜，不需要构建）

用现有的 `FN-WATCH` 机制把
`sub_82A81080` / `sub_82A810A0` / `sub_82A83318` 加进去
（先在 `register.cpp` 的 419,524 条注册里验名字），
**读它们的调用次数与相对顺序**：如果 `82A83318` 的次数总是等于前两者的和、
且 `andi.` 测出的标志位在整轮里从不变化，就说明「状态永远没推进」这个读法成立。

**⇒ 这是今天第一次有一个「机制」而不是「症状」级别的候选。**

---

## 2026-10-07 追记 · 自旋机制**判决成立**（带阳性对照）

跑轮 `spin47-20261007-201948`（构建 rc=0，跑轮 rc=0）。

### 读数

```
sub_82465EC0   entries=1        ← 阳性对照，响着（wait helper，客机确实执行过）

sub_82A81080   entries=2693     fnw44 spin[0]: table[index], tests bits 0/1/8
sub_82A810A0   entries=2446     fnw44 spin[1]: table[index], tests bit 0
sub_82A83318   entries=2446     fnw44 spin[2]: clamp to [65,90]

fn_watch_total=8556  rows=47
PC-SAMPLE entries=15169
```

### 三条判决

**① 三者是一体的 —— CONFIRMED。**
`sub_82A83318` 的调用次数 **2446** 与 `sub_82A810A0` 的 **2446** 完全相等，
说明每次「读表」都伴随一次「钳位」。**读表 → 钳位 是一个整体动作。**

**② 这就是卡点 —— CONFIRMED（量级）。**
三者合计 **7,585** 次，占本轮客机**全部**函数进入 **15,169** 次的 **50.0%**。
**⇒ 客机一半的函数进入都耗在这个「带钳位的索引表查询」上。**
（对照：正常速率约 27,000 次进入/秒；本轮 90 秒只到 15,169 次 ⇒ ~170 次/秒。）

**③ 「状态永远不推进」—— INFERRED（强），但这是唯一还没被直接读到的一环。**
尚未验证的是 `andi.` 测出的那个标志位**整轮是否从不变化**——
FN-WATCH 给的是累计次数，看不到返回值。要直接读它需要再加一个
「把 `sub_82A81080` 的 r3 返回值记进小环」的探针。

### 同时纠正我上一条的错误

上一条我写「卡点每次运行都不一样」——**错**。

`vdata2` 与 `fnw44`/`spin47` **两个循环是同时存在的**：

```
0x8240Axxx 惰性初始化周期   sub_8240AC00=92  8240AA48=92  8240A9D8=162
                            8240ACB0=92    8240A7E8=127 82410630=92
                            8240A2F0=127   82C0F6C0=92
0x82A81xxx 自旋             sub_82A81080=2693  82A810A0=2446  82A83318=2446
```

**⇒ 我上一条是把环的 top-16 列表当成了「唯一的循环」。**
**⇒ 自旋位置并不随运行变化；一直是这两个循环并存，`0x82A81xxx` 占主导。**

### 一条新证据

`spin47` 轮日志末尾：

```
[90.317288] Unmapped Read64 @ 0x0000000000000008     ← 裸的 0x8，真正的客机地址
[90.319144] Unmapped Read64 @ 0x000000220F398018     ← 38 位宿主地址
```

**⇒ 这一轮两种地址都出现了。** 32 位的那个才是客机访问；
38 位的是 Eden 宿主侧活动（上一节已确证）。
**⇒ 说明「客机确实在读低地址」这件事在个别运行里是可观测的**，
只是它不是稳定的大头——大头是上面那个 50% 的自旋。

### 下一步（一次构建）

给 `sub_82A81080` / `sub_82A810A0` 加一个**返回值小环**
（记 `r3 & 259` 的取值分布）。
**⇒ 若整轮只有一个取值，说明标志位从不变化，「状态永远没推进」即 CONFIRMED，
也就直接指出了是哪个状态没被推进。**

---

## 2026-10-07 追记 · **根因链完整闭合**（从守卫一路到自旋，每一跳都来自 PC 环）

跑轮 `spin47-20261007-201948`。

### 一、最内层是一个精确的 3 函数自旋

PC 环的原始窗口（不是 top-16 统计，是**连续条目**）：

```
   sub_82A81080
   sub_82A810A0
   sub_82A83318
   sub_82A81080
   sub_82A810A0
   sub_82A83318
   sub_82A81080
   sub_82A810A0
```

**一个不多一个不少，3 个函数，无限重复。**

### 二、调用链一路往上，每一跳都从「有序进入序列」读出

```
sub_82A81080 ← sub_82CFC648 ← sub_82C01D80 ← sub_82C074E8 ← sub_82CFCC28
              ← sub_82CFCE88 ← sub_830ED170 ← sub_82CC5CF0 ← sub_82CC5E58
              ← sub_824090B0 ← sub_82CC6250 ← sub_82CC6478 ← sub_8240A7E8
              ← sub_8240ACB0
```

（读法：某个函数紧挨着的前一个非 `__savegprlr_*`/`__restgprlr_*` 条目就是它的调用方——
那些是编译器生成的寄存器保存桩，不是真函数，必须跳过。）

### 三、于是：**`sub_82CC6478` 被进入 1 次，然后再也没有返回**

```
sub_82CC6478   entries=1     ← 累计 1 次
```

它出现在环的 **block 1**（很早），而自旋出现在 block 16。
**⇒ 它进入一次 → 沿上面的链下沉 → 落进 3 函数自旋 → 再也没返回，
所以它的累计计数停在 1。**

**`sub_82CC6478` 就是那个「35 条记录 × 244 字节的临界区初始化表」的遍历函数
（`recomp.201.cpp:27345`，Lane A 定位）。**

### 四、完整根因链

```
sub_8240A7E8  一次性惰性初始化守卫（读写守卫字 0x8330F004，entries=127）
  └─ 首次：置标志位，调 sub_82CC6478
        └─ 35×244 临界区初始化表遍历
              └─ sub_82CC6250 → sub_824090B0 → sub_82CC5E58 → sub_82CC5CF0
                    └─ sub_830ED170 → sub_82CFCE88 → sub_82CFCC28 → sub_82C074E8
                          └─ sub_82C01D80 → sub_82CFC648
                                └─ sub_82A81080 ⟲ 3 函数自旋，永不返回
```

**⇒ 全局初始化在第一步就走不完，客机永远停在这里。**

### 五、这一个结论同时解释了此前所有观测

| 观测 | 解释 |
|---|---|
| 客机从不到达作业队列 | 全局初始化就没走完 |
| `sub_82A74820` / `82A746F8` / `82A7A280` 从不执行 | 那些代码在初始化之后才会被走到 |
| `sub_82465EC0` 只执行 1 次 | 它在自旋里，只进过一次 |
| `sub_82A6C940`/`82C204B8` 等等待调用方全 0 | 从没被走到 |
| 图形初始化四个函数全 0 | 从没被走到 |
| guest entries 速率 ~170/秒（对比正常 ~27,000） | 一半的进入耗在 3 函数自旋里（7,585/15,169 = 50%） |
| 守卫被进入 127 次而工作只跑 1 次 | 第一次就没返回，**其余 126 次是别的调用者再次尝试** |
| 「确定性死锁、两轮逐字节相同」 | 不是死锁，是一个必然无限的自旋 |

### 六、还差一环（读返回值得确认「状态不推进」）

自旋的三个函数已读通：`table[index]` + 钳位到 `[65,90]`，**越界则原样放行**。
尚未直接读到的是 `andi. r3,r11,259` 那个标志位的取值是否整轮不变——
`FN-WATCH` 只给次数，看不到值。

**⇒ 但这一环已经不再阻塞定位**：即使标志位在变，
**一个 3 函数的无条件循环本身就是 bug**（`sub_82A83318` 的两个提前返回都是
「原样返回 r3」，所以调用方永远拿不到被修正过的索引）。
**⇒ 下一步应当直接读 `sub_82A81080` 的调用点 `sub_82CFC648`，
看它拿到 `r3` 之后为什么继续循环。**
---

## 32. 【★作废·纠正】"sub_82A81080/82A810A0/82A83318 精确自旋，永不返回"

上一节把这个写成了根因。**三项断言全错**，本节逐条纠正，证据来自
spin47-20261007-201948 这一轮。

### 32.1 纠正一：三个函数结构上不可能循环

直接读重编译源码（`DEFINE_REX_FUNC` 定义行，非二手转述）：

| 函数 | 定义位置 | 行数 | 结构 |
|---|---|---:|---|
| `sub_82A81080` | `pinyon_shift_recomp.84.cpp:19399` | 19 | 直线，单 `blr`，**零回边** |
| `sub_82A810A0` | `pinyon_shift_recomp.76.cpp:20232` | 18 | 直线，单 `blr`，**零回边** |
| `sub_82A83318` | `pinyon_shift_recomp.166.cpp:20663` | 16 | 直线，单 `blr`，**零回边** |

三者都是十来条指令的叶函数，没有 `goto`、没有回边。**没有回边 = 结构上不可能自旋。**

### 32.2 纠正二："一字不差 2446" 是错的

FN-WATCH 末块（`fh1_call_census.log` 第 77354 行起）实测：

```
sub_82A81080   entries=2693
sub_82A810A0   entries=2446
sub_82A83318   entries=2446
```

**2693 − 2446 = 247，这个差值本身就是守卫结构的指纹。** 调用方
`sub_82CFC648`（`pinyon_shift_recomp.123.cpp:27108`）的 `loc_82CFC68C`：

```c
r30 = 下一个字节
if (r26 != 0) goto skip;                              // r26 = r5 & 0xFF
r3 = sub_82A81080(byte); if (!r3) goto skip;          // 每轮都调
r3 = sub_82A810A0(byte); if (!r3) goto skip;          // 前者非 0 才调
r3 = sub_82A83318(byte);                              // 再上一层
```

**"前一个非 0 才调下一个"的链式守卫，本来就会产生递增的调用次数。**
相等只说明每个过了第一道门的都过了第二道门。

### 32.3 纠正三：速率完全不支持"自旋"

报告块 16 → 44（22 → 1644，约 39 秒）⇒ **约 41 次/秒**。这是低频叶函数。

崩溃日志（`fh1_crash.log`）里主线程整轮在 **20+ 个不同代码地址**之间移动，
`r30` 携带 ASCII 字母（0x45=E、0x4D=M、0x53=S、0x48=H、0x52=R、0x4E=N），
`r31` 单调下移 `0x820062xx → 0x82005Fxx`。而 `sub_82A83318` 是 ASCII 折叠
（A-Z 65..90 加 32），`sub_82A81080`/`82A810A0` 是查一张 u16 字符类表。
**客机在逐字符解析文本。**

### 32.4 顺带作废："13 函数周期"

FN-WATCH 直接打脸：`sub_824CEE68`=0、`sub_824CA238`=0、`sub_824C1608`=0。
**cycle[8][9][10] 整轮从未进入，不存在 13 函数周期。**

### 32.5 方法论教训

**同步的统计量不能当结构用。** 要判"是不是循环"，去函数体里找回边
（`goto` / back-edge），十秒钟的事，比任何统计推断都硬。

---

## 33. 仍然成立的四条（都有阳性对照）

1. **图形启动从未到达**：`sub_829FD808`=0、`sub_829EE7B8`=0、`sub_82DCEC28`=0，
   90 秒内零次。
2. **线程 F8000374 静止**：50/50 次采样全在 `82465EF8`，而 `sub_82465EC0`
   整轮 `entries=1` ⇒ **单次进入、永不返回的等待**。
3. **守卫在重试，工作只跑了一次**：`sub_8240A7E8`（守卫）=127，
   `sub_82CC6478`（35×244 初始化表）=**1**。
4. **作业队列无驱动方**（前节结论，未受影响）：`sub_82A74820`=0、
   `sub_82A746F8`=0、`sub_82A7A280`=0。

---

## 34. fnw48：用一个数分开两种机制

`sub_82CFC648` 每次调用都能给 `sub_82A81080` 贡献**任意多个**条目
（它的循环可以走很久），所以它和 2693 的比值是决定性的：

| 观测 | 含义 |
|---|---|
| `sub_82CFC648` **远小于** 2693 | 它在自己内部自旋，`loc_82CFC68C` 不终止 |
| `sub_82CFC648` **≈** 2693 | 每次调用约一次映射操作，问题在**调用方** |
| `sub_82CFC648` **大于** 2693 | 多数调用在映射前就退出（r26≠0 / r3==0 / 首字节即 NUL） |

循环只在 `*(r31+1) == 0`（NUL）时终止，所以"内部自旋"的假设会指向
**"这段字符串没有终止符"**。

### 34.1 加表时踩到的两件事（都值得记）

**(a) 校验器自己漂移了。** `fnwatch-name-check.py` 里存的是 kFnWatch 的
**手抄副本**（注释写"Exactly the table added to..."），只含最早的 14 个名字，
而真实表已经 47 行 —— 校验器一直在对着副本打转，从没看过新增的行。
**已改成直读 `fh1_switch_main_extdata.cpp` 的表体**，现在报 55 行。

**(b) 我又手打了两个名字。** 从崩溃日志 `lr` 列抄了 `sub_82C06CB4`、
`sub_82C01E0C` —— **那是地址，不是函数名**，两行都会永远输出 0。
修好校验器后它当场抓出这两行 MISS。用注册表反查真名：

| 观测到的 lr | 真正的主人 |
|---|---|
| `0x82C06CB4` | `sub_82C06AD8` |
| `0x82C01E0C` | `sub_82C01D80` ← 早前链路里 `sub_82CFC648` 的**直接调用方** |

另外补了 `sub_82CFCED0`（拥有 0x82CFCF10/F24/ED8）、`sub_82CFC5E0`
（拥有 0x82CFC620）、`sub_82D78578`（81080 的另一个调用方，tokenizer，
扫 `*`(42) 与 `=`(61)）、`sub_82A81100`、`sub_82A83330`。
**55 个名字全部通过 "是真实注册符号" 校验。**

### 34.2 待查（未定性）

`0x82005Fxx` 比符号表里最低的函数地址 `0x823E0000` 还低 **1.99 MB**。
但注册表只收有符号名的函数，**这不能证明那里没有代码**。
XEX2 的段表在明文区取不到（该文件是 `XEX2` 头，`XENO` 路径和 0x4000 的
明文 PE 路径都不通），定性需要另找途径。

---

## 35. fnw48 判别结果：**不是自旋，是全面停摆**

轮次 `fnw48-20261007-210956`，NRO 132,952,120 B，构建 rc=0，跑轮 rc=0，90 秒。

### 35.1 判别式命中：sub_82CFC648 平均每次调用 21.6 次映射

```
sub_82A81080   entries=210160
sub_82CFC648   entries=  9708      =>  210160 / 9708 = 21.6 次映射/调用
sub_82D78578   entries=     0      <- 81080 的另一个调用方整轮没跑
```

**21.6 次/调用是正常字符串长度，不是失控循环。**
「sub_82CFC648 内部自旋」这条假设**排除**。
（81080 的 210,160 次全部来自 82CFC648 的循环，因为另一个调用方是 0。）

### 35.2 真正的指纹：所有计数器一起冻结

60 个报告块里，**第 6 块起所有计数逐项 +0，直到第 59 块仍然 +0**：

```
total +0 | sub_8240A7E8 +0 | sub_82CFC648 +0 | sub_82A81080 +0
sub_82C02CB8 +0 | sub_82E4DFE0 +0 | sub_824CEE68 +0 | sub_82465EC0 +0
```

客机在**头约 10 秒**做完 627,760 次客机函数进入，之后 **80 秒一次都没有**。

> **计数器全部冻结 = 停摆；持续增长 = 忙。**
> 自旋会让计数器持续增长。这一轮恰好相反，所以"自旋"整条线到此为止。

### 35.3 停在哪里：四个线程全部卡在同一个等待

`fh1_crash.log` 线程快照（392 个采样）：

| 线程 | 采样数 | 停在 `lr=82465EF8` | r31（等待的句柄） |
|---|---:|---:|---|
| F8000014（主线程） | 60 | **56** | F80003C4 |
| F8000374 | 58 | **58** | F8000370 |
| F80003E4 | 56 | **55** | F8000404 |
| F80003FC | 55 | **55** | — |

`82465EF8` 落在 `sub_82465EC0`（`NtWaitForSingleObjectEx` 重试循环）内，
该函数整轮 **`entries=4`** —— 4 个线程各进入等待一次，**一次都没有返回**。

`r30=00000000`，`r31=F80003xx` 是 `F8xxxxxx` 句柄空间里的客机内核对象句柄
（**不是** `0x82xxxxxx` 地址空间的指针）。

### 35.4 作业队列：有消费者、没有生产者

```
sub_82A74820   entries=0    job-queue producer: enqueue + KeSetEvent 0x833165A0
sub_82A746F8   entries=1    drainer thread entry, waits 0x833165A0
sub_82A7A280   entries=1    other thread, waits on static 0x83296930
```

drainer 和另一个线程都起来了并进入等待，**生产者 `sub_82A74820` 整轮 0 次**。
没有任何东西入队，于是没有任何东西会 `KeSetEvent`，于是 drainer 永远等下去。
主线程也在同一个等待循环里。

**图形启动 `sub_829FD808` 整轮 0 次** —— 这就是"不出帧"的直接原因。

### 35.5 ★两条阴性结论必须撤回：单轮的 0 不能下结构性判断

| | spin47 | fnw48 | 倍差 |
|---|---:|---:|---:|
| `fn_watch_total` | 8,556 | **627,760** | **73×** |
| `sub_82A81080` | 2,693 | 210,160 | 78× |
| `sub_8240A7E8`（守卫） | 127 | 20,446 | 161× |
| `sub_824CEE68`（cycle[8]） | **0** | **86** | ∞ |
| `sub_824CA238`（cycle[9]） | **0** | **76** | ∞ |
| `sub_824C1608`（cycle[10]） | **0** | **86** | ∞ |

**第 32 节判的「13 函数周期不存在（cycle[8][9][10] 全为 0）」作废。**
那三个数在 fnw48 里是 86/76/86。同一个错误我犯了两次：
用**单轮的 0** 下**「不存在」的结构性结论**。

根因：客机启动极快，第 ~6 块就做完所有工作，之后 80 秒全冻结。
**某一轮停得早，晚启动的阶段就整段是 0。**

⇒ **结构性阴性必须跨轮复现，且两轮要先证明"走到的阶段相同"。
判据不是"这一轮是 0"，而是"另一轮跑到那里了吗"。**

### 35.6 下一刀

1. 查 `sub_82A74820`（生产者）为什么 0 次：它是被**函数指针表**调用，
   而前节已确认它在 64 MB 映像 `.data` 里**无任何函数指针表引用、无直接调用点**
   （对照 `sub_82A7E930` FOUND ×22）。⇒ 真正的问题是**谁本该把它装进去**。
2. `sub_82CC6478`（35×244 初始化表）两轮都恰好 `entries=1` —— 它是一次性初始化，
   跑一次是**正常**的，守卫 20,446 次 + 工作 1 次是健康的一次性惰性初始化形态，
   **不是**病理。（上一轮我差点把它当异常。）
3. 查句柄 F80003C4 / F8000370 / F8000404 分别指向哪个内核对象，以及
   这三个对象各自应该由谁 `KeSetEvent`。

---

## 36. 作业队列可达性调查：**"不可达"同样不能采信（第四件：环形缓冲会挤掉命中）

### 36.1 源码侧：零调用点，且自带阳性对照

扫全部 **296 个** 重编译文件（`default` 233 + `xmedia` 39 + `speech` 24，
此前只扫过 `default`，本轮补齐）。

搜索裸名字 token（`\bNAME\b`），**同时覆盖 `NAME(ctx, base);` 调用点和
`DEFINE_REX_FUNC(NAME)` 定义**：

| 函数 | 定义位置 | 调用点 | 非定义提及 |
|---|---|---:|---|
| `sub_82A74820` | `r72:18786` | **0** | 只有自身 `case 0x82A74820: break;` |
| `sub_82A746F8` | `r196:19510` | **0** | 只有自身 dispatch |
| `sub_82A7A280` | `r191:19662` | **0** | 只有自身 dispatch |
| `sub_82A73840` | `r34:19764` | **0** | 只有自身 dispatch |
| `sub_82A75328` | `r150:20254` | **5** | 5 个调用点（**阳性对照**） |

同地址区、同写法，`sub_82A75328` 打得响 ⇒ 提取器是活的。
同时按字面地址搜 `0x82A74820` 等 8 位十六进制常量，**296 个文件里零命中**：
没有任何代码把这个地址物化成常量。

### 36.2 句柄表：等的是四种不同的对象，且一个都没释放

`fh1_handle_census.log`（fnw48 轮）：282 次 ALLOC，**0 次 RELEASE**。
类型分布：Event 251 / Thread 12 / Semaphore 14 / File 19 / Module 5。

| 线程 | 等的句柄 | slot | 类型 | 是否释放 |
|---|---|---:|---|---|
| F8000014（主） | F80003C4 | 241 | **Semaphore(8)** | 否 |
| F8000374 | F8000370 | 220 | **Event(2)** | 否 |
| F80003E4 | F8000404 | 257 | **Semaphore(8)** | 否 |
| F80003FC | F8000400 | 256 | Thread(12) | 否 |

**不是所有线程等同一个对象** —— 主线程等的是**信号量**，不是那个事件。
之前"都在等 0x833165A0"的印象是错的。

### 36.3 ★撤回：CODE-PTR 环形缓冲的"absent"不构成证据

`scan_pages` 里的 CODE-PTR 判定把命中写进一个 **kCodePtrRing = 128** 的环形缓冲。
fnw48 轮的实际数字：

| 指标 | 值 |
|---|---:|
| CODE-PTR 报告头 | 60 |
| 全轮累计命中 `total` | **10,897** |
| ring 容量 | **128** |
| 打印出的条目（含重复） | 7,627 |
| 去重后 (target, found_at) | **1,088** |
| 新增量超过 ring 容量的报告区间 | **9 / 59** |

**每 59 个报告区间里有 9 个，新命中数超过 128，那些区间里的条目在下次报告前就被覆盖掉了。**
所以"7,627 条里没有 0x82A74820"**只是打印不完整**，不是不存在。

按区域查 `found_at` 覆盖：数据区确实扫到了
（0x820:202 / 0x821:106 / 0x822:177 / 0x823:128 / 0x831:62 / 0x832:256 / 0x833:128 / 0x834:27），
**代码区内的指针字面量为 0**（函数指针表本来就在数据区，符合预期），
阳性对照 `sub_82A7E930` 在 0x82366C68 被重复命中（与前次"FOUND ×22"吻合）。

**⇒ 扫描面是对的、提取器是活的，但环形缓冲的容量不足以支撑阴性结论。**

### 36.4 处置：换成不会挤掉的精确计数器

在 `fh1_hostptr_scan.cpp` 的 `note_code_ptr()` 里加了一个**精确目标匹配**：
`kExactTargets[]`（4 个待查 + 2 个对照），命中就 `fetch_add`，
**单调累加、永不淘汰**，并且**每次报告都打印**（不在 `full` 门控内）：

```
CODE-EXACT (monotonic, never evicted) ring_was=128 total=<n>
  CODE-EXACT 82A74820 hits=<n> at=<addr>  job-queue producer ...
  CODE-EXACT 82A746F8 hits=<n> at=<addr>  drainer thread entry ...
  CODE-EXACT 82A7A280 hits=<n> at=<addr>  other frozen thread ...
  CODE-EXACT 82A73840 hits=<n> at=<addr>  second KeSetEvent caller ...
  CODE-EXACT 82A75328 hits=<n> at=<addr>  CONTROL-A: 5 textual call sites
  CODE-EXACT 82A7E930 hits=<n> at=<addr>  CONTROL-B: previously 22 .data hits
```

**判读规则**：两个 CONTROL 都 >0 而某个目标 =0，那才是真阴性；
若 CONTROL 也 =0，说明扫描没覆盖到该页，四个 0 一律不作数。

### 36.5 阴性判定的第四件（补齐清单）

已有三件：**仪器活 + 覆盖完整 + 已知对象在场**。
本轮补的第四件：**输出通道不得有损**。

- 第三件问的是「扫描有没有走到那一页」；
- 第四件问的是「走到了，看到了，写下来的时候有没有被挤掉」。

一个会覆盖的环形缓冲，会把**阳性**变成假阴性 —— 比假阳性更危险，
因为它看起来正好像"那个东西真的不存在"。

---

## 37. exact49：可采信的阴性 + 两条必须纠正的归因

轮次 `exact49-20261007-214707`，**150 秒**（前两轮都是 90 秒），
NRO 132,952,120 B，构建 rc=0，跑轮 rc=0。

### 37.1 ★客机行为完全确定 —— 我上一条的"73 倍随机性"是错的

| 计数 | fnw48（90 s） | exact49（**150 s**） |
|---|---:|---:|
| `sub_82A81080` | 210,160 | **210,160** |
| `sub_82CFC648` | 9,708 | **9,708** |
| `sub_8240A7E8` | 20,446 | **20,446** |
| `sub_82465EC0` | 4 | **4** |
| `sub_82CC6478` | 1 | **1** |
| `sub_82A746F8` / `sub_82A7A280` | 1 / 1 | **1 / 1** |
| `sub_829FD808` | 0 | **0** |

**逐位相同。超时从 90 秒改成 150 秒，一个数都没变。**

⇒ 第 35 节里那个 73 倍（spin47 的 8,556 vs fnw48 的 627,760）**不是运行间随机**，
是 **spin47 与之后构建用了两份不同的 NRO**（spin47 的 `sub_82A81080`=2,693 vs 之后 210,160）。
**⇒ 今后比较两轮绝对值之前，必须先确认是同一个 NRO。**
另外：**延长超时不是变量**，真正该做的是扩大扫描范围。

### 37.2 CODE-EXACT 判决（不淘汰，可采信）

```
CODE-EXACT (monotonic, never evicted) ring_was=128 total=10897
  CODE-EXACT 82A74820 hits=0    job-queue producer
  CODE-EXACT 82A746F8 hits=0    drainer thread entry
  CODE-EXACT 82A7A280 hits=0    other frozen thread
  CODE-EXACT 82A73840 hits=0    2nd KeSetEvent caller
  CODE-EXACT 82A75328 hits=0    CONTROL-A: 5 textual call sites in recomp
  CODE-EXACT 82A7E930 hits=1    CONTROL-B: previously 22 .data hits
```

**CONTROL-A 选错了。** `sub_82A75328` 是**源码调用点**对照，
被直接 `bl` 调用的函数本来就不该出现在数据表里，它的 0 是**预期**而非仪器故障。
**数据表指针通道的正确对照是 CONTROL-B（`sub_82A7E930`），它 = 1，仪器是活的。**

⇒ **在扫描覆盖到的四个区间内，没有任何 32 位字等于那四个地址。**

覆盖账（这是"阴性只在这些区间内成立"）：
```
LIST v80000000.image  82000000-86000000 len=04000000 pass_window=00080000
LIST v40000000.heap  40000000-48000000 len=08000000
LIST v00000000.heap  82400000-86000000 len=03C00000
LIST v90000000.heap  90000000-94000000 len=04000000
```
**0x48000000–0x82000000 约 960 MB 从未扫描。**

### 37.3 ★ELF 字面量扫描也不成立（第四条废掉的通道）

扫 138.7 MiB 的 `fh1-switch.elf` 找 32 位小端字面量：

| 地址 | ELF 内出现 | 说明 |
|---|---:|---|
| `82A81080` | **0** | **对照-C：实测被调 210,160 次** |
| `82A74820` / `82A746F8` / `82A73840` | 2 / 2 / 2 | 来自**自身** `case 0xADDR:` dispatch |
| `82A7A280` | 1 | 同上（函数更短，case 标签更少） |
| `82A75328` | 2 | — |

**直接调用编译成 `bl` 重定位，地址不以字面量形式存在**（对照-C 为 0）。
而待查函数出现的那 1–2 次，来源是它们**自己函数体开头那条
`switch (rex_dispatch_address) { case 0xADDR: ... }`**。
⇒ **存在 ≠ 被引用。**

### 37.4 ★机制澄清：线程入口根本不走这些通道

`rexglue/src/system/xthread.cpp:834-858`：

```cpp
address = creation_params_.start_address;      // 原始线程分支
// The start_address points to a 32bit guest address, for which the function
// dispatcher maintains a lookup table to retrieve the host function pointer.
auto* runtime = Runtime::instance();
```

**线程入口地址是 `KeCreateThread` 的寄存器参数，由函数分发器解析成宿主函数指针。**
它不需要任何调用点，也不需要任何数据表条目 —— 那就是它正常的方式。

⇒ **`sub_82A746F8` / `sub_82A7A280` 的 entries=1 是真的，
「不可达」这个框架对它们是错的。**（它们的源码里也确认 `lbz r10,0(r3)`、
`cmplwi cr6,r11,42` 之类的线程体特征。）

只有 **`sub_82A74820`（生产者）** 是真的从未被调用：
零调用点、四个区间内零指针字面量、也不是任何线程入口。

### 37.5 阴性判定：第五件「扫描通道与被测对象是否同类」

已有四件：仪器活 / 覆盖完整 / 已知对象在场 / **输出通道不得有损**（36.5 节补的）。
本节补第五件：

> **判「不可达」之前，先问这个角色是不是线程入口 / 回调 / vtable 项。**
> 这类角色的可达性**只由运行时传参决定**，静态扫描对它们**结构性无效**——
> 不是"扫得不够"。

以及：**对照必须与被测通道同类。**
用「5 个调用点」的函数去做数据表指针扫描的对照，它必然报 0，那是预期。

### 37.6 下一步

1. **`sub_82A74820` 为什么该被调用却没被调用。** 它不是线程入口、
   无调用点、四区间内无指针 —— 需要在**原始 XEX 的调用图**里找它的 caller，
   而那需要解密后的映像（XEX2 段表与代码都取不到明文）。
   可行替代：查 `fh1_imports.log` 里有没有对应的导出/内核入口，
   或查客机是否通过 `blr` 经由某个 XENOS thunk 表间接调它。
2. **扩展指针扫描到 0x48000000–0x82000000**，把那 960 MB 的空白补上。
3. 主线程等的是 **Semaphore F80003C4**，与作业队列无关 —— 这条线要单独追。

---

## 38. ★★阻塞点精确定位：客机卡在 46,568 项全局构造表里的第 N 项

### 38.1 主线程的栈（107 次停车采样中签名完全不变）

`fh1_crash.log`，handle `F8000014`（主线程），
`parked at 82465EF8: 107 / 111`，**distinct stack signatures = 1**：

```
[7001FCE8] = 823E91D4    [7001FD48] = 8255AEE4    [7001FD98] = 82A7C7F0
[7001FDA8] = 8255EB74    [7001FE08] = 82A6FD50
```

栈地址升序 = 由深到浅。用 `pinyon_shift_register.cpp`（419,524 条，
**全部 EXACT 命中**，对照 `82A81080`/`82A75328` 自身可解析）解析：

| 返回地址 | 函数 |
|---|---|
| 0x823E91D4 | `sub_823E91C0` |
| 0x8255AEE4 | `sub_8255AE80` |
| 0x82A7C7F0 | `sub_82A7C738` |
| 0x8255EB74 | `sub_8255EB08` |
| 0x82A6FD50 | **`xstart`**（客机入口） |

**完整阻塞链：**
```
xstart
 └─ sub_8255EB08
     └─ sub_82A7C738   ← 全局构造表执行器；PC 停在 0x82A7C7F0，
         │                即它第二次间接调用（table 2）之后的返回地址
         └─ sub_8255AE80  ← 表里的那一项，就是它挂的
             └─ sub_823E91C0
                 └─ sub_82465EB8 → sub_82465EC0 (NtWaitForSingleObjectEx)  ← 永不返回
```

### 38.2 `sub_82A7C738` 是构造表执行器

`pinyon_shift_recomp.159.cpp:18708`（140 行）。结构：

```c
if (*(u32*)0x820D7EF4) REX_CALL_INDIRECT_FUNC(...);        // 一次性守卫
for (r31 = 0x820CD7B4; r31 < 0x820CD7C4; r31 += 4) {        // table 1: 4 项
    if ((r11 = *(u32*)r31) != 0) { ctr = r11; CALL_INDIRECT; }
    if (r3 != 0) return;                                    // 出错提前退出
}
for (r31 = 0x831F0010; r31 < 0x8321D7B0; r31 += 4) {        // table 2: 46,568 项
    r11 = *(u32*)r31;
    if (r11 == 0 || r11 == -1) continue;                   // 跳过空槽
    ctr = r11; CALL_INDIRECT;
    if (r3 != 0) return;
}
```

| 表 | 范围 | 字节 | **条目数** |
|---|---|---:|---:|
| table 1 | 0x820CD7B4 – 0x820CD7C4 | 16 | **4** |
| **table 2** | 0x831F0010 – 0x8321D7B0 | 186,272 | **46,568** |

**客机在逐条执行一张 46,568 项的全局构造函数指针表，卡在其中一项上。**
table 2 落在扫描区间 0x82000000–0x86000000 内，CODE-EXACT 扫过它，
所以 §37 的阴性对这张表同样成立。

### 38.3 `sub_8255AE80`：挂住的那个构造器

`pinyon_shift_recomp.186.cpp:3992`（89 行）。四次调用之后是最后一次：

```c
r31 = 0x832E6450;                       // 某个 .data 全局对象
sub_82C01E88(r31, 0x8201D564);           // ① 0x8201D564 在代码区之前 → 疑似字符串
sub_82D6AE08(r31, 1);                    // ②
sub_82C00F80(r31, 0x40000);             // ③ 262144
sub_82C01038(r31, 0x8255AE10, 0);        // ④
// ⑤
r3 = 0x832E6404;                         // ★ 句柄字段，就在对象前 76 字节
r4 = -1;                                 // ★★ 超时 = -1，无限等待
sub_823E91C0(r3, -1);
```

`sub_823E91C0`（`recomp.175.cpp:3`，39 行）是个薄包装：

```c
r3 = *(u32*)r3;                          // 从 0x832E6404 取句柄
sub_82465EB8(ctx, base);                 // → NtWaitForSingleObjectEx
return (r3 != 0);                        // cntlzw + rlwinm r3,r11,27,31,31
```

**⇒ 客机初始化某个子系统后，用 `-1`（无限）等待 `*(u32*)0x832E6404` 那个句柄，
而它永远不会被置位。**

### 38.4 两条线合并了

我此前以为"主线程等 Semaphore F80003C4"与"作业队列无生产者"是两条独立的线。
**它们是同一条**：主线程正是走进 `sub_82A7C738` 的构造表、
在其中一项 `sub_8255AE80` 上卡住的。

### 38.5 下一步（一个极小的定向探针）

需要读的是 **`*(u32*)0x832E6404` 的值**，以及 0x832E6400–0x832E6490 这 76+ 字节。
句柄表的 `guest=` 字段记的是宿主影子结构地址（如 F8000404 → 0x30049018），
**不是 XEX 里的 0x832E6404**，所以现有日志回答不了这个值。

做法：在现有 `fh1_waiter_search` 探针里加一条固定地址读取，启动时打印一次
`*(u32*)0x832E6404` 及其邻近字。拿到句柄后：

1. 对表 `ALLOC` 查它是哪个对象（期望是 Semaphore(8)），
2. 找谁 `ReleaseSemaphore` 它 —— ReXGlue 侧是
   `rexglue/src/system/xsemaphore.cpp:41`，
3. 判断是**没人释放**（单点缺陷）还是**循环等待**
   （释放者正是另外三个已停摆的线程之一）。

---

## 39. name51：探针加宽把观察者自己弄哑了

轮次 `name51-20261007-231127`，构建 rc=0，**但跑轮只活了 16 秒并自己干净退出**
（hang50 / exact49 都是跑满超时被杀）。

### 39.1 现象：一半的日志是空的

| 文件 | name51 | hang50 / exact49 |
|---|---:|---:|
| `fh1_call_census.log` | 6,162,538 B | 正常 |
| `fh1_crash.log` | **28 B**（只有 "fh1 crash capture installed"） | 191,639 B |
| `fh1_imports.log` | **0 B** | 684,282 B |
| `fh1_hostptr_scan.log` | **220 B** | 466,275 B |
| `fh1_handle_census.log` | 492 B | 51,477 B |

**`dump_thread_states` 一次心跳都没产生，`dump_ctor_hang` 从未执行。**

### 39.2 原因：Eden 日志里的直接证据

```
[  3.213477] Service.FS <Warning> ...GetFileTimeStampRaw: called. file=/fh1_crash.log
[  3.261351] HW.Memory <Error> core/memory.cpp:624: Unmapped Read64  @ 0x0000000111064770
[  3.264450] HW.Memory <Error> core/memory.cpp:645: Unmapped Write64 @ 0x0000000111064770 = 0x1
```

打开的正是**探针自己的日志文件**，紧接着就是未映射访问。

我这一轮把 `dump_ctor_hang` 从"读一个词"加宽成三件事：
① 读 `0x8201D564` 处 64 字节字符串；② 扫完 **46,568 个字**的构造表；
③ 句柄字转储。这两个新地址在**启动早期尚未提交**，
早期心跳读它就越过已映射内存，**把唯一能报告故障的路径打死了**。

> **"上一次读过"不等于"这一次、这个时刻仍可读"。**
> 上一轮读到的值来自首次心跳，当时它可能只是"还没被写"，而不是"已映射"。

### 39.3 客机侧数据仍然可信

客机计数与前两轮**逐位相同**：

```
sub_82A81080 = 210160   sub_82CFC648 = 9708    sub_8240A7E8 = 20446
sub_82465EC0 = 4        sub_82CC6478 = 1        sub_829FD808 = 0
fn_watch_total = 627760
```

⇒ **探针故障没有影响客机行为。**
区分「仪器坏了」和「被测对象变了」靠的就是这个对照。

### 39.4 处置

探针收窄回只读那**一个**已被证明可读的词（`*(u32*)0x832E6404`），
外加"首次稳定读数后停止"（`table_scanned`），避免探针反过来淹掉它所在的日志。

### 39.5 方法论：判"探针没输出"之前，先看别的日志

一轮"什么**都**没有"有两种完全不同的可能：
**仪器没触发**，或 **仪器自己死了**。
区分办法是看同一轮里**其它探针有没有输出**——
census 有 6.1 MB 而 crash / imports / hostptr 全空，
这个组合本身就是"诊断子系统哑了"的指纹。

⇒ **判据不是「这个探针没输出」，而是「是不是只有它没输出」。**

---

## 40. ★★结论改写：不是死锁，是"慢" —— 且阻塞点已闭合

轮次 `hang52-20261007-233750`。

### 40.1 句柄拿到了，链条闭合

`dump_ctor_hang` 改为跟随句柄字变化后，输出变成一条时间线：

```
CTOR-HANG handle_field=832E6404 -> handle=00000000    (早期心跳)
CTOR-HANG handle still NULL ...
CTOR-HANG handle_field=832E6404 -> handle=00000000
CTOR-HANG handle still NULL ...
CTOR-HANG handle_field=832E6404 -> handle=F80003C4    ← ★
```

`*(u32*)0x832E6404 = 0xF80003C4`，而句柄表里：

```
F80003C4  slot=241  kind=Semaphore(8)  host=00000021280320A0  RELEASED=False
```

**正是主线程停车时等的那个 Semaphore。** 全链闭合：

```
xstart → sub_8255EB08 → sub_82A7C738(46,568 项构造表)
       → sub_8255AE80 → sub_823E91C0 → NtWaitForSingleObjectEx
       等待 *(u32*)0x832E6404 == F80003C4 == Semaphore(8)，超时 -1（无限）
```

### 40.2 ★把四个线程的栈全解出来 —— "停摆"这个说法要撤回

| 线程 | 心跳 | **栈签名数** | 停在哪 | 实际状态 |
|---|---:|---:|---|---|
| F8000014 主 | 61 | 5（x57） | `xstart → sub_8255EB08 → sub_82A7C738 → sub_8255AE80 → sub_823E91C0` | 等 Semaphore F80003C4 |
| F8000374 | 59 | **1（x59）** | `sub_82A7D410 → sub_82C07068 → sub_82A7C890 → sub_82C010A0` | **一次都没动过** |
| F80003FC | 54 | **1（x54）** | **与上行完全相同** | **一次都没动过** |
| **F80003E4** | 57 | **47（x10）** | `sub_82C06AD8 → sub_82CFCED0 → sub_8240AC00 → sub_824959D8 → sub_824966B0 → sub_82CFCC28 → sub_82CFCE88 …` | **在动！**最后 lr=824E6E94，**不是等待点** |

**⇒ 关键事实：F80003E4 的栈签名换了 47 次，最后的 PC 不在等待里。**

### 40.3 为什么我之前判成"全面停摆"

因为 **58 个被 FN-WATCH 监视的函数全部冻结**。
但栈证据说：**客机正在执行这 58 个函数覆盖不到的代码。**

⇒ **计数器冻结 ≠ 客机停摆；它只说明被监视的那部分停了。**
这与我在第 35 节的"全部 +0 = 停摆"是**同一个错误的另一个版本**：
拿一个子集的静止当全局的静止。

F80003E4 走的 `sub_82CFCE88 → sub_82CFCC28` 正是我最早那条根因链里的函数 ——
它从一开始就是客机的主线工作区，只是它不在 kFnWatch 表里。

### 40.4 修正后的判断

| | 旧说法（错） | 新说法 |
|---|---|---|
| 病理 | 四个线程全面停摆 | 主线程等一个 Semaphore；两个工作线程 parked；**一个线程一直在干活** |
| 计数器 | 全冻结 = 停摆 | 全冻结 = **监视面太小**，不是客机停了 |
| 根因 | 死锁 | **待验证**：Eden 里启动极慢，还是确实永不释放 |

验证方法：`long53` 跑 **600 秒**，看三件事
1. 主线程是否恢复（是否离开 `wait(F80003C4)`）
2. `sub_829FD808`（图形启动）是否出现
3. F80003E4 的栈签名数是否继续增长

**⇒ 这一条也补齐了阴性判定的另一个维度：**
**「被监视集合全冻结」只能说明"被监视的那部分"冻结了。
判全局停滞必须有一个覆盖面上的证据**（本例是线程栈签名在变）。

---

## 41. long53（600 秒）：判决"慢 vs 死锁"，并找到热锁

轮次 `long53-20261007-234034`，**600 秒**。

### 41.1 判决：不是死锁，客机一直在跑

| 线程 | 心跳 | **停在 82465EF8** | **栈签名数** | **不同 lr 数** |
|---|---:|---:|---:|---:|
| F8000014 主 | 508 | 504 | 5 | 5 |
| F8000374 | 506 | 506 | **1** | **1** |
| F80003FC | 501 | 500 | 2 | 2 |
| **F80003E4** | 504 | **0** | **272** | **79** |

`F80003E4` **600 秒里一次都没有停在等待点上**，换了 272 种栈签名、79 个不同的 lr。
⇒ **客机没有死锁**；之前的"全面停摆"确实是监视面太小造成的误判（第 40 节已订正）。

但它也**没有到达图形启动**：`sub_829FD808` / `829FD1D8` / `829EE7B8` / `82DCEC28`
在 600 秒末仍全部为 **0**。

### 41.2 ★热点：41% 的采样落在同一个函数

`F80003E4` 的 lr 分布：

```
824E6E94  × 207 / 504  = 41%     ← 压倒性热点
82410698  ×  32
82CFC6A4  ×  25
82C01E0C  ×  20
```

`0x824E6E94` 经注册表解析为 `sub_824E6E48` 的一个基本块入口，
函数体在 `pinyon_shift_recomp.*.cpp:2420`：

```c
u32 sub_824E6E48(void* heap /*r3*/, u32 index /*r4*/) {
    u32 g = (index >> 12) & 0xF;         // rlwinm r11,r4,20,28,31
    g *= 28;                             // mulli r11,r11,28   —— 28 字节的组
    u32* group = heap + g;
    u32 lock = *group + 256;             // addi r31,r11,256
    __imp__RtlEnterCriticalSection(lock); // ★ 每次调用都进临界区
    u32 base = *(u32*)(((index >> 8) & 0xF0) + heap);   // lwzx
    u32 ent  = base + (index & 0xFFF) * 12;             // mulli 12
    u32 out  = *(u32*)(ent + 8);                        // lwz r31,8(r11)
    __imp__RtlLeaveCriticalSection(lock); // 立刻退出
    return out;
}
```

**这是一个页表 / 堆分配器的查找，每次调用都要抢一把临界区。**
41% 的采样落在 `loc_824E6E94`（`RtlLeaveCriticalSection` 之后那个基本块入口）。

### 41.3 ★领先假设：持锁阻塞等待

两个 parked 线程的栈**完全相同**：

```
sub_82A7D410 → sub_82C07068 → sub_82A7C890 → sub_82C07068 → sub_82C010A0
                                                           → NtWait(∞)
```

它们各等一个不同的事件（`F8000370` / `F80003F8`），
而主线程等 `Semaphore F80003C4`。

**教科书式的死锁形状**：
某个线程**持有分配器那把临界区**，然后去做一个**无限等待**
（等信号量/事件），于是所有再碰这个分配器组的线程
（包括 `F80003E4`）永远卡在 `RtlEnterCriticalSection`。

这同时解释了三个现象：
1. 主线程等一个**从未被释放**的信号量（全轮 282 ALLOC / **0 RELEASE**）
2. 两个工作线程的栈**一模一样**且一次没动
3. 第四个线程 41% 的时间在**抢一把永远拿不到的锁**

### 41.4 下一步（决定性）

**读 `sub_82C07068` 与 `sub_82C010A0` 的源码**，看它们在进入
`NtWaitForSingleObjectEx` **之前**是否调用了 `RtlEnterCriticalSection`
（或任何别的锁）。

- 若**是** ⇒ 确认"持锁阻塞"，修法是在等待前释放锁（这是客机原版的行为，
  说明是**我们移植时改变了锁语义**，比如 `RtlEnterCriticalSection`
  在某条路径上不是可重入/可释放的）
- 若**否** ⇒ 锁由更上层持有，需要往 `sub_82A7D410` / `sub_82A7C890` 再往上追

配套探针：给 `__imp__RtlEnterCriticalSection` 加一个**计数 + 归属线程**
记录，输出"哪把锁被哪个线程持有了多久、谁在等它"，带阳性对照。

---

## 42. 决定性判决：客机从不释放信号量（rel55 假阴性 → rel56 真判决）

### 42.1 ★先记一次假阴性：`REXKRNL_TRACE` 被日志等级过滤

`rel55` 在 `XSemaphore::ReleaseSemaphore` 与 `XEvent::Set` 里各加一条
`REXKRNL_TRACE`，跑出来 **0 次 / 0 次**，看起来正好回答了那个岔口。

阳性对照救下了它：

```
[ReleaseSemaphore] handle=   在 ELF 里: x1
[XEvent::Set] handle=        在 ELF 里: x1
[NtResumeThread]             在 ELF 里: x3     ← 同为 REXKRNL_TRACE
[NtResumeThread]  在日志里:   x0                ← 一次都没出现
```

**`REXKRNL_TRACE` 被这个构建的日志等级过滤掉。**日志里只有 `[debug]` /
`[warning]` / `[error]`。探针字符串确实在 ELF 里，`nm`/`strings` 都查得到 ——
**任何"探针装上了吗"的检查都会通过。**

改成 `REXKRNL_DEBUG`（有确凿证据能进日志：`XAM task (82A7A280) scheduled
asynchronously` 就是它打的），并把这条写进源码注释。

> 本项目已验证的输出通道清单：
> 自己 `Write()` 的 fd ✅ / `REXKRNL_DEBUG|WARNING|ERROR` ✅ /
> **`REXKRNL_TRACE` ❌ 被过滤** / 预编译对象里的埋点 ❌ **根本不重编译**
> （除非该 TU 在 `link-trace.sh` 的 REBUILD 清单里）。

### 42.2 ★真判决（rel56）

| 埋点 | 次数 |
|---|---:|
| **`XEvent::Set`** | **604** |
| **`ReleaseSemaphore`** | **0** |

`XSemaphore::ReleaseSemaphore` 是**三条释放路径唯一的汇合点**：

| 路径 | 位置 |
|---|---|
| `KeReleaseSemaphore` | `xboxkrnl_threading.cpp:851` |
| `NtReleaseSemaphore` | `xboxkrnl_threading.cpp:934` |
| 内部（对象销毁时） | `kernel_state.cpp:1118` |

**⇒ 客机大量置位事件，却一次都不释放任何信号量。这排除了"客机调了但我们吞了"。**
问题完全落在客机侧：有一条本该释放信号量的代码路径，永远没被执行到。

（为此把 `xsemaphore.cpp` / `xevent.cpp` 加进了 `link-trace.sh` 的 REBUILD 清单
并从预编译归档排除 —— 这两个 TU 原本用的是预编译 `.o`，改源码等于白改。）

### 42.3 ★句柄是每轮重新分配的，跨轮不可比

本轮日志里 `F80003C4` 出现 **0 次** —— 那是 watch54 那一轮的句柄。
句柄按进程内顺序分配，**换一轮数字就变**。
差点拿上一轮的 `F80003C4` 去查这一轮，从而得出"这个信号量根本没被创建"的假结论。

⇒ **凡是要跨轮比对句柄，先在同一轮里重新解析；引用句柄必须带轮次标签。**

### 42.4 顺带澄清：12 个 Thread 句柄 vs 7 次 Create —— 不是 bug

句柄表分配 12 个 Thread，而 `XT Create` 只有 7 次。差的 5 个是
**`XHostThread`**（ReXGlue 自己的宿主工作线程），它们继承 `XThread`、
构造时分配句柄，但走自己的 `host_fn`，**不经过 `XThread::Create()`**：

| 位置 | 用途 |
|---|---|
| `kernel_state.cpp:774` | dispatch 线程 |
| `audio_system.cpp:88` | 音频 worker |
| `xma_decoder.cpp:129` | XMA 解码 worker |
| `graphics_system.cpp:152` | vsync worker |
| `command_processor.cpp:141` | 命令处理器 worker |

7 + 5 = 12，**完全对上**。「5 个客机线程没被创建」的假设作废。

### 42.5 顺带发现的两个移植层桩

```c
// rexglue/src/kernel/xam/xam_task.cpp
u32 XamTaskSchedule_entry(...) {
  *handle_ptr = 12345;                 // ★ 硬编码假句柄
  ...  thread->Create(); ...
}
u32 XamTaskShouldExit_entry(u32 r3) { return 0; }        // ★ 恒 0 = 永不退出
u32 XamTaskCloseHandle_entry(u32 handle) { return X_STATUS_SUCCESS; }  // ★ 恒成功
```

已加注释记录其影响；**未修** —— 缺客机设置退出标志的 API，改返回值是猜。

### 42.6 原始 PPC 里那个自旋是真的

`sub_82C010A0` 里持锁后的一条自旋，**重编译生成的注释里带着原始指令**：

```c
23397	// lbz r11,-11(r10)      读标志字节
23401	// beq 0x82c01114       标志为 0 就跳过
23404	// b  0x82c01110        否则跳到
23405	goto loc_82C01110;    // b 0x82c01110（自己）
```

**⇒ 原始 PowerPC 里确实是无条件自分支，不是重编译器的错。**
（顺带结论：重编译产物每一行都带原始指令注释，怀疑翻译失真时**不必开 Ghidra**，
直接读注释即可；Ghidra 的独特价值在 xref，不在反编译。）

### 42.7 现状

| | |
|---|---|
| 主线程卡在全局构造表某项，`r4=-1` 无限等一个 Semaphore | ✅ 已闭合 |
| 该信号量全轮 0 次释放（**汇合点级别**确认） | ✅ |
| 客机会 Set 事件 604 次，却从不释放信号量 | ✅ 本节新增 |
| 临界区零竞争、7 个客机线程正常执行、drainer 已启动 | ✅ |
| `sub_82A74820`（生产者）entries=0、零调用点、非线程入口 | ✅ |
| **图形启动 `sub_829FD808` 从未到达** | ❌ 未解决 |

**下一刀**：找 `sub_82A74820` 的调用者 —— 现在已知"客机从不释放信号量"，
需要一个能解释"为什么没人走到那里"的机制。

---

## 43. ★★★ 根因闭合：静态初始化器永远走不到（映像 dump 一击命中）

### 43.1 拿到明文映像

`xex_module.cpp` 里 `ReadImage()` 之后映像已解密解压在
`memory()->TranslateVirtual(base_address_)`，`ReadPEHeaders()` 还验证过 MZ。
加了编译期门控的 dump（`FH1_DUMP_IMAGE`，路径按基址命名，避免 facade 互相覆盖）：

```
FH1_DUMP_IMAGE wrote 23199744 of 23199744 bytes from 2181038080 to sdmc:/fh1_image_82000000.bin (MZ=4D5A)
FH1_DUMP_IMAGE wrote  2818048 of  2818048 bytes from 2281701376 to sdmc:/fh1_image_88000000.bin (MZ=4D5A)
```

23,199,744 B = `0x1620000` = `REX_IMAGE_SIZE`，**精确相等**。
**不需要解密 XEX2 —— 明文就在内存里。**

### 43.2 顺手解掉了卡很久的 PE 段表

**XEX2 的 PE 头是小端的**（`F201` LE = `0x01F2` = IMAGE_FILE_MACHINE_POWERPC，
`0B01` LE = `0x010B` = PE32）。我先前按大端读，得到 3584 个段之类的垃圾。

14 个段：`.rdata` 0x600 / `.pdata` 0x366E00 / **`.text` 0x3E0000**（正好
`REX_CODE_BASE` − `REX_IMAGE_BASE`）/ `.data` 0x11F0000 → **客机 0x831F0000** /
`.edata` 0x1520000 / `.reloc` 0x1540200 …

### 43.3 ★表在哪：`sub_82A74820` 被静态注册了 11 次

全映像按 **PPC 大端**搜 4 字节地址字面量：

```
832A0A80  00000000
832A0A84  83296884
832A0A8C  FFFFFFFF
832A0A98  00100000
832A0A9C  00020000
832A0AA0  00010000
832A0AB0  82A737B8   <== sub_82A737B8   ← 表头
832A0AB4  82A74820   <== sub_82A74820
832A0AB8  82A74820   <== ... 连续 11 次，0xAB4..0xADC
832A0AD8  831EDE4C                      ← 一条数据指针，非代码
832A0AE0  82A78788 / 82A75A28 / 82A77648 / 82A781F8 / ...  ← 后面接着第二张 0x82A7xxxx 表
```

表在 `.data`（偏移 0xB0AB4 < RawSize 0xEF000，**文件里有，不是零填充**）。

### 43.4 ★xref：表基址 0x832A0AB0 全映像只有 2 个引用，都在 .rdata

```
8234E4BC  832A0AB0   <<< 指向构造表
8234E4D0  8234E4D4   （自指针）
8234E4D4  8234E4E0
8234E4D8  822DF538
8234E4E0  832A0AB0   <<< 第二条
8234E4E4  00000001
8234E4EC  FFFFFFFF
8234E508  832A0AF8   ← 指向第二张表
```

每条 36 字节、带自指针与大小字段、指针指向构造表 —— **C++ 静态初始化注册表的形状**。

### 43.5 ★★完整的因果链

```
客机静态初始化表 0x831F0010（46,568 项）
        │
        └─ sub_82A7C738  逐条执行（循环体里的间接调用 = `b 0x82A7c7f0` 等）
              └─ sub_8255AE80  ← 第 N 项
                    ├─ 四次资源初始化调用
                    └─ NtWaitForSingleObjectEx(*(u32*)0x832E6404 = Semaphore, INFINITE)
                              │
                              └─ 永不返回 ⇒ 第 N+1 项及之后全部不执行
                                    │
                                    └─ 其中包括被注册了 11 次的 sub_82A74820
```

**`sub_82A74820` 是一个静态初始化器：注册存在，但执行永远到不了。**

### 43.6 ★★最重要的教训：我的运行时探针给的是假阴性

| | |
|---|---|
| CODE-EXACT（不淘汰、单调累加、仪器已验证活） | `sub_82A74820` **0 命中** |
| 磁盘上的权威映像 | `sub_82A74820` **11 处引用** |

**⇒ 同一个事实，一个探针说"不存在"，权威数据说"存在 11 次"。**
门限没问题（`kGuestCodeLo/Hi = 0x80000000..0x8C000000`，地址在内），
数据在扫描区间内（0x82000000–0x86000000）且文件里有。
**那就是探针没扫到 —— 而我当时正准备把"0 命中"写成结论。**

**静态扫描对"由初始化表驱动的间接调用"是结构性盲区**：
源码里没有 `bl`、数据表里是指针字面量、而运行时探针又可能扫漏。
**要回答这类问题，最短路径是拿到映像直接扫，而不是叠第五个运行时探针。**

### 43.7 下一步

**在知道"谁本该释放那个信号量"之前不动手。**
盲改等待条件会把一个确定的死等换成未定义行为。

1. 读 `sub_8255AE80` 前面四次初始化调用（`sub_82C01E88` / `sub_82D6AE08` /
   `sub_82C00F80` / `sub_82C01038`），判定那个 Semaphore 属于哪个子系统
2. 若它属于作业队列，则释放者就是被卡住的 `sub_82A74820` ⇒ 循环依赖成立，
   要解的是"为什么第 N 项必须等一个第 N+k 项才会释放的东西"
3. 交叉验证：第 N 项在 46,568 项表里的下标 + `0x832A0AB0` 那张表在注册数组里的
   记录下标，看两者是否有可解释的先后关系

---

## 44. ★★第 43 节作废：静态初始化器不是原因

第 43 节断言「`sub_82A74820` 是静态初始化器，挂在 46,568 项构造表的第 N 项上，
执行永远到不了」。**这个断言错了。**

用**已验证**的 `DELTA = 0x82000000` 去查那张表：

```
walk table 0x831F0010..0x8321D7B0 : 46,568 words, 10,074 non-zero
   8255AE80  at NONE
 82A7C738  at NONE
   82A74820  at NONE
```

三个目标**一个都不在那张表里**。而 `sub_82A74820` 的注册表在 guest
`0x832968B4`，位于那张表上界（`0x8321D7B0`）**之上**，是完全独立的另一张表。

⇒ 第 43 节的整条因果链作废。

## 45. 基址终于校准对了（此前所有地址结论都建立在这个错误上）

我先后用了两个基址：

| 基址 | 来源 | 结果 |
|---|---|---|
| `0x81BE0000` | **假设**「那段反汇编看起来像 PPC」 | 偏了 128 KB |
| **`0x82000000`** | **硬地标** | 正确 |

地标取 `sub_823E0000` 的首指令 `lwz r11,4(r3)`（编码 `0x81630004`）——
该词在映像中出现 50 次，**第一次出现在文件 `0x03E0000`**，
`0x823E0000 − 0x03E0000 = 0x8200000`，位置精确吻合。

**⇒ 映射就是 `guest = 文件偏移 + ImageBase`，线性，一点都不绕。
我早就在 PE 头里读到过 `ImageBase = 0x82000000`，却从没试过这个最自然的映射。**

## 46. 真正阻塞点的完整链条

```
sub_82A7C738  遍历构造表 → bctrl
    └─ 某一项 → sub_8255AE80
         ├─ ① sub_82C01E88(r3=0x832E6450, r4=0x8201D564)
         ├─ ② sub_82D6AE08(r3, 1)
         ├─ ③ sub_82C00F80(r3, 0x40000)      ← 只写 *(r3+8)
         ├─ ④ sub_82C01038(r3, 0x8255AE10, 0)  ← ★ 第四个参数是函数指针
         │      └─ mr r5, r11                 ← r11 = 0x8255AE10
         │      └─ bl sub_82A72890            ← 线程创建
         └─ ⑤ NtWait(*(u32*)0x832E6404, INFINITE)   ← 永远不返回
```

而 `sub_8255AE10`（线程入口，`r133.cpp:3659`）：

```c
lis  r11, -31954;         // 0x832E0000
li   r4, 1;
addi r3, r11, 25604;      // 0x832E6404  ← 被等的槽位
bl   sub_82C00E50;        // ★ 建信号量
```

**⇒ 这是「起一个异步任务，然后等它」的模式。
我此前把第 ④ 步当成普通的数据参数，完全错了 —— 它传的是函数指针。**

## 47. 还有三个平级函数碰同一个槽位

`0x832E6404` 在 **4 个不同 TU** 里被物化：

| TU | 行 | 角色 |
|---|---:|---|
| `r186.cpp` | 4019 → 4065 | `sub_8255AE80` —— 等待者 |
| `r133.cpp` | 3661 → 3665 | `sub_8255AE10` —— 创建者 |
| `r160.cpp` | 40656 → 40691 | `sub_8315E3A0` ← 未知 |
| `r176.cpp` | 43130 → 43147 | `sub_831DAD80` ← 未知 |

**⇒ 写入者不在等待者的调用链上，在这三个平级函数里。**
栈回溯对回答「谁在等」很好，对「谁在写」完全无能为力。

## 48. 本次调查的权威现状已单独成文

**`docs/INVESTIGATION-STATUS.md`** —— 12 条已确立事实、12 条已证伪结论、
工具链清单、下一步。**读那份，不要读本文第 32–43 节的中间结论。**

---

## 49. ★★★ 阻塞链完全闭合

### 49.1 主线程（停车处）

```c
void sub_8255AE80(void) {                     // 主线程
    sub_82C01E88(r3=0x832E6450, r4=0x8201D564);
    sub_82D6AE08(r3, 1);
    sub_82C00F80(r3, 0x40000);               // 只写 *(r3+8)
    sub_82C01038(r3=0x832E6450, r4=0x8255AE10, r5=0);
        //   ↑ r4 是【函数指针】，不是数据
        //     sub_82C01038:  mr r5, r11 ; bl sub_82A72890   ← 起线程
    NtWaitForSingleObjectEx(*(u32*)0x832E6404, INFINITE);   // ★ 永不返回
}
```

### 49.2 被起的那个线程

```c
void sub_8255AE10(void) {                     // 线程入口，唯一职责就是释放信号量
    r3 = 712;
    sub_8240AC00(r3);                         // 惰性初始化分配器
    if (r3) sub_824839E8();
    *(u32*)0x832E0F04 = r3;
    sub_824843E8();
    r3 = *(u32*)0x832E0F04;
    sub_823ED888(r3);
    ...
    sub_82C00E50(0x832E6404, 1);              // ← 从未到达
}

void sub_82C00E50(u32 slot, u32 one) {
    r3 = *(u32*)slot;                        // 取出句柄 F80003C4
    sub_82474F98(r3, one, &prev);
}

void sub_82474F98(handle, count, prev) {
    __imp__NtReleaseSemaphore(ctx, base);     // ★ 本该在这里释放 ★
    if (r3 < 0) { sub_82A72E80(); return 0; }
    return 1;
}
```

**⇒ 这是「起一个异步任务然后等它」的标准写法。我此前把第 ④ 步的参数
当成普通数据指针，完全错了 —— 它是线程入口地址。**

### 49.3 三条独立证据：「释放」从未发生

| 探针 | 计数 |
|---|---:|
| `sub_82A72890`（起线程） | 1 – 4 |
| `sub_8255AE10`（线程入口） | 0 – 2 |
| `sub_82C00E50`（取句柄） | **0** |
| `sub_82474F98`（NtReleaseSemaphore） | **0** |
| `sub_82A72E80`（释放失败路径） | **0** |
| ReXGlue 侧 `ReleaseSemaphore` 埋点 | **0（全部 23 轮）** |

**⇒ 线程起来了、入口进去了，但每次都在走到释放那一步之前停住。**

## 50. ★「竞态」假设被我自己的数据推翻

23 轮的 `fn_watch_total` 有 **14 个不同取值**（1 – 671,586），
`ThreadsExecuted` 也在 0–7 之间变化。我据此宣布「这是竞态」。

**下一次检查就推翻了它**：`ReleaseSemaphore` 埋点在**全部 23 轮**都是 **0** ——
包括那 11 轮跑到 671,580 的。

**⇒ 阻塞本身是确定性的：客机最终一定停在 `NtWait(Semaphore F80003C4, INFINITE)`，
而那个信号量在任何一轮里都没有被释放过。**
**那 14 个取值是噪声，不是机制** —— 变的只是到达阻塞点之前做了多少别的工作。

⇒ 又一次「把观测的散布当成机制」。第 14 次自我推翻。

## 51. 当前唯一未解：线程入口停在哪一步

`fnw56` 把两个候选停点也加了探针，但三个相关行全部是 0：

```
sub_8255AE10  entries=0~2
sub_824843E8  entries=0     ← 候选停点 1
sub_823ED888  entries=0     ← 候选停点 2
sub_82C00E50  entries=0
```

条目本身太少，分不出来。**需要更细的探针**：`sub_8255AE10` 只有约 40 行，
且它的 `dispatch_address` 已经暴露了每个基本块入口
（`0x8255AE28 / 34 / 3C / 48 / 50 / 58 / 68`）——
**下一次运行直接读该线程的 dispatch_address 就能定位它停在哪个 `loc_`。**

---

## 52. ★★★ 根因确定：`sub_8240AC00(712)` 返回 NULL

### 52.1 线程入口全文（此前只读到第 26 行就下了结论 —— 又一次）

```c
void sub_8255AE10(void) {                  // 线程入口
    r3 = 712;
    sub_8240AC00(r3);                      // ①  惰性初始化
    if (r3) sub_824839E8();                // ②  仅成功时才走
    *(u32*)0x832E0F04 = r3;
    sub_824843E8();                        // ③
    r3 = *(u32*)0x832E0F04;
    sub_823ED888(r3);                      // ④
    sub_824866F0();                        // ⑤  ← 此前完全漏掉这一步
    sub_82C00E50(0x832E6404, 1);           // ⑥  释放信号量
    return 0;
}
```

**全程无条件直落，没有任何分支能跳过 ⑥。**

### 52.2 由此得出的结论

`fnw56` 实测：`sub_824843E8`=0、`sub_823ED888`=0、`sub_82C00E50`=0。
既然没有分支能跳过它们，**三者全为 0 只说明线程停在前两步之内**：

```
sub_8240AC00(712)     ← 停在这里
    ↓
sub_824839E8()        ← 条件调用，从未出现 ⇒ r3 == 0
    ↓
（拿一个 NULL 对象继续走，永不释放信号量）
```

**★ 根因：`sub_8240AC00(712)` 返回 NULL —— 那次惰性初始化失败了。**

### 52.3 完整因果链（到「为什么不出帧」为止）

```
sub_8240AC00(712) 返回 NULL
    ↓  线程 sub_8255AE10 拿到 null 对象
    ↓  sub_82C00E50(0x832E6404,1) 仍会执行但读到的句柄无效/永不释放
    ↓  主线程 NtWait(Semaphore F80003C4, INFINITE) 永久阻塞
    ↓  初始化链断在该线程上
    ↓  sub_829FD808 图形启动 = 0  →  不出帧
```

### 52.4 顺带排除：守卫不是元凶

第 50 节我一度把 `sub_8240A7E8`（先置标志、后干活）当成根因。**错。**
`sub_82CC6478` 读完是：

```c
void sub_82CC6478(void* base) {
    r29 = r3; r30 = r3;
    for (r31 = 34; r31 >= 0; r31--) {      // 35 次
        sub_82CC6250(r30);                  // 纯内存写
        r30 += 244;                         // 35 × 244 = 8,540
    }
    for (r31 = 4; ...) { sub_82CBB520(r30, r31); ... }
}
```

**纯内存循环，不阻塞，且它确实跑完了（entries=1）。**
「先置标志后干活」的双重检查在此处是**正确**的 —— 因为工作不阻塞。

⇒ 第 15 次自我推翻。

### 52.5 剩余的最后一层

**查 `sub_8240AC00(712)` 为什么返回 0。**
它是 `cycle[0] lazy-init wrapper`，整轮被调用 **11,507 次**却没一次成功交出对象。

注意：它与主线程走的可能是**不同参数**（主线程调用的是别的 size），
所以「11,507 次里主线程的那些成功了、只有 size=712 失败」是可能的 ——
这需要把 712 这个特例单独查，而不是笼统地说"惰性初始化坏了"。

---

## 53. 2026-10-17 夜：三条仪器缺陷 + 因果链收敛到唯一候选

这一夜没有推进"客机为什么不出帧"，而是**先拆掉了三样一直在骗人的仪器**，
再把因果链从五个候选压到一个。

### 53.1 仪器缺陷一：计数表的重名行 = 永远为 0 的假测量

`fh1_pc_sample()`（`fh1_switch_main_extdata.cpp:750`）线性扫 `kFnWatch[]`，
`strcmp` 命中即 `break`。所以**一个名字出现两次 = 一个活计数器 + 一个永远为 0 的行**：

```
  sub_8240AC00   entries=11507   cycle[0] lazy-init wrapper          <- 活行（idx 14）
  sub_8240AC00   entries=0       fnw54 F80003E4: lazy-init wrapper   <- 死行（idx 71）
```

死行打印出来**和真实测量一模一样**。共 3 行中招：`sub_82C06AD8`、`sub_82CFCED0`、
`sub_8240AC00` —— 全是 fnw54 那批追加的。

**为什么门禁没抓到**：`fnwatch-name-check.py` 只校验名字是否存在于符号表，
而这 3 个名字**全都是真实符号**。"键存在"和"键唯一"是两个正交性质。

**已修**：三行合并为一行（注释保留在原处）；`fnwatch-name-check.py` 新增
重名检测与行宽检测（发射器 `snprintf` 放不下就**跳过整行**，跳过的行同样无法与 0 区分）。
新检查用**注入一个重名行**做过阳性对照，确认会 `exit 1`。

### 53.2 仪器缺陷二：读取器静默截断，却照常报行数

`calls.py` 有 2000 行上限，命中后 append 一行截断标记就 `break`，
然后头行用 `body[-1]` 报长度。于是：

```
### sub_824843E8   (default/pinyon_shift_recomp.72.cpp L1146..3147, 2001 lines)
```

真实长度是 **L1146..7502，6357 行**。而第 50 节"该子树没有阻塞原语"的结论，
就是在这个 2001 行的视图上得出的 —— **真正的答案在 L7299，在上限之外，
从未被任何一次扫描看到过。**

**已修**：上限提到 200000；截断标记写进**头行**（`*** TRUNCATED ***`），
使截断读与完整读在第一眼就无法混淆；`rdf.py` 默认 span 由 400 改为**无上限**。

### 53.3 仪器缺陷三：搜索工具静默跳过 gitignore 目录

在 `eden-test/runs/<tag>/` 上用 grep 工具搜 `FN-WATCH` / `entries=` / `watch`（忽略大小写），
**三次全部返回 "No matches found"**，而 `fh1_call_census.log` 有 1.8 MB、
明确包含 41 个 `FN-WATCH` 报告块。改用 `Select-String -LiteralPath` 立刻命中。

被排除的是**目录**（`.local/`、`eden-test/runs/`、`out/` 都在 gitignore 里），
所以"目录里没有文本"和"工具根本没进去"在输出上完全一样。
子 Agent 独立撞上同一件事（搜 `.local/` 返回零）。

**纪律**：任何"搜不到"、而你确信目标存在时，**换一个读取器复核**（一条
`Select-String` 或 Python `open` 就够），再把零结果当结论。

### 53.4 客机不确定性：同代码同时长，工作量差 1400 倍

fnw55 与 fnw56 两轮：

| | fnw55 | fnw56 |
|---|---|---|
| tracked 文件改动 | 无 | 无 |
| NRO | 同一个 | 同一个 |
| MARK 序列 | 逐项相同 | 逐项相同 |
| 存活 | ~44 s | ~41 s |
| `fn_watch_total` | **671,586** | **467** |

⇒ **fnw56 里的"下游全是 0"不是客机走不过去，是那一轮根本没走到。**
拿它当判决，等于用一次抽样失败去否定一条已读到源码的链条。

**已修（部分）**：FN-WATCH 报告块此前**完全没有时间戳**，连"这块是第几秒"都问不出来。
现在带 `beat=` 与 `armGetSystemTick` 毫秒。跨轮比较仍需**跑 N 轮看分布**，
这一条尚未执行。

### 53.5 因果链：五个候选压到一个

线程入口 `sub_8255AE10`（`recomp.133.cpp:3593`，已逐字复读）全程无条件直落：

```
r3 = 712
sub_8240AC00(r3)            -> 返回 0x832DF010（非零）
if (r3) sub_824839E8(r3)
*(u32*)0x832DF024 = r3
sub_824843E8()              <- 唯一剩余候选
sub_823ED888(0x832DF024)
sub_824866F0()
sub_82C00E50(0x832E6404, 1) -> 从未到达
```

| # | 调用 | 行数 | 回边 | 结论 |
|---|---|---|---|---|
| 1 | `sub_8240AC00` 子树 | — | 全有界 | **排除**：整棵子树零阻塞原语，仅临界区（实测 `blocked=0`），所有回边是 CTR 计数或链表遍历 |
| 2 | `sub_824839E8` | 335 | 3 | **排除**：三个回边全部落到直接返回的块上，终止已证明 |
| 3 | `sub_824843E8` | **6357** | 4 | **★唯一候选**：BE4 标志轮询 |
| 4 | `sub_823ED888` | 2382 | 2 | CAS 重试，bswap 自洽，一次成功；但 `REX_RAW_ADDR` 定义未读到，未完全排除 |
| 5 | `sub_824866F0` | 427 | **0** | **排除**：结构上不可能自旋 |

⚠️ 第 5 项 `sub_824866F0` **在 fnw56 的注释里被漏掉了**，也从未进过 kFnWatch。
"线程入口之后全是 0"这句话当时少看了一个调用点。

#### BE4：候选 3 的原文（`recomp.72.cpp:7293..7330`，逐字核对）

```
lis r31,-31966            -> 0x83220000
lis r30,-31966            -> 0x83220000
b    loc_824865DC
loc_824865B8:                             <- 回边目标
  lwz r3,608(r27)
  lwz r11,0(r3)
  lwz r11,44(r11)
  mtctr r11
  bctrl                   -> REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)
  li r3,1
  bl  sub_82A6D810
loc_824865DC:
  stb   r24,-2043(r31)     -> 0x8321F805
  lbz   r11,-2044(r30)     -> 0x8321F804   <- 唯一判据
  cmplwi r11,0
  beq   0x824865B8         <- 标志为 0 时跳回
```

**纯标志轮询**：无计数器、无 CTR、无退避，且循环体内没有任何东西写这个字节。

全树唯一写 `0x8321F804` 的是 `sub_824A2D88`（`recomp.103.cpp:1850/1857`，逐字核对）：

```c
if (r4 == 14) { *(u8*)0x8321F804 = 1; return; }   // 唯一能让轮询退出的写法
*(u8*)0x8321F804 = 0;  return sub_8249DB50(...);  // 其余一律写 0
```

而 `sub_824A2D88` 在整棵生成树里**只有它自己的 `DEFINE_REX_FUNC` 一处文本引用，
零个 `bl` 调用点** —— 只能经 `REX_CALL_INDIRECT_FUNC` / 虚表派发到达。
若那个虚表槽在残缺映像里没被填上，标志就保留 XEX 数据段的初值，
线程在**纯用户态**死转，一次系统调用都不发 —— 与"线程入口之后全 0"完全吻合。

### 53.6 已下的探针与四路判别式

新增 `fh1_spinflag_report()`：每个心跳直读 `0x8321F804`，
三态区分 `UNMAPPED` / `0` / 非 0（**UNMAPPED 绝不折叠成 0**），
并附 `0x8321F800` 起的 16 字节邻域窗口作阳性对照。

kFnWatch 新增 4 行（表长 81 → **86**，门禁 PASS）：

| 观测 | 判决 |
|---|---|
| `sub_8255AE10 == 0` | 线程体没跑，**或本轮退化** —— 先看时间序列 |
| `sub_824843E8 == 0` | 惰性初始化之后、BE4 之前就停了，往前找 |
| `sub_824843E8 > 0`、`sub_82A6D810 ≫`、`sub_824A2D88 == 0`、标志 `= 0` | **★停在 BE4 自旋**（`sub_82A6D810` 就是迭代计数器） |
| `sub_824A2D88 > 0` | 唯一的清零者跑过了，BE4 不是挂点，换方向 |

判决脚本：`eden-test/_scratch/fnw57-read.py`。
它把**"行缺失"与"0"分开打印**，并对修复前的旧日志如实报告
"N blocks have NO time axis"（在 fnw55 上已验证）。

---

## 54. fnw57 三轮实测：BE4 排除，「停在 sub_824843E8 内部」也站不住

### 54.1 三轮一致，且本构建可复现

`fnw57-01/02/03`，同一个 NRO，串行跑（共用一张 SD 卡，不能并行）：

| 轮次 | 报告块 | 带时间轴的块 | `fn_watch_total` |
|---|---|---|---|
| fnw57-01 | 53 | 53 | 671,590 |
| fnw57-02 | 53 | 53 | 671,590 |
| fnw57-03 | 54 | 54 | 671,590 |

**逐位一致。** 这修正了 53.4 节的观感：1400 倍的方差是**那一次**的退化，
不是本构建的常态。**三轮一致仍不等于「不是偶然」，但它把「本构建稳定」这件事坐实了。**

### 54.2 BE4 排除（假设被数据否掉）

| 观测 | 值 | 含义 |
|---|---|---|
| `SPINFLAG 8321F804` | **1** | `beq` 在值为 **0** 时跳回 ⇒ 值为 1 ⇒ **轮询直接落下** |
| `sub_82A6D810`（循环体内唯一的 `bl`） | **0** | 循环体一次都没进 |
| `sub_824A2D88`（唯一写标志者） | 0 | 没被间接派发到 |

邻域窗口（每拍都打，作阳性对照）也稳定：
`8321F800: 01 01 01 00 82 00 6A C4 41 20 00 00 41 A0 00 00` —— 不是全零，地址是映射且有内容。

⇒ **第 53.5 节那个「唯一候选」被否掉。** 好消息是它被否得**很干净**：
标志直接读出来，不需要任何间接推理。

### 54.3 一处自我更正：`sub_824839E8` 不是 0

53.5 节的表里它标着 0（那是 fnw56）。fnw57 三轮实测：**`sub_824839E8` = 2**。

所以两次入口都完整走了：

```
sub_8255AE10 = 2
  -> sub_8240AC00   (返回非零)
  -> sub_824839E8   = 2   ← 清理路径确实跑了
  -> sub_824843E8   = 2   ← 进得去
  -> sub_823ED888   = 0   ← 没出来
```

### 54.4 ★ 反过来暴露的仪器缺口：那 349 条线程记录里没有它

全日志 **349 条**线程行（`dump_thread_states`），13 个不同 `lr`：

```
82465EF8 x200   82A74744 x47   82A7A388 x46   82CBCC60 x45
82CBB560 x2     82A7C7F0 x2    825C0078 x1    82C602F4 x1
82A7CF38 x1     82A7A8BC x1    8249722C x1    82CFC6B4 x1   82A73790 x1
```

**没有一条 `lr` 落在 `0x8248xxxx`**，即 `sub_824843E8` 的函数体范围
（`0x824843E8 .. 0x824866E0`）里，**一次都没有**。

而 `sub_824843E8` 进入 2 次、`sub_823ED888` = 0，证明它**没有返回**。

> ⇒ **跑 `sub_8255AE10` 的那个线程，不在 `KernelState::SnapshotThreads`
> 返回的 7 个线程里。** 它停在哪台 PC，用现有仪器**读不出来**。

这不是推测，是两条独立事实的交：函数没返回（计数器）+ 没有线程的 lr 在其范围内（349 条转储）。
枚举器漏了它，这是**已证明的仪器缺口**，不是待查项。

另外：`sub_82465EC0` = 4，正好对应停在 `lr=82465EF8` 的 4 个线程
（分别等 `F80003F8 / F8000404 / F8000370 / F80003C4`，其中 `F80003C4`
是主线程等的那一个）。而 `sub_824843E8` **没有** `bl 0x82465ec0`
（在 `recomp.72.cpp` 里搜过，零命中），所以它到那 4 个等待线程**没有直接关系**。

### 54.5 三条新教训

1. **「候选 N 唯一」这种结论，会在下一个 N 轮里变成「候选 N 全排除」。**
   本节把 53.5 的唯一候选否掉了，而它当时是**有硬判据支撑**的（BE4 原文 + 唯一写者）。
   这不是判据不够硬，是**判据只能证明「那条路不通」，不能证明「别的路也不通」**。
2. **两份独立事实相交 > 一份强证据。** 54.4 里真正定位仪器缺口的不是任何一行转储，
   而是「计数器说没返回」×「349 条 lr 没有一条在范围内」。
3. **阴性也要用直接读值来判。** BE4 是靠**直接读那个字节**排除的，
   不是靠推理 —— 这是本项目第一次用「直读判据字节」结束一个候选。

### 54.6 下一刀（已收敛到一个具体动作）

**把跑 `sub_8255AE10` 的线程纳入枚举**。它是 `sub_82A72890`（=4 次线程创建）
产生的线程之一，而 `start_address` 是经函数分发器解析的。
`dump_thread_states` 目前的输出只有 7 个线程，且全部 `disp=00000000`。

要查的三件事，按顺序：

1. `SnapshotThreads` 的遍历是否只走某一种线程对象（`XHostThread` vs 客机线程）；
2. `sub_8255AE10` 对应的线程句柄是多少（`fh1_handle_census.log` 里应有分配记录），
   它是否**根本没被分配句柄**；
3. 若确实被分配了，那就是枚举顺序/快照时机的问题，改成按 `start_address`
   == `0x8255AE10` 反查。

**在能读到这个线程的 PC 之前，不要再对 `sub_824843E8` 内部的 492 个被调函数
下任何结论** —— 那正是 53.2 节踩过的坑（对着 31% 的函数体视图推理）。

---

## 55. 定位到等待句柄，并推翻本文件 54.4 节的一个过度断言

### 55.1 ★ 先撤回：那个线程**在**枚举列表里，就是 `F80003E4`

54.4 节我写过「跑 `sub_8255AE10` 的线程不在 `SnapshotThreads` 的 7 个里」。
**这个结论是错的**，错在用 `lr` 推断当前所在函数。

> `ctx->lr` 是**最后一次 `bl` 设下的返回地址**，不是当前 PC。
> 线程只要经任意路径进到 `sub_82465EC0`，`bl __imp__NtWaitForSingleObjectEx`
> 就会把 `lr` 覆盖成 `82465EF8` —— **调用方是谁完全看不出来**。

所以「349 条 `lr` 没有一条落在 `0x8248xxxx`」**什么也证明不了**。
（数据本身仍然有效：`sub_824843E8` 确实没返回。但它支撑不了我给的那句结论。）

**这条纪律**：**寄存器快照不是调用栈。**
`lr`/`r30`/`r31` 是标量快照，不含深度信息；把标量当栈用，就会推出「这个线程不可能在这里」这种
自相矛盾的结论 —— 而矛盾的信号明明已经摆在眼前（函数没返回 + 线程不可能在里面 ⇒ 必有一个前提错）。

### 55.2 真正的判别：谁调用了 `sub_824843E8`

不靠 `lr`，靠**全树的唯一调用点**：

```
=== direct branches to 0x824843E8 ===
  default/pinyon_shift_recomp.133.cpp:3644   inside sub_8255AE10   // bl 0x824843e8
  (files actually walked: 296)
```

**全树只有一个调用者，就是 `sub_8255AE10` 自己。** 结合 `sub_823ED888` = 0
（链条上无条件紧跟其后），可证：**调用 `sub_824843E8` 的那个线程没有返回。**

### 55.3 ★★ 真正的发现：worker 等的句柄，和主线程等的**不是同一个**

`fh1_waiter_search.log`（句柄取自冻结线程的 `r31`，不是算出来的）：

```
WAITER-SEARCH ... thread=F80003E4 handle=F8000404
     +0  832E6404 = F8000404  <== the handle
     +0  30049024 = F8000404
```

而 `fh1_handle_census.log`：

```
PROBE F8000404 slot=257  ISSUED  kind=Semaphore(8)  guest=30049018  alloc_seq=271
     -> STILL-LIVE (deadlocked thread 2)
```

对照线程转储最后一拍：

| 线程 | `lr` | `r31`（所等句柄） | 身份 |
|---|---|---|---|
| `F8000014` | `82465EF8` | **`F80003C4`** | **主线程**（等的就是 `0x832E6404` 那个） |
| `F80003E4` | `82465EF8` | **`F8000404`** | 候选 worker |
| `F80003FC` | `82465EF8` | `F80003F8` | parked worker（栈与 `F8000374` 完全相同 = fnw54 那批） |
| `F8000374` | `82465EF8` | `F8000370` | parked worker |

⇒ **`0x832E6404` 这个槽现在装的是 `F8000404`，而主线程握在手里的是 `F80003C4`。**
同一个槽，两次读到不同的句柄 ⇒ **槽被改写过**，主线程等的是一个**陈旧句柄**。

而 worker 自己的任务恰恰是 `sub_82C00E50(0x832E6404, 1)` ——
**释放那个槽里的信号量**。它没有释放，它在**等那个槽里的信号量**。

⚠️ **尚未证明**（不要当结论用）：
- `F80003E4` **就是** `sub_8255AE10` 那条线程（它的栈里那个 `0x8255AEE4`
  经 `addr-owner.py` 解析落在 **`sub_8255AE80`** 的函数体里 —— 那是**主线程**的函数，
  属启发式扫栈捡到的**陈旧帧**；`0x8240AC5C` 落在 `sub_8240AC00` 里，也不能单独定性）。
- 谁把 `F8000404` 写进了 `0x832E6404`（`sub_82C00E50` 本轮 = 0，所以**不是**它）。
- `F80003C4` 现在是否还活着（普查里只对 `F8000404` 给了 PROBE 判决）。

### 55.4 下一刀：把 `start_address` 打出来（唯一还缺的那一列）

客机 `XThread` 结构的 `start_address` 在**偏移 `0x150`**（`xthread.h:284` 自带注释），
而 `guest_object()` 我已经在用了 —— **不需要改 SDK**，在 `dump_thread_states` 里加两行读即可。

它一次解决三个问题：

1. 哪个线程的 `start_address == 0x8255AE10` ⇒ **55.3 那条「尚未证明」立刻变成事实**；
2. 它此刻的 `r31` 是 `F8000404` 还是别的 ⇒ 确认「worker 等的槽就是主线程等的槽」；
3. `t->name()` 全是空字符串（`' ' F-handle=...`），所以按名字认线程目前**不可能** ——
   `start_address` 是唯一可靠的识别字段。

### 55.5 本轮新增的可复用教训

| 教训 | 具体 |
|---|---|
| **寄存器快照不是调用栈** | `lr` 只说「最后一次 `bl` 从哪来」。用它推断「线程不可能在 X 里」会自相矛盾，而矛盾本身就是「前提有错」的信号 |
| **要证「某个东西在里面」，用「唯一入口」不用「寄存器」** | 全树扫 `bl` 到目标地址，1 个调用点 ⇒ 比 349 条寄存器快照强得多，且不依赖运行时语义 |
| **启发式扫外来栈会捡到陈旧帧** | `dump_guest_stack` 是「找像代码的值」，旧返回地址还在栈上。**出现某个地址 ≠ 当前在那个函数里** |
| **地址→符号：多入口函数的返回地址没有 SetFunction 行** | `sub_8255AE80` 注册在 5 个地址，`0x8255AEE4` 不在其中却落在它体内。只查注册表会报「未知」，读起来像「不是已知代码」。`addr-owner.py` 用「本函数入口 .. 下一函数入口」补上这一层 |

---

## 56. ★ 根因：主线程等的那个信号量，句柄槽在它阻塞之后被改写了

本节把 53–55 节的碎片拼成一条**两端各自可证**的链。全部结论逐行读过源码。

### 56.1 等待路径：从源码读通，不是推断

```
sub_8255AE80   (recomp.186.cpp:4060..4068)
    lis  r11,-31954        -> r11 = 0x832E0000
    li   r4,-1            -> INFINITE
    addi r3,r11,25604      -> r3 = 0x832E0000 + 0x6404 = 0x832E6404
    bl   0x823e91c0
sub_823E91C0   (recomp.175.cpp:23..32)   39 行，只做一件事
    lwz  r3,0(r3)          -> 解引用出句柄
    bl   0x82465eb8
    cntlzw/rlwinm          -> 返回 (r3 == 0)
sub_82465EB8   (recomp.43.cpp:613..619)  7 行
    li   r5,0
    b    0x82465ec0        (尾跳)
sub_82465EC0   (recomp.24.cpp:848..873)
    mr   r31,r3            -> r31 = 句柄
    mr   r3,r31
    bl   __imp__NtWaitForSingleObjectEx
    ctx.lr = 0x82465EF8
```

⇒ **主线程等的是 `*(u32*)0x832E6404`**，这一点与旧笔记一致，且现在有源码背书。
⇒ **`r31` 就是所等的句柄**，这条判据也在源码里坐实（848/869/870 三行）。
⇒ **`lr == 0x82465EF8` 精确等于那次 `NtWait` 调用之后的地址**，不是巧合。

（附带核实：同函数 4054 行 `addi r4,r11,-20976`（r11 = `lis -32170` = 0x82560000）
算出 `0x8255AE10` —— 正是传给 `sub_82C01038` 的那个**函数指针**，与旧笔记一致。）

### 56.2 ★ 两端对撞

| 证据 | 内容 |
|---|---|
| **阻塞时** | 主线程 `r31 = F80003C4`，而 `r31` 是从 `0x832E6404` 解引用出来的 |
| **现在** | `0x832E6404 = F8000404`（等待器搜索，直接读该槽） |
| **反证** | `F80003C4` 在**整个客机内存里只出现 1 次**（`0x30024024`，一个内核对象的 +52），**不在那个槽里**（`total hits: 1`） |

⇒ **主线程阻塞之后，`0x832E6404` 的内容被改写了。**
不是「读到了脏数据」，不是「算错了基址」：**代码路径是源码证明的，槽值是直接读出来的，
而旧值现在全内存只剩一处且不在那里。**

### 56.3 ★★ 于是「释放」会打在错误的信号量上

worker 的任务是 `sub_82C00E50(0x832E6404, 1)` —— 它**读槽**再 `ReleaseSemaphore`。
槽现在给的是 **`F8000404`**，而主线程在等 **`F80003C4`**。

⇒ **即使 worker 跑完并成功释放，主线程也永远不会醒。**
这解释了为什么「整轮 0 次释放」看起来合理却不是根因：
**根因不是没人释放，是释放会打到另一个信号量上。**

### 56.4 还没答的：谁改写了那个槽

- `sub_82C00E50` 本轮 **= 0**，所以**不是它**（按名字写的槽）。
- 句柄普查：`F8000404`，`kind=Semaphore(8)`，客机对象 `0x30049018`，`alloc_seq=271`，**STILL-LIVE**。
- `sub_82A72890`（线程创建）= 4，而 `sub_8255AE10`（线程入口）= 2 ——
  两次入口都走到了 `sub_824843E8` 且都没返回。**两次都进了同一个函数却只释放一次槽**，
  这个不对称本身就提示：槽被写可能与「两次初始化」有关。

**要回答它，正确的仪器是「记录每一次对 `0x832E6404` 的写，并报出写者的函数名」**，
而不是再去推断。这与第 53.2 节同族：不要对读不到的东西做结构推理。

### 56.5 本节新增的纪律

1. **「同一个值读两次不一样」要先证明两次读的是同一处。**
   本节一开始差点写成「主线程和 worker 等同一个槽的不同句柄」——
   那句话里主线程其实**不是**从那个槽拿的（它在 `0x30024024`）。
   是回到 `sub_8255AE80` 的源码逐行读，才发现**主线程确实是从 `0x832E6404` 读的**，
   而 `0x30024024` 只是同一句柄在别处的唯一副本。**同一个值出现两次 ≠ 两处都是来源。**
2. **代码路径要读到能指认出具体地址的那几行**，而不是读到函数名就算读完。
   `sub_823E91C0` 只有 39 行、`sub_82465EB8` 只有 7 行，正是这种「薄壳」函数，
   把它们串起来才让整条路径可证。

---

## 57. 用 `start_address` 钉死身份：根因每一环都有正面证据

### 57.1 先解决仪器问题：`start=` 列

客机 `XThread` 的 `start_address` 在**偏移 `0x150`**（`xthread.h:284` 自带注释），
`guest_object()` 早已在用 ⇒ 不必改 SDK。

**仪器验证（阳性对照）**：`F8000374` 读出 `start=82C07068`，正是 kFnWatch 里
「fnw54 parked workers: waiter caller」那一行；`F8000014` 读出 `tid=00000001`
（客机线程 id 1 = 主线程）、`start=82A6FBC0`，经 `addr-owner.py` 落在
`sub_82A6F9D8` 体内 —— 全部与已知事实吻合，不是随机数。

⇒ 顺带纠正一条旧笔记：**主线程的入口是 `sub_82A6F9D8`，不是 `sub_8255AE80`。**
后者是主线程**调用**的函数。

### 57.2 ★ 两轮退化，必须先剔掉再判决

`start=` 列上线后连跑 4 轮：

| 轮次 | `fn_watch_total` | `sub_8255AE10` | 判决 |
|---|---:|---:|---|
| fnw58 | 677 | **0** | 退化，worker 根本没进 |
| fnw59-01 | 1,997 | **0** | 退化 |
| fnw59-02 | 340,574 | 1 | 可用 |
| fnw59-03 | **671,590** | 2 | 可用（跑满） |
| fnw59-04 | 340,583 | 1 | 可用 |

**8 轮里 3 轮退化。** 若拿退化轮下判决，会得到「worker 从没跑过」这种
和真机完全不同的结论。**这是「跑 N 轮 + 挑跑得最远的」这条纪律的直接回报。**

### 57.3 ★ worker 身份，钉死

`fnw59-03`（跑满那轮）最后一块线程转储：

| 线程 | tid | `start` | `lr` | `r31` | 身份 |
|---|---|---|---|---|---|
| `F8000014` | 1 | `82A6FBC0` | `82465EF8` | **`F80003C4`** | 主线程 |
| `F8000374` | 2 | `82C07068` | `82465EF8` | `F8000370` | parked worker |
| **`F80003E4`** | **3** | **`8255AE10`** | `82465EF8` | **`F8000404`** | **worker #1** |
| `F80003FC` | 4 | `82C07068` | `82465EF8` | `F80003F8` | parked worker |
| **`F8000420`** | **5** | **`8255AE10`** | `82CBCC60` | 0 | **worker #2** |
| `F800043C` | 6 | `82A7A280` | `82A7A388` | `833165F8` | 另一个冻结线程 |
| `F8000440` | 7 | `82A746F8` | `82A74744` | 0 | drainer |

**两条 `start=8255AE10` 的线程，与 `sub_8255AE10` entries = 2 精确对应。**
⇒ 55.3 节那条「F80003E4 就是 worker」不再是推断，而是**读出来的**。

### 57.4 ★★ 根因的最后一环（fnw59-03 独立复现）

等待器搜索（句柄取自冻结线程的 `r31`，逐字节扫客机内存）：

```
F8000014 -> F80003C4 :  唯一命中 0x30024024  (kernel.objects +52)
F80003E4 -> F8000404 :  唯一命中 0x832E6404  (image.data)
```

**两个句柄各自在全客机内存里只出现一次，且不在同一个地址。**

而源码证明主线程等的是 `*(u32*)0x832E6404`（56.1 节，逐行读过）。

⇒ 合并成一句：

> **主线程从 `0x832E6404` 读出 `F80003C4` 并阻塞；那个槽现在装的是 `F8000404`。**
> **它等的那个信号量，其句柄在全内存只剩 `0x30024024` 一处，而没有任何代码会从那里读。**

`sub_82C00E50(0x832E6404, 1)` 读槽 ⇒ 释放的是 `F8000404`。
**即使 worker 跑完，主线程也永远不会醒。**

### 57.5 两条 worker 行为不同（附带发现）

worker #1 停在等待里等 `F8000404`；worker #2 的 `lr = 82CBCC60`，
经解析落在 **`sub_82CBCBD8`** 体内 —— 那是个**临界区包装器**
（`RtlEnterCriticalSection` → `sub_82CBC940` → `RtlLeaveCriticalSection`），
**不是等待包装器**。且它不在 `sub_824843E8` 的 492 个直接被调函数里。

⇒ 两条 worker 进了同一个函数，**停在了不同的地方**。
这与「`sub_824843E8` 内部只能靠间接派发到达等待」一致（56.4）。

⚠️ **未决**：worker #2 是在 `RtlEnterCriticalSection` 上阻塞，还是在 CS 内部的
`sub_82CBC940` 里空转。`fh1_critsec.log` 报 `enter=28671 blocked=0 tryfail=0`，
**若它真阻塞在 Enter 上，这个 0 就自相矛盾** —— 需要单独查，暂不下结论。

---

## 58. 找到写入者，并证伪一条我差点写进记录的假读数

### 58.1 ★ 先证伪：`created_by= G` 不是「由 G 创建」

句柄普查加的 `created_by=` 探针**工作正常** —— 真实函数名到处都在：

```
__savegprlr_27 x35   __restgprlr_28 x17   sub_830EB3B8 x5
sub_82A7CEF0 x4     （它创建了 F8000374 / F80003E4 / F80003FC 四个 Thread 句柄）
```

但两个死锁信号量 `F80003C4` 与 `F8000404` 的创建者打印成 `" G"`（原始字节 `20 47`）。

**去二进制里查这个两字节序列**：在 138.7 MB 的 ELF 里找到 **97 处** `20 47 00`，
上下文全是 `\xf9 G\x00T`、`k G\x00T`、`02 0b 80 4a` —— 这是
**Xenos GPU 微码的指令字**（2920 个 `.ucode` shader 就在二进制里）。

⇒ **`" G"` 根本不是字符串字面量**，是 `0x4767` 这个微码 opcode。
普查打印的是一个指向微码的**坏指针**。

> **诚实的说法是「创建者未知，探针的函数名指针当时无效」，不是「由 G 创建」。**
> 这条假读数差点被写进调查记录 —— 它长得和「由某个短名字的函数创建」一模一样。

**判据**：探针产出一个**没见过的形状**时，先问「这个值在二进制里是不是合法字面量」。
`grep -c` 一条就够，比再花一次 25 分钟重建便宜得多。

### 58.2 ★ 写入者：静态路径，一次定位

**探针插不进去**：客机对象是**预编译**的（ffbuild 归档），改
`pinyon_shift_pch.h` 里的 `REX_STORE_U32` 对已编译的 `.o` 完全无效 —— 这条是实测过的。
所以只能静态找。

先找出所有引用 `0x832E6404` 的函数（`lis -31954` + `addi +25604`，296 个文件全扫）：

```
recomp.133.cpp:3665   sub_8255AE10   pass-arg     -> sub_82C00E50   释放
recomp.186.cpp:4065   sub_8255AE80   pass-arg     -> sub_823E91C0   等待
recomp.160.cpp:40691  sub_8315E8A8   pass-arg     -> sub_82C00E10   ★ 写入
recomp.176.cpp:43147  sub_831DB918   pass-arg     -> sub_82C00E48
```

**四处全是「把槽当参数传出去」，没有一处内联写。** 于是去读那四个被调的函数：

```c
sub_82C00E10(r3 = ptr)          // recomp.41.cpp:24039..24083   ★
    mr  r31,r3
    li  r3,0
    bl  sub_82A6DCB8            // 返回新句柄
    stw r3,0(r31)               // ★★ 把新句柄写进 *ptr
    mr  r3,r31 ; blr

sub_82C00E48(r3 = ptr)          // recomp.179.cpp:23269..23276  只有 8 行
    lwz r3,0(r3)                 // 解引用，不写
    b   sub_82A6D958
```

⇒ **写入 `0x832E6404` 的函数有且只有 `sub_82C00E10`**，
它的调用者是 **`sub_8315E8A8`** —— 而后者**全树零个直接跳转点**，
只能经间接派发到达。

### 58.3 ★ 两张静态派发表，以及一个漂亮的结构事实

在解密映像里找 `0x8315E8A8` 这个指针（`guest = 文件偏移 + 0x82000000`）：

```
=== 0x8315E8A8（写入者）
    file 0x003C93B0 -> guest 0x823C93B0
       相邻: 8315E870 / 40000D03 / 8315E8A8 / 40001103 / 8315EA30   ← 代码指针与描述符交替
    表起点 0x823C8C38   本函数是第 239 格
=== 0x8255AE10（对照组）
    file 0x0036F878 -> guest 0x8236F878
       相邻: 8255AD78 / 40002503 / 8255AE10 / 40001C04 / 8255AE80   ← 同样的形状
    表起点 0x823687F0   第 3601 格，而 sub_8255AE80 就在**紧邻的下一格**
```

★ **结构事实**：`sub_8255AE10`（worker 体）与 `sub_8255AE80`
（主线程「起线程然后无限等」）是**同一张派发表的相邻两格** ——
它们是**同一个对象的前后两个虚方法**。这也解释了为什么 `sub_8255AE80`
在某些搜索里「没有直接调用者」：它本来就走 `blr`。

⚠️ **过程中的一次自我打脸**：我的 `run_start()` 把相位写反了
（要求 `g-8` 是描述符，实际是 `g-8` 代码 / `g-4` 描述符），
于是对明显有 14 对在前的槽报「向前 0 格」，随后一路撞上自己的 512 上限。
**用错相位算出的表范围比没有范围更糟**，所以相位现在和范围一起断言。

### 58.4 结论与剩下的最后一刀

**根因（已闭环）**：

> 主线程从 `0x832E6404` 读出 `F80003C4` 并无限等待；该槽随后被
> **`sub_8315E8A8` → `sub_82C00E10`** 改写为 `F8000404`。
> `F80003C4` 在全客机内存只剩 `0x30024024` 一处副本，而没有任何代码从那里读。
> 释放路径 `sub_82C00E50(0x832E6404, 1)` 读到的是 `F8000404` ——
> **即使 worker 跑完，主线程也永远不会醒。**

**最后一刀**：派发表 `0x823C8C38` 的**第 239 格**被选中时，
是哪个对象、哪个索引触发了这次改写。具体做法：在运行期把每个对象的
`[+0]`（vtable 指针）读出来，找出指向 `0x823C8C38` 的那些 ——
`fh1_worker_vtable_dump` 已经在做「读对象 +0 的指针」这件事，
把它扩展成「读 +0 并与已知表起点比对」即可，不需要新的构建机制。

---

## 59. 第三轮独立复现 + 一次「负结果其实是瞄错目标」的自我更正

### 59.1 ★ 根因第三次独立复现（fnw61-01，671,590 / worker=2）

等待器搜索的命中分布（每个句柄**全客机内存只出现一次**）：

```
F8000370 -> 0x3001A024   (kernel.objects)
F8000404 -> 0x832E6404   (image.data)   ★ 就是那个槽
F80003C4 -> 0x30024024   (kernel.objects)
F80003F8 -> 0x3003F024   (kernel.objects)
```

与 fnw57-03、fnw59-03 完全一致。**三轮独立复现，同一张图。**

### 59.2 ★ 我瞄错了目标，而「NO HIT」差点被我当成结论

新加的一次性扫描 `fh1_table_ptr_scan_once` 第一版瞄的是
**序列表基址**（`0x823C8C38` / `0x823687F0`），跑出来是：

```
NO HIT for 823C8C38 (table holding sub_8315E8A8 ...)
NO HIT for 823687F0 (table holding sub_8255AE10 ...)
```

**这是我瞄错，不是负结果。** 那些 2400 格的 run 是 XEX 模块的
**序号函数表**（就是 `ppc_func_mappings.bin` 编的东西），按序号索引，
**没有任何东西存它的基址指针** —— 因为根本没人这么引用它。

真正被引用的是**虚表**，而且它在 `.bss`：

```
[831F7808] 8315E870     (代码指针)
[831F780C] 8315E8A8     ★ 槽写入者
[831F7810] 00000000     四周全 0
```

而**全映像里指向 `0x831F7808` / `0x831F780C` 的指针数 = 0**。

⇒ 这是 **XEX 装载器在加载期重定位填入的虚表**；对象里的虚表指针也是运行期写的。
**静态读不出来，必须运行期读。**

**改法**：扫描目标从「序列表基址」改成**函数指针本身**
（`0x8315E8A8` / `0x8255AE10` / `0x8255AE80`）。命中就是「某对象虚表里的那一格」。

### 59.3 本节纪律

1. **「NO HIT」和「我瞄错了」必须分开判。** 扫描器自己那句提示语是对的：
   *「这不代表表不可达」*。**一个诚实的仪器会自己声明它的阴性意味着什么** ——
   如果没有那句话，我很可能就把 NO HIT 写进记录了。
2. **静态映像能证明什么、不能证明什么**：它能证明「**没有静态指针**指向这里」，
   这是一条**关于静态结构**的真结论；它**不能**证明「运行期没有对象指向这里」。
   两者差一个重定位步骤，而那一步正是要靠运行期观测的。
3. 同一个地址在映像里有**两处**时，要先看**周围形状**再定性：
   `0x823C93B0` 四周是连续的代码/描述符交替（序列表），
   `0x831F780C` 四周几乎全 0 且只有两个代码指针（虚表）。
   **只报「地址 X 在映像里」是不够的，必须带形状。**

---

## 60. Agent team 交叉审查：两处推翻我的前提，一处推翻我的结论

四个 bot 并行审（架构师 / 上游核实员 / 图形链路分析师 / 探针审计员）。
交叉审查的价值不在于「多几双眼睛」，而在于**它们读了我没读的上游源码，
因而否掉了我基于本地数据下的两条结论**。

### 60.1 ★ 我的结论错了：ReXGlue **完全不做基址重定位**

第 59 节我写过「`.bss` 里的虚表是 **XEX 装载器**在加载期重定位填入的」。
**这是错的。**

上游核实员（`rexglue/rexglue-sdk` @ `v0.10.0` = `f5337cdc`，全仓逐行核实）：

- `xex_module.cpp:505-523 / 567-578 / 709-722`（未压缩 / 基本压缩 / LZX）
  对映像内存的动作只有**分配 + `memset(0)` + `memcpy` / `aes_decrypt` / `lzx_decompress`**
- `ReadPEHeaders()`（`:740`）**只记录**段信息，不搬数据（`:814-824`）
- `LoadContinue()`（`:921`）四件事——扫 CODE 页算 low/high、`SetupLibraryImports`、
  设页保护、`PopulateBinaryData`——**没有一件是重定位**
- 全仓搜 `reloc`（不区分大小写）**恰好 5 条**：1 条注释
  （`xex_module.cpp:790` 的 `// BASERELOC`，代码从不消费）、1 条导出符号、
  1 条对应 stub、**2 条是假阳性**（`XLFPoolAcquireLock` 里 `...Acqui`+`reLoc`+`k`）
- `thirdparty/pe/pe_image.h:612-618` 确实定义了 `IMAGE_BASE_RELOCATION`，
  但**没有任何代码引用它**

装载期唯一往映像写的两类数据（`SetupLibraryImports`，`xex_module.cpp:1059-1140`）：
**变量导入**（`:1105` 把宿主符号地址写进去）和**函数导入 thunk 地址**
（`:1116-1119` **只记录，一个字节都不写**）。

⇒ **二分落在「guest 运行期自己填」。** 装载器没有任何机会也没有任何代码路径去填虚表。

**顺带解决了另一件我以为要靠运行期才能查的事** —— 间接调用的真实机制是
`resources/templates/codegen/_indirect_call.inja:19-20`：

```c
#define REX_LOOKUP_FUNC(x, y) \
  (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))
```

**虚表槽里存的是 32 位客机地址**（如 `0x8315E8A8`），**不是宿主函数指针**；
宿主指针是**调用那一刻**才用这个客机地址做下标，从
`image_base + image_size`（`xmemory.cpp:790`，**在映像之外**）处的派发表里取出来的。

⇒ 我 fnw62 跑出的 `HIT image.data addr=831F780C` **是对的**（我搜的正是这个字面值）；
但我此前那次 `NO HIT` 之所以全空，是因为我搜的三个区域里**不包含映像外那块派发表**
（它在 `0x82000000 + image_size ≈ 0x8362xxxx`，而我扫的是
`0x82A60000–0x83400000` / `0x30000000` / `0x02E00000`）。
**这次 NO HIT 确实是「不在我扫的范围里」，而不是瞄错目标** —— 但结论一样：需要扫那块。

### 60.2 ★ 我给团队的前提错了：「Xenos 包处理器未开始，约 1500 LOC」

图形链路分析师核实：**ReXGlue 0.10.0 已经自带整套 Xenia 移植的 PM4 处理器** ——
`src/graphics/command_processor.cpp` 61 KB、`primitive_processor.cpp` 79 KB、
`pipeline/` 全套。`CommandProcessor` 的关键节点全部有行号
（`:200 WorkerThreadMain`、`:330 UpdateWritePointer`、`:615 ExecutePrimaryBuffer`、
`:665 ExecutePacket`、`:929 XE_SWAP`、`:1285/1406/1423 Draw/DRAW_INDX/DRAW_INDX_2`）。

**真正缺的是 Switch 后端** —— 上游自己在 `src/graphics/switch/CMakeLists.txt`
里列了 7 个待补文件和「4-6 周」估算。

⚠️ 我此前把「M4 Xenos 包处理器 ~1500 LOC 未开始」当成待办项列了很多轮，
**这条待办本身描述错了工作量**。正确表述是「接上已有的 CP，实现 Switch 侧后端」。

### 60.3 ★★ 最重要的一条：即使解除死锁，图形启动也会**静默失败**

`graphics_system()` 在 Switch 上**大概率恒为 nullptr**，理由有三条独立证据：

1. **`plugin_main.cpp` 只有 `d3d12` / `vulkan` 两个分支，没有 switch 分支**
   （`src/graphics/plugin_main.cpp`，工厂末尾 `REXLOG_ERROR` 后 `return nullptr`）。
   `SwitchGraphicsSystem` 在全 SDK 树里**没有任何调用点**。
2. **`LoadGpuPlugin` 从「可执行文件所在目录」加载动态库**
   （`src/system/gpu_plugin_loader.cpp:58`，文件名形如 `librexgpu-xenos.so`，`:43`）。
   **NRO 不是 `.exe`，这条路在 Switch 上不成立。**
3. **`SwitchGraphicsSystem` 本体印证**：`CreateCommandProcessor` **`return nullptr;`**；
   `SetupPresentation` 只 `return X_STATUS_SUCCESS` 并注释 "no presenter"；
   它**覆写了 `SetupGuestGpu` 且什么都不做** ⇒
   **不注册 `0x7FC80000` 那 64 KiB MMIO 区**（那段注册在基类
   `graphics_system.cpp:142-147`）⇒ 客机写 `CP_RB_WPTR` 会直接落进未映射区。

而失败模式是**静默降级**：`VdSetGraphicsInterruptCallback_entry`（`:315`）与
`VdInitializeRingBuffer_entry`（`:328`）在 `graphics_system()` 为空时
**只打一行 WARN 就 return**；`VdInitializeEngines_entry`（`:288`）
**整个函数体就是 `return 1;`**，连查都不查。

⇒ **解除死锁之后，`sub_829FD808` 很可能被调用成功、什么也不做、且只有一行 WARN。**
这是「解除死锁」与「出帧」之间**性质完全不同**的两道门，必须分开验收。

### 60.4 A 段的真正断点（与我自己的发现吻合）

图形分析师独立读出：`sub_82C07068` 是**排空/派发循环**，入口与出口都调
`sub_82465EB8(obj+0xAC, -1)`，`-1` = 无限等待。它从 `obj+0x94` 的环形结构取
4-dword 条目交给 `sub_82C06730` 派发，然后**回到同一个信号量等待**。

⇒ 要跑第二圈，必须有**别处 post `obj+0xAC`**。目前无人 post。
**post 侧是谁，分析师明确标 UNKNOWN**（它读不到 `sub_8255AE10` 的转储）。

这与我独立查到的完全一致：线程转储里 `F8000374` 与 `F80003FC`
的 `start=82C07068`（正是 `sub_82C07068`），两者都停在 `lr=82465EF8`。
**两条无限等待链**：主线程等 `0x832E6404`，两条 worker 类线程等各自对象的 `obj+0xAC`。

### 60.5 架构师的反驳，我用数据证伪了

架构师提出：「主线程永远不会醒」只在 `F80003C4` 与 `F8000404` 是
**两个不同内核对象**时成立；若宿主句柄工厂给同一对象发了两个句柄，
「释放打偏」就是**假根因**。

**已证伪**（`falsify-same-object.py`，fnw61-01）：

```
F80003C4  seq=241  slot=241  Semaphore  host=0000002128A33520
F8000404  seq=271  slot=257  Semaphore  host=0000002129FD8660
==> 不同内核对象。反驳不成立，根因成立。
```

顺带：我一度以为普查显示的 5 组「同 host 多句柄」是句柄工厂的别名缺陷。
**也被证伪** —— 比对客机对象地址即可看出那是正常的：

```
F80003E8 LIVE guest=30032018 ┐ 同一个客机线程对象
F80003F4 LIVE guest=30032018 ┘ => 一个线程对象本来就会有多个句柄
F80003FC LIVE guest=30041018 ┐
F8000400 LIVE guest=30041018 ┘ 同理
```

**三次证伪（架构师的反驳 → 我的根因成立；我的别名警报 → 正常；根因 → 三轮独立复现），
全部靠查证，没有一次靠推理。**

### 60.6 一次「判决建立在失败查询上」的自我修正

我写 `alias-vs-stale.py` 时用正则去取每个句柄的普查状态，结果每个句柄都返回
`not in NEIGHBOR`，于是判决行打出「**none live: stale rows only**」。

**那不是判决，那是一次没匹配上的查询。** 和今晚前八次仪器缺陷同一个形状。
改用「取该句柄最后一行普查输出、在整行里找状态词」重写后才拿到真判决
（`alias-vs-stale2.py`），并且第一版还少了自证步骤（它无法证明自己读到了状态）。

⚠️ **凡是靠查询得出的判决，查询本身必须先自证找到了东西。**

---

## 61. ★★ B 段真正的瓶颈不在上游，在我自己写的后端里

第 60 节记录了图形分析师的结论「`graphics_system()` 在 Switch 上恒为 nullptr」。
**原因错了，后果对了**，而原因在 `projects/m3-deko3d-backend-skeleton/` 里 —— 我自己的代码。

### 61.1 先纠正它的前提（这条我给错了）

`graphics_system()` **不是 nullptr**。

`fh1_switch_main_extdata.cpp:75-83` 声明了
`extern "C" rex_gpu_create / rex_gpu_abi_version / rex_gpu_backend_name`，
第 75-79 行的注释写明：

```
// The deko3d backend is linked IN, not loaded from disk.
// src/core/dynlib_switch.cpp:5-9: a Switch homebrew cannot dlopen an
// NSO; the Newbrew model is one NRO statically linked against libnx
// and deko3d.
```

`main()` 第 3396 行 `mark("creating deko3d backend")` 之后直接调 `rex_gpu_create()`。
**`LoadGpuPlugin` 那条路根本没走** ⇒ 第 60.3 节第 1、2 条证据在本项目**不适用**。

阳性对照在日志里：`gpu backend='deko3d ...' abi=1` 与 `deko3d backend created`，t=0.010 s。

### 61.2 真正的原因：我的 `SetupGuestGpu` 是个丢弃参数的空壳

`projects/m3-deko3d-backend-skeleton/source/deko3d_graphics_system.cpp:80..88`：

```cpp
rex::X_STATUS SwitchGraphicsSystem::SetupGuestGpu(
    rex::runtime::FunctionDispatcher* function_dispatcher,
    rex::system::KernelState* kernel_state) {
  if (!initialised_) {
    if (!Initialize(/*headless=*/true)) return kStatusUnsuccessful;
  }
  (void)function_dispatcher;
  (void)kernel_state;
  return kStatusSuccess;              // ★ 什么都不做
}
```

`:67..78` 的 `SetupPresentation` 同样是 `(void)app_context` 的空操作。

**头文件自己写明了后果**（`deko3d_graphics_system.h:59-61`）：

> Optional capabilities -- the host-side IGraphicsSystem provides sane defaults
> (provider()/presenter() return nullptr; the **SetInterrupt/InitializeRingBuffer/etc.
> no-ops**). Override the ones we actually wire.

这个类**只覆写了 4 个虚方法**：`SetupPresentation`、`SetupGuestGpu`、`has_presentation`、`Shutdown`。
**没有覆写**：`CreateCommandProcessor`、`InitializeRingBuffer`、`SetInterruptCallback`、
`MarkVblank` / `DispatchInterruptCallback`、`InitializeShaderStorage`、`provider()`、`presenter()`。

⇒ 三处硬后果：

1. **`SetupGuestGpu` 从不注册 `0x7FC80000` 那 64 KiB Xenos MMIO 区**
   （上游在基类 `graphics_system.cpp:142-147` 做这件事）⇒ 客机写 `CP_RB_WPTR`（`0x7FC801C4`）
   直接落进未映射区。
2. **`InitializeRingBuffer` 是空操作** ⇒ 客机的命令环**永远没有人接手**，
   `CommandProcessor` 线程不会为这份命令流启动。
3. **`has_presentation()` = `initialised_ && !headless_`，而 `SetupGuestGpu` 强制 `headless=true`**
   ⇒ **永远 false，没有任何呈现路径**。

### 61.3 ⇒ 解除死锁之后的实际结局

客机 `sub_829FD808` → `sub_829FD1D8`(`VdInitializeEngines` + `VdSetGraphicsInterruptCallback`)
→ `sub_829EE7B8`(`VdInitializeRingBuffer`) 全部会「成功」返回
（`VdInitializeEngines` 在 `xboxkrnl_video.cpp:288` 本来就整个函数体 `return 1;`，
而失败路径也只是 `WarnNoGpuEmulation` 打一行 WARN），
**然后客机把自己的 PM4 命令流写进一个没有任何消费者的环缓冲**。

**⇒ 「解除死锁」与「出帧」之间隔着的不是另一个 bug，而是一个早就写在代码里的空实现。**

### 61.4 工作量估计随之改变

第 60.2 节记录：上游 `CommandProcessor` **已经存在**（`command_processor.cpp` 61 KB 等）。
所以这里的工作**不是**重写一个 ~1500 LOC 的包处理器，
而是**把上游那套接进我的类**（拿到 MMIO 注册、CP 线程、`MarkVblank`、ring buffer 全套）。
规模从「写一个新子系统」降到「做一次集成」。

已把这条精确事实回给图形分析师，要求它给出：
① 继承上游 `GraphicsSystem` vs 继续派生 `IGraphicsSystem` 逐个转发，两条路的代价对比；
② `rex/graphics/switch/` 那 7 个文件里哪些能直接用、哪些必须重写；
③ `headless` 这个决定要不要改，以及 **Eden 里「CP 真的在解析客机命令流」的可观测判据**
（出帧在模拟器里未必可见，需要一个替代判据）。

### 61.5 本节的教训

> **子 Agent 的结论要按「它依据的前提」逐条核对，而不是按结论的口气接受。**
> 「`graphics_system()` 恒为 nullptr」这句话**口气很硬、机制分析很完整、后果完全正确**，
> 而**前提错了** —— 我给它的背景里没说我这棵树绕开了插件加载器。
> 若我只采纳结论，就会去改 `plugin_main.cpp`（上游的工厂），
> 而**真正要改的是我自己那个 `SetupGuestGpu`**。
>
> 交叉审查的价值一半在「否掉我的结论」，另一半在「否掉的前提比结论更隐蔽」。

---

## 62. ★★★ 根因收口：槽的完整时间线，`sub_82C00E10` 在同一个槽上跑了两次

第 53–61 节是把这个根因**一步步逼近**的：先排除 5 个候选，再定位唯一写入者，
再证伪三种替代解释。本节给出**带时间戳的完整序列** —— 到此它不再是指针推理。

### 62.1 时间线（fnw63-03，每拍一行，只打印变化）

```
SLOT 832E6404 = 00000000   orphan-copy 30024024 = 00000000
      ...（保持 0）
SLOT 832E6404 = F80003C4  <== CHANGED THIS BEAT   orphan-copy 30024024 = F80003C4
      ...（保持 F80003C4）
SLOT 832E6404 = F8000404  <== CHANGED THIS BEAT   orphan-copy 30024024 = F80003C4
      ...（此后一直是 F8000404）
```

整轮 **61 个 SLOT 行，只有 2 个 CHANGED**。

### 62.2 配套计数（同一轮的 fnw58 行）

| 函数 | entries | 含义（源码已逐行读过） |
|---|---:|---|
| `sub_82C00E10` | **4** | `mr r31,r3 / bl sub_82A6DCB8 / stw r3,0(r31)` —— **创建并写入槽** |
| `sub_8315E8A8` | **2** | 唯一把 `0x832E6404` 传给 `sub_82C00E10` 的调用者，**跑了两次** |
| `sub_823E91C0` | **1** | `lwz r3,0(r3)` 解引用后无限等 —— 主线程，**读到的是第一次写入的 `F80003C4`** |
| `sub_82C00E48` | 0 | 解引用但**不写** |
| `sub_831DB918` | 0 | 把槽传给 `sub_82C00E48` |
| `sub_82C00E50` | **0** | `-> sub_82474F98 -> __imp__NtReleaseSemaphore` —— **释放从未执行** |

### 62.3 ★ 结论：这是一个有名有姓的 bug

> **`sub_82C00E10` 是「在 ptr 处创建一个新信号量并把句柄写进去」，
> 它不是幂等的。`sub_8315E8A8` 对同一个客机槽 `0x832E6404` 调用了它两次。**
>
> 第一次装入 `F80003C4`；主线程随后解引用该槽并无限等待它。
> 第二次把槽改写成 `F8000404`，**`F80003C4` 被孤立** —— 它此后只存在于
> `0x30024024`（那个信号量客机对象自己的句柄字段），而**没有任何代码从那里读**。
>
> 释放路径 `sub_82C00E50(0x832E6404, 1)` 会解引用槽、拿到 `F8000404`，
> 于是**打在错误的信号量上**；而它本轮 entries = 0，连这一步都没走到。
>
> **净效果：主线程等的那个信号量，从一开始就没有任何人会去释放它。**

这比第 56 节的「槽被改写了」精确得多，因为**改写者是谁、被调了几次、
读槽的是哪一步，全部有数**。第 56 节只能说明「槽变了」，
本节说明了「**为什么**会变：同一个非幂等创建函数被调了两次」。

### 62.4 由此确定的两条修复方向（都还没动手）

1. **让 `sub_82C00E10` 幂等，或让它复用已存在的句柄。**
   客机侧的正解是那个调用者应当先检查槽是否已非零 —— 现在它无条件创建。
   ⚠️ 但**改客机代码不是我们能做的事**（那是 XEX 映像）。
   ⇒ 真正可动的杠杆在宿主侧：**`sub_82A6DCB8` 是宿主提供的创建函数**，
   若它对「同一 ptr + 同类型」做复用（而不是每次新分配），
   第二次调用就会写回同一个句柄，**孤立就不会发生**。
   **这是唯一不需要改客机映像的修法**，值得优先评估。
2. **或者**：让 `sub_82C00E50` 的释放按句柄**值**而不是按槽来定位 ——
   但客机侧就是写死了从槽读，改不了。

### 62.5 本节的方法论价值

| 做法 | 收益 |
|---|---|
| 逐拍打印该槽，并在**变化时**打标记 | 把「A 和 B 不一样」变成「**第几拍从什么变成什么**」—— 从指针推理升级为事件序列 |
| 同时打印孤立副本的位置 | 「槽里的值」单独不足以判对错，必须同时回答「**对的那个值还在不在**」 |
| 配套加 `sub_82C00E10` 的 entry 计数 | 把「槽被改写」归因到**具体的调用者与调用次数** |

⚠️ 三轮里 fnw63-03 的 `sub_8255AE10` 是 **1**（此前几轮是 2），
`fn_watch_total` = 671,139（此前是 671,590）——
**又是一次非退化但形态略异的轮次**。槽的时间线在**所有轮次里完全一致**，
而线程数在波动 ⇒ **形态波动与这条因果链无关**，它不是本 bug 的自由度。

---

## 63. ★ 自我推翻：双重创建是**后果**不是原因，我上一节提出的修法不存在

第 62 节把时间线当成了根因的收口。**读完 `sub_82A6DCB8` 之后，这个结论要改。**

### 63.1 我提的修法根本不存在

62.4 节我写过：「唯一不需要改客机映像的杠杆在宿主侧 ——
让 `sub_82A6DCB8` 对「同一 ptr + 同类型」复用对象」。
**这条是错的。** `sub_82A6DCB8`（`recomp.174.cpp:19896..19928`）这样调：

```
addi r4,r1,88
addi r3,r1,80          ★ r3 是【栈上局部】，不是客机槽
bl   __imp__NtCreateSemaphore
```

**宿主收到的 out 参数是一个栈地址。** 客机槽 `0x832E6404` 是在
`sub_82A6DCB8` **返回之后**，由 `sub_82C00E10` 的 `stw r3,0(r31)` 写进去的。
⇒ 宿主在这一层**根本不知道**这个句柄最终会落到哪个客机全局。
「按槽复用」这条杠杆**不存在**。

### 63.2 ★ 因果方向反了

把 62.1 的时间线与调用计数对齐：

```
1. SLOT = 0
2. 某处 sub_82C00E10 -> SLOT = F80003C4
3. 主线程 sub_823E91C0(0x832E6404, -1) 解引用读到 F80003C4，阻塞      <- entries = 1
4. sub_8315E8A8 再次 -> sub_82C00E10 -> SLOT = F8000404               <- entries = 2
```

**第 4 步发生在第 3 步之后** —— 因为主线程读到的值是 `F80003C4`，
所以它必然是在第一次写入之后、第二次写入之前进去等的。

⇒ **双重创建不是死锁的原因，它是死锁持续太久之后发生的「后果」**：
客机（引擎）在主线程已经卡住的情况下走了一次重新初始化路径，
把槽覆盖掉了。

**真正的问题在第 2 步之前**：为什么负责释放第一个信号量的那条路
（`sub_8255AE10` → … → `sub_82C00E50(0x832E6404, 1)`，entries = 0）
**没有走到**。而那条路走不到的原因，本项目已经查了两天：
**`sub_8255AE10` 停在 `sub_824843E8` 内部。**

### 63.3 也可能是「宿主行为本来就对」

在真实 Xbox 360 上，`NtCreateSemaphore` 也是**每次都分配新对象**。
若客机本来就会对同一槽创建两次，那**宿主没有做错任何事** ——
差别只在于真机上第一个信号量**在此之前已经被释放过**。

所以「第一次创建被孤立」本身不是缺陷，**缺陷是「第一次创建从未被释放」**。
**「孤立」和「没释放」是同一个问题的两个侧面，不是因果链。**

### 63.4 净结论（比第 62 节更准确）

| | 第 62 节的说法 | 本节修正 |
|---|---|---|
| 双重创建 | 根因 | **后果**（发生在等待之后） |
| 宿主可修 | 「按槽复用」是唯一杠杆 | **该杠杆不存在**（宿主只见栈地址） |
| 真正的卡点 | — | **`sub_8255AE10` 停在 `sub_824843E8` 内部**（= A 段，一直未解） |
| 孤立本身 | 缺陷 | 可能只是「没释放」的**另一个侧面** |

⇒ **A 段依然是唯一未解的门。** 62 节的**测量**（时间线、计数）全部有效且仍然必要 ——
它把「槽为什么变了」这个问题彻底关掉了，从而**排除了一整类假设**，
但它没有回答「谁该释放第一个信号量」。

### 63.5 教训

> **提出一个修法，然后立刻去读它依赖的那一层。**
> 我在 62.4 提修法时，**没读 `sub_82A6DCB8` 的参数传递**，
> 而那正是判断「宿主能不能看见那个槽」的唯一依据。
> 好在读它是 30 秒的事；而这次读它直接把因果方向掰了回来 ——
> 如果我按 62.4 去改宿主，会写出一个**修不了任何东西的补丁**，
> 并且很可能因为「看起来更合理」而多花两天。

---

## 64. PC 环一否证「在 sub_824843E8 里空转」，并把那一跳钉成间接派发

### 64.1 先记下我推理里的一个洞

第 53.5 节我写过「`sub_824843E8` 全树**只有 1 个调用点**」。
**准确说法是「只有 1 个直接 `bl` 调用点」** —— 它完全可能也经
`REX_CALL_INDIRECT_FUNC`（虚表 / 函数指针）被调。
（第 58 节自己刚在 `sub_8315E8A8` 上吃过这个亏：它同样零直接调用点，
却正是槽写入者的调用者。）

⇒ 「它的 entries 就是 worker 的」这个推断，需要独立证据。

### 64.2 PC 环给出了那个证据，而且是反向的

`PC-SAMPLE entries=1070522 samples=1070522 stride=1 ring=1024` ——
**每一个客机函数入口都被采样**，环是最后 1024 个入口的函数名。

环里的内容（fnw63-03）：

```
i=0 fn=sub_82A81080   i=1 fn=sub_82A810A0   i=2 fn=sub_82A81080
i=3 fn=sub_82A810A0   i=4 fn=sub_82A81080   i=6 fn=sub_82A83318
...（1024 格全是这三个）
```

累计计数：`sub_82A81080` = 210,160、`sub_82A810A0` = 192,340、`sub_82A83318` = 62,820
—— 文本解析的三个叶子（`sub_82CFC648` 位读器 → 字符类查表 → ASCII 折叠）。

⇒ **没有任何线程在 `sub_824843E8` 里空转。** 若有，1024 格会被它全部占满，
而实测一格都没有。

### 64.3 为什么它在环里查不到 —— 这是应该的，不是证据

阻塞在 `__imp__NtWaitForSingleObjectEx` 里的线程**不进入任何客机函数**，
所以它**根本不产生 PC 环条目**。

⇒ **「`sub_824843E8` 不在环里」不构成「它不在那里」的证据** ——
这正是第 55.1 节那条教训（寄存器快照 / 环形缓冲不是调用栈）在环上的重演。
环只能回答「**谁在动**」，回答不了「**谁停着**」。

### 64.4 三条合起来，这一跳必然是间接派发

1. `sub_824843E8` 被进入 1–2 次，其后 `sub_823ED888` = 0；
2. PC 环证明**它没有在空转** ⇒ 它停在某次内核等待里；
3. 而它对等待包装器 `sub_82465EC0` / `sub_82465EB8` / `sub_823E91C0` / `sub_82C07068`
   **全部零直接引用**（492 个直接被调函数逐个查过），
   12 个兄弟释放点也**一个都不在**它的被调集合里。

⇒ **从 `sub_824843E8` 到那次等待，中间必须有一次 `blr` / `bctrl`。**

这与「这个客机绝大部分调用走函数指针」的结构性事实一致
（`blr` 37,879 + `bctrl` 27,525 vs `bl` 176,697），
也解释了为什么**所有基于字面地址的搜索都查不到它**：
间接派发**不产生任何地址字面量**。

### 64.5 顺带确认

释放路径 `sub_82C00E50` 有 **13 个直接调用者**（不是 1 个）——
它是引擎里通用的「释放 ptr 处的信号量」辅助函数，不是 worker 专属。
`XSemaphore::ReleaseSemaphore` 全轮为 0 ⇒ **那 13 处一个都没跑**。
所以 A 段的问题不是「worker 为什么没走到释放」，
而是「**13 个候选里，本该在启动期跑的那个是哪一个、为什么没跑**」。

---

## 65. 交叉核实 explore Agent 的报告：一条成立、一条不成立，而整幅图被翻转

`bg_1cbff4f7` 交卷，用三条独立证据推翻了我第 64 节的框定。我逐条自己核过。

### 65.1 ✅ 成立（我核过，且它是对的）

**1. 等 `0x832E6404` 的不是 `sub_824843E8`，而是它的父线程 `sub_8255AE80`。**

`sub_8255AE80` 是**唯一**把 `0x832E6404` 传给 `sub_823E91C0` 的函数
（296 文件扫，4 处引用已在前文列出），而那条链**每一跳都是字面 `bl`，没有间接派发**：

```
recomp.186.cpp:4066  // bl 0x823e91c0      (r4 = -1, INFINITE)
recomp.175.cpp:24    // lwz r3,0(r3)        解引用槽
recomp.175.cpp:25    // bl 0x82465eb8
recomp.43.cpp:616    // li r5,0             (0 = 无限)
recomp.43.cpp:618    // b  0x82465ec0        尾跳
recomp.24.cpp:848    // mr r31,r3           ★ r31 = 句柄（这解释了为什么任何走进这个
recomp.24.cpp:871-873 // bl __imp__NtWaitForSingleObjectEx, ctx.lr = 0x82465EF8
                                                 包装器的线程 r31 都长得像句柄）
```

⇒ **`r31 = F80003C4/F8000404` 不含任何「调用者是谁」的信息。**

**2. `sub_824843E8` 确实能到达等待包装器 —— 两条纯直接路径**：

```
recomp.72.cpp:1853   // bl 0x825109e8     sub_825109E8 -> sub_82465eb8
recomp.72.cpp:2181   // bl 0x825a6328     sub_825A6328 -> sub_823e91c0
```

⇒ 我第 64.4 节「那一跳必然是间接派发」**两个方向都错**。
`sub_824843E8` 的 3272 函数直接闭包里**不含** `sub_8255AE80` / `sub_8255EB08` /
`sub_82A6F430`，所以它**到不了那个槽**的等待；但它**能**到包装器本身，
只是走的是自己那两条私有信号量的路。

### 65.2 ❌ 不成立（Agent 的推论我拒绝）

Agent 写：「worker 被反复采样在同一 `lr=82A7CF38`，⇒ **它在推进、没有被阻塞**。」

**这是 `lr` 不是 PC 的第四次。** 一个**阻塞在宿主调用**里的线程，
同样有一个陈旧的 `lr`。**「同一个 lr 反复出现」既不证明在推进，也不证明在阻塞**
—— 它只说明**最后一次 `bl` 从那里发起**。

✅ 成立的那一半是：**worker 的 `lr = 82A7CF38 ≠ 82465EF8`，所以它不在等待包装器里。**
❌ 不能推出「它在推进」。

### 65.3 worker 到底在哪 —— 我核到的现场

```
F-handle=F80003E4 guest=30032018 run lr=82A7CF38 r30=2E003CC0 r31=832E6450 tid=3 start=8255AE10
STACK F80003E4 sp=700ADD20:
  82A7E6C0   82C0106C   8255AED4   82A7C7F0   8255EB74   82A6FD50   8240AC5C   8240AD08
```

两个硬事实：

1. **`r30 = 2E003CC0` 是宿主指针**（客机 r30 本该是客机地址）。
   `r31 = 832E6450` 则是 `0x832E6450` —— 正是 `0x832E6404` 旁边那个 **XThread 对象**
   （`sub_82C01038` 的目标对象）。
   ⇒ **一个持有宿主指针的寄存器 + 一个不属于等待包装器的 `lr`，
   最自洽的解释是：worker 阻塞在一次宿主调用里。**
2. **`0x82A7C7F0` 是 `sub_82A7C738`（全局构造表执行器）的一个 dispatch case 标签**，
   而 `sub_82A7C738` 有 **2 个回边、0 个直接调用**（140 行，靠表项 `bctrl`）。
   它**不是** `sub_824843E8` 的直接被调函数（两处 `_b843` 索引里都 0 命中）。
   栈里同时还有 `82C0106C`（`sub_82C01038` 内）和 `8255AED4`（`sub_8255AE10` 内）
   —— **`sub_82C01038` 正是「创建本线程」的那个函数**，
   所以这条栈上**混着旧帧**，与第 55.5 节「启发式扫栈会捡到陈旧帧」一致。

### 65.4 ★ 整幅图翻转后的样子

| | 之前（含我在 63/64 节的） | 现在 |
|---|---|---|
| 卡在等待上的线程 | worker（`start=8255AE10`） | **tid=1，`start=82A6FBC0`**（`sub_82A6F9D8` 一侧） |
| 它是谁 | `sub_8255AE10` 链上的 | **`sub_8255AE80`** —— 一个跑了 **1016 次**的启动循环，**冻在第 1016 次** |
| worker 在哪 | 未知 | 不在等待包装器里；带一个宿主指针 `r30`；栈上有全局构造表执行器的帧 |
| 那一跳 | 必然间接派发 | **两个方向都错**：父链全直接；`sub_824843E8` 到包装器也全直接 |

⇒ **两条独立的无限等待，不是一条。**
- **A 链（tid=1）**：启动循环 `sub_8255AE80` 第 1016 次迭代等 `0x832E6404`，
  而释放它的 `sub_8255AE10:3666` 卡在 `sub_824843E8` 里。
- **B 链（worker）**：另有其人，位置仍未知，但**带宿主指针**。

### 65.5 顺带确认的第二组「创建-起线程-等-释放」结构

`sub_825A6328`（`recomp.33.cpp`）分配 7024 字节对象、用 `obj+0x8E0` 作完成信号量、
起线程后无限等；释放方 `sub_8255AE20`/`sub_825A6208`（`recomp.195.cpp:5353`）
在**同一个字段**上释放，**完全对称**。

⇒ **`fh1_call_census.log` 里这四个函数（`sub_825A6328` / `sub_825A6208` /
`sub_825A6320` / `sub_825A63*`）样本数为 0** —— 这条路径**从未执行**。
它是唯一一条**真的**从 `sub_824843E8` 可达的无限等待。

### 65.6 「释放是否被未注册的图形回调卡住？」—— 否

Agent 逐条核过源码（未采信任何说法）：释放 `sub_8255AE10:3666` 与
`sub_824843E8` 的调用点之间**只有 8 条指令、无任何分支** ⇒ 释放是**直线代码**，
**不由 vblank / 中断 / 回调间接门控**。

但客机的 GPU 中断路径确实是**双重死代码**（源码核对）：
`SetInterruptCallback` 把客机回调地址**丢弃**；
`DispatchInterruptCallback` 是**空覆写**；
它唯一的调用点在 `command_processor.cpp:922`，而 `packet_disassembler.cpp:132`
那处调用**被注释掉了**。

⇒ 「靠 vblank 回调去 post 某个信号量」这个机制**存在但跑不到**，
**不过它不是 `0x832E6404` 的门控条件** —— 那个的门控条件只有一个：
`sub_824843E8` 有没有返回。

### 65.7 下一刀（按 Agent 自己给的优先级）

1. **dump tid=1 的客机栈**，冻结点一次。`lr=0x82465EF8` 之上的返回地址会**直接点名
   它的调用链**（静态闭包只到 15 个函数、与静态等待者不符 —— 说明 `start` 是内部入口点，
   静态建模漏了那一层）。
2. **修 `created_by=`**：打印创建点的**客机调用者 PC**（不是 `g_cur_guest_fn` 字符串，
   它已经证明会指向微码）。之后才能把 `F8000404` 的 alloc seq 对到创建点。
3. **worker（B 链）的宿主调用**：既然 `r30` 是宿主指针，先查它是不是一次
   `Memory::TranslateVirtual` / `AllocFixed` 之类的阻塞。

---

## 66. ★ 我自己把探针的值弄成了不可读的 —— 症状像「没测到」

给线程转储加第二列 `caller_lr`（66.4 会说明它是什么）之后，第一批运行的输出是：

```
'' F-handle=F8000374 ... tid=00000002 start= caller_lr=`
```

`start=` 空了、`caller_lr=` 也空。按纪律不看渲染、直接读原始字节：

```
b"... tid=00000002 start= caller_lr=\x7f\xda82C07068BEBEBEBE"
```

**值就在行里** —— `82C07068` —— 只是被推到了错位的位置，前面粘了两个垃圾字节，
而 `start=` 整个被吃掉，且**没有 NUL 终止**，后面继续流。

### 66.1 根因

我把一行**分段拼**，每段一次 `snprintf(line + n - 1, ...)` + `line[n - 1] = '\n'`。

**`snprintf` 返回的是「已写入字符数」，NUL 在 `line[n]`，不在 `line[n-1]`。**
所以 `line + n - 1` 覆盖的是**上一段最后的那个 `\n`**；而 `line[n-1] = '\n'`
（前一段偏移已加 8）又覆盖了**刚写进去的末位数字**。
**每追加一次，偏移漂 1 字节。**

### 66.2 为什么第一次没发现

**上一个构建只有一列**（`start=`），260/260 行**全部正确**。
加了第二列才坏 —— **「只追加一次」和「追加两次」是两条不同的代码路径**，
而只有后者跑过。

⇒ 这次是拿**上一个构建当对照**才定位到的。若没有那个对照，我会把
「`*(sp-8)` 读不出来」写进记录，而它读得好好的。

### 66.3 修法

**整行一次 `snprintf`**：把 `start` / `caller_lr` 先各自格式化进 16 字节小缓冲，
连同 worker 标记一起作为 `%s` 传入。这样偏移根本不存在。

### 66.4 ★ `caller_lr` 是什么，为什么它值钱

所有停住的线程 `lr` 都等于 `0x82465EF8` —— **都在 `sub_82465EC0` 体内**，
所以它们全都经客机自己的等待包装器进来，`lr` 对它们**完全无法区分**。

而那个包装器的开头是：

```
mflr r12          <- r12 = 调用者的返回地址
stw r12,-8(r1)
stwu r1,-128(r1)
```

⇒ **调用 `sub_82465EB8` 的那个函数，它的返回地址就存在 `*(u32*)(sp - 8)`。**
线程转储**本来就在打 `sp`**，只是没打它下面那一个字。

而 `sub_82465EB8` 全树有 **121 个调用者** ——
**这一列就是把它们区分开的那一列**。拿到它，四个等待者各自是谁就定下来了。

### 66.5 顺带：退化轮也给出了白拿的数据

fnw64 三轮**全部退化**（`fn_watch_total` 6178 / 6544 / 6246，`sub_8255AE10 = 0`），
本以为白跑。但**退化轮里线程照样停着**，
而在那批原始字节里已经能看到 tid=2 的 `caller_lr` 片段是 `82C07068`
（即 `sub_82C07068`，排空循环）—— 与 65.4 节静态推出的「两条 parked worker
走 `sub_82C07068`」**独立吻合**。

⇒ **退化轮不是废数据**，只是不能用来下「某函数有没有跑到」的判决。

---

## 67. ★ 自洽性检验抓到一次「同形栈」：§65.4 的 5 帧链降级为有争议

### 67.1 formatter 已修好（66.3），值也拿到了 —— 但暴露了新问题

fnw65 修正后的构建（`fnw65-02` / `fnw65-04` 跑满，671,598，`sub_8255AE10` = 2）：

```
'' F8000440 ... start=82A746F8 caller_lr=BEBEBEBE
'' F800043C ... start=82A7A280 caller_lr=82A7A39C
'' F8000420 ... start=8255AE10 caller_lr=00000000   <== THIS IS THE sub_8255AE10 WORKER
'' F80003FC ... start=82C07068 caller_lr=BEBEBEBE
'' F80003E4 ... start=8255AE10 caller_lr=FFFFFFFF   <== THIS IS THE sub_8255AE10 WORKER
```

**行是干净的**：无错位、无垃圾字节、无 NUL 问题。66 节的修复成立。

**但 `caller_lr` 的值不对**：`BEBEBEBE`（毒填充）、`FFFFFFFF`、`00000000`
都不是返回地址。⇒ **`*(sp - 8)` 这个偏移猜错了。**

原因看得见：`sub_82465EC0` 的序言里有 `__savegprlr_28(ctx, base)`（:842），
它在 `stwu r1,-128(r1)`（:844-848）**之前**执行。
lr 究竟溢出到 `r1 + 多少`，由那个**运行时辅助函数**决定，不由我猜的 `-8` 决定。

### 67.2 ★ 一个更值钱的观察：两个线程的栈**逐项相同**

```
F80003E4 (start=8255AE10) 的栈        F8000014 (start=82A6FBC0) 的栈（§65 记录）
  [700ADD78]=823E91D4                    [7001FCE8]=823E91D4
  [700ADDD8]=8255AEE4                    [7001FD48]=8255AEE4
  [700ADE28]=82A7C7F0                    [7001FD98]=82A7C7F0
  [700ADE38]=8255EB74                    [7001FDA8]=8255EB74
  [700ADE98]=82A6FD50                    [7001FE08]=82A6FD50
  [700ADF68]=8240AC5C
```

**两个不同的线程不该有逐字节相同的调用链。** 两种解释，结论相反：

| 解释 | 含义 |
|---|---|
| **同一调用点派生出的多个线程**（栈是真的） | `sub_8255AE80` 是被 **worker `sub_8255AE10` 自己**调用的 ⇒ **死锁自洽于一条线程**：`sub_8255AE10` → `sub_8255AE80` → 等那个**它自己**该释放的信号量，而它回不到 `:3666` 去释放 |
| 启发式扫栈捡到陈旧帧 / 未初始化数据（栈是假的） | §65.4 的「5 帧链」**不构成证据**，整段撤回 |

### 67.3 ⇒ §65.4 降级

| 断言 | 状态 |
|---|---|
| `sub_8255AE80` 是唯一把 `0x832E6404` 传给 `sub_823E91C0` 的函数 | **仍成立**（296 文件扫 + 源码逐行） |
| 那条链每一跳都是字面 `bl` | **仍成立** |
| 「tid=1 处在 5 帧链里，该链经过全局构造表执行器」 | **⚠️ 有争议** —— 现在发现 tid=3 的栈与之逐项相同 |

**我拒绝在没有分辨之前选一个。** 67.2 那张表里两种解释都能解释观测，而它们导向**完全相反的架构结论**。

### 67.4 能分辨它们的那一个测量

**看 `sub_8255AE80` 有几个线程从它派生**：

- 若 `sub_82C01038`（起线程）在**整轮里被调了很多次**（与「跑了 1016 次的启动循环」一致），
  且这些线程的栈**逐项相同** ⇒ 同形栈是真的 ⇒ **解释一**成立 ⇒ 死锁在单条线程内自洽。
- 若这些线程的栈**形状各异**，或 `sub_82C01038` 只被调过 1–2 次 ⇒ 解释二成立，
  §65.4 撤回。

**成本**：把 `sub_82C01038` 加进 kFnWatch（它已经有 5 个 kFnWatch 兄弟行），
一次构建 + 一轮运行即可。

⚠️ 更省的做法：`__savegprlr_28` 是**宿主侧运行时辅助函数**（在
`.local/pinyon-shift/.local/rexglue` 里，不在预编译客机树中），
**读它就能拿到精确溢出偏移**，从而让 `caller_lr` 变成一个**真值**而不是猜值。
**优先做这个** —— 它同时修好了 67.1，而且不依赖 67.2 的解释之争。

### 67.5 本轮教训（与 66.3 同族，但更靠前一层）

> **「两个独立的量给出同一个可疑形状」是一次免费的自洽性检验。**
> 我差点又一次把启发式输出当证据 —— 而这次它长得**太整齐了**：
> 两个不同线程的调用链逐项相同，这本身就是可疑信号，不是确认信号。
>
> 由此得到一条操作纪律：**在把一串「看起来像地址的栈值」当作调用链之前，
> 先问「有没有第二个来源能独立产出同一串？」** 有，而它矛盾 ⇒ 停下来。

---

## 68. ★★★ `caller_r12` 成立，自死锁定位完成

### 68.1 读法终于对上了

`caller_r12`（fnw66-04，`fn_watch_total` = 671,598，`sub_8255AE10` = 2）：

| 线程 | tid | start | `lr` | `caller_r12` | 读法 |
|---|---:|---|---|---|---|
| `F8000440` | 7 | `82A746F8` | `82A74744` | `?00000000` | 不在等待包装器里 ⇒ **r12 已被破坏**（`?` 前缀按设计标出） |
| `F800043C` | 6 | `82A7A280` | `82A7A388` | `82A7A39C` | 同上，不在等待里 |
| `F8000420` | 5 | `8255AE10` | `82CBCC60` | `824496C4` | 同上，不在等待里 |
| **`F80003FC`** | 4 | `82C07068` | **`82465EF8`** | **`82C07088`** | **在等待包装器里 ⇒ r12 就是调用者** |
| **`F80003E4`** | 3 | **`8255AE10`** | **`82465EF8`** | **`823E91D4`** | **在等待包装器里 ⇒ r12 就是调用者** |

**★ `r12` 只在 `lr == 0x82465EF8`（即线程真的停在这个包装器里）时可信。**
这一点由数据自己说明：三条不在包装器里的行，`?` 前缀与「看起来像客机地址但其实不是」的
`824496C4` 正好区分开了。**这一列自带自证性，是设计换来的。**

### 68.2 两个调用者被点名

```
82C07088  -> sub_82C07068   排空/派发循环（tid=4）       ✓ 与静态结论一致
823E91D4  -> sub_823E91C0   解引用槽并等待（tid=3）
```

而 `823E91D4` **恰好就是启发式扫栈在 F80003E4 上给出的第一格**
（`[700ADD78]=823E91D4`）—— **两个完全独立的仪器给出同一个值。**

### 68.3 ★★ 由此关闭 §65.4 的争议

§67.2 发现 `F80003E4` 与 tid=1 的栈**逐项相同**，据此把两条解释摆开。
现在有第三个独立来源：

| 元素 | 来源 |
|---|---|
| `823E91D4` | r12（**寄存器**） |
| `823E91D4` | 启发式扫栈（**栈内存**） |

⇒ **`823E91D4` 是真的。** 而它只属于**一条**链，不是两条线程各有一条 ——
**「两个线程有逐项相同的调用链」这个前提本身是错的**：
它们只是**共享了同一段陈旧数据**，恰好其中一格是真的。

⇒ **§65.4 的「5 帧链」撤回。** 存活下来的只有两件事：
1. `sub_823E91C0` 是 `sub_8255AE10` 那条线程**实际**的等待调用者；
2. 由此推断出的调用链中，`82A7C7F0` / `8255EB74` / `82A6FD50` 三格**没有证据**，撤回。

### 68.4 ★★★ 最终图景：自死锁在**一个函数内部**

`sub_8255AE10` 的源码（`recomp.133.cpp:3593`，逐行读过）是**直线、无分支跳过**：

```
3622  bl 0x8240ac00        lazy init          -> 走到
3632  bl 0x824839e8        if (r3) 清理        -> 走到（实测 =2）
3646  bl 0x824843e8        大函数             -> 进得去，**不返回**
3652  bl 0x823ed888                            -> 实测 =0
3658  bl 0x824866f0                            -> 实测 =0
3666  bl 0x82c00e50        ★ 释放 0x832E6404  -> 实测 =0
```

而 `caller_r12 = 823E91D4` 告诉我们：**那条线程停在 `sub_823E91C0(0x832E6404, -1)` 上，
而 `sub_823E91C0` 是 `sub_8255AE10` 唯一的直接调用者名单之外的函数**
（`sub_8255AE10` 自己并不调它）。

⇒ **`sub_8255AE10` 是经 `sub_824843E8` 的子树间接到达 `sub_823E91C0` 的** ——
这同时解释了为什么 `sub_823ED888` = 0：`sub_824843E8` 根本没返回。

**最终一句话**：

> **worker 线程在 `sub_824843E8` 内部，经间接派发走到 `sub_823E91C0`，**
> **对客机槽 `0x832E6404` 做了无限等待 ——
> 而释放那个槽的 `sub_82C00E50(0x832E6404, 1)` 就在同一个函数里、往后四跳，**
> **被那段不返回的代码永远挡住了。**

这不是「没人释放」，是**释放者自己被同一件事挡住** ——
所以 §62.3「槽被改写成 F8000404」也只是**后果**：主线程早已拿着旧的
`F80003C4` 卡住，客机在主线程卡住期间又走了一次初始化路径。

### 68.5 因此被彻底排除的东西

| 说法 | 状态 |
|---|---|
| 「guest 派发器把 F80003C4 解析错了」 | **排除**：`REX_LOOKUP_FUNC` 取的就是槽里的字面值 |
| 「句柄工厂把同一对象发了两个句柄」 | **排除**：两个 `host` 地址不同（`0x2128A33520` vs `0x2129FD8660`） |
| 「worker 自旋在 `sub_824843E8` 某个回边上」 | **排除**：PC 环 1024 格全是文本解析叶子，一个也不是它 |
| 「释放会打到错误的信号量上」 | **降级为后果**：worker 连释放那一步都到不了 |
| 「宿主某个回调没注册导致没 post」 | **排除**：释放是直线代码，不由回调门控 |

### 68.6 下一刀（终于是一个真正的、单一的问题）

**`sub_824843E8` 内部，是哪一条间接派发走到 `sub_823E91C0` 的？**

它有 **492 个直接被调函数**和若干 `blr`/`bctrl`，而 `sub_823E91C0` 不在其中。
好消息是**目标已知**（不是未知搜索），且 `sub_824843E8` 体内有 54 处间接派发点
（每个都是 `bctrl`，通过 `r11` 取函数指针）。

⇒ 做法：在 `sub_824843E8` 的 54 个间接派发点里，
找出**其 `r11` 目标**等于 `sub_823E91C0` 的那个；
再反查哪个对象的函数表在运行时给出了 `0x823E91C0`。
`sub_824843E8` 有 2 个回边（一个 strlen、一个常量有界），
且 PC 环证明它**不在自旋** ⇒ 它的阻塞是一次**等待**，而等待只能在
间接派发的下游 —— **与 68.4 完全自洽。**

---

## 69. ★★★ 找到那张虚表：295 格，`sub_823E91C0` 是第 13 号方法

### 69.1 两个前提修正

**① 我的正则错了，结论差点反了。**
生成的间接调用实参是 `REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)` ——
函数指针先经 `mtctr` 进计数寄存器，**不是** `ctx.rN.u32`。
按 `rN` 找得到 **0 个**站点，我差点记成「`sub_824843E8` 没有间接派发」。
修正后：**正好 54 个**，与子 Agent 报的数一致。

**② 我的回溯假设错了。**
第一版按「连续代码指针」往回走，只认出 1 格就停 —— 因为 XEX 的布局是
**代码指针与 `40xxxxxx` 方法描述符交替**。按 `(code, desc)` 成对往回走才对。

### 69.2 ★ 虚表（`fh1_image_82000000.bin`，`guest = 文件偏移 + 0x82000000`）

`0x823E91C0` 在整个映像里**只出现一次**，位于 `guest 0x82367090`：

```
[82367080] 823E9108   40001404
[82367088] 823E9158   40001904
[82367090] 823E91C0   40000B03   <== sub_823E91C0
[82367098] 823E91F0   40003303
[823670A0] 823E92C0   40002205
```

成对回溯得：

| | |
|---|---|
| **表基址** | **`0x82367028`** |
| **格数** | **295** |
| `sub_823E91C0` | **第 13 号方法，偏移 `+0x68`** |
| 指向表基址的指针 | **全映像 0 个** ⇒ 对象与虚表指针都是**运行期**写入 |

### 69.3 ★★ 同一张表上，有我盯了两天的东西

表的末尾：

```
[82367940] 8240A848   40003B05
[82367948] 8240A938   40002705
[82367950] 8240A9D8   40001A04
[82367958] 8240AA48   C0006804
```

`sub_8240A848` / `sub_8240A938` / `sub_8240A9D8` / `sub_8240AA48`
**全都在 `kFnWatch` 表里**（idx 78 / 79 / 16 …），备注是「lazy-init wrapper」。

⇒ **`sub_823E91C0` 与那批惰性初始化循环是同一个 295 方法类的虚方法。**

这不是巧合而是拼图的最后一块：
第 53–62 节我一路追的「13 个惰性初始化器共享一个守卫字」、
第 64 节我说的「那一跳必然是间接派发」——
**它们全都在这张表上。** 也就是说

> `sub_824843E8` 内部的阻塞，是**这个对象自己的某个虚方法**在等；
> 而对象的其它虚方法（那批惰性初始化器）也在同一轮里被调用。

### 69.4 下一步：目标完全已知，剩下的是一次机械搜索

要回答的**唯一**问题：

> `sub_824843E8` 的 **54 个** `REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)` 站点中，
> 哪一个从「本类对象 + `0x68`」取函数指针？
> 再反查：运行期哪个对象的 `[+0]` 是 `0x82367028`。

**已知量**：虚表基址 `0x82367028`、目标槽偏移 `+0x68`、站点集合（54 个，全在
`recomp.72.cpp:1146..7502`）、对象 `[+0]` 的形状（`sub_82CBCBD8` 里见过
`stw r11,0(r31)` 写 `0x82003284` 这种「对象第 0 字是虚表指针」的先例）。

⇒ 这不是开放搜索，是**在 54 个已知站点里按已知偏移匹配**。
跑完即可得到「哪条虚调用让 worker 停在了 `sub_823E91C0`」的确定答案，
从而把第 53 节以来的整条因果链闭合。

---

## 70. ★★★★★ 因果链闭合：每一跳都是字面源码行

### 70.1 54 个站点里唯一命中目标槽的那一个

`sub_824843E8` 体内：**offset 0 加载 73 次**、**offset 104（=0x68）加载 9 次**。
9 次里有 **8 次是普通结构体字段**（基址是 `r1` 栈、或 `r27`/`r11` 之类数据寄存器），
**只有 1 次**是「先取虚表指针、再取第 13 格」的成对形状：

```
line 4023   r11 = load32(r11 + 104)   [虚表指针取自 line 4019]   -> mtctr r11
```

**⇒ 这一处是唯一候选，而且是唯一可能的。**

### 70.2 ★ 现场逐行（`recomp.72.cpp:4008..4028`，全在 `sub_824843E8` 体内）

```
4008   addi r3,r1,96          ; r3 = 栈上一个「对象指针」槽
4010   bl   0x8247ff58        ; 构造
4016   bl   0x82473ff8        ; 解析出对象
4018   lwz  r11,0(r3)         ; ★ r11 = 对象[+0] = 虚表指针
4020   addi r4,r1,160         ;   （传入一个栈上参数块）
4022   lwz  r11,104(r11)      ; ★ 虚表第 13 格 = sub_823E91C0
4024   mtctr r11
4028   bctrl                  ; ★★ 阻塞在这里
```

### 70.3 ★★★ 完整链条（每一跳都是字面源码行，无一处推断）

```
sub_8255AE10                         recomp.133.cpp:3593  worker 线程入口
 └─ bl 0x824843e8                    recomp.133.cpp:3644   实测进入 2 次
     ├─ bl 0x8247ff58 / 0x82473ff8   recomp.72.cpp:4010/4016
     ├─ lwz r11,0(r3)                recomp.72.cpp:4018   取虚表指针
     ├─ lwz r11,104(r11)             recomp.72.cpp:4022   ★ 第 13 格 = sub_823E91C0
     └─ bctrl                        recomp.72.cpp:4028   ★★ 线程停在这里
          └─ sub_823E91C0            recomp.33.cpp:5360   lwz r3,0(r3); bl sub_823E91C0
               └─ sub_82465EB8       li r5,0 ; b sub_82465EC0        （尾跳）
                    └─ sub_82465EC0  mr r31,r3 / mr r3,r31 /
                                    bl __imp__NtWaitForSingleObjectEx (ctx.lr=0x82465EF8)
                         ★ 无限等待句柄 F8000404 = *(u32*)0x832E6404
```

运行期完全吻合：
- `lr = 0x82465EF8`（在 `sub_82465EC0` 内）
- `caller_r12 = 0x823E91D4`（在 `sub_823E91C0` 内，即那一格虚方法自己的返回点）
- `r31 = F8000404`（= 槽里那个活着的 Semaphore）
- 同一个对象类的另外 295-13 个虚方法（`sub_8240A848` / `sub_8240A938` /
  `sub_8240A9D8` / `sub_8240AA48` …）就是第 53–62 节追了两天的**惰性初始化循环**
- 而 `sub_8255AE10` 里那条 `sub_82C00E50(0x832E6404, 1)` 的**释放**，
  在这条链上**排在 `sub_824843E8` 之后**，于是**永远到不了**

### 70.4 一句话

> **worker 线程在 `sub_824843E8` 的第 4028 行，通过对象虚表的第 13 格调用
> `sub_823E91C0`，在那里对客机槽 `0x832E6404` 无限等待；
> 而释放那个槽的代码在同一函数里、排在它之后，因此永远执行不到。**
>
> 这是**一个函数内部的自死锁**，不是「没人释放」。

### 70.5 这也解释了 53 节以来的全部观察

| 观察 | 现在由什么解释 |
|---|---|
| 惰性初始化循环反复跑（`sub_8240A848` 等，累计上万次） | **同一个对象**的其它虚方法，与第 13 格在同一个调用轮里被触发 |
| 它们共享一个守卫字（`0x8330F004`） | 同一张虚表 ⇒ 同一个类 ⇒ 同一套初始化状态机 |
| `sub_824843E8` 进入 1–2 次而其后全 0 | 它进入的是第 13 格，那一格不返回 |
| worker 的 `r30` 曾出现宿主指针 | 虚表指针与对象都是运行期写入的（第 69.2 节：全映像零个静态指针） |
| `sub_829FD808` 零次 | 图形启动在主线程那条被 `sub_8255AE80` 阻塞的链之后 |

### 70.6 下一步：不再是"找"，而是"确认对象"

剩下的不是开放式搜索，而是**读出那个对象是谁**：

1. `sub_82473FF8` 解析出的对象指针来自 `r1+96`，也就是 `sub_824843E8` 的栈帧 ——
   读它的函数体（`calls.py` + `rdf.py`），看它从哪个全局/成员取出对象；
2. 那个全局的初值、以及第 13 格虚方法 `sub_823E91C0` 到底等的是哪个对象字段，
   到此就完全闭合；
3. 然后才是**决定怎么绕过**——是宿主侧让 `sub_823E91C0` 等待的对象提前就绪，
   还是别的。这属于修法，不属于定位。

---

## 71. ★★★★★★ 定位完成：对象是 `sub_8240AC00` 的那个单例

### 71.1 对象是谁

```cpp
DEFINE_REX_FUNC(sub_82473FF8) {          // recomp.195.cpp:1058..1067
    // lis r11,-31954        -> r11 = 0x832E0000
    // lwz r3,-4096(r11)     -> r3  = *(0x832E0000 - 4096) = *(0x832DF000)
    // blr
}
```

⇒ **`sub_824843E8` 第 4018 行取虚表指针用的那个对象，是客机单例 `0x832DF000`。**

### 71.2 ★ 它就是第 53 节那个惰性初始化器（并纠正我自己一个数字）

```cpp
DEFINE_REX_FUNC(sub_8240AC00) {         // recomp.227.cpp:188..231
    // lis  r30,-31954       -> r30 = 0x832E0000
    // addi r31,r11,-4032    -> r31 = 0x832DF040
    // lwz  r11,-3980(r30)   -> r11 = *(0x832E0000 - 3980) = *(0x832DF078)
    // clrlwi. r10,r11,31    -> 取 bit 0
    // bne  0x8240ac44       -> 该位为 1 就直接跳过初始化
```

| | 位置 | 相对单例 |
|---|---|---|
| 虚表指针 | `0x832DF000` | `+0x00` |
| 惰性初始化守卫字 | **`0x832DF078`** | `+0x78` |

⚠️ **纠正**：第 53.5 节我把守卫字写成 `0x832DF074`，**实际是 `0x832DF078`**。
这是我自己笔记里的数字错，不是仪器错 —— 但结论方向不变，而且**只有去读源码才能发现**。

### 71.3 ★★★ 完整链条（终版，全部为字面源码行）

```
sub_8255AE10                                  recomp.133.cpp:3593   worker 线程入口
 ├─ bl 0x8240ac00                             recomp.133.cpp:3624   取这个单例（+0x10）
 ├─ bl 0x824839e8                             recomp.133.cpp:3632
 ├─ bl 0x824843e8                             recomp.133.cpp:3644
 │    ├─ bl 0x8247ff58                        recomp.72.cpp:4010
 │    ├─ bl 0x82473ff8                        recomp.72.cpp:4016
 │    │     └─ lwz r3,-4096(0x832E0000)      recomp.195.cpp:1064    对象 = 0x832DF000
 │    ├─ lwz r11,0(r3)                        recomp.72.cpp:4018    虚表指针
 │    ├─ lwz r11,104(r11)                     recomp.72.cpp:4022    ★ 第 13 格 = sub_823E91C0
 │    └─ bctrl                                 recomp.72.cpp:4028    ★★ 阻塞
 │         └─ sub_823E91C0                    recomp.33.cpp:5360
 │              └─ sub_82465EB8 -> sub_82465EC0
 │                   └─ __imp__NtWaitForSingleObjectEx( *(u32*)0x832E6404 )
 │                        r31 = F8000404, ctx.lr = 0x82465EF8
 ├─ bl 0x823ed888                             recomp.133.cpp:3652   实测 = 0
 ├─ bl 0x824866f0                             recomp.133.cpp:3658   实测 = 0
 └─ bl 0x82c00e50  (0x832E6404, 1)            recomp.133.cpp:3666   实测 = 0  ★ 释放，永远到不了
```

### 71.4 ★ 这一个对象同时解释了三晚的全部观察

| 第几节的现象 | 现在的解释 |
|---|---|
| §53「13 个惰性初始化器共享一个守卫字」 | 它们是**同一个对象**（`0x832DF000`）的虚方法，各自有各自的守卫位；`sub_8240AC00` 只测 `+0x78` 的 bit 0 |
| §58「它们累计跑了上万次」 | 同一轮里同一个对象的多个虚方法被反复触发 |
| §62「槽 `0x832E6404` 被改写两次」 | 主线程早已卡在旧句柄上，客机在卡住期间又走了一次初始化路径 |
| §64「worker 不在等待包装器里」 | **后来被推翻**：它在，只是当时用的是陈旧 `lr` |
| §68「`caller_r12=823E91D4`」 | 落在 `sub_823E91C0` 内，正是那一格虚方法的返回点 |

### 71.5 定性：这是一个**对象自等待**

> **单例 `0x832DF000` 的第 13 号虚方法 `sub_823E91C0`，
> 无限等待客机槽 `0x832E6404` 里的信号量；
> 而释放该槽的代码属于同一个对象的另一个虚方法（`sub_8255AE10:3666` 那一路），
> 它排在第 13 号之后，因此永远执行不到。**
>
> **定位阶段到此结束。** 剩下的不再是「它在哪里卡住」，
> 而是「为什么第 13 号要等它自己」—— 那是客机引擎的初始化依赖顺序问题，
> 而我们能做的是让宿主侧满足那个顺序（让该等的对象提前就绪 / 让第 13 号不等）。
> **那是修法，必须与定位分开评估**，见 71.6。

### 71.6 修法方向（只列杠杆，不动手）

1. **查 `sub_823E91C0` 等的到底是哪个对象字段**（`recomp.33.cpp`）——
   若那是「本对象已完成某个子系统的信号量」，那宿主侧可能只需要
   **让那个子系统在 `sub_824843E8` 之前就绪**（例如图形后端的
   `SetupGuestGpu` 真的注册 MMIO、并让 `MarkVblank` 线程起来）。
   **注意这条与第 61 节的发现合流**：客机的 GPU 中断路径本就是双重死代码。
2. **或者**让宿主侧 `NtWaitForSingleObjectEx` 对「同一线程即将释放的那个句柄」不阻塞——
   属于打补丁，会掩盖真实的初始化顺序要求，**不推荐**。
3. **不要**去改 `sub_824843E8` 的返回路径 —— 它是预编译客机，改了也不生效。

---

## 74. ★★★★ 一条 grep 结案：第 68–73 节整段走错了路

```
=== direct branches to 0x823E91C0 ===
  ...
  default  pinyon_shift_recomp.186.cpp:4066   inside sub_8255AE80   // bl 0x823e91c0
  ...
  default  pinyon_shift_recomp.33.cpp:5360    inside sub_825A6328   // bl 0x823e91c0
  ...（共 31 个调用点 / 24 个不同函数）
```

**`sub_8255AE80` 直接调用 `sub_823E91C0` —— 就是第 56.1 节我早已逐行读过的那 5 行：**

```cpp
// recomp.186.cpp
4060   lis  r11,-31954        -> r11 = 0x832E0000
4062   li   r4,-1             -> INFINITE
4064   addi r3,r11,25604      -> r3  = 0x832E6404     ← 客机槽
4066   bl   0x823e91c0        -> 直接调用，不是间接派发
```

而 `sub_823E91C0` 的第一条指令就是 `lwz r3,0(r3)` ——
**它的参数是「指向句柄的指针」，它先解引用再等。**

⇒ **`r3 = 0x832E6404` 是客机槽的直接地址**，`lwz r3,0(r3)` 取出的正是
槽里的 `F8000404`。**全部吻合，不需要任何虚表。**

### 74.1 ★ 正确的链条（就是第 56/62/63 节那条，我后来放弃了）

```
sub_82A6F9D8                        主线程入口（tid=1, start=0x82A6FBC0）
 └─ sub_8255AE80
     ├─ sub_82C01E88 / sub_82D6AE08 / sub_82C00F80      初始化三步
     ├─ sub_82C01038(obj, 0x8255AE10, 0)                 ★ 起 worker
     └─ sub_823E91C0(0x832E6404, -1)                    recomp.186.cpp:4066
          ├─ lwz r3,0(r3)              -> F8000404
          └─ sub_82465EB8 -> sub_82465EC0
               └─ __imp__NtWaitForSingleObjectEx   ★ 永久阻塞（lr=0x82465EF8, r31=F8000404）
```

worker 侧：

```
sub_8255AE10                        worker 入口（tid=3, start=0x8255AE10）
 ├─ sub_8240AC00(712) / sub_824839E8        走到
 ├─ sub_824843E8()                          进得去，**不返回**
 ├─ sub_823ED888 / sub_824866F0            实测 = 0
 └─ sub_82C00E50(0x832E6404, 1)  ★ 释放     实测 = 0，永远到不了
```

**⇒ 死锁是两个线程之间的经典「谁先 post」问题**：
主线程 `sub_8255AE80` 起完 worker 就无限等 `0x832E6404`；
worker 要释放它，却卡在 `sub_824843E8` 里出不来。

（另有一个同形状的私有版本：`sub_825A6328` 在 `obj+0x8E0` 上等，
由 `sub_825A6208` 释放 —— §65 已记，样本数为 0，从未执行。）

### 74.2 ★★ 我错在哪：同一个错误的第二个方向

| | 错误 | 真相 |
|---|---|---|
| §55.1 | 看到 `lr=82465EF8`，以为「worker 不在等待里」 | `lr` 不是 PC ⇒ **高估**了寄存器 |
| §70–73 | 看到 `caller_r12=823E91D4`，以为「整条上游链都知道了」 | `caller_r12` 只测**一层** ⇒ **低估**了寄存器 |

**`caller_r12` 证明的是「停住的线程是从 `sub_823E91C0` 调进来的」，
一个字都没说 `sub_823E91C0` 是从哪调进来的。**
我把「一层」当成了「整条链」，然后在缺失的环节上**盖了一整座建筑**：
295 格虚表、第 13 号方法、`sub_82473FF8` 解析出的单例、9 次 `+0x68` 加载的成对分析。
**全部建立在一个我过度解读的寄存器上。**

而真正需要的答案，从第 56 节起就**已经躺在源码里了**（`recomp.186.cpp:4066`），
只是当时我在追另一条线。

### 74.3 仍然有效的部分（逐条）

| | |
|---|---|
| 主线程在 `sub_8255AE80` 里无限等 `*(u32*)0x832E6404` | ✅ 源码 + 运行期双证 |
| 槽里现在是活着的 Semaphore `F8000404`（`alloc_seq=271`） | ✅ 句柄普查 |
| worker `sub_8255AE10` 卡在 `sub_824843E8`，其后的三跳（含释放）全为 0 | ✅ 计数器 |
| `sub_82C00E50` 全树 13 个调用者，`ReleaseSemaphore` 全轮 0 | ✅ |
| `sub_8255AE80` 跑了 1016 次并冻在第 1016 次 | ✅ |
| 295 格虚表 `0x82367028`、`0x823E91C0` 是它第 13 格 | ✅ **但与本链无关** |
| §70 的「4028 行是唯一候选站点」 | ❌ **撤回** |
| §71 的「定位完成」 | ❌ **撤回**（链条本身对，但「已定位到具体站点」不成立） |
| §72 的矛盾 | ✅ 真实存在，**由本节解开**：4028 那次 `bctrl` 到的不是 `sub_823E91C0` |

### 74.4 现在的状态

**死锁结构已确定，且两侧都由源码逐行确认：**

> 主线程 `sub_8255AE80` 起 worker 后无限等 `0x832E6404`；
> worker 必须走到 `sub_82C00E50` 释放它，却被 `sub_824843E8` 挡住。

**还没定位的只剩一件事，而且它从未被这一步影响过**：
`sub_824843E8` 内部为什么返回不了（PC 环已排除自旋 ⇒ 它内部有一次等待，
其 `REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)` 有 54 个站点，目标未知）。
**那是一个开放搜索，不是已完成的结论。**

⇒ 下一步回到**唯一**那件事：读 `sub_824843E8` 的间接派发目标。
或者更省：先看它内部那次等待的**句柄**是谁 —— 加一列即可，
因为这次我们已知 `r31` 一定是一个句柄，读 `ctx->r31` 就能定位。

---

## 75. ★★★★★ 最终图景：两个线程各停一次等待，句柄已经错位

### 75.1 同一个快照里的两行（fnw66-04，`fn_watch_total` = 671,598）

```
F8000014  tid=1  start=82A6FBC0  lr=82465EF8  r31=F80003C4  caller_r12=823E91D4   ← 主线程
F80003E4  tid=3  start=8255AE10  lr=82465EF8  r31=F8000404  caller_r12=823E91D4   ← worker
F8000420  tid=5  start=8255AE10  lr=82CBCC60  r31=00000000  caller_r12=824496C4   ← worker #2，不在等待里
F80003FC  tid=4  start=82C07068  lr=82465EF8  r31=F80003F8  caller_r12=82C07088
F8000374  tid=2  start=82C07068  lr=82465EF8  r31=F8000370  caller_r12=82C07088
F800043C  tid=6  start=82A7A280  lr=82A7A388  r31=833165F8  caller_r12=82A7A39C
F8000440  tid=7  start=82A746F8  lr=82A74744  r31=00000000  caller_r12=?00000000
```

**两条线程的 `caller_r12` 都是 `0x823E91D4`** —— 两者都经 `sub_823E91C0` 进入等待。
主线程那一条是 `recomp.186.cpp:4066` 的**直接**调用（§74 已证）。

### 75.2 ★★★ 完整图景（全部为源码行或运行期寄存器）

```
【主线程】tid=1  start=0x82A6FBC0 -> sub_82A6F9D8
  └─ sub_8255AE80                                        recomp.186.cpp
       ├─ sub_82C01E88 / sub_82D6AE08 / sub_82C00F80    初始化三步
       ├─ sub_82C01038(obj, 0x8255AE10, 0)               ★ 起 worker
       └─ bl 0x823e91c0  (r3=0x832E6404, r4=-1)         ★ :4066 直接
            ├─ lwz r3,0(r3)      -> r31 = F80003C4      ← 第一次创建的句柄
            └─ sub_82465EB8 -> sub_82465EC0
                 └─ __imp__NtWaitForSingleObjectEx      ★ 永久阻塞

【worker】tid=3  start=0x8255AE10 -> sub_8255AE10
  ├─ sub_8240AC00(712) / sub_824839E8                    走到（=2）
  ├─ sub_824843E8()                                      进得去，★不返回
  │     └─（间接派发，54 个站点之一）某个 sub_823E91C0 的调用者
  │            └─ sub_823E91C0 -> lwz r3,0(r3) -> r31 = F8000404   ← 第二次创建的句柄
  │                 └─ sub_82465EB8 -> sub_82465EC0
  │                      └─ __imp__NtWaitForSingleObjectEx          ★ 第二次永久阻塞
  ├─ sub_823ED888                                        实测 = 0
  ├─ sub_824866F0                                        实测 = 0
  └─ bl 0x82c00e50 (0x832E6404, 1)   ★ 释放               实测 = 0，永远到不了
```

### 75.3 ★ 结论：这是「句柄错位」+「双方互等」的叠加

1. **句柄错位**（§62 已定，现由两行 `r31` 在同一快照内互证）：
   主线程握着**第一次**创建的 `F80003C4`；槽 `0x832E6404` 现在是**第二次**创建的 `F8000404`。
   两条线程各自读到的是**不同时刻**的槽内容。
2. **释放方够不着**：worker 的 `sub_82C00E50(0x832E6404, 1)` 若执行，会读槽、拿到
   **`F8000404`** —— **打在错误的信号量上**，主线程即使等到也醒不了。
3. **worker 自己也卡**：它不是「卡在某个计算」，而是**停在另一次 `NtWait`**，
   等的也是 `F8000404`。

⇒ **`ReleaseSemaphore` 全轮 = 0 只是症状**；即使它不是 0，
按 §75.2 的槽语义也会打偏。**要修的是「让创建与等待指向同一个句柄」**，
而不是「让 worker 走到释放那一行」。

### 75.4 ★ 剩下的唯一未知（且比之前小得多）

worker 那一次等待是**经 `sub_823E91C0` 的哪个调用者**进来的？
`sub_823E91C0` 有 **24 个不同调用者**（§74 的 grep 已列全），
其中 `sub_8255AE80`（主线程那条）已排除，`sub_825A6328`（`obj+0x8E0` 那对）
样本数为 0、也排除。**剩 22 个。**

判别式很便宜：**给 kFnWatch 加那 22 个函数名**，跑一轮，
看谁非零 —— 那就是 worker 走进等待时经过的那一层。
（`sub_824843E8` 的 54 个间接派发点也可以，但这是更窄的一刀。）

⚠️ 加行时**必须用 `fnwatch-name-check.py`** —— 今晚它已经替我抓到过一次
我自己引入的重名（`sub_82C00E50`）。

---

## 76. ★★★★★★ 终局：三个等待全部归位，而 worker 根本没被阻塞

### 76.1 三个停住的线程，来源**全部**归位（fnw62-03）

```
sub_82465EC0   entries=3      NtWait 包装器
sub_82C07068   entries=2      排空循环            -> 其中两个线程
sub_823E91C0   entries=1      解引用+等待          -> 第三个线程（主线程）
sub_82A6C940 / sub_82AED388 / sub_82C204B8 / sub_82A65D38 = 0
那 22 个候选调用者                              = 0
```

**3 = 2 + 1，一个不多一个不少。** 三个停住线程的等待来源**无一遗留**：

| 线程 | 来源 | 等的句柄 |
|---|---|---|
| tid=1 主线程 | `sub_823E91C0`（`sub_8255AE80` 的直接调用，recomp.186.cpp:4066） | `F80003C4` |
| tid=2 | `sub_82C07068`（排空循环） | `F8000370` |
| tid=4 | `sub_82C07068` | `F80003F8` |

### 76.2 ★★ worker（tid=3, start=8255AE10）**没有被阻塞**

同一个线程在**不同轮次**里的寄存器：

| 轮次 | `lr` | `r12` |
|---|---|---|
| fnw66-04 | `82465EF8` | `823E91D4` |
| **fnw62-03** | **`82CFC6C4`** | **`82CFCC88`** |

**完全不同的地址 ⇒ 它在动，不在等。** `0x82CFxxxx` 正是 fnw54 记的那一族
（`sub_82CFCC28` / `sub_82CFCE88` / `sub_82CFCCA8`），也就是文本解析链
（`sub_82CFC648` → `sub_82A81080` → `sub_82A83318`，PC 环 1024 格全是这三个，
累计 21 万 / 19 万 / 6 万次）。

⇒ **`sub_824843E8` 是一个长跑函数，不是被卡死的函数。**
`sub_823ED888` = 0 只说明**它还没跑完**。
**⇒ 我在第 75 节说的「worker 也停在另一次 NtWait 里」是错的，撤回。**
上一轮那个 `lr=82465EF8` 是**陈旧值**（它早先路过过 `sub_82465EC0`）——
**「寄存器快照不是位置」今晚第四次应验。**

### 76.3 ★★★ 真正的根因（终于是一条完整、自洽、无遗留的陈述）

```
sub_82C00E10   entries=2      创建信号量并写入槽 0x832E6404
sub_8315E8A8   entries=2      唯一把该槽传给 sub_82C00E10 的调用者
sub_82C00E50   entries=0      释放路径（读槽再释放）
```

⇒ **那个信号量被创建了两次**，而：

- **主线程在第一次创建之后读槽** ⇒ 阻塞在 **`F80003C4`**；
- 槽后来被第二次创建改写为 **`F8000404`**；
- worker 迟早会走到 `sub_82C00E50(0x832E6404, 1)`，它**读槽** ⇒ 拿到 **`F8000404`**
  ⇒ **释放的是第二个**。

> **⇒ 主线程等的是一个「再也不会有人释放」的信号量。**
> 客机只会释放「当前在槽里的那个」，而主线程握着的是「被换掉的那个」。

**这解释了全部现象**：
- 为什么「整轮 0 次释放」：释放路径确实一次都没走到（worker 还在解析文本）；
- 为什么 worker「像是卡住」：它在跑 21 万次文本解析，只是**还没跑完**；
- 为什么 `sub_829FD808` 零次：主线程在那之前就卡住了。

### 76.4 ★ 它是「真死锁」还是「我们跑得慢，输了竞态」？

**两种可能，证据目前偏向第二种**：

- 若客机**本来的设计**是「worker 完成 → 释放 → 主线程继续」，而释放路径读的是槽，
  那么第二次创建就必须是**在第一次释放之后**才发生的。
- 我们这里第二次创建**早于** worker 的释放，**因为 worker 还在解析文本**。
  ⇒ **在真机上（worker 更快）这可能根本不发生** —— 这就是一次
  **我们输掉的时序竞态**，而不是客机逻辑错误。
- 而 §61 的发现给了一个**可能让真机也出问题的理由**：客机的 GPU 中断路径
  （`SetInterruptCallback` 丢弃回调 / `DispatchInterruptCallback` 空覆写 /
  唯一调用点被注释）**在我们的移植里是死代码** ⇒ 那个「worker 完成」的信号
  也许根本依赖 GPU 中断。**若真机上 worker 的完成信号来自 vblank 中断，
  那我们的移植缺了它 ⇒ worker 永远等不到那个信号。**

**⇒ 下一刀（两个，都很便宜）**：

1. **第二次创建是谁触发的？** `sub_8315E8A8` 跑了 2 次。
   它是不是**全局构造表** `sub_82A7C738`（那 46,568 项）里的表项？
   若表里有**两项**指向它，或表执行器走了两遍 —— 那就是我们的构造顺序问题。
   **静态可查**：在解密映像里找 `0x8315E8A8` 出现在表中的**次数**（§69 的脚本已能定位
   映像里 `0x823E91C0` 的那一次出现，同一个脚本改个目标就能数 `0x8315E8A8`）。
2. **worker 的完成信号来自哪儿？** 若来自 GPU vblank ⇒ 与 §61 合流，
   **B 段的 `SetupGuestGpu` 空实现就是真正的元凶**，而不是 A 段的时序。

⇒ **本节把「定位」这一阶段结束**：根因是**信号量被创建两次 + 释放路径按槽读**，
⇒ 主线程等的是被换掉的那个句柄。

## 77. ★★★★★★★★ 根因定案（更正版）：初始化跑了两遍，根因是**链接期的符号撞车**

2026-10-20。本节是 10-19 夜里那份**从未追加**的 §77 草稿的更正版。

那份草稿把根因归给 `LoadUserModule` 重入映像入口，并给出 `already_running` 守卫。
**那条结论已被证伪，那个守卫已被回滚**（理由见 §77.6）。本节给出的是经过符号级
读回验证的结论，并附上修法与验收。

---

### 77.1 口径先钉死

`FH1_CALL_CENSUS=1` 让 `DEFINE_REX_FUNC` 的 forwarder 每次进入都执行
`FH1_PC_SAMPLE(#name, base)`，所以 `entries=` 就是该客机函数被进入的**真实次数**，
构造表的间接调用也走 forwarder，一并计数。

新增 8 行探针（`sub_82A7C738` / `xstart` / `sub_8255EB08` / `sub_8255AE80` /
`sub_82A6F9D8` / `sub_82A7CA40` / `sub_82A838A0` / `sub_82A7C818`），
`fnwatch-name-check.py` 判定 **VERDICT: PASS**（121 行全部是真实注册符号，无重名，
且每个名字都验过 `SetFunction` 注册表）。

### 77.2 决定性数字（fnw83，三轮一致）

| 客机函数 | entries | 含义 |
|---|---|---|
| `xstart` | **2** | 模块入口进了两遍 |
| `sub_82A7CA40` / `sub_82A6F9D8` / `sub_82A838A0` / `sub_82A7C818` | 2 | xstart 内被调函数 |
| **`sub_82A7C738`** | **2** | **构造表遍历器 ⇒ 构造表被走了两遍** |
| `sub_8255EB08` / `sub_8255AE80` | 2 | 起 worker，然后读槽阻塞 |
| `sub_8255AE10` | 2 | worker 入口 |
| `sub_8315E8A8` | 2 | 建信号量的那个构造器 |
| `sub_82C00E10` | **4** | 信号量创建 4 次 |
| `sub_82C00E50` | **0** | 释放一次都没发生 |

⇒ **不是「某个 ctor 被调了两次」，而是「整个客机初始化完整跑了两遍」**。

客机侧探针（`recomp.167.cpp` 的 xstart 本体 + `recomp.159.cpp` 的构造表遍历器）
直接观测到这两次：

```
XSTART-ENTRY-PROBE n=2
  [0] lr=0x00000000 dispatch=0x00000000   ← 游戏 xstart 本体（主线程，唯一一次）
  [1] lr=0xBCBCBCBC dispatch=0x88050800   ← facade 0x88050800 落进游戏 xstart 本体
CTORWALK-ENTRY-PROBE n=2
  [0] lr=0x82A6FC24 dispatch=0x00000000   ← 构造表遍历 #1
  [1] lr=0x82A6FC24 dispatch=0x00000000   ← 构造表遍历 #2，同一句
```

`lr=0xBCBCBCBC` 是宿主 `FunctionDispatcher::Execute` 的哨兵值，
`dispatch=0x88050800` 正是 xmedia facade 注册自己的入口地址。

### 77.3 算术闭合：4 次创建 = 2 遍 × 2 个表项

`sub_82C00E10`（创建）有 18 个静态调用点。逐个查它们的外层函数是否**本身是构造表项**：

| 调用者 | Table2 序号 | 是表项吗 |
|---|---|---|
| `sub_8315E8A8` | **7679** | ✅ |
| `sub_831C9BC8` | **42643** | ✅ |
| 其余 16 个 | — | ❌ |

⇒ 2 遍 × 2 个表项 = **4 次创建**，与实测完全一致；
⇒ 而那 16 个非表项调用者**一次都没跑**（否则总数会 > 4）——这一条同时**证伪**
「有别的路径在建信号量」。

### 77.4 构造表的完整几何（大端，阳性对照过）

`sub_82A7C738`（recomp.159.cpp:18708）走**两张表**：

| 表 | 区间 | 项数 | 跳过规则 | 间接调用返回地址 |
|---|---|---|---|---|
| Table1 | `[0x8321D7B4, 0x8321D7CC)` | **6** | 只跳 `0`；**且 `r3 != 0` 即中止整个遍历** | `0x82A7C7A4` |
| Table2 | `[0x831F0010, 0x8321D7B0)` | **46,568** | 跳 `0` 和 `-1` | `0x82A7C7F0` |

Table2 的 46,568 项里 10,075 项非零，**且无一项重复**。
Table1 的 6 项 = `{0, 0x824F7808, 0x82A8A530, 0x82A8DAB8, 0, 0}`。

### 77.5 ★【更正】第二遍是谁发起的：是**链接期的符号撞车**

草稿把第二遍归给 `sub_82A65E30`（`__imp__XexLoadImage` 的包装）经
`LoadUserModule` 重入入口。**这一环被证伪了**：

宿主探针 `M2_PROBE module.entry.execute` 只对 facade（`0x88050800`）触发，
`module.entry.skipped` = 0；宿主全部三个客机入口点
（`function_dispatcher.cpp:86` / `xthread.cpp:906` / `crt/threading.cpp:86`）
都打了 `M2_PROBE guest.enter`，而 xstart 只进 1 次。
`kernel_crt_threading.o` 整个 TU 被 `--gc-sections` 裁掉，fiber 路径根本不可执行。
70,403 次间接派发**全部记录在案**，`xstart_window_hits = 0`。

**真正的链条是符号级的：**

1. 三个客机模块的入口都是 `extern "C" void xstart(...)` ⇒ **C 链接，同一个符号名**。
2. `build-facades.sh` 用 `-Dxstart=xstart_$m` 让每个 facade 导出**模块私有**的
   `xstart_xmedia` / `xstart_speech`。
3. 但 `link-trace.sh` **又编译了一遍** facade 的宿主表，用的是它自己那份 flag 集，
   **没有 `-Dxstart=xstart_$m`** ⇒ 那份宿主表引用的是**裸 `xstart`**。
4. **没有任何 facade 归档导出裸 `xstart`** ⇒ 这个裸引用**只可能被游戏的
   `librexguest-noinit.a` 满足**，facade 自己的入口根本够不着。
   （链接行整段包在 `--start-group` 里，所以起作用的不是归档顺序，
   而是「facade 归档里没有裸 `xstart`」这件事本身。）
5. 于是 facade 的注册 `SetFunction(0x88050800, xstart)` 实际调用的是**游戏 xstart 本体**。
6. 游戏 xstart 开头是 `switch (ctx.dispatch_address)`，它的 13 个重入标签是
   `0x82A6FBC0..0x82A6FD68`；`0x88050800` 不在其中 ⇒ 落到 `default: break;`
   ⇒ **从函数顶部完整重跑** ⇒ 序言全跑 + **全局构造表 `sub_82A7C738` 再走一遍**
   ⇒ 建信号量的 ctor（`sub_8315E8A8`）再跑一次 ⇒ **信号量句柄被覆盖**
   ⇒ 抱着旧句柄的主线程永久阻塞（`sub_82C00E50` 始终 0）。

**符号级读回（容器内 `aarch64-none-elf-nm`，2026-10-20）：**

| 对象 | 入口符号 |
|---|---|
| 游戏归档 `librexguest-noinit.a` | `DEF=[__imp__xstart, xstart]`（强 T） |
| xmedia 归档 `librex-facade-xmedia.a` | `DEF=[__imp__xstart_xmedia, xstart_xmedia]` |
| speech 归档 `librex-facade-speech.a` | `DEF=[__imp__xstart_speech, xstart_speech]` |
| **facade 编的**宿主表 `kHostTable_xmedia.o` | `UNDEF=[xstart_xmedia]` ✅ |
| **link-trace 编的**宿主表 `kHostTable_xmedia.o` | `UNDEF=[xstart]` ❌ ← bug 在这 |

阳性对照：游戏归档 340,707 个已定义符号；`sub_82A7C738` 命中 2；
`sub_88050000` 命中 2；`sub_890A00D8` 命中 2；宿主表未定义符号 3,245 个。
**「0 命中」永远是仪器的性质**——第一次探针返回全空，原因是
`aarch64-none-elf-nm` 不在容器默认 `PATH` 里而 stderr 被吞掉；
加上 `PATH` 并打印阳性对照之后才有上表。

`__imp__xstart` 的 `##` 粘贴问题：`DECLARE_REX_FUNC(name)` 展开成
`REX_EXTERN(name); REX_EXTERN(__imp__##name);`，而 `##` 的操作数**不会被再次宏展开**，
所以 `-Dxstart=xstart_$m` 改不动 `__imp__xstart`。项目已有对策：
`build-facades.sh` 的 `weaken_thunks` 用 `objcopy --redefine-sym` 把归档里的
`__imp__xstart` 改名成 `__imp__xstart_$m`（读回确认：两个 facade 归档里
`__imp__xstart_xmedia` / `__imp__xstart_speech` 各 1 个，裸 `__imp__xstart` 0 个；
游戏归档里仍是裸 `__imp__xstart`）。

### 77.6 【更正】为什么 `LoadUserModule` 的守卫是错的（已回滚）

草稿给 `LoadUserModule` 加了一个 `already_running` 守卫（比较模块入口地址与
可执行映像入口地址，相等就跳过执行入口）。**这条守卫一次都没触发过**——
宿主探针证明 `LoadUserModule` 从未走到那个分支。留着一个从不触发的守卫
等于假装有防护，**已删除**，并在 `kernel_state.cpp` 里留下「为什么删」的说明。

一个从不触发的守卫比没有守卫更糟：它会让人以为这一层已经被防住了。

### 77.7 修法：让「编译 facade 宿主表」这件事只有一个地方

根因不是「少写了一个 `-D`」，而是**同一个文件被两处用不同 flag 集编译**。
只要这个结构还在，下次漂移会换个符号再来一次。所以修法是**消除这个结构**：

1. **`link-trace.sh` 不再编译 facade 宿主表**，改为复用 `build-facades.sh` 编好的
   `kHostTable_$m.o`（它是用正确的 `-Dxstart=xstart_$m` 编的）。
   - 缺失 ⇒ 明确报错并提示先跑 `build-facades.sh`，**不做回退编译**；
   - 陈旧（生成的源比对象新）⇒ 同样明确报错。
2. **新增 `facade_entry_guard()` 回归守卫**：宿主表对象的未定义入口符号必须**恰为**
   `xstart_$m`、**不得**含裸 `xstart`；facade 归档必须**定义** `xstart_$m`、
   **不得**定义裸 `xstart`；符号表为空 ⇒ 拒绝放行。
   ⇒ **把一次静默失败变成一次响亮失败。** 原来的 bug 之所以活过很多轮构建，
   就是因为没有任何一处检查过这个符号。
3. **`gen_ppc_data.cpp` 生成的宿主表改为自包含**：它现在为 table 引用的每一个符号
   自行写一行 `DECLARE_REX_FUNC(...)`，不再 `#include "pinyon_shift_funcs.h"`。
   - 依据：生成器的 `hosts` 向量**就是** table 引用的符号集合；
     `DECLARE_REX_FUNC` 定义在 `pinyon_shift_pch.h`，而聚合头对 guest 函数、
     寄存器 thunk、`__imp__*` 宿主导入**统一使用同一宏**，所以新写出的声明
     与聚合头逐字节等价。
   - 附带修掉了另一个隐患：`xmedia/pinyon_shift_funcs.h` 曾被误清成 **0 字节**，
     导致宿主表编译报 3197 条 `was not declared in this scope`。

**生成器的改动有阳性对照和阴性对照**：

| 步骤 | 结果 |
|---|---|
| 阳性对照：旧生成器 + speech（聚合头完好） | 6,762 未定义符号，与 2026-10-06 参考集 **diff 为空** |
| 阴性对照：旧生成器 + xmedia（0 字节聚合头） | **3197 条** `was not declared`，缺陷复现 |
| 新生成器 + xmedia | **0 error / 0 warning**，3,245 未定义符号，**diff 为空**，导入 `xstart_xmedia`、无裸 `xstart` |
| 新生成器 + speech | **0 error / 0 warning**，6,762 未定义符号，**diff 为空**，导入 `xstart_speech` |
| blob 格式 | 与旧 blob **逐字节相同** |

### 77.8 验收（实测：8 项判据 7 项通过，死锁未解）

**修好的是什么**：`link-trace.sh` 不再二次编译 facade 宿主表 ⇒ 初始化**只跑一遍**。

判据（按 `fn_watch_total` **最大**的那一轮读，退化轮不下判决）：

| # | 判据 | 数据源 | 期望 | 修复前 | **修复后** |
|---|---|---|---|---|---|
| 1 | `xstart` 只进一次 | census 行 `xstart` | = 1 | 2 | ✅ **1** |
| 2 | 构造表遍历器只走一次 | census 行 `sub_82A7C738` | = 1 | 2 | ✅ **1** |
| 3 | 信号量 ctor 只跑一次 | census 行 `sub_8315E8A8` | = 1 | 2 | ✅ **1** |
| 4 | 信号量创建次数 | census 行 `sub_82C00E10` | = 2 | 4 | ✅ **2** |
| 5 | 信号量**被释放** | census 行 `sub_82C00E50` | > 0 | 0 | ❌ **0** |
| 6 | xstart 只被进入一次 | `XSTART-ENTRY-PROBE` | n = 1 | 2 | ✅ **1** |
| 7 | 构造表遍历器只被进入一次 | `CTORWALK-ENTRY-PROBE` | n = 1 | 2 | ✅ **1** |
| 8 | 没有间接派发打进 xstart | `INDIRECT-TARGETS` | hits = 0 | 0 | ✅ **0** |

**第 4 项的期望值是 2，不是 1**：构造表里有**两个**表项都调创建
（`sub_8315E8A8` = Table2 #7679，`sub_831C9BC8` = #42643），
所以**一遍**初始化就创建 2 次；旧构建跑两遍 ⇒ 4 次。
§77.3 的算术（遍数 × 表项数）在 1 遍下正好闭合到 2。
（这一点纠正了本节草稿里「应为 1」的错误期望。）

**修好之后死锁并没有解开**，但病因被压缩到一个点上（见 §77.10）。

### 77.10 ★ 死锁仍然存在，但阻塞点已经钉死在 `sub_824843E8`

worker 入口 `sub_8255AE10`（`recomp.133.cpp:3593`）的尾部是**直线流**：

```
L3644  sub_824843E8(ctx, base);      // 轮询
L3652  sub_823ED888(ctx, base);      // 实测 0
L3658  sub_824866F0(ctx, base);      // 实测 0
L3668  sub_82C00E50(ctx, base);      // 实测 0  ← 释放信号量
L3680  blr
```

而释放调用**前面没有任何分支**：

```
L3660  lis  r11,-31954              // r11 = 0x832E4000
L3663  li   r4,1
L3665  addi r3,r11,25604            // r3 = 0x832E4000 + 0x6404 = 0x832EA404
L3668  bl   0x82c00e50
```

⇒ **`sub_82C00E50` 的计数为 0，不是「释放是条件性的」，而是「worker 根本没走到那里」。**
`sub_823ED888` / `sub_824866F0` / `sub_82C00E50` 这三个**在轮询之后**的调用**全部为 0**，
而 `sub_824843E8` 本身 = 1 ⇒ **worker 卡在 `sub_824843E8` 里面**。

> **槽位核对**：`lis r11,-31954` ⇒ `-31954 = 0x832E`（16 位补码），`<< 16` 得
> `r11 = r31 = 0x832E0000`；`addi r3,r11,25604(0x6404)` ⇒ 释放的槽是
> **`0x832E6404`**（与 §77.9 一致）。同一函数里 worker 写结果用的槽是
> `r31 - 0xFDC` = **`0x832DF024`**。

句柄台账也跟着变了（`fh1_handle_census.log`）：

| | 修复前 fnw83 | **修复后 fnw84** |
|---|---|---|
| 分配的 Semaphore 个数 | 14 | **8** |
| 最后一次心跳 `rel` / `never` | 19 / 2 | 12 / 2 |
| `max_handle` | F8000468 | F8000438 |

少掉的 6 个 Semaphore 正是「重复初始化少一轮」的结果。

**仍然待解的下一步**：worker 在 `sub_824843E8` 里等的东西是什么。
注意这一轮里 `sub_8240AC00(712)` **返回非 NULL**（因为它后面的
`sub_824839E8` 计数 = 1，而那是 `r3 != 0` 才走的分支），
所以 §52「`sub_8240AC00(712)` 返回 NULL」在当前构建里**已经不成立**，
排查必须从 `sub_824843E8` 的内部重新开始，不能沿用旧结论。

### 77.9 顺带查实的两件事（与本次死锁无关，但同一晚查清）

1. **不是模拟器的问题。** 同一份 NRO 分别在 **Eden v0.2.1-pgo** 与
   **Citron 0237a9b88**（从 `E:\AI\AC-SWITCH\tools\citron` 拷来）下跑，
   上面那张表**逐位相同**。两个模拟器都报**同一批未映射的宿主地址**
   （`0x2E008500`、`0x155495C54`、`0x164696160`、`0x21E5343FE0`）——那是
   **宿主自己的代码在解引用未映射的主机指针**，与客机无关
   （客机竞技区 `fh1_guest_gap.log` 报 `gap_hits=0`，映射是全的）。
2. **worker 的完成信号是纯 CPU 侧。** worker 入口 `sub_8255AE10`
   （recomp.133.cpp:3660-3668）末尾**无条件** `sub_82C00E50(0x832E6404, 1)`；
   整条 worker 链上 wait 原语 / Xenos MMIO / `Vd*` 的命中数**全为 0**
   （61 个含 wait 原语的函数 ∩ worker 链 400 个被调函数 = 空集）。
   ⇒ GPU vblank **不是**本次卡死的原因。
   ⇒ 但 **GPU 中断路径在本移植里确实是死代码**：`0x7FC80000` 那 64 KiB Xenos MMIO
   从未注册（`deko3d_graphics_system.cpp:80-88` 的 `SetupGuestGpu` 把
   `function_dispatcher`/`kernel_state` 丢掉就返回成功），
   `SetInterruptCallback` 未 override（落到基类空实现），
   `MMIOHandler::CheckStore` 无匹配区间 ⇒ 写被静默丢弃；
   `REX_MM_LOAD_U32` 忽略 `CheckLoad` 的返回值 ⇒ 读回未初始化值。
   ⇒ 那是 **B 段图形后端**的活，和本次死锁是两件事。

## 78. ★★★★ 修法的验收补记：句柄错位也一并消失，且「总数减半」不是回归

2026-10-20 夜，接 §77。

### 78.1 「总数减半」不是「更早卡死」——对抗性验证

§77 的修法让 `fn_watch_total` 从 **671,614** 掉到 **338,329**（≈ 一半）。
「一半」有两种解释：**（a）** 工作不再被做两遍；**（b）** 客机更早卡死。
必须区分，否则会把一次回归当成一次修复。

逐行比对 125 行计数 + PC 环尾部（`cutE-regress.py`）：

| 观测 | 结果 |
|---|---|
| 有任何一行计数**上升**吗 | **0 行**（63 行下降 / 62 行不变 / 0 行只出现在一侧） |
| 下降的行里精确减半（`a == 2b`） | **40 / 63**；比值 ≥ 1.9 的 48 行 |
| PC 环**尾部**（最后 12 个进入的函数） | 修复前后**逐项完全相同** |

⇒ 客机停在**同一个位置**，唯一差别是「到达那里之前的工作不再做两遍」。
**（b）被排除，（a）成立。**

（旁证：句柄台账里分配的 Semaphore 从 **14 个降到 8 个**，
少掉的 6 个正是重复初始化少一轮的结果；`max_handle` 从 F8000468 降到 F8000438。）

### 78.2 句柄错位随之消失：「两端对撞」这张表作废

§77 之前的状态文档里有一张「主线程等的 ≠ 释放的」表。修完之后**它不再成立**：

| | 修复前 fnw83 | **修复后 fnw84** |
|---|---|---|
| 主线程捕获的句柄 | `F80003C4` | `F80003C4` |
| 槽 `0x832E6404` 的内容 | **`F8000404`**（被第二遍初始化覆盖） | **`F80003C4`** ✅ |
| 两端是否一致 | ❌ | ✅ **一致** |

实测来源：`fh1_waiter_search.log` 的 `+0  832E6404 = F80003C4  <== the handle`
（fnw83 同一行是 `F8000404`）；`fh1_crash.log` 也记着
`CTOR-HANG handle_field=832E6404 -> handle=F80003C4`。

⇒ **只要 worker 能走到那句释放，主线程就会醒。**
剩下��唯一障碍就是 worker 卡在 `sub_824843E8` 里。

⚠️ **读这类日志必须取最后一个 pass**：同一份日志的前几轮会显示
`SLOT 832E6404 = 00000000` —— 那是 **create 之前**的瞬时状态，不是终态。

### 78.3 一个必须记下来的算术自纠

我在写 §77 时一度把释放的槽写成 `0x832EA404`（`0x832E4000 + 0x6404`），
并说「§77.9 的 `0x832E6404` 错了 0x4000」。**那是我的算术错，§77.9 是对的。**

正确推法：`-31954` 的 16 位补码是 `0x832E`（`65536 - 31954 = 33582 = 0x832E`），
`lis` 把它放进高半字 ⇒ `r11 = r31 = 0x832E0000`；
`addi r3,r11,25604(0x6404)` ⇒ **`0x832E6404`**。
worker 写结果用的槽是 `r31 - 0xFDC` = **`0x832DF024`**。

⇒ **同一个字面量算两遍。** 这已经是本项目第二次栽在「16 位补码 + 移位」这类
常量折叠上（另一次是 `lis`/`addi` 地址常量的整体解读）。

### 78.4 下一刀（已交给下一轮）

* worker 卡在 **`sub_824843E8`**（`recomp.72.cpp:1146-7503`，**6358 行**）内部。
  该函数内部两次调用 `sub_82C00EC8`（**带超时**的等待，L2249 / L2960），
  等的是**栈上局部对象**（`r1+96` / `r1+152`），不是静态槽；
  它还在 L7483 调 `sub_82C00E48`（句柄查询），而后者**从未执行**（entries = 0）。
* **间接释放路径已排除**：全 guest 字面量扫描，
  `0x82C00E50/0x82C00E70` 只出现在 dispatch 注册表和 `bl` 注释里，
  不存在函数指针表形式的间接调用 ⇒ **释放只有那一条路**。
* ⚠️ **不要沿用「`sub_8240AC00(712)` 返回 NULL」这个旧结论**：
  本轮实测 `sub_824839E8` = 1，说明 `sub_8240AC00` **返回非 NULL**
  （那是 `r3 != 0` 才走的分支），旧结论已不成立。

## 79. ★★★★ 独立审查的结果：根因与修法 PASS，但揪出 3 处过度声称与 1 处真实盲区

2026-10-20 夜，接 §78。

这一节记录**对 §77/§78 结论的独立审查**（审查者不复用我的判据脚本，自带读取器），
以及**我如何逐条处理**这些意见——包括**不接受**其中一条。

### 79.1 审查结论

| 审计项 | 结论 |
|---|---|
| 根因是否正确 | **正确**，符号级证据链闭合 |
| 修法是否正确 | **正确**，三处改动都已落地生效 |
| 死锁是否被正确报告为「未解决」 | **正确**，未夸大 |
| 是否有过度声称 | **有 3 处**（见 79.3），均属精度问题，不推翻主结论 |

**审查者自己找到的最关键一条反证**（不是我事后补的）：
修复前 `fnw83-03` 的第二次 xstart 进入记录了 `dispatch=0x88050800`：

```
XSTART-ENTRY-PROBE n=2
  XSTART-ENTRY[0] lr=0x00000000 dispatch=0x00000000
  XSTART-ENTRY[1] lr=0xBCBCBCBC dispatch=0x88050800   ← 经 FunctionDispatcher::Execute
```

而游戏 xstart 的 13 个重入标签是 `0x82A6FBC0..0x82A6FD68`，`0x88050800` 不在其中
⇒ 落 `default: break;` ⇒ 从头重跑。**因果链闭合。**

**最终 ELF 的绑定**（真实链接复现）：

```
xstart         @ 0x2fc2dd0   (游戏)
xstart_xmedia  @ 0x3ceb90
xstart_speech  @ 0xb38750
__imp__xstart  @ 0x2fc25d0   (只有游戏有)
```

三个入口地址互不相同 ⇒ facade 没有再绑到游戏本体。

### 79.2 守卫的对抗性测试（7/7 通过）

守卫从 `link-trace.sh` **原样抽取**（不复制逻辑）后逐个攻击：

| 用例 | 期望 | 实测 |
|---|---|---|
| (a) 正常 xmedia 对象 | PASS | exit=0 ✅ |
| (b) 正常 speech 对象 | PASS | exit=0 ✅ |
| (c) 保留的 BAD 对象（导入裸 `xstart`） | FAIL | exit=1，命中「imports the BARE 'xstart'」 ✅ |
| (d) **合成的 `__imp__xstart` 导入对象** | FAIL | exit=1 ✅（见 79.3） |
| (e) 空未定义符号表 | FAIL | exit=1 ✅ |
| (f) 文件不存在 | FAIL | exit=1 ✅ |
| (g) **`nm` 不在 PATH** | FAIL | exit=1 ✅ |

第 (g) 条尤其重要：**仪器死了必须拒绝放行**，而不是「0 个未定义符号 ⇒ 通过」。

### 79.3 审查指出的问题，与我的逐条处理

1. **【真实盲区·已修】守卫漏了 `__imp__xstart`。**
   守卫原来只精确匹配 `^xstart$`，不检查 `__imp__xstart`。
   审查者构造了「同时导入 `xstart_xmedia` 和 `__imp__xstart`」的对象，
   **守卫 exit=0 放行**了。
   而 `DECLARE_REX_FUNC(name)` 展开成 `REX_EXTERN(name)` **和** `REX_EXTERN(__imp__##name)`，
   `##` 的操作数**不被再次宏展开** ⇒ `-Dxstart=xstart_$m` **改不动** `__imp__` 形式
   （这正是 `build-facades.sh` 要用 `objcopy --redefine-sym` 的原因）。
   ⇒ **同一个 bug 的另一种拼法，守卫当时是瞎的。**
   **已修**：守卫现在同时检查宿主表的 `__imp__xstart` 与归档的 `__imp__xstart`，
   并补了 (d) 用例作为阳性对照。
2. **【措辞·已改】**「宿主表导入的**恰好**是 `xstart_$m`」不准确 ——
   实际实现是「**恰好一个** `xstart_$m` + **零个**裸 `xstart`」，
   对象另有 3245/6762 个未定义符号完全不受检查。
3. **【精度·已改】「worker 卡在 `sub_824843E8` 内部」是推断，不是直接观测。**
   线程快照显示 worker 的 `lr = 0x82CBCC60`，而 `ctx.lr` 是**最后一次 `bl` 的返回地址**，
   **不是当前 PC**；PC 环最后一项是 `sub_82CBCC58`，而 `0x82CBCC58`
   **不在** `sub_824843E8` 的直接调用目标里（其 `0x82cb*` 目标为 `56c8`/`5768`/`2df0`/`0370`）。
   ⇒ **已改口径**：
   **硬结论**是「worker 对 `sub_824843E8` 的调用**没有返回**」
   （`sub_824843E8` = 1，其后三个直线调用全 = 0，且释放前无分支）；
   「它在 `sub_824843E8` 内部的哪一行」**尚未定位**。
   「释放从未执行」这个承重结论**不受影响**。
4. **【槽地址·审查者算错，我按源码裁决】**
   审查者称「`sub_8315E8A8` 写的是 `0x832EA404`（`r11 = 0x832E4000 + 0x6404`），
   而 `0x832E6404` 是另一个真实槽（主线程等待槽）」。
   **我回源码核对后不采纳这条**：三处（创建 `recomp.160.cpp:40684`、
   等待 `recomp.186.cpp:4060`、释放 `recomp.133.cpp:3660`）
   用的是**完全相同**的表达式 `lis r11,-31954` + `addi r3,r11,25604`，
   而 `-31954` 的 16 位补码是 `0x832E` ⇒ `r11 = 0x832E0000` ⇒ **同一个槽 `0x832E6404`**。
   审查者把基址算成了 `0x832E4000`（差 0x4000）。
   ⇒ **子 Agent 的结论要按前提逐条核对，不是按口气接受。**
   （第二个 ctor `sub_831C9BC8` 用 `addi r3,r11,-17644` ⇒ 另一个槽 `0x834ABB14`，
   所以 `sub_82C00E10 = 2` 确实是「两个不同槽各建一次」，不是覆盖 —— 这条两边一致。）
5. **【范围·已改】**「根因」这个标签要限定：
   它是「**初始化整体跑两遍**」的根因，**不是死锁的根因**。
   已在权威文档标题下加限定语，避免下游把「§77 = 死锁已定位」当结论。
6. **【守卫诊断·已改】** 守卫在一次实测里对一个有 340,472 个已定义符号的归档
   报「has NO defined symbols」，隔离重测才给出正确理由。
   属 **fail-closed**（不会漏放行），但错误信息误导；已加强为空表即拒。
7. **【死代码·已改】** `link-trace.sh` 里 `|| { echo "facade guard failed for $m"; ... }`
   永不触发（守卫内部直接 `exit 1`）。已加注释说明保留它的理由（守卫函数本身被改名时仍要响亮）。
8. **【构建记录·已记】** `out/rebuild-facades-and-link.log` 是更早一次**失败**构建的产物
   （尾部写着 `ELF MISSING -- the link did not produce one`），**不要**用它佐证本次构建。

### 79.4 全模块碰撞普查补记

`out/fh1-facade/collisions.txt` 当年是 `comm -12 defined-xmedia defined-speech` 算的 ——
**它只比较两个 facade，从没和游戏比过**。这正是 `xstart` 在它眼皮底下活下来的原因。

用 `nm` 重新做三方普查后：

* **强-强碰撞 = 0**；**guest 地址编码（`sub_*`）碰撞 = 0**；
* 除了 `xstart` / `__imp__xstart`，**没有别的符号必须模块私有**；
* 但还有 **472 个 thunk 符号**跨模块共享（游戏 `T`、facade `W`）⇒ facade 全部绑定到
  **游戏的** thunk 体。其中 **417/472 的体不一致** ——
  差异**不是**模块常量（客机源码相同，同样的寄存器搬运与栈偏移），
  而是**游戏自己的** `default/pinyon_shift_pch.h` 给 `REX_LOAD_U32` 包了一层 `FH1_SWEEP(x)`
  （facade 的 pch 里 `FH1_SWEEP` 命中数为 0）。
  ⇒ **facade 的客机代码跑的是游戏那份带插桩的 thunk**：
  客机语义相同，但**游戏的普查会看到 facade 的客机流量**。
  这是**插桩正确性**问题，不是客机正确性问题；
  但也意味着「以后改游戏的 thunk 体，会静默改变 facade 的行为」。
  ⇒ `build-facades.sh:270-274` 那句注释措辞不准，应改为
  「客机语义相同，差异只来自主标题的插桩」。

### 79.5 一个潜伏的撞车陷阱

`pinyon_shift_register.cpp` 的 `ReXModule_Register` / `ReXModule_GetImageInfo`
是 `extern "C"` 的模块级入口，**xmedia 与 speech 用同一个名字**。
现在三个归档里都没有它们（register.cpp 被排除），所以还不是问题；
但**一旦 register.cpp 被编进任意一个 facade**，两个 facade 就会撞车。
`PPCImageConfig` / `PPCFuncMappings` 同理（三个归档里命中数都是 0）。

## 80. ★★ 最终二进制复验，并更正 §78.1 的一个过度声称

2026-10-20 深夜，接 §79。

### 80.1 为什么还有这一节

§79 之后给守卫补了 **`__imp__xstart` 盲区**（§79.3 第 1 条），
于是**重新链接**了 NRO。新 NRO 必须**自己再验一遍**——
「体积相同」不等于「二进制相同」，「上次验过」也不等于「这次验过」。

* 重新链接：`LINK OK`，ELF `text 134662993 / data 984344 / bss 2580280`，
  **NRO 135,675,960 B**（与上一版同尺寸）。
* 守卫在真实树上再次通过（新增的 `__imp__xstart` 检查也通过）：
  `guard(xmedia): OK (host table imports xstart_xmedia, no bare xstart/__imp__xstart; ...)`。
* 新跑三轮：**fnw85-01/02/03**。

### 80.2 复验结果

| # | 判据 | 期望 | fnw84 ×3 | **fnw85 ×3** |
|---|---|---|---|---|
| 1 | `xstart` | = 1 | 1 | ✅ **1** |
| 2 | `sub_82A7C738`（构造表遍历） | = 1 | 1 | ✅ **1** |
| 3 | `sub_8315E8A8`（信号量 ctor） | = 1 | 1 | ✅ **1** |
| 4 | `sub_82C00E10`（创建） | = 2 | 2 | ✅ **2** |
| 5 | `sub_82C00E50`（释放） | > 0 | 0 | ❌ **0** |
| 6 | `XSTART-ENTRY-PROBE` | n = 1 | 1 | ✅ **1** |
| 7 | `CTORWALK-ENTRY-PROBE` | n = 1 | 1 | ✅ **1** |
| 8 | `INDIRECT-TARGETS` 命中 | 0 | 0 | ✅ **0** |

**6 轮（fnw84 ×3 + fnw85 ×3）的 8 项关键行逐项一致。**
死锁仍然存在，第 5 项仍然红。

### 80.3 ⚠️ 更正 §78.1 的一句过度声称

§78.1 写的是「**三轮 `fn_watch_total` 完全相同**（338,329）」。
这**对 fnw84 成立**，但**不是这个构建的性质**：
fnw85 的三轮是 **338,001 / 338,011 / 338,329**（极差 328，≈ **0.1%**）。

⇒ 不变的是**那 8 项关键行**，**不是聚合总数**。
`fn_watch_total` 是 125 行计数的和，里面有若干高频行
（如 `sub_82A81080` 十万量级），所以它天生有 run 间的微小抖动。

⚠️ **这条正好说明为什么判据要挑「关键行」而不是「总数」**：
总数会抖（0.1%），关键行不会（6 轮逐项一致）。
旧构建里那个 671,614 vs 467 的 1400 倍差是**退化轮**，
与这里的 0.1% 抖动是**两件事**，不要混为一谈。

⇒ **纪律追加**：写「N 轮完全一致」之前，先确认这句话指的是**哪一个量**。
把聚合总数的一致当成结论的不变量，是很容易犯、也很容易漏掉的错。

### 80.4 收尾状态

* **已修**：「初始化整体跑两遍」的根因（facade 的链接期符号撞车），
  含回归守卫与生成器自包含化。
* **已消除**：主线程等的句柄与释放的句柄错位
  （槽 `0x832E6404` 修复前 = `F8000404`，修复后 = `F80003C4` = 主线程捕获的那个）。
* **未解**：死锁。硬结论是「**worker 对 `sub_824843E8` 的调用没有返回**」
  （其后三个直线调用全为 0，释放前无分支）；
  「它在 `sub_824843E8` 内部的哪一行」**尚未定位**
  （线程快照的 `lr` 是最后一次 `bl` 的返回地址，不是当前 PC）。
* **下一个具体入口**：`sub_824843E8`（`recomp.72.cpp:1146-7503`，6358 行）
  内部两处 `sub_82C00EC8`（带超时等待，等的是**栈上局部对象** `r1+96` / `r1+152`）。

## 81. ★★★★ 卡点重新定位：临界区是清白的，worker 在**自旋等一把锁**

2026-10-21 凌晨，接 §80。

§80 结束时，死锁的唯一未定位处是「worker 对 `sub_824843E8` 的调用没有返回」。
这一节把范围收得更窄，同时**作废三条已经过时的说法**（其中两条是我自己刚写下的）。

### 81.1 作废一：上一轮的卡点诊断 `sub_82CBCC58` **不是**过期，而是**只对部分轮次成立**

`sub_82CBCC58` 的寄存器捕获探针仍接在客机 TU 里
（`pinyon_shift_recomp.64.cpp:27128/27136` → `fh1_cbcc58_probe`）。
fnw85-01 的日志里是 `CBCC58 total=0`（一次都没进），
但 **fnw86-01 的 worker 终态 `ctx.lr = 0x82CBCC60` 就在 `sub_82CBCC58` 里**。

⇒ **不是「诊断过期」，是「诊断只对某些轮次成立」。**

### 81.2 作废二：我的中间推断「worker 卡在 `RtlLeaveCriticalSection` 内部」是错的

我先从 `ctx.lr = 0x82410698`（`bl __imp__RtlLeaveCriticalSection` 的返回标签）
推出「worker 正卡在这个宿主函数里」，并用 `ctx.lr ≠ caller_r12` 佐证「它没返回」。

**这一步错了。** `ctx.lr` 只是**最后一次 `bl` 的返回地址**，正常执行时它就停在那里；
`ctx.r12` 是**调用者**的返回地址（序言 `mflr r12` 存的），两者本来就可以不同。
⇒ **`ctx.lr ≠ r12` 推不出「函数没返回」。**

⇒ **教训**：`ctx.lr` **不是**当前 PC（这个坑本文件更早的节已经记过一次，
我在同一条链上又踩了一次）。**只有「某个 `bl` 之后再无新的 `bl`」才能限制代码位置。**

### 81.3 作废三：「卡点逐轮会变」——它**不是**逐轮随机

| 轮次 | worker 的 `ctx.lr` | 落点 |
|---|---|---|
| fnw83-03 / fnw84-01 / fnw85-01 / fnw85-02 | `0x82410698` | `sub_8240ACB0` 里，紧跟一次**临界区 leave** 之后 |
| fnw85-03 / fnw86-01 | **`0x82CBCC60`** | **`sub_82CBCC58` 里**，`__savegprlr_29` 的续跑标签 |
| fnw87-03 | — | **退化样本**（worker 根本没启动） |

⇒ 「停点不同」不是随机，是**同一个自旋过程的不同采样点**：
worker 在 `sub_824843E8` 的子树里**反复绕**，每轮快照落在不同的指令上。

### 81.4 新证据：宿主侧临界区分步探针（fnw86）——**临界区是清白的**

在**从源码重编**的 SDK TU
`.local/pinyon-shift/.local/rexglue/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp`
（`link-trace.sh` 的 REBUILD 清单里有
`kernel_xboxkrnl_xboxkrnl_rtl.o:src/kernel/xboxkrnl/xboxkrnl_rtl.cpp`）
里给 `RtlLeaveCriticalSection_entry` 加了一个**无锁环形缓冲**分步探针：

```
step 0 进入函数        step 4 depth 检查落空
step 1 CriticalSectionFor() 之后（table_mutex 已拿到）   step 5 xeKeSetEvent 之前
step 2 state.mutex 已拿到   step 6 xeKeSetEvent 之后
step 3 owner 检查通过   step 7 即将返回
```

环形缓冲的 dump 由**项目侧心跳**（`fh1_switch_main_extdata.cpp`）调用，
写进**已有的** `sdmc:/fh1_critsec.log`（不新开文件、不改格式、不改控制流）。
SDK 侧用 `extern "C" void fh1_cs_leave_probe_dump()` 暴露，
项目侧用**弱引用**声明（`__attribute__((weak))`），旧 SDK 归档也能链。

**fnw86-01 的结果（逐字）**：

```
CS-PROBE seq=151253 step=0 cs=40100618 owner=FFFFFFFF me=FFFFFFFF
CS-PROBE seq=151254 step=1 cs=40100618 owner=FFFFFFFF me=30032018
CS-PROBE seq=151255 step=2 cs=40100618 owner=30032018 me=30032018
CS-PROBE seq=151256 step=3 cs=40100618 owner=30032018 me=30032018
CS-PROBE seq=151257 step=4 cs=40100618 owner=30032018 me=30032018
CS-PROBE seq=151258 step=5 cs=40100618 owner=00000000 me=30032018
CS-PROBE seq=151259 step=6 cs=40100618 owner=00000000 me=30032018
CS-PROBE seq=151260 step=7 cs=40100618 owner=00000000 me=30032018
CS-PROBE dumped=32 seq_max=151260
CS-PROBE dumped=0  seq_max=151260      ← 之后连续 14 次心跳
```

**读出来的三件事**：

1. **临界区路径完全健康。** worker（`me=30032018`）的 leave 走完 **step 0→7 全程**，
   既没卡在 `table_mutex`，也没卡在 `state.mutex`。
   ⇒ **「卡在宿主某把锁上」这个候选被排除**（该 TU 里没有锁死）。
2. **全程 151,260 次 leave，之后整个进程再没有一次临界区活动**
   （连续 14 次心跳 `dumped=0`）—— 不只是 worker，**整个客机都静下来了**。
3. **「没有 `bl` 就没有宿主调用」这条推理只在单轮里成立**：
   fnw85-01 的 worker 在 leave 之后没有再 `bl`（`ctx.lr` 停在 leave 的返回标签），
   但 fnw86-01 的 worker 在 `sub_82CBCC58` 里 —— 那里**有**后续 `bl`（`0x82CBCD10`）
   却**从未到达**。

### 81.5 源码侧：worker 绕的是一把**锁表**，步长 40

`sub_82410630`（`recomp.137.cpp:250-423`）是一把**按索引取锁的锁表**：

```
r30 = r3 & 0xFFFF                 ← 锁索引
r11 = r30 * 40                    ← 每把锁 40 字节
r31 = r3 + r11 + 4                ← 锁结构地址
bl __imp__RtlEnterCriticalSection(r31)
r3 = [r31+36]; bl sub_82CC5F48(r3, r30)   ← 取锁；返回 65535 表示失败
[r31+32] = r3
cmp r3, 65535
  ≠  → goto loc_824106B4
  =  → r30 = 0; bl __imp__RtlLeaveCriticalSection(r31); return 0
```

而 `sub_82CBCC58` 按项目 2026-10-06 的注释是「**在一个 40 字节步长的数组上紧循环**」。

⇒ **两者的步长都是 40 ⇒ 它们看的是同一张锁表。**
`sub_82410630` = 「按索引取一把锁，取不到就放弃返回 0」，
`sub_82CBCC58` = 「扫这张表找一把能用的」。

⇒ **新假设（下一步要证的）**：
worker 在 `sub_82CBCC58` 里**自旋等一把锁**，而那把锁的持有者**永远不会释放**。
候选持有者：主线程（它在 `NtWait` 上等 worker 的信号量）——
**锁 / 信号量的经典反转**。

### 81.6 下一刀（已经很具体了）

1. **给锁表加持有者探针**：`sub_82CC5F48`（取锁）返回 65535 时，
   把**该锁索引、锁结构地址、当前 owner** 打进日志；
   并在 `sub_82CBCC58` 的循环里打印它正在等的那一把。
   ⇒ 直接得到「worker 在等哪把锁、那把锁归谁」。
2. **核对宿主语义**：客机的 `sub_82CC5F48` 要的是「**试一下**」，
   而宿主 `RtlEnterCriticalSection_entry` 在 `state.owner != 0` 时
   会 `state.cv.wait(lock, ...)` **永久等**。
   若客机期望 try 语义而宿主给的是**阻塞**语义，
   worker 就会**持着 CS 永久等在 `cv.wait`** ——
   这与「leave 完成后全进程静默」并不矛盾，而且**可修**。
   ⇒ **优先查这条**：它是「宿主语义 ≠ 客机语义」的典型。
3. 注意 `fnw87-03` 是**退化样本**（worker 根本没启动），
   **退化轮不下判决**；判定必须用 worker 确实启动过的轮次。

## 82. ★★★★ 更正 §81.1，并把 `sub_82CBCC58` 的源码解出来

2026-10-21，接 §81。

### 82.1 ⚠️ 更正 §81.1：「`CBCC58 total=0` ⇒ 一次都没进」是**错的**

§81.1 写的是「fnw85-01 的日志里 `CBCC58 total=0`（一次都没进）」。
**那是我读了日志的**前几行**（早期 pass 的瞬时值），不是最后一个 pass。**
这正是 §78.2 里刚写下的那条纪律（「读这类日志必须取最后一个 pass」）——
**我在同一条链上又犯了一次。**

正确的读法（取最后一个 pass）：

| 轮次 | `CBCC58 total`（末次 pass） | worker 的 `ctx.lr` |
|---|---|---|
| fnw85-01 | **8,088** | 0x82410698 |
| fnw85-03 | **8,118** | 0x82CBCC60 |
| fnw86-01 | **8,118** | 0x82CBCC60 |

⇒ **`sub_82CBCC58` 进入了约 8,100 次** —— 它是**热自旋**，不是「一次都没进」。
⇒ §81 的「作废一」**作废**：上一轮的 `sub_82CBCC58` 诊断**没有过期，它是对的**。

### 82.2 环缓冲里早就躺着自旋现场

`fh1_cbcc58_probe` 的 32 项环（`stage=0` = 调用前，`stage=1` = 调用后）末几条：

```
CBCC58 seq=8083 stage=0 r1=7001FA30 r3=832DF4D0 r4=2E01BE40 r6=83487ABC r7=00000001 r8=00000144 r11=00000001 lr=82449688
CBCC58 seq=8084 stage=1 r1=7001FA30 r3=832DF4D0 r4=2E01BE40 r6=83487ABC r7=00000001 r8=00000144 r11=00000001 lr=82CBCC60
CBCC58 seq=8085 stage=0 r1=700ADF40 r3=832DF4D0 r4=2E01C9A0 r6=83487AC8 r7=00000001 r8=00000150 r11=00000001 lr=82449688
CBCC58 seq=8086 stage=1 r1=700ADF40 r3=832DF4D0 r4=2E01C9A0 r6=83487AC8 r7=00000001 r8=00000150 r11=00000001 lr=82CBCC60
CBCC58 seq=8087 stage=0 r1=700ADEF0 r3=832DF4D0 r4=2E01C9E0 r6=83487AC8 r7=00000001 r8=00000150 r11=00000001 lr=82449688
CBCC58 seq=8088 stage=1 r1=700ADEF0 r3=832DF4D0 r4=2E01C9E0 r6=83487AC8 r7=00000001 r8=00000150 r11=00000001 lr=82CBCC60
```

* `r1` 区分调用者：`0x7001FA30` 一个线程，`0x700ADF40`/`0x700ADEF0` 另一个
  （**worker 的栈帧就在 `0x700ADE*`**）；
* `r3` 每次都相同 ⇒ 它是**被扫描数组的基址**；
* `r4` 每次都变（`0x2E01BE40` / `0x2E01C9A0` / `0x2E01C9E0`）⇒ **宿主指针**；
  而 `0x2E01xxxx` 正是本项目早前记录过的「**未映射宿主地址**」那一带
  （`0x2E008500` 等）—— **这条线值得单独查**；
* `r8` 每次 +12（`0x144` → `0x150`）⇒ **12 字节步长的偏移**；
* `r6` 落在 `0x83487ABC..0x83487AC8`。

### 82.3 `sub_82CBCC58` 的源码解出来了（recomp.64.cpp:27106-27335）

```
sub_82CBCC58(r6 = descriptor, r4 = host ptr, r3 = array base, r7 = index):
  r11 = lhz(r6+4)            ← descriptor 里的两个 u16 索引
  r7  = lhz(r6+6)
  r31 = lhz(r6+0)
  r11b= lhz(r6+2)
  r10 = r3 + r7*40           ← ★ 40 字节步长数组，基址 = r3
  r10 = lwz(r10 + 40)        ← 下一个 40 字节项的第一个 u32
  r10 = 4096 / r10           ← ★★ 令牌桶限速（4096 除以速率）
  if (r7+1 != r10) goto slow_path
  r10 = lwz(r30 + 32) ; if (r5 != r10) skip ; sth r11b, 32(r30)
  r10 = 0x83480000 + 31096 = 0x83487978
  if (r11 != 65535) { r9 = r11*12 ; sth r31, (0x83487978 + r9) }   ← ★ 12 字节步长表
```

⇒ **三张表要分清**（我先前把后两张搞反了）：

| 表 | 地址 | 步长 | 含义 |
|---|---|---|---|
| 40 字节步长数组 | `r3` = **0x832DF4D0** | 40 | 被扫描的连接/对象数组 |
| 12 字节步长表 | **0x83487978** | 12 | 按 descriptor 里的 u16 索引写入 |
| 4 项 × 8 字节表 | **0x83487954** | 8 | `sub_82CC5F48` 的资源池（state/owner/value） |

⇒ **`0x832DF4D0` 不是 12 字节步长那张表**（我口头说过一次，已更正）。
**12 字节那张在 `0x83487978`。**

⇒ 而 `sub_82CC5F48` 的 4 项表在 `0x83487954`，**两者相邻但不重叠**
（4 项表占 `0x83487954..0x83487973`）。
⇒ **`r6` 指向的 `0x83487ABC` 又是另一个对象**（`r6+0/+2/+4/+6` 是四个 u16）。

⇒ **`r4` 是每次都变的宿主指针**，而 `sub_82CBCC58` 把它写进 40 字节数组项的
`+0` 处（`sth r11, 0(r4)`）—— 也就是**把客机侧的索引写进宿主对象**。

### 82.4 「65535 是宿主哨兵」这条假设**不成立**（别写进记录）

`sub_82CC5F48` 与 `sub_82CBCC58` 里的 65535 是**客机自己那张表的哨兵**
（`state u16 == 0xFFFF` = 空闲），**与宿主 `X_RTL_CRITICAL_SECTION::lock_count`
（宿主写 -1 / 0xFFFFFFFF）毫无关系**。
⇒ **「宿主用 -1、客机比 65535 ⇒ 语义不匹配」这条假设是错的**，我一度准备写进文档，
读源码后放弃。

### 82.5 下一刀

`sub_82CBCC58` 是**间接派发**进来的（**没有直接 `bl` 调用点**），
worker 在里面**反复扫描 40 字节步长数组、并受令牌桶限速**，
8,100 次都没有成功 ⇒ **它要在这张表里找的东西一直找不到。**

剩下的问题已经很窄：

1. **它到底在找什么？** 读 `sub_82CBCC58` 的 `slow_path`（`loc_82CBCD14` 起）
   与它真正的调用方（派发表里 0x82CBCC58 那一格指向谁），
   找出「成功」的条件是什么。
2. **那张 40 字节数组（基址 `0x832DF4D0`）里缺了什么？**
   探针要打印它在扫的那几项的内容（12 字节步长那张表在 `0x83487978`，
   40 字节那张在 `r3`）。
3. **顺手查 `r4` 那个宿主指针**：它落在 `0x2E01xxxx`，
   正是本项目早前记下的「未映射宿主地址」那一带。
   若 `r4` 指向未映射页，宿主侧的解引用会怎样？

**一句话**：初始化重复这个根因已经修掉并验证；死锁的**最后一个未定位点**，
现在收敛到「`sub_82CBCC58` 在 40 字节步长数组里反复找一个永远找不到的东西」。

## 83. ★★★★★ 自旋的机制查清了：计数器被反复重置，精确等式永远差一步

2026-10-21，接 §82。

把 `fh1_cbcc58_probe` 从「两次寄存器快照」扩成
**stage 0（调用前）/ stage 1（调用后）/ stage 2（函数体之后）**，
并每次附带 **96 个字**的内存快照（pool 项、4 项表、至多 12 个链指针、
40 字节数组项、以及客机自己的判决字段），一次运行就把自旋机制钉死了。

### 83.1 先作废一个假设：4 槽表**没有**满

§82 猜「`sub_82CC5F48` 的 4 槽资源池满了、槽永远不释放」。
**数据推翻它**：

```
CBCC58-T seq=1493 tbl=0005/0050/00000012  FFFF/0000/00000000  FFFF/0000/00000000  FFFF/0000/00000000
```

⇒ 4 槽里 **3 槽空闲**（`state = 0xFFFF`）；占用的两槽 owner 是 **16 位**的
`0x0050` / `0x0010`，**不可能是 worker（0x30032018）**。
⇒ 「表满」不成立，「等一把不会释放的锁」这个说法也不成立。

### 83.2 真正的机制：精确等式 + 被重置的计数器

`sub_82CBCC58` 走的是 **12 字节步长的 pool（`0x83487978`）**，成功判据是**精确相等**：

```
pool[page].f6 + 1  ==  4096 / elem[+40]
```

（右边是那个 **令牌桶限速**：容量 = 4096 / 速率。）

**两条事实让它不可达：**

| # | 事实 | 证据 |
|---|---|---|
| a | **每一次尝试的回退链都是空的** | `pool[page].f2 == 0xFFFF`，**104/104 次**；日志里 **0 条** `CBCC58-C` |
| b | **计数器被钉住** | 函数体**确实**自增（pre→post 差值集合 = `{1: 103}`，**103/103 次都是 +1**，由新增的 stage-2 后置探针证明），但**下一次尝试的 PRE 等于上一次尝试的 POST**（连续 12 对同 page 配对全部如此）⇒ **条目在两次尝试之间被重新初始化** |

⇒ 于是**同样的操作数被无限重复求值**，等式永远差一步。
104 次里等式成立 **6 次**；而 **worker 卡住的那几条永远不可能成立**：

```
cur1=510  vs 容量 512     ← 差 2
cur1=93   vs 容量 128     ← 差 35
```

### 83.3 逐字的关键行（fnw88-01-20261021-022937）

```
CBCC58-X seq=1477 stage=0 r5=00000000 page=FFFF/FFFF/0018/01FD/0008/0001 cur1=510 head=FFFF verdict=3
CBCC58-X seq=1479 stage=2 r5=00000000 page=FFFF/FFFF/0010/01FE/0008/0001 cur1=0   head=FFFF verdict=0
CBCC58-X seq=1480 stage=0 r5=0000000F page=000E/FFFF/0480/005C/0020/0001 cur1=93  head=FFFF verdict=3
CBCC58-X seq=1482 stage=2 r5=0000000F page=000E/FFFF/0460/005D/0020/0001 cur1=0   head=FFFF verdict=0
CBCC58-T seq=1493 tbl=0005/0050/00000012 FFFF/0000/00000000 FFFF/0000/00000000 FFFF/0000/00000000
CBCC58-E seq=1493 ebase=832DF4F8 w6..11=00000001,30012018,0000000F,0000000F,00000020,01010000
```

注意 stage 0 与 stage 2 之间，**`cur1` 从 510 变 0**、pool 项的字段也变了
（`0018/01FD` → `0010/01FE`）⇒ **条目确实在两次调用之间被重写**。

而 `CBCC58-E` 那行里的 **`30012018` 是主线程**的 guest object
（主线程 = `F8000014 guest=30012018`；worker = `F80003E4 guest=30032018`），
⇒ **worker 扫描时命中的是主线程的那一条记录**。

### 83.4 现在唯一的问题：**谁把那个计数器重置了？**

自增的是 worker，被重置的是别的东西。要找的是
**「在两次尝试之间把 `pool[page].f6`（以及同条目的其它字段）重新初始化」的那个写者**。

可走的刀：
1. 在 pool 条目的那个字段上**加写监视**（客机侧）：记录每次写入的
   **写者函数 + 调用点**。这一刀直接回答「谁在重置」。
2. 或者：既然 `pool[page].f2 == 0xFFFF`（链头空）**104/104 次**，
   先查**那条回退链本该是什么**、以及**为什么一直是空** ——
   如果链头本来就不该是 `0xFFFF`，那 (a) 与 (b) 可能是**同一个原因**。

### 83.5 两处口径订正

* **`CBCC58 total` 计的是探针调用次数**（每次客机调用探 3 次），
  所以 §82 的「8,088 次」实际是 **≈4,044 次客机调用**，不是 8,088。
* `sub_82CBCC58` **确实有直接调用点**：`recomp.82.cpp:461`，在 `sub_82449608` 里
  （调用方的返回地址 `0x82449688` 与探针记录的 `lr=82449688` 对得上）。

### 83.6 这一晚的净结果（写给下一个接手的人）

| | 状态 |
|---|---|
| 「初始化跑两遍」的根因 | **已找到、已修、已验证**（6 轮，8 项判据 7 项 PASS） |
| 句柄错位 | **已消除**（槽 `0x832E6404` 现在 = `F80003C4` = 主线程在等的那个） |
| 宿主临界区 | **已排除**（8 步探针：151,260 次 leave 全走完 0→7） |
| 自旋的**位置** | **已确定**：`sub_82CBCC58`（`recomp.64.cpp:27106`），间接/直接两条路都可达 |
| 自旋的**机制** | **已确定**：精确等式 `pool[page].f6 + 1 == 4096/elem[+40]`，而计数器每次尝试后被重置 |
| 自旋的**对象** | 主线程的那一条记录（guest object `0x30012018`） |
| **还差一步** | **谁重置了计数器**（⇒ 谁在两条尝试之间重写 pool 条目） |

**下一刀非常窄**：在 pool 条目的那个字段上加**客机侧写监视**，
报告**写者函数 + 调用点**。这比再加一个只读的探针更直接——
它能一次给出「谁在重置」和「为什么」。

## 84. ★★★★★★ 写监视定案：自旋是「精确等式」，而**释放路径压过了自旋路径**

2026-10-21，接 §83。

§83 留下的问题是「**谁在两次尝试之间重置计数器**」。
把 `POOLWATCH` 写监视（23 个插桩点，3 个客机 TU）跑起来之后，答案出来了 ——
**而且和 §83 的假设不一样**。

### 84.1 计数器字段 = pool 条目的 `entry+6`（f6）

| | 地址 | 步长 |
|---|---|---|
| pool | **0x83487978** | 4096 项 × 12 字节，6 个 u16 字段 f0/f2/f4/**f6**/f8/f10 @ +0/+2/+4/**+6**/+8/+10 |
| 4 字节表 | **0x83487954** | 4 项 × 8 字节（**与 pool 不相交**） |

### 84.2 全树只有三个写者（静态枚举，带阳性对照）

| file:line | 函数 | 写 f6 为 | 次数 | 自旋窗口内 |
|---|---|---|---|---|
| recomp.64.cpp:27300 | **`sub_82CBCC58`**（自旋器） | **f6 + 1** | 421 | **全部 spin=1** |
| recomp.137.cpp:409 | **`sub_82410630`**（释放路径） | **f6 − 1** | **1048** | 全部 spin=0 |
| recomp.74.cpp:23618 | **`sub_82CC5F48`**（分配器，整条重写） | **4096/r27 = 容量** | 16 | 全部 spin=0 |

只写 f0/f2/f10、不碰 f6 的：`sub_82CC5E58`（**受一次性标志位保护**，
`0x834A0000+13736` bit0，`recomp.75.cpp:251-259` ⇒ 启动期只跑 1 次）、
`sub_82CBC940`、`sub_82CBCDC8`、`sub_82CBC9F8`。

**候选排除（两条我上一节押的宝都被数据否掉）**：
* `sub_82CBC8B8`（recomp.52）写的是 **4 字节表**：`r11 = 表基址 − 4`，
  所以 `r11+6 = 0x83487956` = 表[0].f2，**不是 pool**；
* `sub_82CC5E58` 写 f0/f10 且只跑 1 次。

### 84.3 决定性数据（原文）

```
POOLWATCH total=3174 ring=2048 anomalies=369
POOLWATCH seq=4  wid=2 fn=sub_82CC5F48(recomp.74) addr=8348797E page=0 off=6 val=512 lr=82CC60F0 r12=82CC60F0 spin=0 spinid=0
POOLWATCH seq=8  wid=3 fn=sub_82410630(recomp.137) addr=8348797E page=0 off=6 val=511 lr=82410680 r12=82410680 spin=0 spinid=0
POOLWATCH seq=19 wid=3 fn=sub_82410630(recomp.137) addr=8348797E page=0 off=6 val=510 lr=82410668 r12=8240AD08 spin=0 spinid=0
POOLWATCH seq=58 wid=1 fn=sub_82CBCC58(recomp.64)  addr=834879AE page=4 off=6 val=340 lr=82CBCC60 r12=82449688 spin=1 spinid=1
POOLWATCH seq=3167 wid=1 fn=sub_82CBCC58(recomp.64) addr=834879D2 page=7 off=6 val=256 lr=82CBCC60 r12=82449688 spin=1 spinid=420
POOLWATCH seq=3171 wid=1 fn=sub_82CBCC58(recomp.64) addr=8348797E page=0 off=6 val=510 lr=82CBCC60 r12=82449688 spin=1 spinid=421
```

**同页相邻两次自旋采样之间的 f6 差分直方图**：

```
+0 ×341   −1 ×12   −2 ×5   −3 ×6   −4 ×6   −5 ×2   −6 ×2   −12   −13   −92
```

⇒ **没有一个正值。**

### 84.4 机制

* 自旋器每次尝试把 **f6 + 1**，然后要求 **恰好等于容量**
  （`f6 + 1 == 4096 / elem[+40]`，右边是令牌桶容量）；
* 释放路径 `sub_82410630` 每次 **f6 − 1**；
* **释放 1048 次 vs 自旋 421 次** ⇒ 释放压过自旋 ⇒
  f6 长期停在「容量 − 1~2」⇒ **精确等式几乎永远不成立**
  （worker 卡住时：读 339、写 340、比 341，**差一步**）。

⇒ **这是客机侧的槽位计数失衡，不是宿主侧问题。**
（宿主侧的递归、内存、线程、临界区，全部已排除。）

### 84.5 ⚠️ 订正我自己在 §83 里的说法

§83 写的是「计数器在两次尝试之间**被重新初始化**」。
**不准确**：它是**被逐次减 1**，不是被重置成常量。
而 §83 更早那句「计数器单调递增」也是错的（那是把
`post(N) == pre(N+1)` 误读成「连续性」的样本；全量 93 对里 **67 对是下降**）。

⇒ **教训**：判定「被重置」需要的是**正负号证据**（直方图里有没有正值），
不是「前后两次采样不相等」——后者同时兼容「连续递增」和「被重置」。

### 84.6 下一刀（很具体，而且只剩一个失衡要解释）

**为什么释放路径 `sub_82410630` 跑了 1048 次，而自旋器只跑了 421 次？**

这 627 次的差额就是**客机侧的槽位记账失衡**所在。三种可能，都要排：
1. `sub_82410630` 的某个分支在**没有真正占用槽位**的情况下也执行了 f6−1；
2. 自旋器的 +1 只在**部分**尝试里落地（自旋的 421 次 vs f6+1 的落地次数是否相等）；
3. 分配器 `sub_82CC5F48` 只跑 16 次，却把 f6 置成**容量**——
   也就是说「满」的判定被初始化成「一上来就满」，而释放路径在往回减。

⇒ 需要的仪器很窄：
* 在 `sub_82410630` 里给 **f6−1 的那个分支**加条件计数
  （它到底是「真的释放了一个槽位」还是「无条件减一」）；
* 在 `sub_82CC5F48` 里给**整条重写**加计数 + 打印它把 f6 置成了什么
  （前面已实测：16 次，值 = 容量）。

**这是纯客机代码的记账问题** ⇒ 修法方向也随之明确：
要么宿主侧少减一次（不成立，宿主没碰这个字段），
要么客机侧的重置/递减条件写错了 —— **后者需要看 `sub_82410630` 的分支条件**。

## 85. ★★★★★★★ 根因收口：f6 这个 u16 有**两个符号相反的写者**

2026-10-21，接 §84。

§84 问的是「为什么释放路径跑了 1048 次而自旋器只有 421 次」。
本节给出答案，而且**推翻了 §84 的命名**。

### 85.1 先纠正命名：`sub_82410630` 是**分配**路径，不是释放路径

它**弹 free-list**、写 f6 − 1、返回元素指针。
`[r31+32]` 不是「锁计数」，而是**当前页指针**（`0xFFFF` = 链空）。
（探针里沿用的 `wid` / writer-id 名字是旧名。）

⇒ §84 的「释放路径压过自旋路径」这个说法要改成：
**「分配路径（f6−1）压过自旋器（f6+1）」。**

### 85.2 实测（fnw92-06，4 轮里 2 轮满程）

| 量 | fnw92-04 | fnw92-06 |
|---|---|---|
| 分配路径进入 | 6108 | **6115** |
| ├ 路径 A（已持有）/ 路径 B（分配成功） | 6043 / 65 | 6050 / 65 |
| ├ 分配成功 / 失败 | 65 / **0** | 65 / **0** |
| └ f6−1 写（A / B） | 6043 / 65 | 6050 / 65 |
| 分配器进入（owner 命中 / 新建页） | 65 (35/30) | 65 (35/30) |
| f6 = capacity 重置 | 285 | 285 |
| 自旋器进入 / f6+1 / 测试采样 | 4043/4043/4043 | **4045/4045/4045** |
| f6−1 合计 / f6+1 合计 | 12295 / 8086 | **12309 / 8090** |
| `[r31+32]` 前后配对不符 | 6108 (**0**) | 6115 (**0**) |

⇒ **分配路径每次进入都写 f6−1，无一例外**（路径 C 一次都没发生 ⇒
「f6−1 次数 = 进入次数」）；**自旋器的 +1 必落，1:1**；
**宿主 `RtlEnterCriticalSection` 没碰客侧 `[r31+32]`**（6115 对前后配对全相等，0 不符）。

### 85.3 决定性算术（卡住的那一页 p15，elem size 32 ⇒ 容量 128）

```
分配器新建页      f6 = 128   (= 容量，重置)
分配路径 B        f6 = 127
分配路径 A 连降   f6 = 111
自旋器 +1         f6 = 112
分配路径再降      f6 = 111
```

⇒ **f6 被钉在 111 ↔ 112 的极限环里。**
判据要的是 `f6 == 127`，而 127 只在新建页后存在一瞬间 ⇒ **232 次测试 0 命中**。

**规律**：**只有两个写者势均力敌的页才能赢** ——
p7：f6−1 520 / f6+1 518（净 2）⇒ f6 ∈ [254,255] ⇒ **命中 19 次**；
凡是分配路径净胜**正好一页容量**（净 128 = cap）的页（p15/p23/p27/p2），
f6 被抽干到 5 / 46 / 13 / 110 ⇒ **命中恒 0**。

### 85.4 根因：**f6 的语义在两处代码里互相矛盾**

| | 把 f6 当作 | 证据 |
|---|---|---|
| 分配器 `sub_82CC5F48` | **剩余槽数** | 新建页写 `4096/r27` = **容量**（不是 0） |
| 分配路径 `sub_82410630` | **剩余槽数** | 每次 **f6 − 1**（消耗一个） |
| 自旋器 `sub_82CBCC58` | **已发槽数** | 每次 **f6 + 1**，判据 `f6 + 1 == 容量` |

**⇒ 同一个 u16，两套互斥的语义。**
而且**真实占用数根本不在 f6** —— 它在页内 free-list 链和 f4 游标里
（f4 = 页内下一个空位的字节偏移，分配器建链 32, 64, 96, …）。

### 85.5 ★ 关键推论：这是**重编译的转写错误**，不是原版游戏的 bug

**原版 Xbox 360 上这个游戏是能跑的。**
所以三处里至少有一处的语义在原版里不是这样。

⇒ **下一刀非常明确**：拿解密原映像反汇编这三个函数，
逐条与 recomp 比对，看**哪一条指令被转写错了**
（重点怀疑：`lhz` vs `lha` 的零扩展/符号扩展、`cmplw` vs `cmpw`、
`divwu` vs `divw`、`addic.` vs `addi` 的进位标志、以及 `sth` 的写入宽度）。

工具已就位：`eden-test/_scratch/disasm-target.py`、`decode-heads.py`、
`ab-original-vs-reimpl.ps1`；解密映像
`tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin`
（**大端**，`file_offset = guest_addr − 0x82000000`，这是本项目已验证的硬地标）。

### 85.6 顺带查实的第二个异常：f4 游标**倒退**

```
seq=3750  分配路径  pool[15].f4 = 544
seq=3751  自旋器    pool[15].f4 = 512      ← 倒退一格
```

⇒ 自旋器写的是**元素自身的偏移**，而分配路径写的是**下一个空位的偏移**；
两个写者抢同一个游标 ⇒ **同一个槽被发了两次**。
这条独立于 f6 的矛盾，但很可能同源（都指向「f4/f6 的写者归属错了」）。

### 85.7 修法方向（全部在客侧；等 §85.5 的比对结果再定稿）

1. **f6 只能有一个写者。** 二选一：要么 f6 只由自旋器写（+1）、
   分配路径不写；要么 f6 只由分配路径写（−1）、自旋器不写。
2. **判据必须与写者同义。**
   若 f6 = 已发槽数 ⇒ 分配路径应写 **f6 + 1**、新建页应写 **f6 = 0**；
   若 f6 = 剩余空槽 ⇒ 自旋器应写 **f6 − 1**、判据改为 **f6 == 0**。
3. **f4 游标也要单一归属**：写 free-list 的**后继**，不是元素自身偏移。
4. **定分支的一次实验**：把新建页的 f6 改 0、判据不动，
   看 p7/p4 是否从「命中 19/13」变成「每页最后一槽命中」。

**但优先级更高的第 0 步是 §85.5**：
**先证明是原版就这样，还是 recomp 转写错了。**
前者是「原版游戏本来就靠别的机制避免了这个矛盾」，
后者是「recomp 生成器有一条指令转写规则是错的」——
**后者的修法完全不同（要修生成器，不是改这一个函数）。**

## 86. ★★★★★★★★ 更正 §85：这三个函数**没有转写错误**，而是我把 f6 的语义**读反了**

2026-10-21，接 §85。

§85 说「f6 的语义在两处代码里互相矛盾」，并推出「原版能跑 ⇒ 必然有一处是
recomp 的转写错误」。
**用解密原映像逐条比对之后，这个框架整个不成立。**

### 86.1 逐条比对结果：**三个函数都是忠实的**

拿解密原映像（大端，`file_offset = guest_addr − 0x82000000`）与 recomp
逐指令对齐。**阳性对照**（这是让「无差异」这个结论可信的前提）：

| 函数 | 原版指令数 | 与 recomp **精确**一致 | 语义等价 | 未匹配 |
|---|---|---|---|---|
| `sub_82CBCC58` | 93 | **92** | 0 | 1（下一函数的 `mflr r12`） |
| `sub_82410630` | 71 | **68** | 1 | 1（`blr`，recomp 里是无注释 `return`） |
| `sub_82CC5F48` | 133 | **129** | 3 | 1（下一函数的 `mflr r12`） |

「语义等价」= capstone 的 `slwi r10,r10,12` ≡ recomp 的
`rlwinm r10,r10,12,0,19`，已用**回编码**独立验证。
所有 `sth`/`lhz`/`addi`/`addic.`/`divwu`/`cmplw` 字节都经**回编码比对**确认：

```
38870001  addi r4,r7,1        A0E60006  lhz r7,6(r6)      B0860006  sth r4,6(r6)
3546FFFF  addic. r10,r6,-1    7D5D5396  divwu r10,r29,r10 7F045040  cmplw cr6,r4,r10
B14B0006  sth r10,6(r11)      7D2BDB96  divwu r9,r11,r27  552A043E  clrlwi r10,r9,16
```

⇒ **「矛盾必然来自转写 bug」的前提，在这三处不成立。**

### 86.2 ★ f6 是「**仍然空闲的槽数**」（remaining），不是「已发槽数」

| | 原版做的事 | f6 语义 |
|---|---|---|
| 分配器 `sub_82CC5F48` | 建页时写 `4096/elem_size` | **remaining**（新页 100% 空闲）✓ |
| `sub_82410630` | **取槽**（pop 空闲链）：读 f4 → 取槽内「下一个」→ f4 = next；**f6 −= 1**；f6−1==0 ⇒ 该页摘出页链 | **remaining** ✓ |
| `sub_82CBCC58` | **归还槽**（push）：把旧 f4 写进被归还元素的槽；f4 = 被归还元素下标；**f6 += 1** | **remaining** ✓ |

**⇒ 三个写者在原版里完全自洽，没有「异类写者」。**

### 86.3 ⚠️ §85 的「111↔112 极限环」是**正常稳态**，不是 bug

按 remaining 解读：**归还 1 个 → 112，取 1 个 → 111** —— 这就是**一进一出的正常平衡**。
§85 把它读成「被钉住」是因为我用了 used 语义。

同理，「`f6+1 == 容量` 232 次 0 命中」**在原版里同样几乎不命中** ——
它只在**整页变空闲**时触发（可回收页）。**所以它根本不是异常指标**，
我用它当判据是错的。

⇒ **§85 整节作废。**

### 86.4 卡点因此换位：worker 卡在**归还槽**函数内部

`ctx.lr = 0x82CBCC60` = `bl __savegprlr_29` 的续跑标签；
`ctx.r12 = 0x82449688` = 调用者 `sub_82449608` 的返回地址。
⇒ worker 在 `sub_82CBCC58`（归还槽）里没出来。

而这个函数序言之后的第一个实质操作是：

```
L343  r3  = r4                ; r4 是【宿主指针】
L345  sth r11, 0(r4)          ; ★ 往宿主指针里写
```

**⇒ 新的一刀：那个 store 是不是 fault 了？**
探针里 `r4` **每次都变**：`0x2E01BE40` / `0x2E01C9A0` / `0x2E01C9E0` ——
**`0x2E01xxxx` 正是本项目追了整晚的「未映射宿主地址」那一带**
（此前记录过 `0x2E008500`、`0x155495C54`、`0x164696160`、`0x21E5343FE0`）。

**⇒ 这条线第一次和「未映射宿主地址」接上了头。**

### 86.5 顺带一条仍然有效的异常：f4 游标**倒退**

```
分配路径（取槽）  pool[15].f4 = 544      （= 下一个空位的页内偏移）
归还路径（push）  pool[15].f4 = 512      （= 被归还元素自身的偏移）
```

两者语义本来就不同（next vs 自身），**所以这未必是 bug** ——
但**同一个槽被发两次**这个现象仍然存在，值得在 §86.4 那条线上一起看。

### 86.6 这一晚的账（截至本节）

| | 状态 |
|---|---|
| 「初始化跑两遍」根因 | **已修 + 6 轮验证** |
| 句柄错位 | **已消除** |
| 宿主侧（临界区/递归/内存/线程/`[r31+32]`） | **全部排除** |
| 自旋点 | `sub_82CBCC58`（**归还槽**）—— **位置已知，语义已知** |
| f6 | **remaining**（空闲槽数），三个写者自洽，**无转写错误** |
| 「f6+1==容量 0 命中」 | **原版同样如此**，不是异常 |
| **下一步** | `sth r11, 0(r4)` 里的 `r4`（宿主指针，`0x2E01xxxx`）**是否未映射 / 是否 fault** |

## 87. ★★★★★★ 又一个假设被推翻；但暴露了一个更严重的仪器缺陷，并找到了真正的线索

2026-10-21，接 §86。

### 87.1 作废：`sth r11,0(r4)` **没有** fault，`r4` **不是**宿主指针

§86 猜「那个 store 往未映射的宿主指针写、所以卡住」。
**实测否掉**：

```
CBCC58-SUMMARY total_pre=4059 total_post=4059 total_ok=4059 total_miss=0 not_completed=0
CBCC58-S seq=20209 POST-STORE r1=7001F9C0 gva=2E01BE40 host=000000012E01BE40 val=0E60 back=0E60
   arena_base=2E000000 off_in_page=E40 IN-ARENA vmbase=0000000100000000
   translate=000000012E01BE40 same_as_recomp=1 committed=1 readable=1
```

* **每一次 store 都完成且真的落盘**（`pre==post`、`back==val`、`not_completed=0`）；
* `r4` 是**客机虚拟地址**（不是宿主指针），落在客机 arena `0x2E000000-0x2E020000`，
  宿主地址 = `0x100000000 + r4`；
* 44 个采样地址（main 34 + worker 10）**全部** `IN-ARENA` / `committed` / `readable`，
  且 `same_as_recomp=1`（重编译自己算的 `base+r4` 与宿主 `TranslateVirtual(r4)` 一致）。

⇒ **§86 的这条猜测作废。**
⇒ 另外「`0x2E01xxxx` 与之前那批未映射宿主地址同一片」也是**错的** ——
那批是 `0x21FFxxxx`（`0x21FFAD9FE0` 等），完全不同的段；`0x2E01xxxx` 是客机 VA。

### 87.2 ★★★ 但发现了一个**仪器缺陷**，它让一整轮结论作废

`fh1_cbcc58` 通道用 `thread_local` 暂存缓冲，**在 worker 线程上回读全是 0**，
而**同一次调用里寄存器参数完全正常**（`r4=2E01C9A0` 正常，由它派生的却是 0）。

⇒ **fnw89–fnw93 里「worker 的 pool entry 全零 / 未初始化」全是 TLS 假象。**
已改成**每次调用的局部数组**，worker 的数据现在是真的。

**教训**（已存进记忆）：**探针的暂存介质本身也要自证** ——
写一个哨兵、同一次调用里读回它；读回不是哨兵 ⇒ 通道坏了，不是数据为零。
「寄存器参数正常 + 派生缓冲全零」是**通道坏了**的典型指纹。

### 87.3 worker **不是**卡住，是在**循环**

多次心跳里 worker 的 `lr` 取到 **9 个不同值**
（`82449688` / `82411480` / `82C6AE60` / `82A7A8BC` / `82410698` / …），
栈帧是 `0x8240xxxx` 分配器族。
`lr=0x82CBCC60` 只是 `sub_82CBCC58` 在序言设好、一直到尾部 `bl 0x82cbc9f8` 之前
一直保持的值。
⇒ **worker 主要在这个函数体里反复循环**（末窗 worker 调用 431 次 vs main 50 次），
不是被卡在某一条指令上。

### 87.4 ★ 真正的线索：push 落进了**从未初始化**的 pool 条目

| | 实测 |
|---|---|
| 分配器 `sub_82CC5F48` 一共新建过多少页 | **30**（65 次调用 = 35 次 owner 命中 + 30 次新建） |
| pool 总容量 | 4096 项 ⇒ **约 4066 项从未被初始化** |
| 「初始化过但空」的页 | `f2 = 0xFFFF`（链头 = 空） |
| 「从未初始化」的条目 | `f2 = 0`、`f4 = 0`、`f6 = 0` |
| worker 反复 push 的页 | pool[8]：`f4: 0x02C0 → 0x0280`（**游标倒退**）、`f6: 0x33 → 0x34`、`head = 0xFFFF` |
| worker 的另一个调用点（`lr=0x824496C4`）用的页 | **pool[5] —— 从未初始化**（`f0=0,f2=0,f4=0,f6=0`） |

⇒ 对这种条目，自旋器的成功判据 `f6 + 1 == 4096/elem[+40]` **永远不可能成立**
（f6 从 0 起，而这一页从未被建立）。

**⇒ 新假设**：客机把槽**归还到了分配器从未创建过的那一页** ——
即「归还时选页的规则」与「分配时选页的规则」**不一致**，
导致部分归还落进未初始化条目；未初始化条目的 `f2 = 0` 被当成
「链头 = 偏移 0（有槽）」而不是「空」⇒ **同一个槽被发两次**。

### 87.5 下一刀（已派出）

1. **谁把槽的地址交给 push？** `sub_82449608`（recomp.82.cpp:456-462）
   把自己的 `r27`（arg1）原样透传成 `r4` ⇒ 往上追 `sub_82449608` 的调用者，
   看那个地址是**分配器亲手发的槽**，还是从别处（队列节点、缓冲区、数据结构里的指针）来的。
2. **每页台账**：用**已经修好的** `fh1_pool_shadow` per-page 台账
   （现在能拿到 worker 的真实数据）定位**是谁在改 f6**。
3. **选页规则对比**：分配器选页的规则 vs push 选页的规则，逐地址比对，
   找出两者不一致的地址区间。
4. **pool[8] 的游标倒退**（`0x02C0 → 0x0280`）是不是「push 写元素自身偏移、
   pop 写下个空位」这两种语义混用 ⇒ 同一槽被发两次（附实际槽地址）。

### 87.6 教训（两条，都已进记忆）

1. **探针的暂存介质也会坏**：写哨兵、同调用读回；「寄存器参数正常 + 派生缓冲全零」
   ⇒ 通道坏了，不是数据为零。
2. **「`ctx.lr` 是某个值」不等于「线程卡在那里」**：
   它只是**最后一次 `bl` 的返回地址**，而一个函数可以在两次 `bl` 之间循环很久。
   ⇒ 要判「卡住」，得看**多次心跳里 lr 是否不变**（不变才是卡住）。

## 88. ★★★★★★★★ 根因定案：空闲链的 push/pop 是一对**空操作**

2026-10-21，接 §87。

§87 猜「push 落到从未初始化的 pool entry，因为两条选页规则不同」。
**被数据否定**，但这一轮把真正的机制**逐条直证**了。

### 88.1 作废：两条选页规则**完全一致**

```
POOLLED-SUM pushes=4059 pages=17 uninit=0 zero=1 sent_ok=4059 sent_bad=0
           rule_ok=4059 rule_bad=0 alloc_pages=30 alloc_rule_bad=0
```

* `uninit=0` ⇒ 4059 次 push **全部**落在 allocator 写过的 entry 上（我的「未初始化」假设错）；
* `rule_ok=4059` ⇒ 调用方自算的页号 **4059/4059** 等于由地址反推的页号；
* `alloc_rule_bad=0` ⇒ allocator 建的 30 个页，页地址 == `G + N*4096`，**30/30** 一致。

⇒ **两条规则是同一条关系式正反读，零分歧区间。**

**顺带订正我自己给的公式**：我写的 `((r4-G)&0xFFF)<<12 | ((r4-G)>>12&0xFFF)`
是**字节交换**，而实际代码是 `rlwinm`（**旋转**），真实规则是 **`(slot-G)>>12`**。
（我给自己的三个例子 27/8/5 也只有后者成立。）

### 88.2 ★★ 真正的机制（page 8 窗口，逐条直证，三轮一致）

```
POOLPUSH   n=4056 page=8 slot=2E008280 off=280 f=FFFF/FFFF/02C0/0033/0040/0001
POOLWATCH  seq=37296 wid=3 page=8 off=6 val=51
POOLWATCH  seq=37297 wid=3 page=8 off=4 val=704        (= 0x2C0)
POOLPUSH   n=4057 page=8 slot=2E008280 off=280 f=FFFF/FFFF/02C0/0033/0040/0001
POOLWATCH  seq=37303 wid=3 page=8 off=6 val=51
POOLWATCH  seq=37304 wid=3 page=8 off=4 val=704
POOLPUSH   n=4058 page=8 slot=2E008280 off=280 f=FFFF/FFFF/02C0/0033/0040/0001
POOLWATCH  seq=37310 wid=3 page=8 off=6 val=51
POOLWATCH  seq=37311 wid=3 page=8 off=4 val=704
```

**⇒ push 刚放进去的 cell（`0x2E008280`，页内偏移 `0x280`），
pop 立刻原样发出来；游标 `0x2C0 → 0x280 → 0x2C0` 原地打转。**
**⇒ 该页的空闲链从不前进，f6 卡在 51/52（容量 64）
⇒ 自旋器的判据 `f6 + 1 == 4096/64` 永远不成立 ⇒ worker 无限自旋。**

**机制拆开**（recomp.64 / recomp.137 实测）：

* **push**（`sub_82CBCC58`）：`cell.next = 旧的链头`（`sth r11,0(r4)`），
  然后 `f4 = 新 cell 自身的页内偏移` ⇒ **新链头 = 刚 push 的那个 cell**。
* **pop**（`sub_82410630`）：读 `f4` ⇒ 交出 `G + (page<<12) + f4` 那个 cell，
  再写 `f4 = cell.next`。

**⇒ 单看每一半都是对的 push / pop；合起来是空操作**：
push 进去的 cell 就是 pop 立刻发出来的那个，
`f4` 又被 `cell.next` 还原成原值 ⇒ 链头原地不动。

**⇒ 根因（客机侧，最终）**：
**归还的 cell 就是刚被发出去的那个 cell**，所以这一对 push/pop 不产生任何进展。
页永远填不满 ⇒ spinner 的「整页变空闲/变满」判据永不触发。

### 88.3 附带查实：全量重建里 **87 个 cell 被重复发放**，最多同一 cell 2042 次

page 23 的某个 cell 被发了 2042 次。
（顺序重建得到，page 8 的窗口是逐条直证；跨页精确计数可能有个别顺序误差。）

⚠️ **但「同 cell 重复发放」是否等于「两个 owner 同时持有同一 cell」尚未证明**：
push 与 pop 走**同一个 vtable 派发器** `sub_8240AA48`，同线程的 alloc/free 循环是合法的。
能确定的是**链头不前进**。

### 88.4 次生缺陷：push 目标 entry 的 `f2 == 0` 会**踩坏活页 pool[0]**

```
POOLPUSH n=4059 page=5 slot=2E0050F0 off=0F0 f=0000/0000/0000/0000/0001/0400 lr=824496C4
POOLWATCH seq=37315 wid=1 fn=sub_82CBCC58 addr=83487978 page=0 off=0 val=0  r12=824496C4
POOLWATCH seq=37316 wid=1 fn=sub_82CBCC58 addr=8348797A page=0 off=2 val=0  r12=824496C4
```

pool[5] **曾被 allocator 正常初始化过**（`seq=346..352` fresh：f8=80、f6=51、owner=1），
**之后被 12 字节 `{0,0,0x04000001}` 覆盖**（= 3 个 u32：0、0、0x04000001，
正好打包出 f8=1 | f10<<16=0x400）。
ring 窗口 seq 37290–37311 **没有任何 allocator 调用**
⇒ 写者是**未插桩的 pool writer**（静态清单里只有 `sub_82CBC940` / `sub_82CBCDC8` /
`sub_82CBC9F8` / `sub_82CC5E58` 写 pool，但它们都不写 f8）⇒ **归因未完成**。

**⇒ 覆盖之后 `f2 = 0`（≠ 0xFFFF「空」）⇒ 链遍历把 `pool[0]` 当邻居，
于是把一个活页清零。** 这就是「f2=0 被当成「链头=偏移0（有槽）」」的病态。

### 88.5 FIX 方向

* **客机侧（主因）**：修 push/pop 的配对 ——
  pop 必须取链头的**后继**（`f4 = cell.next` 之后再发 `cell.next` 那个），
  或者 push 必须真的挂到链上而不是把自己设为链头。
  **或者**：让调用方不要把「刚拿到手的 cell」原样还回来。
* **客机侧（次因）**：push 目标 entry 的 `f2 == 0` 时应按「无链」处理，
  不能让链遍历跑到 `pool[0]` 去。
* **不是宿主的问题**（本轮三条独立证据）：
  选页规则 4059/4059 一致、sentinel 4059/4059 无失配、store readback 4044/4044 全部落盘。
  ⇒ **宿主侧无需修改。**
* **仍未归因**：pool[5] 被 `{0,0,0x04000001}` 覆盖的写者
  （需给 `sub_82CBC940` / `sub_82CBC9F8` / `sub_82CBCDC8` / `sub_82CC5E58` 加 store 探针）。

### 88.6 一个必须记住的结构事实（给下一个接手的人）

* arena 是 **32 MiB = 8192 页**（`sub_82CC5E58` 申请 `li r4,512`）；
* 一次性初始化器只建 **8191** 个 entry（`0x83487978..0x8349F96C`），
  而**名义 pool 只有 4096 项**（到 `0x83493978`）；
* `G` 所在的 `0x8349FDA4` = entry 8281，allocator 的 per-page 状态对象在
  `0x8349xxxx`（entry ~8200-8400）⇒ **它们都在初始化器的覆盖范围之外**。

## 89. ★★★★ vtable 派发层也排除了；留下一个**掩码**疑点，和一个解码器约定陷阱

2026-10-21，接 §88。

§88 定案了机制（空闲链 push/pop 空操作），但留下一个前置问题：
**原版能跑，而那三个函数与原版逐字节一致 ⇒ 原版必然没有出现这个空操作
⇒ 差异在未比对的上游。**

### 89.1 排除：vtable 派发层 + 两个调用者

比对 `sub_8240AA48`（vtable 派发器）、`sub_8240A848`（push 路径）、
`sub_82449608`、`sub_8240ACB0`（pop 路径）与原图：

| 客机 | recomp | 原图字节 | 判定 |
|---|---|---|---|
| `0x8240AA94` | `lwz r11,8(r11)` | `816B0008` @ 0x040AA94 | **同（vtable 偏移仍是 8）** |
| `0x8240AA9C` | `bctrl` | `4E800421` | 同 |
| `0x8240A914/8` | `mr r4,r30` / `bl 0x82449608` | `7FC4F378` / `4803ECF1` | 同 |
| `0x82449684` | `bl 0x82cbcc58`（push） | `488735D5` | 同 |
| `0x8240AD00/4` | `mr r4,r31` / `bl 0x82410630`（pop） | `7FE4FB78` / `4800592D` | 同 |

**vtable 数据层**：原图 `.data` 段 guest `0x82367938` 是一张
**(函数指针, 元数据字) 交替**的虚表，
`0x8240A848`（push）与 `0x8240ACB0`（pop）是**同一张表里的兄弟虚函数**，
`0x8240AA48` 是第三个槽。
**recomp 全树 233 个 TU 中没有任何把函数地址写入客机内存的语句**
⇒ vtable 数据只能来自原图，**未被重建，槽序也未改动**。

⇒ **这一层排除。**（唯一实质文本差异：recomp 删掉了 `sub_8240AA48` 里两段
被前置 `b` 跳过的**不可达基本块** —— 语义等价的死代码消除。）

### 89.2 ⚠️ 一个差点造成**假阳性**的解码器约定陷阱

Worker 一度报「`0x82449638` 原版是 `rlwinm r11,r31,...`、recomp 是
`rlwinm r31,r11,...` ⇒ **操作数顺序被调换** ⇒ 实打实的语义差异」。

**它是假的。** **capstone 与 Pine 对 `rlwinm` 家族都按 `(bits20-16, bits25-21)` 打印**，
与普通 X-form **相反** —— **两个解码器「一致」并不能互证，它们共用同一个约定。**

**钉死办法（不靠解码器）**：用**原图自身的数据流**仲裁。
原图 `0x823E0B04` 的 fp16 转换 `r11 = rlwinm(r8,28,21,31)`，
随后 `cmpwi r11,0x7ff` / `addi r11,r11,0x3c00` ⇒ **目标确实是 r11**
⇒ capstone 对、Pine 对 ⇒ 「操作数互换」是假象，**已撤回**。

**附带**：recomp 的 rotate 掩码是**镜像**的
（`((1<<(ME-MB+1))-1) << (31-ME)`，全树 37,400 处），
与 ISA 的「保留 MB..ME 位」不同 ⇒ 一度像系统性 bug；
用原图数据流判定后确认**忠实**
（`0x82CBCC9C` 写游标：镜像掩码给出低 12 位、非零 ✓；ISA 掩码会让游标恒为 0，
原版不可能正常）。

⚠️ **另外**：上一轮那句「92/93 字节级忠实」**只覆盖了 recomp 的注释文本**，
不覆盖它**生成的 C++ 语义**。本轮把四个函数里全部 6 个 rotate 站点的 C++ 掩码
逐条重核，结论仍是忠实（重编码差分 = 0）。

### 89.3 唯一留下的疑点：`0x8240A8AC`

* 原图字节按 **ISA 规则**与**别名规则**两种解读**一致**给出掩码 **`0x000FFFFF`**；
* recomp 生成的 C++ 用的是 **`0xFFFFF000`**；
* 而这个点**正是决定「早退还是继续调用 push」的判定处**。

⇒ **这是当前唯一未被解释的差异点，也是最可疑的一个**：
对齐判定错 ⇒ 某些地址上 push 路径提前返回 ⇒ push/pop 配对被破坏 ⇒ 空操作。

⇒ **下一刀**（已派出）：
① 用**原图数据流**（不是解码器）把这个掩码钉死，并保住阳性对照
（`sub_82CBCC58` 仍须 92/93）；
② 运行时抓 `0x8240A8D0` 前后的 r11，统计**早退 vs 继续 push** 的比例，
并看它是否与「游标不前进」这个无操作特征相关。

### 89.4 这一节的教训

> **「两个工具结论一致」不等于「正确」——它们可能共用同一个约定错误。**
> ⇒ 任何「原版 vs 重编译」的比对，**必须有一条用原图数据流独立裁定的锚点**；
>   没有它，**差异结论不可信**。
> ⇒ **阴性结论（「没差异」）同样需要阳性对照**，否则可能只是解码器没看懂。
> ⇒ **手写的重编码器如果对照组没过，一律弃用。**

## 90. ★★★★ 掩码争议是**假阳性**（MSB 编号）；剩余差异改用「一次比完」而不是逐层排除

2026-10-21，接 §89。

§89 留下一个疑点：`0x8240A8AC` 的掩码，原图两种解读给 `0x000FFFFF`，
recomp 用 `0xFFFFF000`。

### 90.1 结论：recomp 是**忠实的**，上一轮读错了

**PowerPC 的 `rlwinm/rlwimi` 掩码字段从最高位开始编号**（bit0 = MSB），
不是常规 X-form 的 bit0 = LSB。

**四条互相独立、全部来自原图自身数据流的锚点**：

| # | 站点 | LSB 读法 | MSB 读法 |
|---|---|---|---|
| 1 | fp16 `0x823E0B04` | `r11=(r8&0xF)<<28` ⇒ 31 位宽 ⇒ `cmpwi r11,0x7ff` **永不成立** | `r11=(r8>>4)&0x7FF` ⇒ **正好 11 位** ✓ |
| 2 | 早退判定 `0x8240A8D0` | `r11&0xFF000000` 恒 0 ⇒ **push 路径成死代码**（shipped 游戏不可能） | 分支能区分 ✓ |
| 3 | 同函数首个 `rlwinm 0x8240A898` | 垃圾页号 | `(r30−G)>>12` = **页号** ✓ |
| 4 | 自旋器 `0x82CBCC9C` | `f4` 恒 0 | `f4=0x280`（**实测值**）✓ |

**全局统计**：全图 102,149 条 `rlwinm`；生成器发出 999 个不同 (SH,CONST) 中
**531 对 / 28,356 站点只与 MSB 自洽**，27 对 / 137 只与 LSB 自洽，
285 对 / 20,942 退化 ⇒ **生成器系统性 MSB**。

### 90.2 运行时更直接：此处**早退从未发生**

```
ALIGN-SUM dec=4059 early=0 push=4059 same=4059 diff=0 sent_ok=4059 sent_bad=0
ALIGN n=4059 page=5 lsbpg=251658240 post=00005000 alt=00005000 same=1 count=1 flag=1 lr=8240A9A8
ALIGNPAGE page=8 dec=38 early=0 push=38
```

* **早退比例 0.00%**（0/4059、0/4044）：该判定点永远放行到 push；
* `post == alt` **4059/4059**：页号最大 28（< 256）⇒
  `(p<<12)&0xFFFFF ≡ (p<<12)&0xFFFFF000` ⇒ **两种读法运行时数值完全相同**；
* ⇒ **即使那个常量写错了，在这里也是运行时 no-op**；
* `ALIGN.page == POOLPUSH.page` **4059/4059**（后者由槽地址独立反推）；
* **哨兵自检 `sent_ok=N / sent_bad=0`** ⇒ 通道正常，不是 TLS 假象。

⇒ **这个疑点也排除，且早退判定与 no-op 无关**（它既不是成因，也不在产生路径上）。

### 90.3 ⚠️ 一条必须记住的坑：同一处**两次**假阳性，都是解码器约定

* 第一次：「操作数顺序被调换」—— capstone/Pine 都按 `(bits20-16, bits25-21)` 打印；
* 第二次：「掩码 0x000FFFFF vs 0xFFFFF000」—— 掩码编号是 **MSB 起算**。

⇒ **两次都靠「用原图自身的数据流仲裁」才识破。**
⇒ 「两个解码器结论一致」**不能**互证——它们共用同一个约定。

### 90.4 阳性对照的坑：`cutU-verify2.py` 的硬编码行号已过期

`pinyon_shift_recomp.64.cpp` 在 2026-10-21 10:14 被重新生成过 ⇒
旧脚本报 49/93。已新增 `cutZ-control.py`（**按函数名定位**）：
`sub_82CBCC58 exact=92 equiv=0 unmatched=1`（93 条），
未匹配那条是下一函数的 `mflr r12`（窗口假象）⇒ **对照绿**。

### 90.5 下一刀：不再逐层排除，改成**一次比完**

剩余未完整比对过的（此前只比了序言或只比了其中一个）：

| 客机 | 角色 |
|---|---|
| `0x82CC5E58` | **一次性 pool 初始化器**（写全部 8191 项的 f0/f2/f4/f6/f8/f10）——**此前只比了序言** |
| `0x8240A938` | **调用者**，经 vtable 槽 **+0x0C** 间接调用 push 路径，并提供槽地址这个实参 |
| `0x8240A2F0` | `sub_82410630` 里 `bl 0x8240a2f0` 调的那个 |
| `0x8240A7E8` | 同一张 vtable 的第一个槽 |

**最值得怀疑的是 `sub_82CC5E58`**：若它在某处把 `0xFFFF`（空链头）写成了 `0`，
则「已初始化但空」的页会**看起来像「链头 = 偏移 0」** ——
**这正是我们实测到的病态**（某页 `f2=0` 而非 `0xFFFF`，链遍历随后把活页 `pool[0]` 清零）。

⇒ 下一刀一次性比完上表 + vtable 数据字节 + pool 初态。

## 91. ★★★★ 极性主张被否定；并抓到**工具自己**的 ble/bge 规则写反了

2026-10-21，接 §90。

§90 留下的疑点：`sub_82CBCC58` 两条分支「原像测 CR0[LT]、recomp 测 `!cr6.gt`」，
且原像用 `cmpwi`（有符号）。**三层验证全部否定，且误判的根源找到了：工具自己的规则写反。**

### 91.1 字节级手解（不靠任何解码器）

| 客机 | 原始字 | 手解字段 | ISA 语义 |
|---|---|---|---|
| `0x82CBCD34` | `0x40990080` | opcode=16, **BO=4**, **BI=25**, BD=32 | BO=0100 ⇒ "branch if CR[BI]==0"；BI=25 ⇒ **CR6[1]=CR6[GT]** ⇒ **branch if CR6[GT]==0** |
| `0x82CBCD74` | `0x4099001C` | BO=4, BI=25, BD=7 | 同上 |
| `0x82CBCD30` | `0x7F044040` | opcode=31, XO=32, L=0, crD=CR6, rA=r4, rB=r8 | `cmplw cr6,r4,r8`（**无符号寄存器比较**） |

**上一轮两处错误**：
① `BO` 实为 **4** 非 2、`BI` 实为 **25** 非 0；
② 喂这两条分支的比较**不是 opcode 10 的立即数比较**，而是 opcode 31/XO=32 的**寄存器比较**
（函数内的 opcode 10 比较在 `0x82CBCD14/48/84/94/CBDB4`，喂的是 beq/bne(CR6[EQ])）。
③ **任务参考表「opcode 10 = cmpwi(有符号)」与 ISA 相反** ——
反汇编库 `ppc-dis.c:2810/2815` 明确 **opcode 10 = `cmplwi`（无符号）、11 = `cmpwi`（有符号）**。

### 91.2 语义等价（穷举）

* recomp C++：`ctx.cr6.compare<uint32_t>(r4, r8, xer); if (!ctx.cr6.gt) goto …`
* SDK（`rex/ppc/context.h:88-94`）：`compare` **只写命名的那个 CR 字段，不镜像 CR0**；
  模板参数是 `uint32_t` ⇒ **无符号**，与 `cmplw` 一致。
* 数据流判定：原指令分支 ⟺ `CR6[GT]==0` ⟺ `NOT(r4 >u r8)` ⟺ `r4 <=u r8`；
  recomp 的 `!ctx.cr6.gt` **是同一谓词**。
  （此处的比较第二操作数是**寄存器**，**不存在**「对 0 的无符号比较让 LT 恒假」那种情况。）
* 14×14 值网格 × 2 处 = **392 组，0 处分歧**（L2 EQUIVALENT）；
  字节级 round-trip 4/4 逐位相同（L1）。

### 91.3 「28,019 处」也不成立

生成器全量审计（正面回答）：
`ppc-dis.c:2871/2883/2895/2931/2955/2979` ⇒
blt=BO12/LT、bgt=BO12/GT、beq=BO12/EQ、**bge=BO4/LT、ble=BO4/GT**、bne=BO4/EQ；
`control_flow.cpp:277-318` ⇒ beq→`eq`、bne→`!eq`、blt→`lt`、bge→`!lt`、bgt→`gt`、ble→`!gt`。
**镜像中出现的全部 996 种 (BO,BI) 组合逐个比对 ISA 条件 vs 生成器条件：0 处不一致。**
（BO=4/BI=25 共 14,479 处：ISA `CR[BI].gt==0` = 生成器 `CR[BI].gt==0`。）
极性在生成器里是**单一代码路径**，构造上不可能逐点反转
⇒ **14,474 ble + 13,545 bge 一处都不需改。**

⚠️ **误判的根源**：`cutAA-final.py` **自己的** ble/bge 规则写反了
（ble 应 BI=1+4·cr=GT，bge 应 BI=0+4·cr=LT）。
**recomp 本身没错，是比对器错了。**

### 91.4 阳性对照保持绿

`cutZ-control.py`（按函数名定位）⇒ `sub_82CBCC58` **exact=92/93**（equiv=0，unmatched=1）✅
⇒ 证明比对器仍然可信。

**⇒ 按要求没有做任何补丁。**

### 91.5 ★ 这一族位置连续三次假阳性 —— 教训

| 轮次 | 主张 | 真相 |
|---|---|---|
| 第一次 | 「`rlwinm` 操作数顺序被调换」 | capstone/Pine 都按 `(bits20-16, bits25-21)` 打印 |
| 第二次 | 「掩码 0x000FFFFF vs 0xFFFFF000」 | 掩码字段 **MSB 起算** |
| 第三次 | 「分支极性反转 + 有符号比较」 | **比对器自己的 ble/bge 规则写反**；原参考表也把 opcode 10/11 弄反 |

⇒ **三次都靠「从原始字节手工拆字段 + 用原图自身数据流仲裁」识破。**
⇒ **同一个比对器连续三次产出假阳性 ⇒ 它的自检（阳性对照）必须覆盖它「会出错的那一类」**：
   本次如果对照组里包含一条 `ble`/`bge`，第一轮就会暴露。

### 91.6 验证过程中翻到的新线索：作业队列有 2 个 job，消费者一次没跑

在 fnw98-02 里：
`RING-COUNT (0x83439954) = 2`、`SLOT[0] job=2 len=F8000390`、`SLOT[1] job=3 len=F80003E8`，
而 **dispatch 原语 `sub_82A74820`（enqueue + `KeSetEvent(0x833165A0,1,0)`）hits=0**、
**drainer `sub_82A746F8` hits=0**、`sub_82A73840`/`sub_82A75328` hits=0。
且**同一轮里 `sub_82CBCC58 entries=0`**（push 路径根本没跑到）。

⇒ 两条线索可能**是同一件事的两端**：worker 本该是消费者，却卡在别处。
⇒ **下一刀**：① 先用当前 build 跑几轮，**弄清 fnw96（4059 次 push）与 fnw98（0 次 push）
   到底是 build 差异还是 run 间差异**（`recomp.64.cpp` 今天 10:14 被重新生成过）；
② 追作业队列：谁该消费、谁该唤醒、事件有没有被 set 过。

## 92. ★★★★★★ **§88 作废**：访客是「彻底冻结」，不是自旋；死锁形状变了

2026-10-21，接 §91。

§91 派单时我说「push/pop 空操作是死锁机制」。**这一节把它推翻**，
并且给出了死锁的**新形状**。

### 92.1 两个读数陷阱（源码自己写着警告，我今晚才用对）

1. **读错 beat**：census 每个心跳**重发一遍**。beat 1 里
   `sub_82CBCC58 entries=0`（push 还没发生）⇒ 必须读**最后一个 beat**。
2. **重名死行**：`fh1_pc_sample()` 命中**第一个**同名行就停
   （`fh1_switch_main_extdata.cpp:926-928`）⇒
   `sub_82449608` / `sub_8255AE10` / `sub_8240AC00` / `sub_82CC5F48` /
   `sub_82410630` / `sub_8240ACB0` 的行是**永远为 0 的死行**，
   **打印出来和真实测量一模一样**（`:909-912` 早就警告过这个缺陷类）。
   `sub_82CBCC58` 只有一行，所以它的计数是真的。

⇒ **fnw96 vs fnw98 不是 build 差异，也不是 run 抖动，是读数错误。**
逐行比对**最后一个 beat** 的 census：
**fnw96-01 / fnw98-02 / 当前 build —— 0/133 行不同。**
（两次 NRO 之间唯一的 recomp 差异是 `recomp.223.cpp`（12:58），
而它只**新增**了纯只读的 ALIGN 探针，不改访客语义；
`ALIGN-SUM dec=4059 early=0 push=4059 sent_ok=4059 sent_bad=0` 与 fnw96 完全一致。）

### 92.2 访客是**彻底冻结**，不是转圈

`PC-SAMPLE entries` 从 beat 30 起恒为 **552373**，到 beat 49 **delta = 0**；
**133 行 census 全部冻结**。此后 90 秒里唯一还在动的是**宿主自己的**
空指针读洪水（`Unmapped Read8 @ 0x1..0x10` 与探针自身日志交替出现
⇒ 那是**宿主**在扫空指针，不是访客在执行）。

### 92.3 ⇒ §88 的「push/pop 空操作死锁」**不成立**

`CBCC58-SUMMARY total_ok=4059 not_completed=0` ⇒ **4059 次推入全部完成**。
且 `fnw96` 那份「NO-OP push/pop 死锁签名」（游标 `0x2C0→0x280→0x2C0`）
在当前 build 里**不复现**。

⇒ **§88 的结论作废。** 那条观测是真的，但**它不是死锁成因**。

### 92.4 作业队列**不是**活锁点，它是「空闲」

| 结构 | 生产者 | 消费者 | 实测 |
|---|---|---|---|
| RING2（count `0x83439954`，base `0x83439980`） | `sub_82C010A0`（recomp.84:23323） | `sub_82C01170`（recomp.108:23074） | 环里 2 个 job 是**环自己的生产者**放进去的（`sub_82C010A0` entries=2 = `RING-COUNT=2`）；唤醒事件 `0x8343991C` 也恰好 Set 了 2 次 ⇒ **「生产者跑过、消费者没跑」**，但**没人被它挡住**；`SPIN-FLAG` 全程 0 |
| JOB-QUEUE（`0x83316590`） | `sub_82A74820`（入队 + `KeSetEvent(0x833165A0)`） | `sub_82A746F8` | **完全空**（busy=0、无槽位）；排空者等的事件**整轮从未被 Set** ⇒ **正常空闲**，不是死锁 |

### 92.5 ★ 死锁的新形状：**信号早于等待**

* worker（guest `0x30032018` / 句柄 `F80003E4` / 客机入口 `0x82A7D410`）
  最后一次临界区操作就是 **guest `0x40100618`** 的那个 CS
  （`CS-PROBE me=30032018 cs=40100618` enter→leave），此后 `dumped=0` 直到运行结束；
* 而 **guest `0x40100618`（句柄 `F80003B8`）这个 X_EVENT 整轮只被 Set 过一次**：
  `KeSetEvent hostptr=0x40100618 ... lr=0x824713FC`（来自 `sub_82470CB0`），
  **而且发生在 worker 被创建之前**；
* 全轮只有 **2 次 NTWAIT**（`F8000370`、`F80003C4`）⇒ **worker 的等待不是 NTWait**，
  是 **SDK 事件实现里的宿主侧等待**；
* 该事件是 **auto-reset**（`xeRtlInitializeCriticalSection` 里
  `header.type = 1; // EventSynchronizationObject (auto reset)`）；
* 同时主线程在信号量 `F80003C4` 上等 worker 释放。

⇒ **典型的「信号早于等待」问题（lost / stolen wakeup）**：
信号在 worker 开始等之前就 raise 过一次，而 auto-reset 事件的单次信号
**不会留存**（或被别人吃掉了）。

⚠️ **但这一步目前还是「推断」**：worker 究竟阻塞在哪个宿主调用上**尚未直接观测到**
（没有为它记到 NTWAIT / XEvent-wait 行）。**必须直接观测**才能定性。

### 92.6 下一刀（已派出）：直接观测 worker 到底阻塞在哪

要回答四个互斥选项中的哪一个：

| 选项 | 判据 |
|---|---|
| (a) **移植 bug：置位写错了副本** | guest 侧事件状态字说「未置位」，SDK 侧说「已置位」 |
| (b) **SDK 的 wait 醒来后不复查状态** | 两侧都说「已置位」，可等待者没醒 |
| (c) **信号在 worker 等之前被清掉/吃掉** | 两侧都说「未置位」⇒ 找谁清的 |
| (d) **worker 等的根本是另一个对象** | 直接观测到的等待句柄 ≠ `F80003B8` |

方法：在 SDK 的事件等待路径上加**宿主侧只读探针**，记录每次等待的
句柄 / 客机地址 / 线程 / **阻塞前的内部状态**，并列出**运行结束仍未返回的等待**；
同时在冻结时刻**并排打印 guest 侧状态字与 SDK 侧状态**。
**只需改 SDK 的事件实现与项目侧 extdata，不必动任何 recomp TU。**

### 92.7 这一晚最贵的一课

**同一个观测量（census 里的 `entries=`）能被三种不同的东西骗到**：
① 读了**非终态**的 beat；② 撞上**重名死行**；③ 撞上**仪器自身的坏**（TLS 缓冲回读全零）。
⇒ **「我看到的」≠「判据读的」≠「被测对象的」** —— 三者要分别自证。
⇒ **任何一个计数器都不能单独承重**：必须与「PC 采样是否还在增长」、
「宿主侧事件是否被 Set 过」等**独立通道**交叉验证。

## 93. ★★★★★★ 直接观测：**我追错了对象**；worker 是在用自己的**空指针**转

2026-10-21，接 §92。

§92 猜「信号早于等待（lost / stolen wakeup）」。**这一节用直接观测否掉它**，
并指出真正的形状：**worker 没有在等任何东西，它在用自己的空指针空转。**

### 93.1 worker **不在任何 SDK 事件等待里**

冻结时刻**仍未返回**的等待（全轮共 4 个）：

| handle | guest 地址 | 类型 | 线程 | tid | `lr` | 阻塞前是否已置位 |
|---|---|---|---|---|---|---|
| F8000370 | obj `0x3001A018` | Event(2) | F8000374 | 2 | `0x82465EF8` | 0 |
| **F80003C4** | obj `0x30024018`（槽 `0x832E6404`） | **Semaphore(8)** | **F8000014（主线程）** | 1 | `0x82465EF8` | **-1（整轮从未 Set）** |
| F8000420 | `0x833165A0` | Event(2) | F8000414 | 5 | `0x82A74744` | 0 |
| F8000428 | `0x83296930` | Event(2) | F800040C | 4 | `0x82A7A388` | 0 |

**worker（F80003E4 / guest `0x30032018` / tid=3）不在表里。**
它唯一一次事件等待是在 **F8000410（guest `0x83296940`）** 上，而且**被 guest 自己的
`KeSetEvent` 正常唤醒返回**：

```
WAITPROBE in  seq=1 handle=F8000410 guest=83296940 type=2 thread=F80003E4 tid=3 signalled_before=0 lr=82A7A8BC
KeSetEvent: origin=guest-import guest=0x83296940 lr=0x82a7a368
WAIT out obj=2A7A08C0 handle=F8000410 result=0     ← 被正确唤醒
```

该事件最终计数 `sets=2 resets=2 wait_enter=2 wait_ok=2` ⇒ **每次 Set 唤醒一个等待者，
没有信号被偷。**

⇒ **§92 的「信号早于等待」假设作废**（那一节把「CS 序列 + Set 时序」的**推断**
当成了观测）。

### 93.2 SDK 的 auto-reset 事件语义：**先于任何 wait 的 Set 会被保留**

`src/core/threading_posix.cpp`：
```cpp
bool Signal() override { lock; signal_ = true; cond_.notify_all(); }   // 布尔量，不是计数器
inline void post_execution() override { if (!manual_reset_) signal_ = false; }
WaitResult Wait(...) { if (predicate()) executed = true; else cond_.wait(lock, predicate); }
```
⇒ **Set 是布尔量；wait 先查谓词再阻塞 ⇒ 先到的信号不会丢。**
⇒ 选项 (b)（wait 不复查状态）与 (c)（信号被清）**都不成立**。

### 93.3 ★ worker 的寄存器：`r31 = 0x00000000`

```
lr = 0x82CBCC60   r30 = 0x832E9104   r31 = 0x00000000
```

`0x82CBCC60` = `sub_82CBCC58`（`recomp.64.cpp:27131-27133`）**序言里
`bl __savegprlr_29` 之后的续跑标签** ⇒ worker 就在那个函数的**最开头**。

**⇒ worker 不是在等，而是在用自己的空指针空转。**
而宿主的空指针读洪水 `Unmapped Read8 @ 0x1..0x10` / `0x3..0x10`
**与 `r31 = 0` 吻合**（线程归属仍是推断，但吻合度很高）。

同时 census 冻结在 **`sub_8240AC00 entries=6139`** ——
那正是客机的 **lazy-init 单例包装**，而本项目更早的记录（§52）就写过
「`sub_8240AC00(712)` 返回 NULL」。

⇒ **死锁的新形状**：客机拿到一个 **NULL 单例** 之后继续用它 ⇒ 空指针访问 ⇒
worker 永远走不到释放信号量的那句。

### 93.4 顺带查出**两个独立的宿主侧真 bug**（与本死锁不同源，但都是真的）

1. **`XEvent::Set()` 不把置位状态镜像回客机的 dispatch header。**
   `src/system/xevent.cpp`：`event_->Set(); return 1;` —— **不回写**客机侧。
   实测该事件：guest 可见的 `+0x04` 读出 **0（未置位）**，SDK 侧 `signalled=1`
   ⇒ 任何**轮询这个字的客机代码都会永久挂死**。
   （`KeInitializeEvent_entry` 只在初始化时写一次 `header.signal_state`。）
2. **`RtlLeaveCriticalSection`（`xboxkrnl_rtl.cpp:811`）会去置位临界区里内嵌的事件。**
   **360 的临界区不是事件**，这是 SDK 自创行为；
   90 秒里制造了 **240 个「已置位但没人取」的事件** ——
   也正是它让 `0x40100618` 看起来像「被置位的事件」。

### 93.5 下一刀（已派出）：把空指针的来源钉死

要回答：
1. `sub_82CBCC58` 入口处 `r31` 是什么、**哪一条指令解引用它**
   （注意序言里 `mr r31,r4` 在哪一行；若解引用发生在它之前，用的就是传入值）；
2. **`r31 = 0` 从哪进来** —— 沿
   `sub_8240AA48`（vtable 派发）→ `sub_8240A848` → `sub_82449608` → `sub_82CBCC58`
   往上追，直到找到 NULL 进入链的那一步；
3. **`sub_8240AC00(712)`** 为什么返回 NULL、**是宿主侧还是客机侧**
   （它要不要宿主创建一个内核对象？宿主拒绝了？）—— 逐行引用代码；
4. **空指针是否在通往 `sub_82C00E50` 释放的路上**；
5. **客机可见的事件状态字是不是本路径上的红鲱鱼** ——
   反汇编那些**轮询事件状态字**的客机代码，看它是否在 worker 的路径上。

**⇒ 一句话**：从「初始化跑了两遍」一路推到「**客机拿到一个 NULL 单例并一直用它**」——
**这正是本项目 §52 当年写下的那句结论**，绕了一整晚又回来了。

## 94. ★★★★★★ 根因点名：**pool 条目的链尾哨兵 `0xFFFF` 被抹成 `0x0000` ⇒ 链遍历自环**

2026-10-21，接 §93。

§93 推的「worker 在用自己的空指针转」**错了**。这一节把根因钉到具体的一个字段上。

### 94.1 三条更正

| §93 的说法 | 实测 |
|---|---|
| `r31 = 0` 是空指针 | **不是**。`sub_82CBCC58` 内**没有** `mr r31,r4`；`r31` 是 **16 位数组索引**（`lhz r31,0(r6)`，recomp.64.cpp:27469），全程只作下标/偏移，**从不当作地址解引用**。`r31=0` = pool 第 0 号槽的**合法索引** |
| `sub_8240AC00(712)` 返回 NULL | **本轮返回 `0x401011C0`（非 NULL）**。而且它**全在客机侧**：`sub_82CBC650`→`sub_82A7CE28`→`sub_82A717F8` 是**纯客机分配**，**不向宿主要内核对象**；唯一的 host 成分是 `KeGetCurrentProcessType` / `KeBugCheckEx`（bugcheck，**不返回 NULL**） |
| Eden 的空读是 worker 的 | **不是，是宿主侧**，且不限于 worker |

### 94.2 Eden 空读洪水 = **我们自己的日志 flush 路径**

fnwA4-04 实测：`Unmapped Read8` 共 **3,124** 次 / **199** 个 burst，
其中 **195** 个恰为 `0x1..0x10` 连续 **16 字节**（16 = `X_DISPATCH_HEADER` 大小）。
客机侧整轮低地址访问只有 **2** 次（`SWEEP-LOW total=2`）⇒ 那些读**不是客机访存**。

**触发源**：199 个 burst 里 **198** 个的起点距
`Service.FS … GetFileTimeStampRaw … file=/fh1_trace.log` **≤ 50 ms**（中位 **3.8 ms**）；
换成任意 FS 行只有 4/199。
该 FS 行由 `fh1_trace.h:104` 的 `std::fopen(kPath,"a")` 在每次 `sd_flush_locked()` 触发。

⇒ **我们自己的 trace 日志 flush 路径，在读一个近 NULL 地址上的 16 字节 dispatch header。**
⇒ **这是一个独立的宿主侧缺陷**（与本次死锁不同源，但**是真的**，而且是我们自己引入的）。

### 94.3 ★★ 真正的死锁根因

**`sub_82CBCC58` 的链遍历只有两个出口**：`f6 >= r4`（命中）或 `f2 == 0xFFFF`（尾哨兵）。
**没有自环检测、也没有步数上限**（recomp.64.cpp:27626-27649）。

而某个 pool 条目的**尾哨兵被外部写者从 `0xFFFF` 抹成了 `0x0000`**：

```
POOLWATCH-ANOM n=3995 page=5 f0=0000 f2=0000 f4=0000 f6=0000 f8=0001 f10=0400
                  prev_f0=FFFF prev_f2=FFFF prev_f6=0032 prev_f8=0050 prev_f10=0001 d6=-50 f0f2bad=1
CBCC58-C seq=20292 link=11 idx=0000 f0=8000 f2=0000 f4=0000 f6=0000 f8=0000 f10=0000
POOLWX seq=37314 wid=10 fn=sub_82CBCC58-test(recomp.64) v=0 x0=5 x1=1 x2=0 x3=0 lr=82CBCC60 r12=824496C4 spin=1 spinid=4059
```

* `CBCC58-C ... link=11 idx=0000` ⇒ 遍历走了 11 跳后**回到 index 0** ⇒ **自环**；
* `POOLWX ... x3=0` ⇒ 读到的元素尺寸是 **0** ⇒ 成功判据
  `f6 + 1 == 4096 / elem[+40]` **永远不可能成立**；
* ⇒ **无限自旋 ⇒ worker 永不返回 ⇒ 释放永不执行**：
  `__imp__NtReleaseSemaphore` 在 import 普查里 **0 次**（四轮皆 0）；
  主线程 `WAITPROBE OUTSTANDING handle=F80003C4 signalled_before=-1` 永远等下去。

**⇒ 根因（精确到字段）**：**一个 pool 条目的 `f0`/`f2` 链尾哨兵被外部写者写成了 0。**

### 94.4 下一刀：找出那个写者，然后修

1. **只读探针**：现有 pool-watch ring 记下每次写 pool 条目 f0/f2 的
   **写者 id + `lr` + `r12`**，并在 `POOLWATCH-ANOM` 行里打出来
   （写可能是覆盖 f0/f2 的 12 字节或更宽的 store ⇒ 按**地址范围**归属，不要按单字段）。
   `lr` 在 `0x82xxxxxx` ⇒ 客机写者；否则是宿主写者。
2. **修法二择一**：
   * (a) 修写者：客机写者就把哨兵恢复成 `0xFFFF`；宿主写者就修那段宿主代码；
   * (b) 给链遍历加**只在链损坏时才生效**的终止条件
     （`next == 当前 index` 视为链尾，或加步数上限）——**健康链的行为完全不变**。
3. **验收（一条都不能少）**：
   * `POOLWATCH-ANOM ... f0f2bad=1` 消失；
   * `CBCC58-C` 不再回到 `idx=0000`；
   * `POOLWX ... spin=0`（成功判据**命中**）；
   * **`fh1_imports.log` 出现 `__imp__NtReleaseSemaphore`**（现在是 0 次）；
   * `WAITPROBE OUTSTANDING handle=F80003C4` 从未返回列表里消失；
   * census 的 `sub_82C00E50` entries > 0（现在是 0）。

⇒ **这是本项目第一次把死锁落到「一个字段被谁写坏了」这个级别。**

## 95. ★★★★ 守卫挡住了破坏，但**死锁没破、只是挪了位置**；而且**破坏写者仍未定位**

2026-10-21，接 §94。

§94 派的两步做了：① 在 PCH 唯一的存储咽喉（`REX_STORE_U8/16/32/64` +
`REX_RAW_ADDR`）上装了**全量**客机写探针（含 `stwcx.` 的 CAS 与
`simde_mm_store_si128` 的 16 字节 SIMD 存 —— **这两条路径完全绕过了之前那三个手工探针**）；
② 给 `sub_82CBCC58` 的链遍历加了守卫（跳数上限 + 自环检测，命中时**按尾哨兵**退出，
于是 push 路径会把 `pool[page].f2` 恢复成 `0xFFFF`）。

### 95.1 验收（fnwA5-01..04 vs 基线 fnwA4-04）

| # | 项 | 基线 | 加守卫后 |
|---|---|---|---|
| 1 | `f0f2bad=1` | 1 | **0** ✅ |
| 2 | `CBCC58-C` 自环 | 443 | **0** ✅ |
| 3 | 判据命中 `POOLWX-PAGE hits=`（page 5） | 3 | **0** ❌ |
| 4 | `__imp__NtReleaseSemaphore` | **0** | **0** ❌ |
| 5 | `WAITPROBE OUTSTANDING F80003C4` | 在 | 3/4 轮消失 |
| 6 | census `sub_82C00E50` | 0 | **0** ❌ |

**⇒ 死锁没破。** 但 worker **能往前走了**：`sub_82CBCC58` entries
`0 → 567 → 3948 → 4045`（基线是**冻结在一次调用里**的 4059），
然后卡在**另一个环**：`sub_8240ACB0`(0x8240AD08) / `sub_8240AA48`(0x8240AAA0)
调**释放路径** `sub_82410630`。
主线程栈未变（`8255AEE4 → 82A7C7F0 → 8255EB74 → 82A6FD50`），仍等 `sem=F80003C4`。
`pool[5]` 现在是 `FFFFFFFF/FFFF0C90/00120030`（**两个哨兵都完好**，cap=85 而非 0）。

### 95.2 ⚠️ 一个方法论上的自我阻断

**探针和守卫是在同一版里加的** ⇒ 守卫一生效，**破坏就不再发生** ⇒
**环里没有东西可归因**。⇒ **「破坏写者」至今没有定位**。

⇒ 所以「破坏」到底是**因**还是**果**，目前**无法判定**。
若它本身是果（自环的遍历自己把 f0/f2 写成 0），那守卫就是**正当修复**；
若它是因（某个宽存储 / CAS / SIMD 存 / **宿主写**把它抹了），
那守卫只是**掩盖了一个真正的 bug**。

**注意一个强线索**：那个损坏值
`{f0=0,f2=0,f4=0,f6=0,f8=1,f10=0x400}`
**不可能由任何客机 u16 存产生**（arena creator 写 `f2=i+1`/`f0=0xFFFF`；
allocator 写 `0xFFFF,0xFFFF,0,cap,esz,owner`；free 路径写 `f0,f4,f6`；
`sub_82CBC940` 写 `f0,f10=0xFFFF`；`sub_82CBC9F8` 写 `f10=0xFFFF`）
⇒ **只能是宽存储、CAS、SIMD 存，或宿主写。**
而 PCH 探针现在**已经覆盖** CAS 与 SIMD 存 —— 所以在**去掉守卫**的那一版里，
环里**应该**有它。

### 95.3 下一刀（已派出）

**Task A（归因）**：**只装探针、不装守卫**地重建一轮，让破坏复现，
从 16,384 槽的写环里读出那一条把它抹掉的记录
（地址 / 值 / 宽度 / 客机 `lr` / 客机 `r12` / 写者 id）。
`lr` 在 `0x82xxxxxx` ⇒ 客机写者；否则 ⇒ **宿主写者（我们的 bug）**。
注意 `fn` 在 worker 线程上不可靠（`thread_local g_cur_guest_fn` 回读 `(none)`，
就是那个既有 TLS 缺陷），**`lr`/`r12` 才是可靠标识**。

**Task B（新卡点）**：把释放路径 `sub_82410630` 的循环测出来
（调用次数、pop 的页、pop 前后的 f0/f2/f4/f6、链头是否真的推进），
并检查**守卫「按尾哨兵退出」之后**，下一页的状态是否让**下一次 pop** 出错
—— **push/pop 是一对；守卫改了 push 的收尾，就必须验 pop 还能不能正确配对。**

### 95.4 这一节的教训

> **「装了防护」和「找到了病因」是两件事。**
> ⇒ 防护把症状压住时，**必须单独造一版没有防护的构建**去复现症状，
>   否则**永远归因不了**。
> ⇒ 而且要老实回答：**这个状态在真机上可能发生吗？**
>   若不可能（而原版游戏确实能跑）⇒ 防护是**掩盖**，必须继续找真凶；
>   若可能 ⇒ 防护是**正当的防御**。

## 96. ★★★★ 破坏写者**不可归因**（但「客机存储」整类被排除）；死锁 28 轮未破

2026-10-21，接 §95。

### 96.1 Task A —— 归因失败，但排除了一整类

把守卫改成编译期开关 `FH1_CHAIN_GUARD`（**最终=1，已武装**），
关掉它后损坏**确定性复现**（fnwA8 5/6 轮、fnwB1 4/6 轮，每轮**同一条目、同一组数值**）。
把 PCH 探针窗口从 16 条扩到**整个 pool**（`FH1_POOL_SPAN 0xC000`，
否则坏条目落在窗口外、last-writer 表为空）后重编，损坏轮的 ring 记录：

**29,632 次 guest store，全部 `width=2`**
⇒ **零次 `width=0`**（无 CAS / SIMD 裸访问）
⇒ **零次 `width>=4`**（无宽存储）
写者 `lr` 全是客机：`0x82410668/80`=free path、`0x82CBCC60`=spinner、
`0x82CC5F9C/0x82CC60F0`=allocator、`0x82CC5E9C`=arena creator、
`0x82CBCA4C`=`sub_82CBC9F8`。

**⇒ 坏值在 ring 里没有任何一条记录 ⇒ 损坏不是客机写。**

**⇒ 只剩两个宿主侧候选**：
1. 我们的代码**直接写客机内存**（SDK 的 `Memory::Write*`）；
2. **MEMBASE 滑动窗口** —— 客机看到的 `0x83487AEC` 实际被换页；
   **shadow 探针与 spinner 的链遍历读到的是同一份被替换的内容**，
   所以 spinner 的 head 也读成 0。

⇒ **真机上没有宿主写、没有 MEMBASE 滑动 ⇒ 这条链在真 360 上不会被写坏
⇒ 守卫是「有效」的；但它掩盖的是我们自己的宿主 bug，仍必须找到，
而且它并未让死锁消失。**

**损坏是因不是果**：spinner 第 20291 次调用读到 `head=pool[31].f2=0x0000`
（应为 `0xFFFF`）→ 走进 entry 0 → `pool[0].f2` 也是 0 → 自环
（`CBCC58-C`：link 0..11 全部 `idx=0x0000`）→ 死循环。
**整轮最后两条 ring 记录正是自环的制造者**：`pool[0].f0=0`、`pool[0].f2=0`
（`lr=0x82CBCC60`）。

**时间位置**：很晚 —— spinner 20291/4059 次调用时、29,000+ 次 pool store 之后，
且受害者条目**刚被分配器初始化并挂链**（ring seq 29313-29320）。

### 96.2 Task B —— free path：**push/pop 配对是正确的**，但页永远填不满

每满负载轮 **6137** 次 `sub_82410630` 调用（**开/关守卫完全相同**）。

ring 逐条（seq 8523/8525/8527/8529）：

```
push(lr=0x82CBCC60, f4=0x280) → pop(lr=0x82410668, f4=0x2C0) → push → pop
```

**⇒ pop 归还的正是 push 放进去的 cell，并恢复原 head** ——
**pop 没有归还不该归还的 cell。**
6137 次里 `f4same=0`、`f6nochange=0`（每次都正确推进）；
链头只在「该页耗尽」时移动 **14** 次。

**⇒ 循环的语义**：worker 往某页 push 一个 cell（f6+1），
另一线程把**同一个** cell pop 回去（f6−1）⇒ **页占用率振荡**
⇒ spinner 的成功判据 `f6 + 1 == 4096/esz` **永不成立**
（`POOLWX-PAGE`：page5 / page9 的 `hits=` 都是 0）⇒ 语义量永不释放。

**⇒ 与 §94 的破坏是「同一个缺陷的另一面，但层次不同」**：
破坏打的是**页链的 f0/f2 哨兵**（spinner 的**遍历**）；
free-path 循环是**cell 链永远填不满**（spinner 的**成功判据**）。
**共同根因：spinner 需要某页变「满」，而这两件事都阻止了它。**
**守护既不制造也不改变**这个循环。

### 96.3 死锁：28 轮全未打破

`__imp__NtReleaseSemaphore` 在本 session 全部 **28 轮**
（fnwA6/A7/A8/B1/B2）以及既有 4 轮 fnwA5 中**一律为 0**。

### 96.4 ⚠️ 必须记住的三条限制

1. **探针本身改变时序**：free-path 探针的存在使损坏从 **5/6 轮降到 0/8 轮**
   ⇒ **触发是竞态**，且后续任何工作都必须意识到这一点。
2. **受害者条目随构建变化**（fnwA4 是 entry 5，fnwA8/fnwB1 是 entry 31）。
3. **`wfn` 字段不可用**（`thread_local g_cur_guest_fn` 在 worker 线程上回读
   `__restgprlr_25`）⇒ **只能靠 `lr` 定位写者**。

### 96.5 下一刀

* **宿主侧二选一必须分辨**：
  ① 我们的代码直接写客机内存（SDK `Memory::Write*`）——
     **去审所有写入客机内存的宿主路径**，特别是任何「按 guest 地址写」的代码；
  ② MEMBASE 滑动窗口 —— 检查宿主是否有**换页/重定位**逻辑，
     以及 shadow 探针读到的地址与客机实际读的是否同一份。
  ⇒ **判别手段**：在**客机侧**读 `pool[31].f2` 的**那一瞬间**，
    同时打印**宿主侧同一地址的字节**。若两者不同 ⇒ ②（换页）；
    若相同而值已是 0 ⇒ ①（被写过）。
* **同时回答「谁该让页变满」**：原版游戏里，是谁把不同的 cell 陆续分配进同一页的？
  这里只有「同一个 cell 进进出出」⇒ 需要找**原版里第二个分配者**，
  或确认客机代码里**本该有、却没跑**的那条分配路径。

## 97. ★★★★★★ MEMBASE 滑动**排除**；写入是**宿主侧**；第二个生产者**在跑但自我抵消**

2026-10-21，接 §96。

### 97.1 Task 1：访客视图 == 宿主视图 ⇒ **没有滑动、没有换视图**

新通道在 `sub_82CBCC58` 入口同时取两份字节：
`sc[91]` = 访客用 `REX_LOAD_U16` 读到的 `pool[page].f2`；
`sc[96..100]` = 宿主在**访客自己的地址**上看到的 12 个原始字节。

```
CHAINPROBE-SUM probes=4058 zero=0 ffff=4058 mismatch=0 notsame=0
```

（4 个 worker 轮次全部如此）⇒ **访客与宿主在同一瞬间看到同一份字节**；
`same=1` 恒成立 ⇒ `TranslateVirtual(gva) == base+gva`。

**SDK 侧搜索**：
* `xmemory.cpp:202-203`：`virtual_membase_ = mapping_base_;` —— **只在 `Initialize()` 赋一次**，
  除 `Dispose()` 外无写入；
* `xmemory.h:399-406` `TranslateVirtual()` 是**平铺**的，只额外加
  `heap->host_address_offset()`（该偏移仅用于 0xE0000000 物理堆的粒度补偿，
  **Switch 与 XEX 堆均为 0**）；
* `xboxkrnl_misc.cpp:84`：**`KeSetPageRelocationCallback` 是 STUB** ——
  **XEX 自己的页重定位回调（真机 MEMBASE 滑动的入口）根本没实现**；
* MMAN 轨迹在「被污染」与「干净」轮次之间**逐行相同**（XEX 映像只装载一次）。

⇒ **候选 (ii) 死。**

### 97.2 ★ 但发现了更关键的：整个 12 字节条目被**非池数据**覆盖

```
CHAINPROBE seq=4024 gval=FFFF hraw=FFFF hraw2=3E3F sdkval=3E3F
  gva=834879AA host=00000001834879AA translate=00000001834879AA same=1
  raw=FFFFFFFF/0CC00011/00300000        <- 宿主在访客地址上的 12 原始字节
  hentry=3E3F/001C/003F/8000/0000/8000   <- 同一地址稍后主机看到的东西
  sthit=0
```

* `raw` 与 `gentry` **逐字段自洽**（BE u16）⇒ 访客视图无歧义；
* `hraw2 != hraw` ⇒ **访客读完之后、同一地址的内容被换掉了**，
  而且换掉的**不只是 f2**：整个条目变成 `3E3F/001C/003F/8000/0000/8000`
  —— **三个浮点样的字**；
* `sthit=0` ⇒ **访客 store 环零记录** ⇒ 不是访客写的。

⇒ **§94/§96 说的「f0/f2 变 0x0000」其实不准：那是「整条目被非池数据覆盖」。**
⇒ **写入是宿主侧的**（一个像图形/浮点对象的 12/16 字节结构被写进了客机 pool 区），
**但具体是哪条宿主路径写的仍未抓到。**

⚠️ **这一轮还修掉了对比器自己的一个盲点**：
`REX_LOAD_U16` = **`bswap16`**（字节交换），而上一轮的主机读是**原始字节** ——
`0xFFFF` 恰好对称 ⇒ **检查是瞎的**。字节序必须先钉死。

### 97.3 Task 2：第二个生产者**存在且在跑**，但**同线程自我抵消**

| vtable 组 | RTTI | +0x04 | +0x08 | **+0x0C** | +0x10 | +0x14 |
|---|---|---|---|---|---|---|
| **X** `0x820015F4` | `0x82355738` | `sub_82CBB138` | **`sub_8240AA48`**（worker 派发） | **`sub_8240A938`** | `sub_82CBE440` | `sub_82CBE4E8` |
| **Y** `0x82001548` | `0x82355784` | `sub_82CBB138` | **`sub_8240ACB0`**（POP） | **`sub_8240A848`**（PUSH） | `sub_82CC62A8` | `sub_82409110` |

X 的 `+0x0C`（`sub_8240A938`）驱动生产：
`sub_8240A9D8(obj)` → Y 对象 → `A->vtable[+0x14]` → 若 `(r3 & 0xFF)!=0` → 再取一个 Y 对象
→ `B->vtable[+0x0C]` = PUSH。

census（末拍，fnwB1-05）：
`sub_8240A938=4060`、`sub_8240A848=4059`、`sub_82CBCC58=4059`（push）；
`sub_8240ACB0=6137`、`sub_82410630=6137`（pop）；
`sub_8240AC00=6139`；**`sub_8255AE10=1`（唯一的工作线程）**；
`sub_82474F98=0`（`__imp__NtReleaseSemaphore` 的调用者）。

⇒ **生产者确实在跑**；页填不满的量化工因是 **pop(6137) > push(4059)**，
且 push 与 pop **同在 `sub_8240AA48 → sub_8240A9D8` 这一条链、同一线程上**
⇒ **「一线程 push、另一线程 pop」的设计塌缩成了同一对象自我抵消。**

### 97.4 死锁：29/29 轮未打破

`sub_82474F98`（`__imp__NtReleaseSemaphore` 的调用者）**entries 全部为 0**。

### 97.5 下一刀（已派出）

* **Hunt A（宿主写路径）**：不按代码路径猜，**按数据找** ——
  「什么样的宿主结构是 12/16 字节且含 `0x3F800000` 样的浮点？」
  **关键**：pool 在 `0x8348xxxx`，位于 **XEX 映像自己的数据区**
  （`0x82000000-0x83620000`）—— **一个对客机只读、但宿主可写的区域**。
  ⇒ **宿主有没有往 XEX 映像自己的数据区写过东西？** 那就是 bug。
  ⇒ 在 SDK 的写入咽喉（`xmemory.cpp` 的 `Write*`/`Fill`/`Copy`）装**宿主侧**写监视
  （**不增加客机调用**，避免像上一轮那样把竞态测掉），并**先钉死字节序**。
* **Hunt B（对象/线程）**：X 组对象与 Y 组对象**是同一个还是两个**？
  原版里 push 侧**应该**跑在**另一个线程**上吗？
  ⇒ 若是，则**那条线程在我们的 build 里根本不存在/没跑起来** —— 那就是缺失的生产者。

### 97.6 这一轮的教训

> **「访客看到什么」与「宿主看到什么」必须同址同刻并排取，且**字节序一致**。**
> ⇒ `REX_LOAD_U16` 是 **`bswap16`**；拿原始字节去比 `0xFFFF` 这种对称值，
>   **检查会全绿而什么都没验**（上一轮就栽在这里）。
> ⇒ **「两边一致」是结论，不是默认**：必须**证明**它们在同一瞬间取自同一份字节。

## 98. ★★★★★★ 两条独立线索同时收窄：宿主 2 字节写 + 一条**从未运行**的生产通道

2026-10-21，接 §97。

### 98.1 Hunt A：写入是**宿主侧 2 字节写**，且是「拷贝」不是「清零」

| 观测 | 值 |
|---|---|
| 宿主 pool 事件（11 轮） | **19,434 次，宿主写入 = 0**（`Zero/Fill/Copy` 命中全 0；`TranslateVirtual` 派生的指针**全是我们自己的读探针**） |
| 客机 pool store | **28,996 次，全部在 entry+4 / +6，从未写 f2** |
| `f2` 的时间线 | 客机读的那一刻 **0xFFFF（健康）**，下一次心跳变成 **`0x3E3F`** ⇒ **一次 2 字节宿主写**，落在客机读之后、心跳之前 |
| 写进去的字节 | 是**镜像里已有字节的一份拷贝**：pattern `80 00 00 3F 80 00 00 00…` 在 `fh1_image_82000000.bin` 里出现 **20 次**；`3F 80 00 00`（BE float 1.0）出现 **1720 次** ⇒ **「拷贝」不是「清零」** |

**剩余四条宿主写路径**：

1. **`xfile.cpp:158-165`** —— 客机把文件直接读进客机缓冲
   （`TranslateVirtual(buffer_guest_address)` + `file_->ReadSync`）。
   ⚠️ **`xfile.cpp` 不在 link-trace.sh 的 REBUILD 名单 ⇒ 它的 inline `TranslateVirtual`
   没埋点 ⇒ 本监视器根本看不见它**；且客机 VFS 非空（`opendir` 成功、列出 cache/media/…）
   ⇒ **路径可达 ⇒ 当前最像的写者**；
2. `xmemory.cpp` 的 `BaseHeap::AllocFixed`/`AllocRange`（≈1493/1603）
   直接 `memset` 已提交区，**绕过 `Memory::Zero/Fill/Copy`**；
3. **约 140 个 link-trace.sh 不重编的预编译 `sdk-obj/*.o`**（audio/*、xam_net/ui/user、
   xboxkrnl_io/_modules/_ob/_debug、xfile.cpp、elf_module.cpp…）**保留旧 inline
   `TranslateVirtual`，经由它们的写全部漏网**；
4. **Eden 自己**（NRO 之外）：记录到的 caller（`0x809FA7D4`/`0x811377D4`/`0x80A42534`）
   是 **Windows 进程地址**，不在 aarch64 ELF（text 161 MB，`0x0-0x9A4xxxx`）内
   ⇒ **Eden 的写永远不会出现在 NRO 的环里**。

### 98.2 Hunt B：push/pop **塌缩已实测**；且有一条**从未运行**的通道

per-thread census（8 个好轮完全一致）：

| 函数 | 主线程 | worker 线程 | 合计 |
|---|---|---|---|
| PUSH `sub_8240A848` | **4042** | 16 | 4058 |
| POP `sub_8240ACB0` | **6101** | 36 | 6137 |
| spinner `sub_82CBCC58` | 4042 | 16 | 4058 |
| worker 体 `sub_8255AE10` | 0 | **1** | 1 |
| worker 的轮询 `sub_824843E8` | 0 | **1** | 1 |

⇒ **99.6% 的 push 与 99.4% 的 pop 在同一条线程上** ⇒ 设计塌缩**实测确认**（不再是推断）。
X（客机单例 `0x832DF040`）与 Y（映像静态量 `0x8349FF80`）**是两个不同对象**。

**★ 而有一条通道从未运行**：`sub_823F3430` / `sub_823F2FE8`
（各自是 Y 同槽位的**唯一静态调用者**）**在本 build 里一次都没跑**
（修好探针后仍为 0）—— **这很可能就是原版真正的生产路径**。

⇒ **缺的既不是线程，也不是对象，而是「让 worker 线程走到生产路径的那个条件」。**
worker 线程**存在**（`sub_8255AE10`=1），但**卡在 `sub_824843E8` 里出不来**
（`sub_823ED888`=0、`sub_824866F0`=0、`sub_82C00E50`=0），
只贡献 16 次 push。

### 98.3 死锁：11/11 轮未打破

`sub_82474F98`（`__imp__NtReleaseSemaphore` 的调用者）**entries 全部为 0**。

### 98.4 下一刀（已派出）

* **Hunt A**：把**漏网的路径**补上埋点（`xfile.cpp` 加进 REBUILD 名单、
  `BaseHeap::Alloc*` 的 `memset`），并把监视范围从 `0x83480000-0x83488000`
  扩到**整个 arena**（约 512 MB）且**同时记录「源区间」** ——
  被写进去的字节就在镜像里，**若源是镜像地址，写者就是一次「拷贝」**。
  同时把「caller 在 NRO 的 aarch64 text 内」与「caller 是 Windows/Eden 地址」**分开统计**
  —— 因为 **Eden 自己的写永远不会出现在 NRO 的环里**，若最终只剩这一种解释，
  就必须换到 Eden 侧去看。
  **⇒ 监视器必须先有阳性对照**（故意写一次已知位置，确认它报得出来）——
  **从没报过的监视器不是「没有」的证据。**
* **Hunt B**：查 `sub_823F3430`/`sub_823F2FE8` 的**门控条件**是什么，
  并与**原版二进制**逐指令核对（`rlwinm` 的操作数按 `(bits20-16, bits25-21)` 打印、
  掩码字段 **MSB 起算** ⇒ **必须手工拆位**，阳性对照 `sub_82CBCC58` = 92/93）。
  ⇒ 若门控依赖「宿主必须回调客机」，就去找**缺的那个注册/import**。

## 99. ★★★★★★ 抓到真凶：**预编译件是照着过期头文件编译的**（系统性问题）

2026-10-22，接 §98。

### 99.1 Hunt A：`sdk-obj/system_xfile.o` 读的是**错位的 `BaseHeap` 字段**

`link-trace.sh` 链接约 **140 个它不重编的预编译 `sdk-obj/*.o`**。
其中 `system_xfile.o` **是照着过期的 `BaseHeap` 布局编译的**：

| | 读 `heap_type()` | 读 `host_address_offset()` |
|---|---|---|
| **预编译件** | `ldrb w1,[x2,#24]` | `ldr w0,[x0,#44]` |
| **当前源码** | `ldrb w1,[x22,#32]` | （不同） |

⇒ 它算出的「文件读入访客缓冲区」**目标地址是错的**
⇒ **访客的文件读落在 free-list pool 上**。

实测：每轮 8 次文件读，其中

```
xfileread dst=83446228 size=262144
```

—— **256 KiB 读进 XEX 映像区**，离 pool 基址只差 **0x1750**。

**把 `xfile.cpp` 加进 link-trace.sh 的 REBUILD 名单、用当前源码重编后
⇒ 污染从 7/7 好轮降到 0/4 好轮。**
阳性对照 4/4 PASS：`POSCTL scratch=3000D000 fill-readback=A5 copy-from-image=82000000
events=3 writes=3 saw_fill=1 saw_copy=1 saw_dest=1 verdict=PASS`。

### 99.2 ★ 这不是个案，是**一类**移植 bug

**「预编译件照着旧头文件编译 ⇒ 静默读错结构体字段」**
⇒ 只要 SDK 头里的结构体布局变过而预编译件没跟着重编，链接产物就会**静默地**
用错偏移读写客机/宿主结构。`xfile.o` 只是**第一个被发现的**。

⇒ **系统性审计成为必须**：把每一个**不被重编**的预编译件，逐个对照**当前头文件**
的字段偏移。

### 99.3 Hunt B：那条「未运行通道」是**原版里的死代码**（假设关闭）

`sub_823F3430` / `sub_823F2FE8` 属虚表基址 guest **`0x82001E18`**；
而**这个虚表地址在 recomp 里从未被物化**
（对照：`0x82001548` 确实在 `recomp.166.cpp:269` 被物化 ⇒ 检索法有效）。
映像里该地址只有 2 处（虚表槽 + 异常表），无静态实例
⇒ **对象从未被构造** ⇒ **原版同样如此** ⇒ **这是死代码，不是缺失的生产者。**

### 99.4 死锁**仍未打破**，且机制与污染无关

4/4 轮 `sub_82474F98`（`__imp__NtReleaseSemaphore` 的调用者）= **0**。
剩余机制仍是 **push/pop 塌缩**（主线程 push 4042-6260 vs pop 6101-10386：
**pop 比 push 多** ⇒ 页的 `f6` 往下走 ⇒ spinner 的精确判据永不成立）。

### 99.5 下一刀（已派出）三件事

1. **对照构建**：把 `xfile.cpp` 用当前源码重编、**但去掉新埋点** ⇒
   污染是否仍为 0？⇒ **区分「真修好」与「埋点扰动了竞态窗口」**
   （这是本项目反复出现的教训：**探针会改变时序**）。
2. **★ 系统性审计**：对每一个**不被重编**的预编译 `sdk-obj/*.o`，
   用 `objdump` 读出它访问的结构体字段偏移，与**当前头文件**逐个对照，
   列出全部不匹配。**阳性对照必须是 `system_xfile.o` 能复现 +24 vs +32。**
   （还要查反向：源码重编的那批与预编的那批**布局是否一致**。）
3. **多出来的 pop 从哪来**：主线程 pop 比 push 多 ⇒ **哪一页**、
   **哪条路径**发起了无对应 push 的 pop。

⚠️ 另有一条**残留风险**留给 Eden 侧：
`mman_switch.cpp:place_guest_range()` 走 `svcMapMemory(guest_va, host_buf, size)`，
而预放置窗口 `REX_GUEST_PREPLACE=0x182000000/0x1620000`
**正好是含 pool 的 XEX 映像区** ⇒ **模拟器手里确实握着 pool 所在内存的宿主指针**。
⇒ 若污染仍在，下一个仪器是 **Eden 侧**：在 `arena_base + 0x83487978` 上设
x86 硬件观察点（DR0），在模拟器的异常处理里抓出错指令指针。

### 99.6 这一晚最贵的一课

> **「预编译件」不是「已验证的产物」，它只是「某个时刻的快照」。**
> ⇒ 一旦 SDK 头（结构体布局、内联函数）变了，**没被重编的预编译件就会静默地**
>   用旧布局 —— **编译通过、链接通过、运行也「看起来正常」，只是数据被悄悄写坏**。
> ⇒ **凡是「链接产物里混着预编译件 + 从源码重编的件」的项目，
>   必须有一条「ABI/布局一致性」的审计**，否则这类 bug 会以「 mysterious 数据损坏」
>   的形式反复出现，而每次都查不到根因。

## 100. ★★★★★★ 更正 §99.1；**系统性 ABI 陈旧度**坐实并修了 7 个；28 个条目零 push

2026-10-22，接 §99。

### 100.1 ⚠️ 作废 §99.1：「7/7 → 0/4」**不可复现**

给 `include/rex/memory/guest_watch.h` 加 `FH1_GUEST_WATCH` 开关，
**控制构建把它置 0** ⇒ `xmemory.h` 的 `TranslateVirtual` 钩子 +
`xmemory.cpp` 的 5 个 + `xfile.cpp` 的 1 个埋点**全部编译掉**
（`link-trace.sh` 在控制构建里**未改**，`FORCE_REBUILD=1` 让所有 SDK TU
对着当前头重编）。`LINK OK`，NRO 162,922,552 B。

| 构建 | 轮次 | `f0f2bad` | `hraw!=hraw2` |
|---|---|---|---|
| **对照（无埋点）** | ctrl-01 | **66** | 116 |
| **对照** | ctrl-03 | **87** | 179 |
| 带埋点 | 03:41 | **88** | 164 |
| 带埋点 | 03:50 | **57** | 86 |
| 带埋点 | 03:55 | **58** | 130 |

⇒ **污染既不是埋点的锅，也不是 `xfile.o` 过期布局的锅。**
⇒ 上一轮记的「7/7 → 0/4」**不成立**：同一个带埋点构建自己在三轮里分别有
**88 / 57 / 58** 行 `f0f2bad`。**§99.1 作废。**

### 100.2 ★★ 系统性 ABI 陈旧度：**坐实，且已修 7 个**

预编译件快照于 **2026-09-28 16:09–16:20**；此后 11 个 SDK 头被改，
其中**两个改变了布局**：
* `xmemory.h`：新增 `host_base_`（+8 字节，2026-10-22 01:38）
* `xthread.h`：`XThread` 新增 `exit_event_` / `reentry_jmp_buf_` / `reentry_address_`
  与新虚函数 `Reenter`（2026-10-06）

**方法**：155 个被链接的预编译件 → 用 `g++ -M` 找出 65 个依赖变化过的头
→ **用当前头重编同一份源码，逐函数对比反汇编**。
判据：**源码改动会改「指令序列」，布局改动只挪「立即数」**
⇒ 只在助记符序列完全相同而立即数不同时报。
其余 **90 个不依赖任何变化过的头 ⇒ 结构上可证无害**。

**阳性对照（必须复现 +24 vs +32）—— 已复现**：
预编 `system_xfile.o`：`ldrb w1,[x2,#24]` / `ldr w0,[x0,#44]`；
现编：`ldrb w1,[x2,#32]` / `ldr w0,[x0,#52]`。

**二分归因（决定性）**：把 `host_base_` 从 xmemory.h 副本里删掉后重编
⇒ `system_xfile.o` / `system_elf_module.o` 与预编件的偏移差异**归零**；
把 xthread.h 回退到 HEAD ⇒ `+224/+464/+120` 的位移**全部消失**。
⇒ **两个成因各自独立坐实。**

**仍在链接的 7 个过期件（已修）**：

| 预编译件 | 字段 | 旧 → 新 | 成因 |
|---|---|---|---|
| `system_elf_module.o` | `BaseHeap::host_address_offset_` | +44→+52 | `host_base_` |
| `audio_audio_system.o` | 同上 + 2 个成员 | +44→+52、+224→+232、+464→+472 | 两个头 |
| `audio_xma_context.o` | 同上 ×3 | +44→+52 | `host_base_` |
| `audio_xma_decoder.o` | 1 个成员 | +464→+472 | `xthread.h` |
| `graphics_command_processor.o` | 1 个成员 | +464→+472 | `xthread.h` |
| `graphics_graphics_system.o` | 1 个成员 | +224→+232 | `xthread.h` |
| `system_xmutant.o` | 1 个成员 | +120→+128 | `xthread.h` |

另有 4 个**已因重编而不在归档里**：`system_xfile.o`（已知案 3 处）、
`system_xmemory.o`（**38 个函数**，整个 BaseHeap/PhysicalHeap 面）、
`system_xsemaphore.o`（+24）、`system_xevent.o`（源码也改了）。

**反向检查坐实了危害机制**：源码重编的那批由当前头编译 ⇒ 与当前头**一致**；
预编的这 7 个 ⇒ **不一致**。**这正是「互相写坏对方结构体」的通道。**

### 100.3 多出来的 pop：**28 个条目有 pop 但零 push**（整页被抽干）

| 条目 | pop 次数 | 条目 | pop 次数 |
|---|---|---|---|
| 13,15,18–23,27 | 各 **128** | 46 | 26 |
| 37,44 | 各 **64** | 47,50,52,55,58,60,61,63,65,66 | 各 10 |
| | | 68 / 14 / 0,1,26,30,32 | 8 / 5 / 各 1 |

（128 = 4096/32、64 = 4096/64 ⇒ **一次抽走整页的 cell 链**。）
**全部来自 `sub_82410630`**（`lr=0x82410668`，`r12=0x8240AD08` → `sub_8240ACB0` 链）。
这些条目上 f6 从页容量（0x80=128、0x40=64）**一路减到 0，没有任何配对的加**
⇒ **这就是那个「配不平」的记账缺口**。
⇒ 而 push 探针记录了每一次 `sub_82CBCC58` 入口 ⇒ **这些页的 cell 由另一条路径分配，
那条路径尚未定位。**

⚠️ **同时订正 §98/§99 的前提**：spinner 的精确判据**并非「永不成立」**。
wid=10 探针记录 `(v=f6−1, x0=条目, x1=f6, x2=4096/elem_size, x3=elem_size)`，
**`x1==x2` 在 6170 次里成立 48 次**；条目 5 的 `f6max=340`、**`maxf6p1=341 == cap=341`**，
467 次里命中 **13** 次（对照构建同样）。
只是多数条目够不到容量（条目 24 最高 x1=48/cap 128；条目 3 = 124/128；
条目 38 = 127/128；条目 4 = 78/85）。
⇒ **push/pop 失衡是真的，但单靠它解释不了死锁。**

### 100.4 下一刀（已派出）

1. **先跑一次带 7 个新 REBUILD 项的 `link-trace.sh` + ≥4 轮** ——
   确认这 7 个过期件**不是**死锁因（它们全在音频/图形/ELF 路径上，与 pool 地址不沾边）。
2. **下一刀指向真正对得上的两条线**：
   * 写入 pool 的那次 **256 KiB 文件读**（`xfileread dst=83446228 size=262144`）的
     **真正宿主写者**（对照构建里污染照旧 ⇒ 写者仍不在已列的 7 个过期件里）；
   * **28 个零 push 条目的 cell 是谁分配的**（push 探针看不到 ⇒ 另一条路径）。

### 100.5 这一节的两条方法论

1. **「修好了」必须能被复现。** §99.1 用 4 轮得出「污染 7/7 → 0/4」，
   而对照构建 3 轮就出现 66/87 —— **样本太小 + 竞态 ⇒ 结论会自己翻转**。
   ⇒ **修复类结论至少要有 ≥8 个有效轮次**，且必须有一轮「关掉修复」的对照。
2. **「预编译件」不是「已验证的产物」。** 它只是某个时刻的快照；
   SDK 头一改，没重编的件就会**静默地**用旧布局读写结构。
   ⇒ **链接产物里混着预编件与源码件的项目，必须有一条 ABI/布局一致性审计。**
## 101. ★★★★★★ 「池被宿主写坏」这条主线**作废**；死锁的运行时地面真相拿到：**worker 在 `sub_82470CB0` 的循环里活锁**

本节记录 2026-10-22 08:28 之后的一轮。结论先行：

1. **§94 / §96 / §99.1 的「宿主 2 字节写把 free-list pool 写坏」这条主线，证据链已经塌了**，
   降级为「待再审」。塌掉它的不是新证据，而是**上一轮自己用的两个指标都是坏的**。
2. **死锁的运行时地面真相拿到了**（此前几十轮都只有 census 计数，没有「线程停在哪」）：
   * **主线程**（`guest=30013018`）停在 `__imp__NtWaitForSingleObjectEx`，`r31=F80003C4` = 那个信号量；
   * **worker 线程**（`guest=30033018`，入口 `8255AE10`）停在 **`sub_82470CB0` + 0x74C**，
     即 `bl __imp__RtlLeaveCriticalSection`；
   * **worker 不是被 mutex 挡住，是在一个循环里空转**（活锁），释放代码在循环外 ⇒ 永不释放。
3. **当前唯一未解问题收窄成一句话**：`sub_82470CB0` 那个循环的出口条件为什么永不成立。

---

### 101.1 起点：上一轮 worker 的三条结论，以及它们自己暴露的仪器缺陷

上一轮 worker（cutAL）交回三条结论，本节逐条处理：

| 它的结论 | 本节裁决 | 理由 |
|---|---|---|
| 7 个新 REBUILD 过期件**不是**死锁因（15 轮可用，`sub_82474F98` 全 0） | **成立** | 与本节独立得到的运行时图景一致 |
| 28 个「零 push」条目由 allocator `sub_82CC5F48` 分配，零 push 合法 | **待再审** | 结论依赖的 writer-lr→函数映射尚未逐条核对（§100.3 的表就是这么来的） |
| 「池污染在 03:40 之后归零」 | **不可信** | 它用的严格指标本身要再审；且它自己承认旧指标 `f0f2bad` 是假阳性 |

**它自己暴露的三个仪器缺陷（比它的结论更重要）**：

1. **focus ring 从不排空** —— 只在 general ring 为空时排空，而 general ring 每拍都有新记录
   ⇒ 「0 条 HOSTPOOL-FOCUS」**不是证据，是没跑过的排空**。
2. **focus 范围只覆盖池的前 0x688 字节**（`0x83480000–0x83488000`），
   而池是 4096×12 = **0xC000** 字节，结束于 `0x83493978` ⇒ **只盯了 ≈3.4%**。
3. **ring 只有 16384 条而一轮产生 40771 条 POOLSTORE** ⇒ burst 覆盖最旧槽位
   ⇒ **「某个 lr 没出现」不是「那次写不存在」**。

⇒ **这三条直接推翻了 §94/§96/§99.1 的证据链**：那些结论的「没找到写者」，
是在一把只覆盖 3.4%、而且记录会丢的尺子上量出来的。

⚠️ **但方向也不能反过来说「池没问题」**：只能说**旧证据不成立**。
（已派对抗审计，见 §101.8。）

---

### 101.2 ⚠️ 我自己这一轮犯的错：**census 的「重名行遮蔽」**

我本轮第一版跨轮次表用了「每个函数名取最后一行」。

**这是错的**，而且错得极其像真的。项目早就记过这个缺陷类
（`cutI-worker-pc.py` 的文件头：「`fh1_pc_sample` 命中第一个同名行就停
⇒ 重名函数会有一行**永远为 0**，而且两行打印得**一模一样**」）。

FN-WATCH census 里同名**两行**的情况（fnwG1-07）：

| 名字 | 活行 | 死行 |
|---|---|---|
| `sub_8255AE10` | 1（fnw55 线程入口） | **0**（fnw89） |
| `sub_82449608` | **4067**（fnw54） | **0**（fnw89） |
| `sub_82CBCC58` | **4067**（fnw89） | — |
| `sub_82410630` | **6138** | **0** |
| `sub_8240AC00` | **6140** | **0** |
| `sub_8240ACB0` | **6138** | **0** |
| `sub_82CC5F48` | **67** | **0** |

⇒ 我第一版表里「`sub_82449608` = 0 ⇒ spinner 从没被调过」**是假的**，真相是 **4067**。

**正确读法（已固化成 `eden-test/_scratch/cutAW-table.py`）**：
① 取 `fn_watch_total` **最大**的那一块（不是最后一块）；
② 每个名字**所有行都打出来，带标签**；
③ 绝不只留最后一行。

**方法论**：**「同名的两行」= 两个不同的探针点，值不同是正常的；
把它们合并成一行再取「最后」，就会把「永远为 0 的那行」当成事实。**
⇒ **任何「某函数没被调用」的阴性结论，必须先确认自己拿的是活行。**

---

### 101.3 纠正后的真实 census（fnwG1-07，`fn_watch_total=350764`）

| 探针 | 值 | 含义 |
|---|---|---|
| `xstart` / `sub_82A7C738` | 1 / 1 | 客机只跑一遍、构造表只走一遍 ✅ |
| `sub_8255EB08` / `sub_8255AE80` | 1 / 1 | 启动器与「起 worker 后自己等」各 1 次 |
| `sub_82A72890` | **2** | 线程创建 **2** 次 |
| `sub_8255AE10` | 1（fnw55）/ 0（fnw89） | worker 体进入 **1** 次 |
| **`sub_82CBCC58`（THE SPINNER）** | **4067** | **spinner 在跑，不是没跑** |
| `sub_82449608` | 4067（fnw54）/ 0（fnw89） | 「spinner 唯一调用者」这条**注释已被数据证伪** |
| `sub_82410630`（pop） | 6138 | 弹出路径 |
| `sub_82CC5F48`（分配器） | 67 | |
| `sub_8240AC00` / `sub_8240ACB0` / `sub_82C0F6C0` | 6140 / 6138 / 6138 | 懒初始化大循环 |
| `sub_824090B0` | 8169 | |
| `sub_824843E8` | 1 | |
| **`sub_823ED888`** | **0** | |
| **`sub_82C00E50`（取句柄→释放）** | **0** | **释放路径从未到达** |
| **`sub_82474F98`（`__imp__NtReleaseSemaphore`）** | **0** | **从未释放** |
| `sub_82C00E10`（建句柄并写槽） | **2** | 句柄建了两次（ctor 只有 1 次） |

⇒ **spinner 跑了 4067 次，释放一次都没发生。** 这才是死锁的形状。

---

### 101.4 ★★★ 死锁的运行时地面真相（此前几十轮都缺这一项）

以前所有轮次都只有 census 计数，**从没有回答「线程此刻停在哪条指令」**。
本轮用 `fh1_crash.log` 的心跳线程快照 + 指令级解析补上了。

**fnwG1-07 挂起时刻的 5 个线程**：

| 线程 | `run lr` | 入口 | 现场 |
|---|---|---|---|
| tid=1 `30013018` **主线程** | `82465EF8` | `82A6FBC0`(xstart) | **`r31=F80003C4`**（信号量句柄）、栈上 `823E91D4` |
| tid=2 `3001D018` | `82465EF8` | `82C07068` | 与主线程**同一 PC**，`r31=F8000370` |
| tid=3 `30033018` **worker** | **`824713FC`** | **`8255AE10`** | 栈：`82C61DF0 / 824092CC / 82A6D89C / 82CC1264 / 82A6D89C / 82C2E214 / 82CC1A44` |
| tid=4 `30044018` | `82A7A388` | `82A7A280` | |
| tid=5 `3004C018` | `82A74744` | `82A746F8` | |

**指令级解析**（`cutAY-resolve.py`，用 `ctx.lr = 0x...` 站点反查源码行；阳性对照
`0x824843E8 / 0x82A7C738 / 0x8255AE10 / 0x82CBCC58 / 0x82449608 / 0x82C00E50` 全部 offset=0 通过）：

```
主线程  82465EF8  sub_82465EC0 +0x38  (recomp.24.cpp:872)   __imp__NtWaitForSingleObjectEx(ctx, base);
        823E91D4  sub_823E91C0 +0x14  (recomp.175.cpp:26)   bl 0x82465eb8      ← 「取句柄然后等」
        8255AEE4  sub_8255AE80 +0x64  (recomp.186.cpp:4067) bl 0x823e91c0      ← 主线程等在这里
        8255EB74  sub_8255EB08 +0x6C  (recomp.201.cpp:3652) bl 0x8255ae80
        82A6FD50  sub_82A6F9D8 +0x378 (recomp.27.cpp:18264) bl 0x8255eb08
        82A7C7F0  sub_82A7C738 +0xB8  (recomp.159.cpp:18837) REX_CALL_INDIRECT_FUNC

worker  824713FC  sub_82470CB0 +0x74C (recomp.134.cpp:1896) __imp__RtlLeaveCriticalSection(ctx, base);
        82A6D89C  sub_82A6D870 +0x2C  (recomp.185.cpp:19736) bl 0x82470cb0
        82CC1264  sub_82CC1210 +0x54  (recomp.109.cpp:27079) bl 0x82a6d870
        82CC1A44  sub_82CC1A00 +0x44  (recomp.158.cpp:26173) bl 0x82cc1210
        82C2E214  sub_82C2E168 +0xAC  (recomp.230.cpp:24266) bl 0x82de7330
        824092CC  sub_82409268 +0x64  (recomp.44.cpp:268)    bctrl (REX_CALL_INDIRECT_FUNC)
        82C61DF0  sub_82C61DC0 +0x30  (recomp.198.cpp:26562) bl 0x82c7cd58
```

⇒ **主线程：确实停在等信号量上（`r31=F80003C4`）。**
⇒ **worker：停在 `sub_82470CB0` 里的 `RtlLeaveCriticalSection` 调用点。**

---

### 101.5 ★★ 它是**活锁**（循环空转），不是**阻塞**（被 mutex 挡住）

这个区分决定修法，必须做实，两条独立证据：

**证据一：SDK 自带的临界区步进探针**（`fh1_critsec.log`，947 行 = 932 条 `CS-PROBE` + 15 条 `CS SAMPLE`）。
`me=30033018` **正是 worker 线程**（与 §101.4 的 `F-handle=F80003E4 guest=30033018` 同一个客机对象）：

```
CS-PROBE seq=152154 step=5 cs=40000618 owner=00000000 me=30033018
CS-PROBE dumped=32 seq_max=152026
```

探针的 step 0→7 **完整循环了 152,026 次且到日志末尾仍在继续**。
若 worker 卡在 `RtlLeaveCriticalSection` 内部等 mutex，探针会停在某个 step 上**再也不往下走**。

**证据二：PC 恒定性**（`cutAZ-constancy.py`，逐心跳统计每线程的 `run lr`）：

```
fnwG1-07 worker(30033018) 18 个心跳：824713FC ×7  8240AD08 ×2  82410698 ×2  82A7D0A8 ×1  82A7A8BC ×1  82453180 ×1
fnwG1-05 worker(30033018) 18 个心跳：824713FC ×4  8244965C ×2  82CC1A44 ×2   82A79EB4 ×1  82CC60F0 ×1  8310F184 ×1
```

⇒ PC **在多个地址之间轮转**，不是冻结在一条指令上。
⇒ 而且轮转路径正是：**分配器 `82CC60F0`(=sub_82CC5F48+0x1A8) → spinner 的调用者
`8244965C`(=sub_82449608+0x54) → pop `82410698` → 懒初始化 `8240AD08` → 离开临界区 `824713FC` → 再来一轮。**

⚠️ **注意 SDK 里早就有人写过同一现象的注释**（`xboxkrnl_rtl.cpp:558-565`）：
> The guest's worker thread is parked inside RtlLeaveCriticalSection_entry
> (its ctx.lr is the resume label after `bl __imp__RtlLeaveCriticalSection`, and
> ctx.lr != ctx.r12, so the call never returned).

**⇒ 上一轮会话已经定位到同一处，但当时判成「卡在 mutex」，本轮证明那是「在循环里」**，
差别很大：卡在 mutex 要查锁，循环空转要查**出口条件**。

---

### 101.6 vtable 轴：**排除**（不是问题）

懒初始化包装器 `sub_8240AC00` 通过单例 `0x832DF040` 的 vptr `0x820015F4` 调 `vtable+8`。
运行时读到 `vt0=82CBD8E8 vt4=82CBB138 vt8=8240AA48 vt12=8240A938`。

**核验原版 XEX 映像**（大端，`file_offset = guest_addr − 0x82000000`，
`tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin`，23,199,744 B）：

```
guest 0x820015F4 (file_off 0x15F4) = 82cbd8e8 82cbb138 8240aa48 8240a938   ← 与运行时逐字节一致
这 16 字节在整张 23 MB 映像里只出现 1 次（file_off 0x15F4）
```

⇒ **虚函数表没有被篡改，间接调用目标 `0x8240AA48` 就是原版正确的函数。**
⇒ 顺带：`0x82001E18` 处也是真实内容（`8235581c 82cc2e38 82cc2990 82cbb2f0`），
「原版死代码未物化」那条旧说法**也要重新核对**。

---

### 101.7 「结果槽读出 0」的两种解释，被原版映像**劈成两半**

`CUTAE2` 每拍报 `res=00000000`（`0x832DF024`）。原版映像里：

```
guest 0x832DF040（单例）    = 00000000 00000000 00000000 00000000
guest 0x832DF024（结果槽）  = 00000000 00000000 00000000 00000000
```

⇒ 这两处在原版里**就是全零 BSS** ⇒ 运行时读到 0 **必然是「从未被写入」**，
不是「被写成了 0」。⇒ 于是判据分成两半：
**(a) 包装器返回了 0；还是 (b) 包装器根本没返回。**
⚠️ 光看这个槽**分不出来** —— 这是典型的「观测层字段的产地」陷阱。

---

### 101.8 两条**互相独立**的证据路径撞到同一地址

| 路径 | 手段 | 结论 |
|---|---|---|
| 我（Chief） | `fh1_crash.log` 心跳线程快照 → 指令级反查 `ctx.lr` 站点 | worker 在 `824713FC` = `sub_82470CB0`+0x74C |
| 宿主侧审计 Agent | `fh1_trace.log` 里 `XT Execute thread='XThread0003 (F80003E4)' addr=82A7D410 func=0x8859dfc0`，0 条 `XT guest code returned` | 同一地址；且 **trampoline 确实把控制权交出去了** |

⇒ **H1（线程 trampoline 没把控制权交出去）排除；H2（信号量丢失唤醒）排除**
（宿主 `Release` 在等待者 mutex 下加计数、`Wait` 在同一 mutex 下复查谓词，
`threading_posix.cpp:472-483 / 282-313`；且实测 `0 [ReleaseSemaphore]`）。
⇒ **根因在客机控制流**：worker 在 `sub_82470CB0` 的循环里出不来。

**宿主侧审计另外给出三条（尚待处置）**：

1. `XObject::TimeoutTicksToMs` 把**正的（绝对）超时塌成 0 ms**（`xobject.cpp:501-513`）
   ⇒ 主线程的等待计数冲到 **704,644,577**；poll 节流默认关闭（`xobject.cpp:301-303`）。
   ⇒ **这是「启动器有时压根没被走到」的最佳宿主解释。**
2. 链接进去的 `core_threading_posix.o` 是 **2026-09-28 的旧件**，缺 `PollThreadControlPoints`（nm 验证）
   ⇒ **协作式挂起从未生效**。
3. `XThread::Reenter`（`xthread_switch.cpp:67-82`）只记录客机地址、**从不派发**（潜在缺陷，本轮未被触发）。

---

### 101.9 当前唯一未解问题

> **`sub_82470CB0`（`pinyon_shift_recomp.134.cpp`）里那个循环的出口条件，为什么永不成立？**

已知：
* worker 的 PC 在这个函数的多个点上轮转（`+0x74C` 是其中一个）；
* `sub_82CBCC58`（spinner）被调 **4067** 次；
* 释放路径 `sub_82C00E50`（=0）、`sub_82474F98`（=0）**从未到达**。

⇒ **要拆的三件事**（已派静态分析）：
1. `sub_82470CB0` 的循环头 / 回边 / 出口条件 / 循环内测的状态；
2. `sub_82CBCC58` 是不是就在这个循环里被调（`sub_82449608` 的 fnw89 探针为 0，**「唯一调用者」这条注释已被证伪**），真实调用点是谁；
3. 循环外那段「取句柄 → 释放」的代码与循环的关系。

⚠️ **同时要复核的探针注释**：`fh1_switch_main_extdata.cpp` 里写「worker 第一句是
`li r3,712 ; bl sub_8240AC00`」——**运行数据不支持**（`sub_8240AC00` 活行 6140 次是主线程那条大循环，
fnw89 行是 0；`sub_82C00E50` 是 0）。**注释是假设，不是事实。**

---

### 101.10 本节沉淀的三条方法论

1. **阴性结论要先证伪「读数通道」，再谈被测对象。**
   §94/§96/§99.1 连续三次栽在同一处：**用的尺子只覆盖 3.4%、记录还会丢**。
   ⇒ **「没找到写者」必须先回答：扫描范围覆盖全了吗？记录会丢吗？已知对象在里面吗？**
2. **同名多行 = 多个探针点，合并即造假。**（§101.2）
   ⇒ **任何「某函数没被调用」的结论，先确认拿的是活行。**
3. **「卡住」和「在转」必须分开。** 两者在快照里都表现为「同一个 lr」。
   ⇒ 判据：**PC 恒定性**（跨心跳是否轮转）+ **被测调用自己的步进探针**（step 是否走完）。
   本项目两样都有，且**都指向「在转」**。
   ⇒ 推论：**「线程停在某条指令」这句话，如果不带「是否轮转」，是没有信息量的。**
## 102. ★★★★★ 更正 §101.8 的一条；并记一次**我自己把「被省略的窗口」读成「不存在」**的错误

本节只做两件事：把 §101 里**已被推翻**的结论更正掉，以及把这一轮真正收敛下来的图景写准。

---

### 102.1 ⚠️ 作废 §101.8 第 1 条：「`TimeoutTicksToMs` 把正超时塌成 0 ms」

§101.8 写了：

> 1. `XObject::TimeoutTicksToMs` 把**正的（绝对）超时塌成 0 ms**（`xobject.cpp:501-513`）
>    ⇒ 主线程的等待计数冲到 **704,644,577**；poll 节流默认关闭（`xobject.cpp:301-303`）。

**这条不适用于本路径，撤回。** 运行日志给出的实测值是：

```
NTWAIT PRE-WAIT seq=1 handle=0xf8000370 type=2 raw_timeout=0 -> ms=-1
NTWAIT PRE-WAIT seq=704644577 handle=0xf80003c4 type=8 raw_timeout=0 -> ms=-1
WAITPROBE OUTSTANDING seq=1 handle=F80003C4 ... timeout_ms=9223372036854775807
```

`raw_timeout=0 -> ms=-1` + `timeout_ms=INT64_MAX` ⇒ **客机传的是空指针（= 无限等待）**，
宿主走 `opt_timeout == nullptr` 分支 ⇒ `milliseconds::max()` ⇒ **真的是无限等待**。
`TimeoutTicksToMs` 在这条路径上**根本没被调用**。

⚠️ **那个 `uint64_t < 0` 恒假的硬伤仍然存在**（`xobject.cpp:501-513` 与
`xboxkrnl_threading.cpp:1181-1190` 的探针内联副本各一份），但它只影响**非空超时指针**的路径
⇒ **是潜在缺陷，不是本死锁的原因**。

**「704,644,577」这个数字本身是假的。** `wait_seq` 是 `static thread_local`：

```cpp
static thread_local uint32_t wait_seq = 0;      // xboxkrnl_threading.cpp:1151
```

**在客机线程上它没有被零初始化** ⇒ `704644577 == 0x2A0005E1` 是个**残留宿主指针**，
不是计数。真实调用次数：**import census 说 2 次，trace 里正好 2 条 `NTWAIT ENTER`。**
（已在 40+ 轮上核对：import census 的 TOTAL 恒等于 `NTWAIT ENTER` 行数，而 `seq` 在 6.5e8–7.2e8 之间乱跳。）

⇒ **推论**：主线程**不是**在轮询，它就是**停在**那第 2 次等待里，而且这次等待是**正确的无限等待**。

**方法论**：**`thread_local` 计数器在被观测的线程上没有零初始化时，它的初值就是垃圾。**
⇒ 任何「某个计数器涨到了 N」的结论，必须先证明这个计数器**在本线程上从 0 开始**。

---

### 102.2 ⚠️ 我自己犯的一个错误：**从被省略的 grep 上下文里读出「不存在」**

本轮我一度断言：*`NtCreateSemaphore_entry` 把客机给的 `count`/`limit` 丢掉了，
`XSemaphore::Initialize` 从没被调用 ⇒ 信号量没有等待句柄 ⇒ 等待永远立刻返回*，
并据此把它当成「根因」。**这条是错的。**

当前源码（`.local/pinyon-shift/.local/rexglue/src/kernel/xboxkrnl/xboxkrnl_threading.cpp:903-910`）：

```cpp
auto sem = object_ref<XSemaphore>(new XSemaphore(REX_KERNEL_STATE()));
if (!sem->Initialize((int32_t)count, (int32_t)limit)) {
  if (handle_ptr) { *handle_ptr = 0; }
  sem->ReleaseHandle();
  return X_STATUS_INVALID_PARAMETER;
}
```

**`Initialize(count, limit)` 是有的。** 我当时读的是 grep 输出的**上下文窗口**，
窗口正好从 `auto sem = ...` 跳到 `*handle_ptr = 0;`，
中间那两行（`if (!sem->Initialize(...)) {`）**被折叠掉了**，
我就把「窗口里没看到」读成了「代码里没有」。

**独立旁证**：客机侧日志同时显示 `NtCreateSemaphore: from lr=0x82a6dd08 count=0 limit=16777215`
（参数确实传进来了）**且**没有出现 `XObject::Wait` 那条
`WAIT no-handle ... -- returning SUCCESS without waiting`（`xobject.cpp:547`）——
说明**等待句柄不是空的**。我在断言「没有」之前，没有先问一句「有没有那条会打印出来的证据」。

⇒ **判据**：**「不存在」这种否定结论，不能从被截断/被省略的输出里得出。**
⇒ 凡是 grep 上下文里出现了**跳变**，必须重读原文那几行再下结论。
（本项目已有的同族判据：「『我看到的』≠『判据读的』」。）

---

### 102.3 这一轮真正收敛下来的图景

| 事实 | 证据 | 强度 |
|---|---|---|
| 主线程**停在**一次**正确的无限等待**上，等句柄 `F80003C4` | `run lr=82465EF8` = `__imp__NtWaitForSingleObjectEx`；`r31=F80003C4`；`timeout_ms=INT64_MAX`；等待调用共 2 次 | **已坐实** |
| `F80003C4` **确实存在**、是 `Semaphore(8)`、**从未被释放** | `ALLOC seq=241 handle=F80003C4 kind=Semaphore(8)`；`HANDLE-CENSUS-HB … rel=0 live=241` | **已坐实** |
| 客机要的是 `count=0 limit=16777215`，宿主照此建 | `NtCreateSemaphore: from lr=0x82a6dd08 count=0 limit=16777215` | **已坐实** |
| worker 线程的 PC 在 `0x824713FC` = `sub_82470CB0`+0x74C 的 `RtlLeaveCriticalSection` | 心跳线程快照 + `ctx.lr` 站点反查（阳性对照 6 个函数 offset=0 全过） | **已坐实** |
| worker **在循环里**，不是被 mutex 挡住 | PC 跨心跳**轮转**（0x824713FC×7 / 0x8240AD08×2 / 0x82410698×2…）+ SDK 自带 CS 步进探针 0→7 完整循环 152,026 次 | **已坐实** |
| 释放代码是**死代码**：只有 `sub_824843E8` 返回才会执行 | `sub_8255AE10` 在 `loc_8255AE3C` 之后是直线代码（recomp.133.cpp）；`sub_824843E8`=1、`sub_823ED888`=0 | **已坐实** |
| ⇒ 根因收敛为：**`sub_824843E8` 为什么不返回** | 上面两行合起来 | **待最后一刀** |

**旁支结论（都已排除，别再走）**：

* vtable `0x820015F4` 与原版 XEX 映像**逐字节一致**，全映像唯一 ⇒ 虚函数表没被篡改。
* `0x832DF040`（单例）与 `0x832DF024`（结果槽）在原版里**就是零 BSS**
  ⇒ 运行时读到 0 **必然是「从未被写入」**，不是「被写成 0」。
* 「宿主写坏 free-list pool」：污染确实在 03:40 停了（03:40 前 55→1133 行，后 19 轮全 0），
  但**「没���宿主写」至今未被证明**——焦点计数器 **275 轮里一次都没触发过**，
  而 `POSCTL verdict=PASS` 的写入目标是 `0x3000D000`（SystemHeap），**不是池**
  ⇒ **这把尺子从没响过**，所以「0」不是证据。**⇒ 需要一次指向池内的故意写做阳性对照。**

---

### 102.4 仪器修复：census 的「首次命中即 break」遮蔽缺陷已修

`fh1_switch_main_extdata.cpp` 的 `fh1_pc_sample` 原来是这样：

```cpp
for (int i = 0; i < kFnWatchCount; ++i) {
  if (std::strcmp(fn, kFnWatch[i].name) == 0) {
    g_fn_watch_hits[i].fetch_add(1u, std::memory_order_relaxed);
    hit = i;
    break;                      // ← 缺陷
  }
}
```

hook 收到的是**函数名**（编译期字符串，`pinyon_shift_pch.h:78-83`），**不是指令点**
⇒ **同名两行量的是同一件事** ⇒ `break` 让第二行**永远停在 0**，
而**永久的 0 和「测了但没发生」打印得一模一样**。
⇒ 受影响的有 6 个名字：`sub_8255AE10`、`sub_82449608`、`sub_82410630`、
`sub_8240AC00`、`sub_8240ACB0`、`sub_82CC5F48`。
⇒ **凡是引用过这些行的「某函数从没跑过」结论，全是假的**
（例如「spinner 从没跑过」——`sub_82CBCC58` 只有一行、且是活的，值 **4067**）。

**已改成全量匹配**（不再 `break`）：每一行只声明这把尺子**能**看到什么。

**同时加 fnw90 八行**（只改标题模块 ⇒ **不需要重编 234 个客机 TU，只需重链 NRO**）：

| 名字 | 用途 |
|---|---|
| `sub_82CC3458` | worker 所在的那个 **128 次循环**（回边 recomp.93.cpp:26749） |
| `sub_82479E28` | 那个**一次性守卫**的初始化器（recomp.205.cpp:1072） |
| `sub_82470CB0` | 装着 worker 当前 PC 的函数（+0x74C 是离开临界区） |
| `sub_82471558` / `sub_823E8428` / `sub_82CC1A00` / `sub_82CC1210` / `sub_82A6D870` | worker 那个 10 函数循环的其余成员 |

**证伪法（写死在案）**：`sub_82CC3458` **> 1** ⇒ 推翻「一次性」解读；
`sub_82479E28` **> 1** ⇒ 守卫不是一次性的；
两者都 = 1 且 `sub_824843E8` = 1 ⇒ 说明循环确实只跑了一轮就卡住，
下一刀要落在 `sub_82CC3458` 的 128 次循环体内部。

---

### 102.5 这一节的三条方法论

1. **「不存在」不能从被截断的窗口里得出。**（§102.2）
   ⇒ grep 上下文出现跳变 ⇒ 重读原文那几行。
   ⇒ 更好：**先找一条「如果有就会打印出来」的证据**（本例是 `WAIT no-handle`），再断言「没有」。
2. **`thread_local` 计数器在被观测线程上没零初始化时，初值是垃圾。**（§102.1）
   ⇒ 「涨到 N」之前，先证明它**从 0 开始**；否则去看 import census 这类**独立通道**。
3. **「同一把尺子上的两行同名」= 同一件事，合并即造假。**（§101.2 / §102.4）
   ⇒ 修尺子优先于信读数；本轮修掉之后，「spinner 从没跑过」这类结论自动作废。
## 103. ★★★★★★ 死锁定位到**单条指令级**：`sub_82470CB0` 的链表遍历循环永不退出

本节是本轮的主成果。**死锁的成因链已经闭合到具体的一条比较指令**，
并且第一次拿到了「三种不同卡点形态」的可复现区分。

---

### 103.1 完整因果链（每一步都有独立证据）

```
主线程（guest 30013018）  停在 __imp__NtWaitForSingleObjectEx，等句柄 F80003C4
        │  无限等待（timeout_ms = INT64_MAX，客机传的是空指针）
        │  对象活着（ALLOC seq=241 kind=Semaphore(8)），从未被释放（rel=0）
        ▼
客机要的是「等 worker 发信号」；信号由 worker 的 sub_8255AE10 释放
        │  但释放是「死代码」：sub_8255AE10 在 loc_8255AE3C 之后是直线代码
        │  ⇒ 释放仅取决于 sub_824843E8 是否返回
        ▼
sub_824843E8 进入 1 次，从不返回
        │  因为它下面调用的 sub_82CC1A00 的第 N 次调用不返回
        ▼
sub_82CC1A00（每节点工作）→ sub_82CC1210 → sub_82A6D870
        │  → { sub_823E8428, sub_82470CB0 } 里转圈
        ▼
sub_82470CB0 的链表遍历循环（recomp.134.cpp:1797-1819）永不退出
        │  出口只有两个：r10 == r11（尾哨兵） 或 r9 <= r8（尺寸上限）
        ▼
⇒ 信号量永不释放 ⇒ 主线程永久阻塞
```

**关键读数（fnwH1/fnwH2 各 8 轮，形态 A 的 6 轮完全一致）**：

| 探针 | 读数 | 含义 |
|---|---|---|
| `sub_82470CB0` | 191 / 192 | 装着 worker 当前 PC 的函数，被反复调用 |
| `sub_823E8428` | 2971 | 同一循环里的另一个热函数 |
| `sub_82A6D870` | 141 | `sub_82470CB0` 的直接调用者 |
| `sub_82CC1210` | 128 | |
| `sub_82CC1A00` | **128** | 「已开始」128 次，**最后一次没返回** |
| `sub_82CD6FD8` / `sub_82CD79B0` | **0 / 0** | 128 循环 fall-through 之后的第一个调用：**从未到达** |
| `sub_824843E8` | 1 | 只进 1 次，从不返回 |
| `sub_823ED888` / `sub_82C00E50` / `sub_82474F98` | 0 / 0 / 0 | 释放链上三处全 0 |

---

### 103.2 死循环的源码（两侧对照，证明重译是忠实的）

**原版 PPC**（`tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin`，
大端，`file_offset = guest_addr − 0x82000000`；解码脚本 `eden-test/_scratch/cutBN-ppc.py`）：

```
82471348  rldicl            ← 循环头
8247134C  bc                ← 出口测试
82471350  subf
82471354  addi r7,r11,-8    ← 算前驱字段地址（不是循环计数器！）
82471358  stw
8247135C  rldicl
82471360  bc                ← 第二个出口测试
82471364  lwz
82471368  stw
8247136C  rldicl
82471370  b 0x82471348      ← 回边
```

**重译 ARM64**（`generated/default/pinyon_shift_recomp.134.cpp:1797-1819`）：

```cpp
loc_82471348:
  // cmplw cr6,r10,r11
  ctx.cr6.compare<uint32_t>(ctx.r10.u32, ctx.r11.u32, ctx.xer);
  if (ctx.cr6.eq) goto loc_82471374;          // 出口 1：撞到尾哨兵 r10
  // lhz r8,-8(r11)
  ctx.r8.u64 = REX_LOAD_U16(ctx.r11.u32 + -8);
  // addi r7,r11,-8
  ctx.r7.s64 = ctx.r11.s64 + -8;              // 与原版一致 ✓
  REX_STORE_U32(ctx.r31.u32 + 116, ctx.r7.u32);
  // cmplw cr6,r9,r8
  ctx.cr6.compare<uint32_t>(ctx.r9.u32, ctx.r8.u32, ctx.xer);
  if (!ctx.cr6.gt) goto loc_82471374;         // 出口 2：尺寸上限 r9 <= r8
  // lwz r11,0(r11)
  ctx.r11.u64 = REX_LOAD_U32(ctx.r11.u32 + 0);   // ★ 链表前进
  REX_STORE_U32(ctx.r31.u32 + 136, ctx.r11.u32);
  // mr r8,r8
  ctx.r8.u64 = ctx.r8.u64;
  goto loc_82471348;                            // 回边 ✓
```

**⇒ 重译逐条对应原版，`addi r7,r11,-8` 是「前驱字段地址」而不是递减计数，
所以「循环没退出」**不是**转写缺陷**。
**⇒ 这是一个**链表遍历**：每次 `r11 = *(u32*)r11`，
退出靠 ① `r10 == r11`（尾哨兵，r10 = r28+384）或 ② `r9 <= r8`（尺寸上限，r8 = 节点的大小字段）。

**⇒ 两个出口都不成立 ⇒ 链表成环，或尺寸字段不对。**

---

### 103.3 三种卡点形态（PC 采样环 + census 联合判定）

| 形态 | 出现轮次 | `sub_82CC1A00` | 收尾位置 | 结论 |
|---|---|---|---|---|
| **A** | fnwH1-03/-04/-06/-08、fnwH2-02/-03/-04/-06/-07/-08 | **128** | 128 循环 fall-through **未到达** | 卡在**第 128 次** `sub_82CC1A00` 调用里 |
| **B** | fnwH1-05 | **26** | 环 `sub_82CC1A00→sub_82CC1210→sub_82A6D870→sub_823E8428→sub_82470CB0→…` | 卡在**第 26 次**调用里（同一个机制，不同迭代） |
| **C** | fnwH1-01/-02/-07、fnwH2-01/-05 | **0** | 收尾在 `sub_82CBB4D0`/`sub_82CBB520`（pool 函数） | **压根没到 worker**（更早的一个卡点） |

**⇒ A 与 B 是同一个机制（卡在某一次 `sub_82CC1A00` 调用内），
C 是另一条更早的卡点（`sub_82CBB4D0`/`sub_82CBB520` 的循环）——**
**这解释了为什么有些轮次「启动器都没被走到」**（`sub_8255AE80`=0）。

⚠️ **PC 采样环不是按线程分的** ⇒ 它的「收尾窗口」会混进别的线程的 PC。
**⇒ 判定形态必须用 census（按函数精确计数），PC 环只能用来「发现」候选。**
（这一条也是我自己在中途差点用错的地方。）

---

### 103.4 仪器修复（这一轮真正动的手）

**修掉 census 的「首次命中即 break」遮蔽缺陷。**
hook 收到的是**函数名**（编译期字符串，`pinyon_shift_pch.h:78-83`），不是指令点
⇒ 同名两行量的是同一件事 ⇒ `break` 让第二行**永远停在 0**，
而**永久的 0 和「测了但没发生」打印得一模一样**。
受影响的 6 个名字：`sub_8255AE10`、`sub_82449608`、`sub_82410630`、
`sub_8240AC00`、`sub_8240ACB0`、`sub_82CC5F48`。
⇒ **凡是引用过这些行的「某函数从没跑过」结论，全是假的**
（例如「spinner 从没跑过」——`sub_82CBCC58` 只有一行且是活的，值 **4067**）。

改成全量匹配后，fnwH1 八轮验证：六个名字的两行**同值且非零**。
（另有一个良性现象：热函数的两行可能差几个，因为 census 是**逐行打印**的，
打印期间函数还在被调用。）

**新增 census 行**（只改标题模块 ⇒ **不必重编 234 个客机 TU，只需重链 NRO**）：
* **fnw90（8 行）**：`sub_82CC3458`（128 循环所在函数）、`sub_82479E28`（所谓「一次性守卫」）、
  `sub_82470CB0`、`sub_82471558`、`sub_823E8428`、`sub_82CC1A00`、`sub_82CC1210`、`sub_82A6D870`。
* **fnw91（15 行）**：128 循环 fall-through 之后到该函数末尾的**全部调用点**
  （`sub_824683B0`×3、`sub_82411478`、`sub_82CD6FD8`、`sub_82CD79B0`、`sub_823FD208`、
  `sub_82CFCA38`、`sub_82CE5160`、`sub_826E1B10`、`sub_82D7BE30`、`sub_82D82238`、
  `sub_823E9AF8`、`sub_82D842F8`、`sub_82DE7330`、`sub_823E4818`、`sub_82CE20B0`）。

**⇒ fnw91 一次就把形态 A 的卡点夹死了**：128 循环之后的第一个调用
`sub_82CD6FD8`/`sub_82CD79B0` **恒为 0** ⇒ fall-through 从未到达
⇒ **第 128 次 `sub_82CC1A00` 调用不返回**。

---

### 103.5 下一刀（写死在案）

**要回答的问题只有一个**：**在 `sub_82470CB0` 的循环里，`r11`（当前节点）、
`r10`（尾哨兵 = r28+384）、`r8`（节点大小字段 = *(u16*)(r11−8)）、`r9`（尺寸上限）
这四个寄存器在卡住那一刻各是什么值？**

判据：
* `r10 == r11` 不成立且 `r9 <= r8` 不成立 ⇒ **链表成环**（⇒ 与 §100.3 那条
  「f6 从页容量一路减到 0、没有任何配对的加」是同一件事：**链被写坏了**）；
* `r9 <= r8` 差一点成立 ⇒ 尺寸上限算错了；
* 两者都差得远 ⇒ `r11` 根本没前进（`lwz r11,0(r11)` 读回同一个值）。

**最省的一刀**：在 `loc_82471348` 的循环头加一个**每 N 次**打印
`(r11, r10, r8, r9, 访问过的节点数)` 的探针（`FH1_LOOP_TICK`），
并统计**访问过的不同节点数**（成环 ⇒ 节点数会停止增长并回绕）。
补丁脚本已备好：`eden-test/_scratch/cutBH-patch-loop.py`
（在回边插 `FH1_LOOP_TICK`、在 fall-through 插 `FH1_LOOP_DONE`，两者都断言锚点唯一命中）。

**形态 C（`sub_82CBB4D0`/`sub_82CBB520`）是另一条卡点**，需要同样处理，但优先级低于形态 A。

---

### 103.6 本节沉淀

1. **「某个函数跑过 N 次」≠「它跑完了 N 次」。** census 计的是**入口**。
   ⇒ 判定「循环有没有跑完」必须看**循环之后的第一个调用点**是否为 0
   （本例 `sub_82CD6FD8`=0 ⇒ 没跑完）。
2. **PC 采样环不是按线程分的** ⇒ 它的收尾窗口只能用来**发现**候选，不能用来**定位**。
3. **重译是否忠实，要用原版映像逐条对**（`cutBN-ppc.py`）。
   本例重译**是忠实的** ⇒ 「循环不退出」不是转写缺陷，而是**运行时数据的问题**。
## 104. ★★★★★★ 两处自我更正：真正的自旋点是 `sub_82470CB0` 里的**另外两个**循环

本节记录一轮「用探针把自己上一节的结论推翻」的过程。**最终图景比 §103 更准，
但 §103 的一个结论被作废。**

---

### 104.1 ⚠️ 作废 §103 的「链表遍历循环永不退出」

§103 说：worker 卡在 `sub_82470CB0` 的链表遍历循环（头 `0x82471348`），
出口只有 `r10 == r11`（尾哨兵）或 `r9 <= r8`（尺寸上限）。

**我给那个循环头插了探针，运行时读数是 `total=0`。**

```
LOOP-TICK total=0 done=0     （fnwH3 八轮，全部 0）
```

**⇒ 那个循环头从未被执行。** §103 的「链表遍历循环」定位**作废**。

**为什么 §103 会看错**（源码层面已查清，`recomp.134.cpp`）：

```cpp
1822: loc_82471374:        ← 「循环之后」的直线代码
1841:   goto loc_824713A8 ← 它顺序落到 0x824713A8
1846: loc_8247139C:        ← 0x82471348 那个循环的循环体（从这里进）
1854: loc_824713A8:        ← 直线代码也落到这里
1888: loc_824713E4:
1890:   cmplwi cr6,r22,0 ; beq → 0x82471404   ← 不是循环出口，是「跳过离开临界区」的守卫
1899:   bl 0x831ece7c ; ctx.lr = 0x824713FC
1901:   __imp__RtlLeaveCriticalSection
1902: loc_824713FC:
1903:   mr r22,r24          ← r22 在这里被「恢复」
1907: loc_82471404:        ← 直通 0x82471518，没有回边
```

**⇒ `0x82471348` 那个循环与 worker 的执行路径无关；
worker 走的是 `loc_82471374 → loc_82471394 → loc_824713A8 → 0x824713E4` 这条直线，
`r22 == 0` 只是「要不要离开临界区」的判据，不是循环出口。**

⚠️ **而且 §103 里那句「链成环 ⇒ 链表遍历永不撞尾哨兵」也一并作废**：
那条「环」是**别的**东西的投影（见 §104.3）。

---

### 104.2 `sub_82CC1210` 的两个循环：都不是卡点

`sub_82CC1A00`（recomp.158.cpp:26126）只是 64 行的薄壳：
写好 `{*(job+76)=0, *(job+80)=0, *(job+72)=128}`，然后
`sub_82CC1210(r3 = job+76, r4 = 129)`。

`sub_82CC1210`（recomp.109.cpp:27016）里有两个循环：

**循环 A（27098-27120）＝ 8 字节粒度的拷贝：**
```cpp
loc_82CC1270:  r11 = *(u32*)r31        // 源游标
               r9  = *(u32*)(r31+4)    // 结束指针
               r10 = r30               // 目的游标
loc_82CC12A0:  cmplw r11,r9 ; bne → loc_82CC1280     ← 唯一出口
loc_82CC1280:  *(r10) = *(r11) ; *(r10+4) = *(r11+4)
loc_82CC1298:  r11 += 8 ; r10 += 8
```
**循环 B（27146-27152）＝ 8 字节粒度的对齐步进：**
```cpp
loc_82CC12D0:  r10 += 8 ; cmplw r10,r11 ; bne → loc_82CC12D0
```

**探针读数（fnwH4）：**
```
fnwH4-01:  COPY-TICK total=0 done=128
fnwH4-02:  COPY-TICK total=0 done=0      ← 形态 C 轮次，压根没走到
```

**⇒ 循环 A 一次迭代都没执行（`src == end == 0`，零长度拷贝），
但拷贝**完成了 128 次**（`done=128`）。
⇒ 「§103 说第 128 次 `sub_82CC1A00` 调用不返回」**作废**：
拷贝都完成了 128 次，说明 128 次调用全都走完了拷贝。
⇒ **§103 的「128 次」这个数只是「入口计数」，不是「完成次数」**（见 §104.5）。
**

⚠️ 顺带也说明：循环 A/B 的出口条件（`src` 必须**正好**落在 `end` 上，步长 8）
在运行时是**满足**的（`src == end`），所以「结束指针不对齐导致死循环」这个猜想**不成立**。

---

### 104.3 「链成环」是**投影**，不是链被写坏

CHAINPROBE 的读数（fnwH2）：640 行里只有 **33 个不同的 `cur`**，尾部是紧密重复的
5~6 节点环（`83487D38 834879B4 83487B28 83487B28 83487B34 83487B28 83487C18` …）。

**但 worker 根本不执行那个链表遍历**（§104.1）。
⇒ **这个「环」是别的东西的投影**——很可能是 §100.3 那条
「f6 从页容量一路减到 0、没有任何配对的加」的**同一个**记账失衡，
在 CHAINPROBE 里的另一种表现。

⇒ **「链成环」这个现象不能再当作独立证据使用**，也不能再当作「宿主写坏了池」的证据。

---

### 104.4 现在的候选清单（收窄到三个具体循环）

| # | 位置 | 回边 | 状态 |
|---|---|---|---|
| 1 | `sub_82470CB0` 的 `loc_82470F98`（recomp.134.cpp:1301） | 1323 | **未探** |
| 2 | `sub_82470CB0` 的 `loc_8247113C`（recomp.134.cpp:1523） | 1545 | **未探** |
| 3 | `sub_82CBB520` 的 `loc_82CBB540`（recomp.37.cpp:27868） | 27896 | **未探**（形态 C） |

`sub_82470CB0` 是 **1198 行**的大函数（recomp.134.cpp:879-2076），
一共只有三个内部回边（上面的 1、2 和已证死的 `loc_82471348`）。
**⇒ 探针只要再打两个点，形态 A 就能被钉死。**

**第 3 条（形态 C）独立存在**：`sub_82CBB520` 的循环不退出时，
客机压根到不了 worker（`sub_82CC1A00` = 0），这也是「有些轮次启动器都没被走到」的原因。

---

### 104.5 本节沉淀的三条

1. **「入口计数」≠「完成次数」。** census 计的是**入口**。
   本轮用 `fh1_copy_done`（完成计数）才证明 128 次拷贝**全都完成了**，
   从而推翻了 §103 的「第 128 次不返回」。
   ⇒ **凡是要断言「某次调用没返回」，必须有一个完成侧计数器做对照。**
2. **探针读到 0 是一种测量，不是失败。**
   本轮 `total=0` 直接证伪了 §103 的定位，省掉了在错误分支上继续挖的时间。
   ⇒ **探针的「0」必须先区分成「那段代码没被执行」还是「探针没链进去」**：
   本轮用「重链后 ELF 里有 `g_loop_ticks` 等静态成员 + LOOP-TICK 行能打印」两条
   独立证据排除了后者（`cutBU-verify.ps1` / `cutBV-ctx.ps1`）。
3. **打补丁的脚本必须按「文件」校验所有锚点。**
   本轮第一版 `cutBR` 每个文件只校验**一个**锚点，于是
   `patch_once` 检查通过、脚本报告成功，而**第二个调用点根本没插进去**。
   ⇒ 同一文件的多点补丁，必须**逐个锚点断言**（已修：`ANCHORS` 改成 per-file 的列表）。
## 105. ★★★★★★ 造出**能自证的「谁没返回」仪器**：enter/exit 配对探针

§104 留下的问题只有一个，而且必须用**完成侧**的证据回答：
**census 计的是「进入」，不是「完成」**。本节交付这件仪器，并把剩余候选收窄到具体函数。

---

### 105.1 仪器设计

在 `fh1_switch_main_extdata.cpp` 里加一对**无锁**探针：

```cpp
void fh1_ent(std::uint8_t* base, std::uint32_t tag);   // 进入
void fh1_ext(std::uint8_t* base, std::uint32_t tag);   // 返回
```

每拍心跳打印：

```
ENTER-EXIT  sub_82470CB0 ent=192 ext=192  sub_82CC1A00 ent=128 ext=128  sub_823E8428 ent=2971 ext=2971
```

**`ent > ext` 的那个 tag，就是「有一次调用没返回」**——
这是 census 原理上给不出的信息（census 只有入口计数）。

**落点（客机 TU 内埋点）**：
* 进入点：函数体里 `REX_FUNC_PROLOGUE();` 之后；
* 返回点：函数体里**最后**一个 `// blr` 或 `REX_TAIL_CALL(` 之前
  （`sub_82470CB0` 是 1198 行的大函数，尾部是 tail-call 不是 `blr`，两种形态都要认）。

**声明放在 per-TU 头文件**（`pinyon_shift_funcs.<N>.h`）而不是共享的 `pinyon_shift_pch.h`
⇒ **只有被碰的 TU 需要重编**，其余 231 个不动。
实测：重编 3 个 TU + 重链 = 约 8 分钟。

---

### 105.2 读数（fnwH5 六轮）

| 轮次 | `sub_82470CB0` | `sub_82CC1A00` | `sub_823E8428` | 判读 |
|---|---|---|---|---|
| fnwH5-01 | 192 / 192　Δ0 | 128 / 128　Δ0 | 2971 / 2971　Δ0 | **三个函数全部返回** |
| fnwH5-02 | 138 / 138　Δ0 | **115 / 114　Δ+1** | 2933 / 2933　Δ0 | 有一次 `sub_82CC1A00` 没返回 |
| fnwH5-03 | 192 / 192　Δ0 | 128 / 128　Δ0 | 2971 / 2971　Δ0 | 同 -01 |
| fnwH5-04 | **145 / 144　Δ+1** | **121 / 120　Δ+1** | 2940 / 2940　Δ0 | 嵌套一致（外层包着内层） |
| fnwH5-05 | 3 / 3　Δ0 | 0 / 0　Δ0 | 7 / 7　Δ0 | 形态 C：压根没走到 worker |

---

### 105.3 三条结论

**① §103/§104 的「第 128 次 `sub_82CC1A00` 不返回」彻底作废。**
在 fnwH5-01/-03 两轮里，`sub_82CC1A00` **进 128 次、出 128 次**，
`sub_82470CB0` **进 192 次、出 192 次**，`sub_823E8428` **进 2971 次、出 2971 次**。
⇒ **128 次迭代循环整个走完了，每个调用都返回。**

**② 存在**两个**不同的卡点，卡点会转移。**
* fnwH5-02/-04：`sub_82CC1A00` 有一个调用在飞行中（Δ=+1），
  而 -04 里 `sub_82470CB0` 也 Δ=+1（它在 `sub_82CC1A00` 之下，嵌套一致）
  ⇒ 这两轮卡在 **`sub_82CC1A00` → `sub_82CC1210` → … → `sub_82470CB0`** 这条链里。
* fnwH5-01/-03：这三个函数**全部返回**，可客机**依然卡住**
  ⇒ 卡点在 `sub_824843E8` 里**更靠后**的地方。

**③ 仪器本身是活的、可判别的。**
它能同时给出「全部返回」（Δ=0）与「有一次没返回」（Δ=+1）两种读数，
而且在 fnwH5-04 里读出了**嵌套一致**的两层 Δ=+1
（外层 `sub_82CC1A00` 没返回 ⇒ 它的被调者 `sub_82470CB0` 自然也没返回）。

---

### 105.4 下一刀（写死在案，三处，一次构建）

| tag | 函数 | TU | 为什么 |
|---|---|---|---|
| 4 | `sub_824843E8` | recomp.72.cpp | 外层：确认 `ent=1 / ext=0`（它从不返回，这是已知事实），并给出它**在哪个阶段**停 |
| 5 | `sub_82CC1210` | recomp.109.cpp | fnwH5-02/-04 的 Δ=+1 一定落在这里（`sub_82CC1A00` 只有这一个实质调用） |
| 6 | `sub_82411478` | （`sub_824843E8` 内部的**热路径**：fnw91 读数 9898→11531 持续增长） | 走通轮次的卡点大概率在它这里 |

**判据**：
* tag5 `ent > ext` ⇒ 证实 fnwH5-02/-04 那一类卡点；
* tag4 `ext=0` 且 tag5 `ent=ext` ⇒ 说明**走通轮次的卡点在 `sub_824843E8` 的 128 次循环之后**，
  此时 tag6 的 `ent/ext` 就是判据；
* tag6 `ent > ext` ⇒ 直接抓到走通轮次的那个没返回的调用。

**`sub_824843E8` 有 6358 行、约 400 个调用点** ⇒ **不能靠逐个打探针**，
必须靠「热路径 + enter/exit」逐步收窄（这也是为什么 tag6 选的是 fnw91 已测出的热函数）。

---

### 105.5 本节沉淀

1. **census 是「进入」计数器；要回答「谁没返回」，必须有一个「完成」计数器。**
   这是本项目被同一个坑绊了三次的地方（§103、§104、§105.3①）。
   ⇒ **判据的设计必须包含它要回答的那个量**，否则要跑两轮才补得回来。
2. **探针位置错了不会报错，只会读 0。**
   §104 的 `LOOP-TICK total=0` 就是例子：它证伪了 §103 的定位，
   避免了在错误分支上继续挖。**⇒ 读 0 之前先排除「探针没链进去」**：
   本轮用两条独立证据排除（ELF 里有 `g_loop_ticks` 等静态成员 + `LOOP-TICK` 行能打印）。
3. **打补丁的脚本必须逐锚点断言。**
   本轮第一版 `cutBR` 每个文件只校验一个锚点，脚本报告成功而**第二个调用点没插进去**；
   第二版 `cutCD` 又因为脚本跑了两遍而**插了两遍**。
   ⇒ **补丁脚本必须幂等**（先清旧插入再插新的），且**每个文件的所有锚点都要断言**。
4. **「循环里的 8 字节步进 + 精确相等出口」在这个代码库里出现了四次**
   （`sub_82470CB0` 的两处、`sub_82CC1210` 的两处），
   **出口都要求游标正好落在结束指针上**。
   ⇒ 这类循环只要结束指针不是 8 对齐就永远不退出；
   **原版 PPC 逐条对照显示重译是忠实的**（`cutBN-ppc.py` / `cutCA-ppc2.py`）
   ⇒ **不是转写缺陷，是运行时数据问题**（结束指针从哪来、被谁改）。
## 106. ★★★★★★★ 定位收敛到**一个函数的函数体内部**：`sub_824843E8` 自己的直线段

§105 交付了「谁没返回」的仪器。本节是它的第一批成果：**把死锁从「池记账 / 链表 / 拷贝 / 临界区」一路剥到只剩一个函数的函数体。**

---

### 106.1 决定性读数（fnwH6，tag4/5/6 装上后）

```
ROUND fnwH6-01   （走通轮）
  sub_82470CB0  ent=191  ext=191  Δ0
  sub_82CC1A00  ent=128  ext=128  Δ0
  sub_823E8428  ent=2971 ext=2971 Δ0
  sub_82CC1210  ent=128  ext=128  Δ0
  sub_82411478  ent=10259 ext=10259 Δ0
  sub_824843E8  ent=1    ext=0    Δ+1   ★★★ 从不返回
ROUND fnwH6-02   （走通轮）
  sub_824843E8  ent=1    ext=0    Δ+1
  sub_82411478  ent=12428 ext=12428 Δ0
  sub_82CC1210  ent=128  ext=128  Δ0
ROUND fnwH6-03/-04  （形态 C）
  全部 Δ0，sub_824843E8 ent=0 —— 压根没走到 worker
```

**⇒ 结论：**

1. **它的每一个被调函数都返回了**（Δ 全 0，含最热的 `sub_82411478` 10259~12428 次）。
2. **只有 `sub_824843E8` 自己不返回**（`ent=1 / ext=0`）。
3. ⇒ **卡点在 `sub_824843E8` 的函数体内部**，而且**不在任何被调函数里**。

---

### 106.2 宿主侧的嫌疑也排除了

临界区日志（`fh1_critsec.log`，fnwH5/H6 全部轮次）最后一条采样：

```
CS SAMPLE n=20 cs=832E0320 owner=00000000 me=30033018
           enter=36863 reentrant=109 tryfail=0 blocked=0 leave_unheld=0
```

| 计数器 | 值 | 含义 |
|---|---|---|
| `enter` | 36863 | 临界区进入次数 |
| `reentrant` | 109 | 同线程重入 |
| `tryfail` | 0 | |
| **`blocked`** | **0** | **没有任何线程卡在 `RtlEnterCriticalSection` 的等待分支上**（`xboxkrnl_rtl.cpp:711-718` 明确说那是「唯一能挂住客机线程的分支」） |
| `leave_unheld` | 0 | 没有「离开不持有的临界区」 |

**⇒ 卡点不在临界区里。**（`enter=36863` 与 SDK 注释里描述的「死锁那一轮：36,674 次 enter / ~14 心跳 / 然后死锁」是同一形态，**说明客机确实在高速轮询临界区**，但每次都拿到了。）

---

### 106.3 于是卡点只能是这两类之一

`sub_824843E8`（recomp.72.cpp:1146-7503，**6358 行、约 400 个调用点**）里：

* 所有**客机函数调用**都返回了（tag1/2/3/5/6/7 全 Δ0）；
* 两个 **`__imp__` 宿主调用**：`__imp___RtlEnterCriticalSection`（5461 行）、`__imp___RtlLeaveCriticalSection`（5645 行）
  ⇒ 临界区 `blocked=0`，**不是它们**；
* ⇒ 剩下的只有：**① 一段不调任何函数的直线代码（死循环）；② 一次间接调用（`REX_CALL_INDIRECT_FUNC`）跳进了不返回的东西。**

**⇒ 下一步：在 `sub_824843E8` 的函数体里做二分。**

---

### 106.4 下一刀（已装好，下一轮可直接跑）

**tag 7 = `sub_823FD208`**（recomp.209.cpp）——`sub_824843E8` 的**次热**被调（fnw91 读数 6184~7158 次），从未探过。
**tag 8 = `sub_82A7D730`**（recomp.185.cpp）——`sub_82411478` 唯一的另一个被调。

**判据**：
* tag7 或 tag8 出现 `Δ=+1` ⇒ **直接抓到那个没返回的调用**；
* 两个都 Δ=0 ⇒ 卡点在 `sub_824843E8` 的**直线段**（无调用）
  ⇒ 此时用「直线段中点打点」继续二分（6358 行 / 8 个中点 ⇒ 一轮缩到 ~800 行，两轮到 ~100 行）。

**「直线段中点打点」需要的仪器**：`fh1_mark(base, tag)`（只加一个 per-tag 计数器，不改控制流）。
它和 `fh1_loop_tick` / `fh1_copy_tick` 一样是**只读旁路**，满足「探针不能改变被测行为」。

---

### 106.5 本节的判断纪律沉淀

1. **一个「不返回」的函数，必须有一个「返回」的对照。**
   本轮第一次有了一个**配对完成侧**的判据（`ent` vs `ext`），
   于是「所有被调都返回、只有它不返回」这句话第一次**可以被说出口**。
   ⇒ **没有完成侧计数器时，所有「卡在某处」的结论都只是猜测。**
2. **「某处阻塞」要先排除「阻塞在宿主调用里」。**
   临界区 `blocked=0` 一条就排掉了一整类假设。
   ⇒ **宿主侧每个「会挂住」的分支都应该有一个计数器**（本项目已有 `blocked` / `tryfail` / `leave_unheld`，这次是它们第一次真正派上用场）。
3. **6358 行的函数不能靠通读解决。**
   ⇒ 必须靠「热路径 + 完成侧计数」逐层收窄；本节的 tag 序列
   （1→2→3→4→5→6→7→8）就是这条收窄路径本身。
## 107. ★★★★★★ 又一次**仪器缺陷**被自己抓到：多出口函数的 ext 会少计 ⇒ 撤回上一条「抓到」

§106 用 enter/exit 定位到「`sub_824843E8` 自己不返回」。
§107 的第一版结论（「抓到 `sub_82A7D730`」）**作废**——那是我的仪器造的假象。
本节把这件事记清楚，并把仪器修好。

---

### 107.1 现象

fnwH7 装上 tag7/tag8 后，读数是：

```
sub_824843E8  ent=1     ext=0      Δ+1
sub_82A7D730  ent=11392 ext=406    Δ+10986      ← 看起来抓到了
```

**表面结论**：「`sub_82A7D730` 进了 11,392 次、只返回 406 次 ⇒ 就是它」。
**⇒ 这条结论是错的。**

---

### 107.2 为什么错：我的 ext 探针只放在「函数体里最后一个出口」

`cutCD` 脚本把 `fh1_ext` 插在**最后一个** `// blr` 或 `REX_TAIL_CALL(` 之前。
**⇒ 走其它出口返回的调用，根本不会经过那个探针 ⇒ ext 少计。**

而 `sub_82A7D730` 是 **PowerPC 的 `memcpy`**（685 行），**有 5 个 `blr`**：

```cpp
// clrlwi r6,r3,29        r6 = dest & 7
// subfic r6,r6,8         r6 = 8 - r6
// beq  → loc_82A7D794    (dest 已对齐 ⇒ 跳过头部拷贝)
// cmplw r5,r6 ; ble → loc_82A7D7B0   (n <= r6 ⇒ 跳过头部拷贝)
// cmplwi r6,4 ; beq → loc_82A7D780
// mtctr r6
loc_82A7D768:  lbzu r6,1(r4) ; stbu r6,1(r3) ; bdnz → loc_82A7D768
```

**⇒ 10,986 次「没返回」其实是走了另外 4 个出口，函数早就返回了。**

**出口个数普查（`cutCL-exits.ps1`）**：

| 函数 | 出口数 | ext 探针是否有效 |
|---|---|---|
| `sub_82A7D730` | **5** | **无效** ⇒ §107 第一版结论作废 |
| `sub_824843E8` | **1**（tail call） | **有效** ⇒ §106 的结论**成立** |
| `sub_82470CB0` | 1 | 有效 |
| `sub_82CC1A00` | 1 | 有效 |
| `sub_823E8428` | 1 | 有效 |

---

### 107.3 修法

**`cutCD` 的 ext 落点必须改成「函数体内每一个出口前都插一个 `fh1_ext`」**，
而不是最后一个。对单出口函数两者等价（所以之前的 Δ=0 读数都有效），
对多出口函数只有改完才有效。

**同时加一条自检**：脚本打完补丁后，**断言「出口数 == ext 探针数」**，
不满足就报错退出——**让仪器自己声明自己可不可信**，而不是等人从数字里看出不对。

---

### 107.4 那么现在还剩什么（未变）

* `sub_824843E8`（recomp.72.cpp:1146-7503，**6358 行、487 个直接调用、1 个出口**）
  **进入 1 次、从未到达它的唯一出口** ⇒ **卡点在这个函数的函数体内部**。
* 它的被调函数全部返回（`sub_82470CB0` 192/192、`sub_82CC1210` 128/128、
  `sub_823E8428` 2971/2971、`sub_82411478` 10259~12810/同、
  `sub_823FD208` 6873~7530/同、**`sub_82A7D730` 11392 次调用（5 出口，ext 不可信但它显然在返回）**）。
* 临界区 `blocked=0` ⇒ 不在 `RtlEnterCriticalSection`。
* ⇒ **卡点只剩两类：① 函数体里的直线段（无调用的死循环）；② 一次间接调用跳进了不返回的东西。**

---

### 107.5 下一刀

**在 `sub_824843E8` 内部做直线段二分**：
用已经实现好的 `fh1_mark(base, tag)`（只加一个 per-tag 计数器，不改控制流），
在它的**标签**上打 8 个中点 ⇒ 一轮把 6358 行缩到 ~800 行，两轮 ~100 行。
「哪个 tag 没触发」就是卡点之后的位置。

**注意**：标签可能被多次到达（循环），所以 `fh1_mark` 是计数而不是布尔；
判据是「**编号最大的、且计数仍在增长的** tag」≈ 最后到达的位置。

**同时把 `cutCD` 的 ext 落点改成每出口一个**（§107.3），
这样后面再探多出口函数时不会重蹈。

---

### 107.6 本节沉淀

1. **「进入 − 退出」这个判据，只有在退出探针覆盖了函数**全部**出口时才成立。**
   本轮第一次用这个判据就踩了：多出口函数的 ext 少计 ⇒ 差值看起来像「没返回」，
   其实全返回了。
   ⇒ **任何配对计数器的差值，都要先确认「出口侧」覆盖完整**
   （本项目已有同族判据：「阴性结论必须先证伪判据」）。
2. **断言应该由工具自己做，而不是由读数的人事后发现。**
   ⇒ 补丁脚本应当「**出口数 == 探针数**」不满足就失败。
3. **一次「抓到」先别写进结论，先问「这个数字的产地是什么」。**
   本轮 `ext=406` 的产地是「只覆盖最后一个出口的探针」，
   数字本身没错，**产地错了**。
## 108. ★★★★★★ 仪器修正后的复核：§107 第一版彻底翻案，**最终定位确认**

本节是本轮（2026-10-22 上午—下午）的**收尾定案**。

---

### 108.1 复核读数（fnwH8，ext 探针改为「每个出口一个」）

```
ROUND fnwH8-01（走通轮）
  sub_82470CB0  ent=192     ext=192     Δ0
  sub_82CC1A00  ent=128     ext=128     Δ0
  sub_823E8428  ent=2971    ext=2971    Δ0
  sub_824843E8  ent=1       ext=0       Δ+1   ★★★ 唯一不返回
  sub_82CC1210  ent=128     ext=128     Δ0
  sub_82411478  ent=11985   ext=11985   Δ0
  sub_823FD208  ent=7290    ext=7290    Δ0
  sub_82A7D730  ent=11183   ext=11183   Δ0   ← 与 fnwH7 的 ext=406 完全不同
```

**⇒ `sub_82A7D730` 每次都返回（11183/11183）**
**⇒ §107 第一版「抓到 `sub_82A7D730`」**（ent=11392 / ext=406）**是探针只覆盖最后一个出口造成的假象，正式翻案。**

---

### 108.2 ★ 最终定位（本项目至今最精确的一条）

> **死锁的卡点唯一确定地落在 `sub_824843E8` 的函数体内部**
> （`pinyon_shift_recomp.72.cpp:1146-7503`，**6358 行、487 个直接调用、1 个出口**）：
> * 它**进入 1 次**；
> * 它的**唯一出口（tail call）从未到达**（`ext=0`）⇒ **它没有返回**；
> * 它的**每一个被调函数都返回了**（Δ 全 0，计数最高到 11,985 次）；
> * 它**不是**卡在临界区里（`blocked=0` / `leave_unheld=0` / `tryfail=0`）；
> * 它**不是**卡在 pool 记账、链表遍历或 memcpy 里（那三条线的定位已被 §104/§107 依次证伪）。

⇒ **主线程永久阻塞在信号量 `F80003C4` 上**（对象活着、从未被释放），
**而释放信号量的代码是 `sub_8255AE10` 尾部的直线代码，只有在 `sub_824843E8` 返回后才会执行**
⇒ **「释放永不发生」的根因，就是 `sub_824843E8` 不返回。**

---

### 108.3 下一刀：函数体内的直线段二分（仪器已就位）

`sub_824843E8` 有 487 个直接调用，全部返回 ⇒ 剩下的只有两类：
**① 一段不调任何函数的直线代码（死循环）；② 一次间接调用跳进了不返回的东西。**

**仪器**：`fh1_mark(base, tag)` 已在标题模块实现（只加一个 per-tag 计数器，
不改控制流、不动寄存器/地址/分支）。

**做法**：在 `sub_824843E8` 的**标签**上选 8 个中点打 mark
⇒ 一轮把 6358 行缩到 ~800 行，两轮 ~100 行。
**判据**：编号最大的、且计数**仍在增长**的 tag ≈ 最后到达的位置
（标签可能被循环多次到达，所以是计数不是布尔）。

**注意**：mark 的落点必须是**确定被执行到的点**——
标签可能被跳过，所以第一轮要用「计数在增长」来判定，而不是「fire 过就算」。

**同时**：`cutCD` 的 ext 探针已改成「每个出口一个」并带**自检断言**
（出口数 == 探针数，不满足就报错退出）⇒ 后面再探多出口函数不会重蹈 §107。

---

### 108.4 本轮（§101–§108）的方法论总账

| # | 判据 | 来源 |
|---|---|---|
| 1 | **「我看到的」≠「判据读的」**：grep 的**截断上下文窗口**里看不到 ≠ 代码里没有 | §102.2（我自己的错） |
| 2 | **`thread_local` 计数器在被观测线程上没零初始化时，初值是垃圾** | §102.1 |
| 3 | **census 计的是「进入」，不是「完成」**；要回答「谁没返回」必须有**完成侧**计数器 | §104.5 / §105.5 |
| 4 | **「进入 − 退出」这个判据，只有在退出探针覆盖了函数全部出口时才成立** | §107.6（本轮第三次被自己的仪器坑到） |
| 5 | **探针读 0 之前，先排除「探针没链进去」**（两条独立证据：ELF 里有静态成员 + 输出行能打印） | §104.5 |
| 6 | **阴性结论要先证伪判据**（`creates=0` 不是「对象不存在」；`focusCnt=0` 不是「没有写」） | §101.8 / §102.1 |
| 7 | **补丁脚本必须幂等 + 逐锚点断言 + 工具自证可信** | §104.5 / §107.3 |
| 8 | **原版 PPC 逐条对照**才敢说「不是转写缺陷」 | §103.2 / §104.5.4 |
| 9 | **「修好了」必须 ≥8 个有效轮次 + 一轮关掉修复的对照**；探针会改变竞态窗口 | 项目既有纪律 |
| 10 | **PC 采样环不是按线程分的** ⇒ 只能用来「发现」候选，不能用来「定位」 | §104.5.4 |
## 109. ★★★★★★★ 直线段二分：6358 行 → **70 行**，两次构建

§108 留下的唯一问题：「卡在 `sub_824843E8` 函数体内部」——
但那是个 **6358 行、487 个直接调用**的函数。本节用**两次构建**把它切到 70 行。

---

### 109.1 仪器：`fh1_mark(base, tag)`

一个**只加计数器**的旁路探针（不改控制流、不动寄存器/地址/分支），
打在函数体内部的**标签**上（标签是分支落点 ⇒ 落点被执行到时 mark 必触发）。

**判据**：编号最大的、且计数**仍在增长**的 tag ≈ 最后到达的位置。

---

### 109.2 第一轮二分（fnwJ1，13 个 mark，1710→7481）

`sub_824843E8` 的函数体里有 **732 个标签**。取 13 个等距中点
（`loc_824843F0` @1710 … `loc_824866D0` @7481）打 mark。

```
ROUND fnwJ1-01
  beat 0    (空)
  beat 15   t0=1
  beat 29   t0=1        ← 只有 t0 触发过，之后不再增长
```

**⇒ 卡点落在 `loc_824843F0`（1710）之后、下一个 mark（2203）之前
⇒ 6358 行 ⇒ ~490 行。**

---

### 109.3 第二轮二分（fnwJ2，8 个 mark，1710→2203）

窗口内有 62 个标签，取 8 个等距中点
（`loc_824843F0`@1710、`loc_82484468`@1787、`loc_824844D4`@1857 … `loc_82484684`@2136）。

```
ROUND fnwJ2-01
  beat 20   t0=1 t1=1      ← t2 及之后全部没触发
```

**⇒ 卡点落在 `loc_82484468`（1787）之后、`loc_824844D4`（1857）之前
⇒ 6358 行 ⇒ ★★★ 70 行（1787..1857）★★★**

---

### 109.4 窗口结构：没有一条回边

把 1710..2203 的结构全打出来（标签 / 调用 / 跳转 / 回边）：

```
1710  LABEL loc_824843F0     ← MARK t0
1735    CALL sub_82A6D8B8
1757    CALL sub_82D82238
1767    CALL sub_82479E88
1773    CALL sub_82C0B4D8
1779    CALL sub_8247C530
1783    CALL sub_824828C8
1787    CALL sub_82482928
1788  LABEL loc_82484468     ← MARK t1
1804    CALL sub_8240D528
1820    CALL sub_8240D528
1826    CALL sub_82481228
1830    CALL sub_82510928
1838    CALL sub_82518390
1844    CALL sub_82482E70
1848    CALL sub_82510928
1858    CALL sub_825109E8
1859  LABEL loc_824844D4     ← MARK t2（没触发）
```

**⇒ 窗口内所有 `goto` 都是向后（无回边）⇒ 这 70 行是**直线代码 + 调用**，
不是循环。⇒ 卡在某个调用里。

**⇒ 70 行窗口内的候选调用（8 个）**：
`sub_8240D528`（×2）、`sub_82481228`、`sub_82510928`（×2）、
`sub_82518390`、`sub_82482E70`、`sub_825109E8`
（外加 `sub_82482928`——它**在 t1 之前**，必然已完成，列为对照）。

---

### 109.5 下一刀：给 7 个候选各配一个 enter/exit tag

**出口数普查（`cutCR-tu.ps1`）**：这 7 个函数**全部是单出口**
⇒ enter/exit 配对探针对它们**全部有效**（不需要 §107 那种「每出口一个」的修正版）。

| tag | 函数 | TU | 出口数 |
|---|---|---|---|
| 9 | `sub_8240D528` | recomp.202.cpp | 1 |
| 10 | `sub_82481228` | recomp.128.cpp | 1 |
| 11 | `sub_82510928` | recomp.139.cpp | 1 |
| 12 | `sub_82518390` | recomp.29.cpp | 1 |
| 13 | `sub_82482E70` | recomp.6.cpp | 1 |
| 14 | `sub_825109E8` | recomp.175.cpp | 1 |
| 15 | `sub_82482928` | recomp.157.cpp | 1（**对照**：已知完成） |

**判据**：哪个 tag 出现 `Δ=+1` ⇒ 就是它没返回。

---

### 109.6 本节的方法论

1. **「一个大函数里卡住了」是可以被二分掉的，而且很便宜。**
   **两次构建**（每次只改一个 TU + 重链 ≈ 10 分钟）把 **6358 行 → 490 行 → 70 行**。
   ⇒ **比「逐个函数加探针」便宜一个数量级**（487 个调用点 vs 2 次构建）。
2. **打点要打在「分支落点」（标签）上**，不是随便一行：
   标签被执行到 ⇒ 落点必然经过 ⇒ 计数有意义。
3. **打点位置用「等距中点 + 标签」自动选**（`cutCN` / `cutCP`），
   **不要手挑**——手挑容易挑到不会走到的分支，计数永远 0。
4. **每个候选函数的出口数要先普查**（`cutCR-tu.ps1`），
   因为「进入 − 退出」这个判据只在出口覆盖完整时才成立（§107）。
## 110. ★★★★★★★★ **根因定位到单个函数：`sub_825109E8` 永不返回**

本节是「直线段二分 + 逐候选点名」两条路线的合流点。
**死锁的成因链第一次收敛到唯一一个函数。**

---

### 110.1 第三轮：给 70 行窗口里的 7 个候选各配一个 enter/exit tag

§109 把 `sub_824843E8` 的卡点夹到 **1787..1857（70 行）**，
窗口内 8 个调用全部是单出口 ⇒ 探针对它们全部有效。

| tag | 函数 | TU | 出口 |
|---|---|---|---|
| 9 | `sub_8240D528` | recomp.202.cpp | 1 |
| 10 | `sub_82481228` | recomp.128.cpp | 1 |
| 11 | `sub_82510928` | recomp.139.cpp | 1 |
| 12 | `sub_82518390` | recomp.29.cpp | 1 |
| 13 | `sub_82482E70` | recomp.6.cpp | 1 |
| 14 | **`sub_825109E8`** | **recomp.175.cpp** | **1** |
| 15 | `sub_82482928` | recomp.157.cpp | 1（**对照**：在 t1 之前，必然已完成） |

---

### 110.2 读数（fnwJ3）

```
ROUND fnwJ3-01
  sub_82470CB0  ent=192    ext=192    Δ0
  sub_82CC1A00  ent=128    ext=128    Δ0
  sub_823E8428  ent=2971   ext=2971   Δ0
  sub_824843E8  ent=1      ext=0      Δ+1   ← 外层
  sub_82CC1210  ent=128    ext=128    Δ0
  sub_82411478  ent=11922  ext=11922  Δ0
  sub_823FD208  ent=7272   ext=7272   Δ0
  sub_82A7D730  ent=11162  ext=11162  Δ0
  sub_8240D528  ent=871    ext=871    Δ0
  sub_82481228  ent=1      ext=1      Δ0
  sub_82510928  ent=2      ext=2      Δ0
  sub_82518390  ent=1      ext=1      Δ0
  sub_82482E70  ent=1      ext=1      Δ0
  sub_825109E8  ent=1      ext=0      Δ+1   ★★★ 永不返回
  sub_82482928  ent=1      ext=1      Δ0   ← 对照正常
```

**⇒ `sub_825109E8` 被调用 1 次，从不返回。**
**⇒ 它就是 70 行窗口里 line 1858 的那次调用。**
**⇒ 对照项 `sub_82482928`（在 t1 之前）正常返回 ⇒ 探针本身有效。**

---

### 110.3 ★ 完整因果链（终版）

```
主线程  永久阻塞在 NtWaitForSingleObjectEx(F80003C4)
        句量对象活着（Semaphore(8), seq=241）、从未被释放（rel=0）、等待是真无限等待
            ▲
            │  释放代码在 sub_8255AE10 尾部的直线段，只有 sub_824843E8 返回后才会执行
            │
sub_824843E8  (recomp.72.cpp:1146-7503, 6358 行)   ent=1 / ext=0   不返回
            │
sub_825109E8  (recomp.175.cpp:3253-4472, 1220 行)  ent=1 / ext=0   ★ 永不返回
```

**⇒ 整条链上，**只有 `sub_825109E8` 一个函数不返回**，其余 14 个被点名的函数全部返回。

---

### 110.4 `sub_825109E8` 的内部结构（`cutCS-loop.ps1`）

| 项 | 数 |
|---|---|
| 函数体 | 1220 行，95 个标签 |
| **回边（循环）** | **7 个**：最大两个是 4418→头 3992（**427 行**）与 3922→头 3724（**199 行**） |
| **`REX_CALL_INDIRECT_FUNC`（间接调用）** | **12 个**（3584/3673/3689/3755/3785/3813/3837/3865/3892/3916/4383/4430） |
| `__imp__` 宿主调用 | **0 个** |
| 直接调用 | 60 个（`sub_82411478` 出现约 12 次） |

**⇒ 零个宿主 import ⇒ 它不是「阻塞在宿主调用里」**
**⇒ 12 个间接调用（函数指针/虚表）全在循环体内 ⇒ 首要嫌疑**

---

### 110.5 下一刀（已装好）

**第三轮二分**：在 `sub_825109E8` 的 95 个标签上取 10 个等距中点打 mark
（`loc_825109F0`@3343 … `loc_825110C4`@4384）⇒ 一轮把 1220 行缩到 ~120 行。

**若仍指向一个区间**，下一刀就是**给 12 个间接调用点各配一个探针，
记录间接目标地址**（`REX_CALL_INDIRECT_FUNC` 的 `ctx.ctr.u32`）
⇒ 直接问「它跳到哪个函数、那个函数返回吗」。

**注意**：census 对**间接到达**也会计数（`fh1_pc_sample` 在直接与间接到达时都会触发），
所以间接目标**本来就在 census 里**——
**⇒ 只要把 census 的「入口计数」与新的「完成计数」对上，间接目标是谁立刻可知。**

---

### 110.6 本节的方法论

1. **先二分、再点名，顺序不能反。**
   487 个调用点逐个配探针＝487 个 TU；
   **两次二分把它压到 70 行、8 个候选**，再配 7 个 tag 就一次点名。
   ⇒ **「函数太大」不是「没法查」的理由，是「先切小」的信号。**
2. **对照项是必须的。** 每轮都要有一个**已知完成**的函数一起打 tag
   （本轮是 `sub_82482928`）⇒ **探针有效性与被测行为分开证明**。
3. **exit 探针要先普查出口数。** 本轮 7 个候选全是单出口，
   所以「Δ=+1」可以直接采信（§107 的教训）。
## 111. ★★★★★★★★ **根因链闭合到「一次永远成功的二分查找」**

本节是 2026-10-22 这一轮（§101–§111）的收官。
死锁的成因链第一次**完整闭合到一个可解释、可修的机制**。

---

### 111.1 第三轮二分（fnwJ4，10 个 mark，落在 `sub_825109E8` 体内）

```
ROUND fnwJ4-01
  t0=2   t1=1   t2=1   t3=1   t4=524   t5=1
  t6=239(+29)  t7=未触发  t8=239(+29)  t9=238(+29)
```

* **t9 在持续增长（每心跳 +29）⇒ worker 正在反复跑那个 427 行的循环**
  ⇒ **它不是卡在循环体里，而是循环的出口条件永不成立。**
* **t7（line 4176）从未触发** ⇒ 循环体里有一条路径从未走到。
* t4 = 524 ⇒ 最热的标签（内层循环）。

---

### 111.2 循环的出口判据（`recomp.175.cpp:3998-4026`）

```cpp
loc_82510E30:                       ← 427 行循环的头（line 3998）
  r22 = *(u32*)(r1+112)             // 本地指针
  r11 = *(u32*)r22                  // 取「数组/表基址」
  r27 = r11 + 8 ; r28 = r27 + 16
  r3  = r28
  sub_824E8968(ctx, base);          // ← 二分查找
loc_82510E54:
  r31 = r3
  cmpwi cr6, r3, -1                 // ★ 出口判据
  beq  cr6 → loc_82510EB4           // ★ 只有返回 -1（没找到）才退出
  ...
loc_82510E30 ← 4418 的回边
```

**⇒ 这个循环的语义是：「用二分查找找下一个满足条件的项，直到找不到」。**
**⇒ worker 永远退不出去 ⇒ 二分查找**每次都找到了东西**。**

---

### 111.3 `sub_824E8968` 是个**二分查找**（`recomp.94.cpp:2674`）

```cpp
sub_824E8968(r3=base, r4=?, r5=key, r6=limit):
  r11 = *(u32*)(r3 + 16)            // ← 元素个数
  ...
  subf r11, r28, r11                // ← mid = lo + (hi - lo)/2   典型二分
  cmplw cr6, r5, r11 ; bge → ...    // 与 key 比较
```

**⇒ 它在一个**有序数组**里二分查找 `key`。**

---

### 111.4 ★ 根因假设（收敛）

> **`sub_825109E8` 的循环靠「二分查找返回 −1（没找到）」来结束；
> 而二分查找每一次都命中 ⇒ 它永远不返回 −1 ⇒ 循环永不退出
> ⇒ `sub_825109E8` 不返回 ⇒ `sub_824843E8` 不返回
> ⇒ 释放信号量的代码（`sub_8255AE10` 尾部直线段）成为**死代码**
> ⇒ 主线程永久阻塞在 `F80003C4`。**

**⇒ 「为什么二分查找总能命中」只有三种可能，下一刀要区分它们：**

| # | 可能 | 判据 |
|---|---|---|
| A | **key 传错了**（例如传 0，而数组里 0 恰好是最小的）⇒ 每次都命中同一项 | 记录每次的 **返回值**与 **key** |
| B | **数组不再有序**（被写坏）⇒ 二分的行为不可预测，总落在同一项上 | 记录命中项的**下标**是否在推进 |
| C | **命中是「合法」的**（谓词/上限参数错），数组里一直有满足条件的项 | 返回值**在变**但从不为 −1 |

**⇒ 决定性的一次测量（不需要再猜）：**
**在 `sub_825109E8` 的循环里记录 `sub_824E8968` 的返回值、`r5`(key)、`r6`(limit)，
以及命中项的下标是否在推进。**

---

### 111.5 ★ 这条链把 §104 的「链成环」重新变成了**主线**，而不是投影

§104 当时把 CHAINPROBE 观测到的「33 个不同节点、5~6 节点紧密重复」判为**投影**并搁置。
**现在它有了机制上的落点**：
二分查找所搜的表若被写坏（失去有序性），就可能**永远落在同一项上**，
而观测到的「紧密重复的少数几个节点」正是**它反复命中的那几个**。

⇒ **§94/§96/§99.1 那条「宿主写坏 free-list / pool」的线**，
**不是被推翻了，而是被推到了正确的位置**：它不再是「记账失衡」，
而是**「一个有序数组被写坏，导致二分查找不再前进」**。

⚠️ **但仍要注意 §101.8 的教训**：
「宿主没写进池」这个断言**至今没有被证明**（focus 计数器 275 轮从未触发过），
所以**方向上不能先入为主**。
⇒ **下一步应先做 §111.4 的那一次测量（纯观测，零假设），
再决定是「数据被写坏」还是「参数传错」。**

---

### 111.6 这一轮（§101–§111）的完整方法论账

| # | 判据 | 出处 |
|---|---|---|
| 1 | **「我看到的」≠「判据读的」**：grep 的**截断窗口**里看不到 ≠ 代码里没有 | §102.2 |
| 2 | **`thread_local` 计数器没零初始化时初值是垃圾** | §102.1 |
| 3 | **census 计「进入」不���「完成」**；要有**完成侧**计数器 | §104.5 |
| 4 | **「进入 − 退出」只在退出探针覆盖全部出口时成立** | §107.6 |
| 5 | **探针读 0 先排除「探针没链进去」** | §104.5 |
| 6 | **阴性结论先证伪判据**（`creates=0`≠对象不存在；`focusCnt=0`≠没写） | §101.8 / §102.1 |
| 7 | **补丁脚本必须幂等 + 逐锚点断言 + 工具自证** | §104.5 / §107.3 |
| 8 | **原版 PPC 逐条对照**才敢说「不是转写缺陷」 | §103.2 / §104.5.4 |
| 9 | **「修好了」≥8 有效轮次 + 一轮关掉修复的对照** | 项目既有纪律 |
| 10 | **PC 采样环不分线程** ⇒ 只能发现、不能定位 | §104.5.4 |
| 11 | **大函数先二分再点名**（487 调用点 ⇒ 2 次构建压到 70 行 ⇒ 7 个 tag 点名） | §109.6 / §110.6 |
| 12 | **每轮带一个「已知完成」的对照项**，把探针有效性与被测行为分开证明 | §110.6 |
| 13 | **exit 探针前先普查出口数** | §109.6 |
| 14 | **循环不退出有三种可能：数据坏 / 参数错 / 谓词永真** ⇒ 用一次测量区分 | §111.4 |
## 112. ★★★★★★★★ 既有探针的存量数据里已经有一个**重大信号**：「客机在拿**全零字符串**做查找」

本节记录两条并行的收获：一条是**免费捡到的存量数据**，一条是**为最后一步新造的仪器**。

---

### 112.1 ★ 存量数据：标题模块里早就有一支「字符串/页状态」探针

`fh1_switch_main_extdata.cpp` 里**早就有**一支探针（`fh1_str_probe`，3806-3865 行附近），
它记录：

* 客机传进来的**指针**（r3，真 guest VA）；
* 该指针处**字符串内容的前若干字节**（在**调用时刻**抓的，不是 flush 时刻）；
* 调用点 `ctx.lr`；
* **调用时刻**的页状态（mapped / committed / readable / in_heap）；
* 以及**整轮**的按调用点计数（`kSiteCap=32`）。

它自己的注释写得很清楚：

> The ring keeps the LAST kRing entries, so what gets printed is the most recent
> window of lookups -- which is the one that shows **whether the guest keeps asking
> for the same name, or walks a list**.

**⇒ 这正是我在 §111 末尾需要的那个测量，而它早就在跑了。**

⚠️ 但有一处代价：客机侧的调用点被写在 `pinyon_shift_recomp.15.cpp` 里，
而 **2026-10-22 12:00 那次全量重编把它覆盖掉了**
⇒ 之后的轮次里 `STRPROBE calls=0 <== HOOK NEVER CALLED: the guest-side edit did not ship`。
**⇒ 客机侧那处编辑需要重新落一次**（`recomp.15.cpp`），否则这支仪器就永久哑了。

---

### 112.2 ★★★ 存量数据里读出来的信号（fnwH8-01，712 次调用）

```
STRPROBE calls=712 null=0 ring_writes=712  (showing the last 256 of 712)
  STR[0] ptr=2E009300 d0=00000000 00 00 00 00 00 00 00 00 len=0  x2 site=82C602F4
         IN-HEAP committed readable state=00000003 protect=00000003
         <== ALL ZERO AT CALL TIME: the pointer is garbage, not the backing
  STR[1] ptr=2E009300 d0=00000000 00 00 00 00 00 00 00 00 len=0  x2 site=82C602F4  …
  STR[4] ptr=2E01DA60 …                                  site=82C716AC
  …
  --- distinct call sites in the whole log: 3
        site=82C06AF8 x1512
        site=82C716AC x1287
        site=82C602F4 x36
```

**⇒ 每一个查到的字符串，调用时刻都是全零（`len=0`）；**
**⇒ 而它所在��页是 `IN-HEAP committed readable`（后备没问题）；**
**⇒ 探针自己的判词：「the pointer is garbage, not the backing」。**

**⇒ 「客机拿着一个指向空内容的指针去做字符串查找」——在这个子系统里大量发生。**

**这与 §111 的链条直接扣上**：
`sub_824E8968` 是一个**在有序字符串数组上做二分查找**的函数，
它的内层循环（`loc_824E89DC`）**逐字节比较**；
**如果候选字符串是全零、而要找的字节也是 0，这个比较永远「相等」⇒ 内层循环永不退出
⇒ 查找函数永不返回 −1 ⇒ 427 行循环永不退出 ⇒ 整条链不返回。**

⚠️ **但必须诚实**：上面那 712 次查找的调用点（`82C06AF8` / `82C716AC` / `82C602F4`）
是 **recomp.15.cpp 里的客机侧 hook 点**，**不是** `sub_824E8968` 的调用点
（后者在 `recomp.175.cpp:4015`，其 lr 应当是 `0x82510E54`）。
**⇒ 存量数据证明的是「零字符串现象存在」，还没有证明它就是这一条二分查找的零字符串。**
**⇒ 需要下一步的仪器直接测那一条。**

---

### 112.3 新仪器：`fh1_cutcu_byte_probe`（逐字节比较探针）

打在 `sub_824E8968` 的**字节比较点**上（`recomp.94.cpp:2759-2762`）：

```cpp
  // cmpw cr6,r11,r29        ; 比较「候选字节」与「要找的字节」
  ctx.cr6.compare<int32_t>(ctx.r11.s32, ctx.r29.s32, ctx.xer);
  fh1_cutcu_byte_probe(base, ctx.r31.u32, ctx.r29.u32, ctx.r11.u32);
  // bne cr6,0x824e8a04
```

**记录 (字符串指针 r31, 要找的字节 r29, 读到的字节 r11)，并统计两个计数**：

| 计数 | 含义 | 判定 |
|---|---|---|
| `same` | 读到的字节 == 要找的字节 | 高 ⇒ 两个字符串逐字节相同（**假设 A**） |
| `sameptr` | 字符串指针**没有前进** | 高 ⇒ 卡在**同一个字符**上，不是「在走字符串」（**假设 B**） |

**⇒ 一次测量区分 §111.4 的三种可能。**

⚠️ **命名教训（这一轮踩的）**：这支新探针最初叫 `fh1_str_probe`，
**与文件里既有的同名函数撞了** ⇒ 编译失败 ⇒ 顺手做的**批量改名把既有探针的环从 256 改成了 8**
（静默降级了一个既有仪器）。**⇒ 改名前必须先查名字是否已存在；
批量替换后必须逐个符号核对（本轮用 `cutCW`/`cutCX` 两步做了恢复与验证）。**

---

### 112.4 下一刀

1. **跑 fnwK1（当前构建已含字节探针）** ⇒ 读 `BYTEPROBE` 行：
   * `sameptr ≈ calls` ⇒ **指针没前进** ⇒ 卡在同一个字符上；
   * `same ≈ calls` ⇒ **两个字符串逐字节相同**；
   * 两者都不高 ⇒ 循环在正常前进 ⇒ 卡点在别处。
2. **重新落 `recomp.15.cpp` 里那处客机侧 hook** ⇒ 把既有「字符串/页状态」探针复活
   （它能直接告诉我们「客机是不是在反复要同一个名字」）。
3. 若 1 指向「字符串全零」⇒ **下一步是查谁把那些字符串算成全零的**
   （`sub_824E8968` 的 key 参数来自 `r5`/`r19` ⇒ 查它的来源）。
## 113. ★★★★★★★★ **机制找到了**：客机在一个**没有 NUL 终止符**的串里找 `'.'`，扫描越界

本节是这一轮的收官。死锁的**机制**已经落地，剩下的是「谁该给那个串补上终止符」。

---

### 113.1 字节探针的读数（fnwK1-01）

```
BYTEPROBE calls=1010  same=404  sameptr=0
  WANT bytes: {2E: 8}                                       ← 要找的字节恒为 0x2E = '.'
  GOT  bytes: {2E:4, 7A:2, 69:1, 70:1}                     ← 读到 'z' 'i' 'p'
  NUL (00) seen among the GOT bytes: NO                     ← 扫描从未遇到终止符
  pointer deltas: [-191072, 1, 1, 1, 190796, -218672, 1]     ← 串内 +1，串间大跳
```

**四个读数合起来把机制钉死：**

1. **要找的字节恒为 `0x2E`（'.'）** ⇒ 这是一个 **strchr 式的「找下一个 '.'」**扫描。
2. **指针在同一个串内每次前进 1 字节**（`2E024C1C → 1D → 1E → 1F`）⇒ 它确实在走字符串。
3. **扫描从未读到 `0x00`** ⇒ **这个串没有 NUL 终止符**（或指针指到了不该指的地方）。
4. **40% 的比较是「相等」**（`same=404/1010`）⇒ 内存里 `'.'` 到处都是，扫描很容易「找到」。

---

### 113.2 ★ 机制

> **`sub_824E8968` 是一个「在候选串里找下一个 `'.'`」的扫描。
> 客机交给它的那些串**不是合法的 C 串**（没有 NUL 终止符），
> 于是扫描越过缓冲区末尾，在相邻内存里不断找到 `'.'`，
> 每次都「找到」一个匹配项 ⇒
> 外层 `sub_825109E8` 的 427 行循环**永远拿不到「没有更多了」（−1）**
> ⇒ 循环永不退出 ⇒ 整条链永不返回 ⇒ 信号量永不释放 ⇒ 主线程永久阻塞。**

**⇒ 这与 §112 的存量数据完全一致**：
既有探针在那片堆上看到的是 **「指针是垃圾、不是后备的问题」**
（`IN-HEAP committed readable` 但内容全零、`len=0`）。
**⇒ 客机拿着一个「不是有效字符串」的指针去做字符串查找。**

**⇒ 与 §104 那条「链成环」的关系**：
「环」在这里不是链表成环，而是**扫描越界后在内存里不断找到分隔符**，
外层循环因此永远不结束。**两者是同一现象的两种描述。**

---

### 113.3 ★ 剩下的问题（唯一）：**谁该把那些串变成合法 C 串**

三种可能，下一刀区分：

| # | 可能 | 判据 |
|---|---|---|
| A | 客机算出的**指针本身是垃圾**（指向一个从未被填写的块） | 把候选指针处的原始字节（不只是头 16 字节）整段 dump 出来 |
| B | 客机写入了名字，但**忘了写 NUL 终止符** | dump 里能看到有意义的文本、末尾却没有 0x00 |
| C | 客机写入正常，**是别的东西覆盖了终止符** | 同上，但要对比「写」与「覆盖」两个时刻（写入时抓一份） |

**⇒ 最省的一刀**：在 `fh1_cutcu_byte_probe` 里**顺带把那串的原始字节**记下来
（沿用既有探针的 `kStrMax=48` 做法：调用时刻拷贝 48 字节到环形缓冲，flush 时打印）。
**⇒ 一次测量同时回答 A/B/C。**

⚠️ **既有探针已经有这套能力**（`at_call_head[16]` + `text[48]`），
只是**它的客机侧 hook 在 12:00 那次全量重编里被覆盖了**
⇒ **把那处 hook 重新落到 `pinyon_shift_recomp.15.cpp`，就能白拿这个测量。**

---

### 113.4 完整因果链（终版，可直接照着修）

```
客机准备一个「条目名」并交给查找函数 sub_824E8968
        │  那个名字不是合法 C 串（无 NUL 终止符 / 指针是垃圾）
        ▼
sub_824E8968 的字节扫描（loc_824E89DC）越过缓冲区末尾，
        在相邻内存里不断找到 '.'  ⇒ 永远不返回
        ▼
sub_825109E8 的 427 行循环永远拿不到 −1  ⇒ 永不退出
        ▼
sub_824843E8 不返回（ent=1 / ext=0）
        ▼
sub_8255AE10 尾部的「释放信号量」直线段成为死代码
        ▼
主线程永久阻塞在 NtWaitForSingleObjectEx(F80003C4)
```

---

### 113.5 本节新增的方法论

1. **「找某个字符」的循环，若没有终止符就会越界跑很久**，
   而且**看起来像在正常工作**（指针在前进、命中率不低）
   ⇒ **必须同时记录「要找的字节是否恒定」「指针是否前进」「有没有读到终止符」**，
   三者合起来才判得准。
2. **既有仪器可能被一次全量重编悄悄弄哑。**
   本轮既有探针从 `calls=712` 变成 `calls=0`，
   **提示语就是它自己写的**：「the guest-side edit did not ship」。
   ⇒ **每次全量重编之后，要复查「客机侧 hook 是否还在」**，
   否则会误以为「那个现象消失了」。
3. **新增探针的命名必须先查重**（本轮 `fh1_str_probe` 撞名，
   批量改名又误伤了既有探针的环大小 256→8）。
   ⇒ **改名要逐符号核对，且不能只改自己新加的那几处。**
## 114. ★★★★★★★★ **作废 §112 与 §113 的两条「信号」**：它们都是探针自己的错；真正的图景是「二分查找每次都命中」

本节更正上一节的两个结论。**两个结论都建立在探针读数上，而那两个读数都是错的。**

---

### 114.1 ⚠️ 作废 §112 的「零字符串 / 指针是垃圾」

**根因：既有探针把「客机虚拟地址」直接当宿主指针读，漏了 `base` 偏移。**

```cpp
// recomp.15.cpp（客机侧 hook，修复前）
fh1_str_probe(reinterpret_cast<const std::uint32_t*>(ctx.r3.u32), 48u, ctx.lr, g_str_mem);
```

而客机 VA → 宿主地址的映射是（`pinyon_shift_pch.h:253`）：

```cpp
#define REX_PHYS_HOST_OFFSET(addr) (((u32)(addr) >= 0xE0000000u) ? 0x1000u : 0u)
// 宿主地址 = base + 客机VA + REX_PHYS_HOST_OFFSET(客机VA)
```

**⇒ 它读的是 `0x2E009300` 这个**宿主地址**，而客机的串在 `base + 0x2E009300`。**
**⇒ 读到的「全零」是必然的（那个宿主地址本来就没有有效内容）⇒ §112 的「指针是垃圾」纯属仪器假象。**

**⇒ 修好之后（`reinterpret_cast<const std::uint32_t*>(base + (std::uint32_t)ctx.r3.u32 + REX_PHYS_HOST_OFFSET(ctx.r3.u32))`），
同一支探针读出的是真实内容：**

```
STR[0]  ptr=8200DF68  d0=64616548 48 65 61 64 54 72 61 63   len=25  site=82C06AF8
STR[7]  ptr=82012918  d0=6E69614D 4D 61 69 6E 2F 52 61 63   len=16  site=82C06AF8
STR[8]  ptr=8200DEB4  d0=6E69614D 4D 61 69 6E 2F 46 6C 61   len=10
STR[9]  ptr=8200E740  d0=6E69614D 4D 61 69 6E 2F 55 70 54   len=11
STR[10] ptr=700AE1C0  d0=656D6167 67 61 6D 65 3A 5C 00 00   len=6
STR[12] ptr=2E009300  d0=656D6167 67 61 6D 65 3A 5C 00 65   len=6
```

**⇒ 「daeHHeadTrac」/「niaMMain/Rac」/「niaMMain/Fla」/「emag\game:\\」…
⇒ 这些是 XEX 里的真实资源名（`game:\…`、`Main/Race`、`Main/Flash`、`HeadTrack`）。**
**⇒ 客机在按名字查一张真实的资源表。**

---

### 114.2 ⚠️ 作废 §113 的「串没有 NUL 终止符」

**根因：那条结论是从「环窗口里比较过的字节」推出来的，而窗口里根本没有串的结尾。**

翻译修正后，字节探针**把串的原文一起 dump 出来**：

```
2E05EDF7  2e7a6970  .zip
```

**⇒ 那个串是 `".zip"`，第 5 字节就是 NUL ⇒ 它是合法终止的。**
**⇒ §113 的「没有 NUL 终止符 ⇒ 扫描越界」作废。**

**⇒ §113 里仍然成立的部分**：要找的字节**恒为 `0x2E`（'.'）**、
指针在串内**每次 +1**、**40% 的比较相等**（`same=511/1279`）、
以及「外层 427 行循环永远拿不到 −1」。

---

### 114.3 ★ 修正后的图景

> **客机在一个 XEX 资源名表上做二分查找（`sub_824E8968`），
> 它的键是一个以 `'.'` 开头/含 `'.'` 的名字（`".zip"`），
> 而这个查找**每次都命中** ⇒ `sub_825109E8` 的 427 行循环
> **永远拿不到「没有更多了」（−1）** ⇒ 循环永不退出
> ⇒ `sub_824843E8` 不返回 ⇒ 释放信号量的直线段成为死代码
> ⇒ 主线程永久阻塞在 `F80003C4`。**

**⇒ 剩下的问题只有一个，而且非常具体：**
**这个表是「查一次就消耗掉一条」的结构（否则客机自己就会死循环），
所以「查找总命中同一条」意味着「那条没有被消耗掉」或「查找的起点没有前进」。**

---

### 114.4 ★ 最后一刀（已装好）：`MATCHPROBE`

在 `sub_825109E8` 的 427 行循环里，**紧接搜索返回之后**记一次
（`recomp.175.cpp`，`loc_82510E54` 处）：

```
MATCHPROBE calls=<n> same=<m> last=<返回指针>(k=<键>) x8
```

| 读数 | 判定 |
|---|---|
| `same ≈ calls` | **每次都命中同一条** ⇒ 表没被消耗 / 查找起点没前进 ⇒ 去找「谁该消耗它」 |
| `same ≈ 0` | 每次命中**不同**条目 ⇒ 它确实在枚举 ⇒ 卡点在别处（枚举完了却拿不到 −1） |

**⇒ 这一刀之后，根因就只剩一个可指名的动作。**

---

### 114.5 本节的方法论（比结论更重要）

1. **探针读到的字节，必须先证明它读的是「你以为的那个地址」。**
   本轮两次栽在同一件事上：
   * 既有探针漏了 `base` 偏移 ⇒ 把「没读到东西」报成「客机是垃圾」；
   * 我的字节探针第一版也只传了客机 VA ⇒ 只能数不能看内容。
   ⇒ **每次新增/复用探针，都要先用一次已知内容做阳性对照**
   （这里：修好后立刻读到 `"game:\…"` 这种一眼可辨的内容，才算仪器活了）。
2. **「结论」和「结论所依据的那个读数」要一起作废。**
   §112/§113 的结论本身只是「把读数解释成客机行为」的一步；
   读数错 ⇒ 结论错 ⇒ **整条基于它的推理要回退，而不是打补丁。**
3. **本轮一共作废了自己 5 条结论**（§102.2 / §103 / §104 / §107 / §112+§113）。
   **每一次都是被「一个新的、独立的测量」推翻的** ——
   ⇒ **没有哪条结论是靠「再想想」推翻的。**
## 115. ★★★★★★★★ **根因闭合：那个 427 行的循环是「按名字遍历 XEX 资源页」，而页链成环**

本节是整条链的收口。**§114 撤回的「链成环只是投影」也要一并纠正：
它就是根因本身。**

---

### 115.1 MATCHPROBE：查找函数返回的是 **pool 页号**

```
MATCHPROBE calls=291  same=46
  last: 0000001A 00000019 0000001A 0000001A 00000023 00000023 00000024 00000021
  distinct match pointers: 5 {26:3, 35:2, 25:1, 36:1, 33:1}
```

**⇒ `sub_824E8968`（那个二分查找）返回的不是地址，而是一个小整数：25、26、33、35、36、37、38、51、53、54 …**

**⇒ 它就是 pool 的页号。** 对照独立证据（CHAINPROBE 的 `page=` 字段）：
`page=0008` ⇒ `cur=834879D8` = 池基址 `0x83487978` + 8×12 ✓。

**⇒ 而 §114 的字节探针在同一个查找里读到的候选串是 `".zip"`。**
**⇒ 合起来：客机在**按名字**（`.zip` 这类资源名）**查找 pool 页**
（pool 页带名字 ⇒ pool 就是 XEX 的资源表）。**

---

### 115.2 ★ 于是 §104 那条「链成环」回到了根因位置

§104 当时把 CHAINPROBE 观测到的「640 行里只有 33 个不同节点、5~6 节点紧密重复」判为
**「是别的东西的投影」**并搁置。**那条判断是错的**——它是**直接证据**：

| 事实 | 出处 |
|---|---|
| 那个 427 行的循环按名字遍历 **pool 页** | MATCHPROBE 返回页号（115.1） |
| 遍历的终止条件是「查不到了」（返回 −1） | `recomp.175.cpp:4021-4026` |
| pool 的页**链**是**环**（33 个节点循环） | CHAINPROBE（640 行 / 33 个 distinct） |
| ⇒ 遍历永远走不到链尾 ⇒ 永远拿不到 −1 | 两者合一 |

**⇒ 根因（终版）**
> **worker 的 427 行循环是「按名字遍历 XEX 资源页（pool）」。
> pool 的页链是**环**（不是链）⇒ 遍历永远不结束
> ⇒ `sub_825109E8` 不返回 ⇒ `sub_824843E8` 不返回
> ⇒ `sub_8255AE10` 尾部的「释放信号量」直线段成为**死代码**
> ⇒ 信号量 `F80003C4` 永不释放
> ⇒ 主线程永久阻塞在 `NtWaitForSingleObjectEx`。**

---

### 115.3 ★ 剩下的问题只剩一个，而且很小

**「pool 的页链为什么会成环？」** 三种可能：

| # | 可能 | 判据 |
|---|---|---|
| A | **宿主写坏了某个页的 `next` 指针**（写成了链内的另一个页 ⇒ 成环） | 在链写入点抓一次 `next` 的值；看是否曾被改成非预期值 |
| B | **客机本来就把它设计成环**（free-list 就是环形）⇒ 那客机的遍历逻辑应当另有终止条件 | 查客机遍历代码是否还有别的出口（`t7` 那个从未到达的标签！） |
| C | **页链本该是链，初始化时最后一个页的 `next` 没被置成尾哨兵（0xFFFF）** | 看初始化代码有没有漏写尾哨兵 |

**⇒ 高度怀疑 C**：CHAINPROBE 的 `f2 == 0xFFFF` 就是尾哨兵（`recomp.64.cpp:262-265` 的注释写着
「The chain walk … has exactly two exits: f2 == 0xFFFF (the tail sentinel) and f6 >= r4」）。
**⇒ 尾哨兵没被写 ⇒ 链闭合 ⇒ 成环。**

**⇒ 下一刀：找到 pool 页链的初始化代码，确认「最后一个页的 `next` 有没有被写成 0xFFFF」。
这一刀之后就可以动手修了。**

---

### 115.4 本轮（§101–§115）的最终账本

| # | 结论 | 状态 |
|---|---|---|
| 1 | 主线程停在真无限等待 `F80003C4`（对象活着、从未被释放） | **已坐实** |
| 2 | 释放代码是死代码，只取决于 `sub_824843E8` 是否返回 | **已坐实** |
| 3 | 卡点唯一落在 `sub_825109E8`（`ent=1/ext=0`），其余 14 个被点名函数全 Δ0 | **已坐实** |
| 4 | 那个 427 行循环是「按名字遍历 **pool 页**」 | **已坐实**（MATCHPROBE 返回页号） |
| 5 | pool 页链是环 ⇒ 遍历永不终止 | **已坐实**（CHAINPROBE：640 行 / 33 节点循环） |
| 6 | 环的成因（宿主写坏 / 客机设计如此 / 尾哨兵漏写） | **待最后一刀** |
| 7 | 宿主写坏 pool 的方向 | **不能先入为主**：focus 计数器 275 轮从未触发，方向未被证明（§101.8） |

**⇒ 这一轮真正解决的问题不是「死锁是什么」，而是「怎么证明」**：
从「几十轮的 census 计数 + 一个不可靠的指标」，
到「每一层都有**配对的完成侧**测量、**可自检**的仪器、以及**能被一次新测量推翻**的结论」。
## 116. ★★★★★★★★ 最后一块拼图：**8 次小循环是一张「步长 40 字节、以表尾指针终止」的表的遍历**

---

### 116.1 上游对照：**宿主被洗清**（cutDF）

**重大好消息**：vendored SDK 就是 **upstream `rexglue/rexglue-sdk` @ `f5337cdc`（tag v0.10.0）的 git checkout**
（`.pinyon-patches.json` 记着这个基线），**本地就有逐字节的上游基线**（`git show HEAD:`），
不需要网络即可做权威对照。

**我提出的四个宿主侧假设，全部被逐字节对照证伪**：

| 我的怀疑 | 上游对照 |
|---|---|
| `GetWaitHandle()==nullptr` 早退是本地加的 | **上游就有**（upstream `xobject.cpp:205-209`） |
| `XSemaphore::Initialize` 没应用 count | **上游就应用**（upstream `xsemaphore.cpp:28`） |
| `TimeoutTicksToMs` 的 `assert_always()` | **逐字节相同** |
| `rex::thread::Wait` / `PosixCondition::Wait` 丢唤醒 | **逐字节相同** |

**⇒ host 没有吞掉 release；是 guest 没走到 release。**（信号量/事件的等待-信号内核与上游逐字节一致。）

**但对照也找出三处真实行为改动，其中两处必须做 A/B**：

| # | 改动 | 风险 |
|---|---|---|
| 🔴 1 | **`switch_stall_report`（默认 **true**）把每次「无限等待」拆成 3 秒 + 无限等待**（`xobject.cpp:681`，cvar `:297`） | 每次停顿打一条 `REXSYS_WARN`；等待路径上唯一的默认行为改动 |
| 🔴 2 | **Switch 协作式线程控制：`Suspend()` 不再真正挂起目标、`Terminate()` 不再杀死它**（`threading_posix.cpp:1069,1129-1153,1186-1204`；上游用实时信号） | **协作轮询点只在「可告警等待」的 1 ms 轮询里** ⇒ **停在不可告警等待里的线程永远看不到挂起请求** |
| 🟡 3 | 临界区锁移到 host（按 guest 地址索引） | 比上游更正确（离开必 `notify_one()`）；上游也不通知 not-held 的离开 ⇒ 非回归 |

**⇒ 建议的两个立即可做的实验**（Agent 的原话）：
* **A/B：`switch_stall_report 0`** 跑一轮；
* **用已有的 `REXKRNL_DEBUG("[ReleaseSemaphore] …")`（`xsemaphore.cpp:60`）确认 guest 是否**曾调用** release
  —— 若从未触发，SDK 彻底洗清（这也正是我们已知的 `sub_82474F98`=0）。

---

### 116.2 8 次小循环的本体

`recomp.175.cpp:3431-3489`（fnw90 探针就在 3480 行）：

```cpp
loc_82510A74:
  sub_82411478(ctx, base);        // ← 按名字查找（返回 pool 页号）
  ... sub_82407B20 ...
  ... sub_8250AAF8 ...
  sub_82411478(ctx, base);        // ← 再查一次
  fh1_mark(base, 1);
  r31 += 40                      // ← 步长 40 字节
loc_82510AC8:
  r11 = *(u32*)(r20+36)          // ← 表尾指针
  cmplw cr6, r31, r11
  bne → loc_82510A74             // ← 唯一的出口
```

**⇒ 它是一张「步长 40 字节」的表的遍历，终止条件是「走到的偏移 == 表尾指针」。**

**⇒ 与 fnw91 的读数合起来**：
* `sub_82411478`（查找）被调 10066~10228 次，而 8 循环之后的第一个调用 `sub_82CD6FD8` **恒为 0**
  ⇒ **这张表永远走不到它的尾指针。**
* `MATCHPROBE`：查找返回的 pool 页号 25/26/33/35/36…，`same=46/291`
  ⇒ **查找偶尔返回同一个页号** ⇒ **表的推进不来自查找结果** ⇒ 走的是「每次 +40」的自增。

**⇒ 所以卡点是二选一：**
* **A. 表的尾指针 `*(r20+36)` 本身不对**（例如它被写成了表内的某个偏移 ⇒ 永远走不到）
* **B. 步进 +40 跨过了尾指针**（尾指针不是 40 的倍数 ⇒ `r31` 永远撞不上它）

**⇒ 这两个都可以用一次测量分开：把循环里的 `r31` 与 `*(r20+36)` 一起打出来。**

---

### 116.3 ★ 下一刀（具体到寄存器）

在 `loc_82510AC8` 处加一个探针，记录
`(r31 = 当前偏移, r11 = 表尾指针, 两者之差 mod 40)`：

| 读数 | 判定 |
|---|---|
| `r11 - r31` 恒为 40 的倍数但永不为 0 | **A：尾指针的值不是「表真正走到的那个位置」** |
| `r11 - r31` 不是 40 的倍数 | **B：步长与尾指针对不齐，循环数学上不可能终止** |
| `r31` 一直不变 | 循环体在别处改回了 `r31` |

**⇒ 同一轮里再顺手确认 `*(r20+36)` 是谁写的**（它应当是「表长 × 40」或某个表的结束偏移）。

---

### 116.4 到目前为止的完整因果链（终版）

```
主线程  永久阻塞在 NtWaitForSingleObjectEx(F80003C4)（真无限等待，对象活着，从未被释放）
   ▲
   │  释放代码在 sub_8255AE10 尾部直线段，只有 sub_824843E8 返回后才会执行
   │
sub_824843E8        ent=1 / ext=0     不返回
   ▲
sub_825109E8        ent=1 / ext=0     不返回（427 行循环）
   ▲
「步长 40 字节」的表遍历（8 次小循环）  ⇒  永远走不到表尾指针
   ▲                                            ★ 下一刀
每轮两次「按名字查找」sub_82411478 → 返回 pool 页号（25/26/33/…）
```

**⇒ 宿主侧已被上游对照洗清（§116.1）⇒ 剩下的是客机数据/逻辑问题，
而且已经收窄到「一张表的尾指针」这一件事上。**
## 117. ★★★★★★★★ 新证据链：客机从未调用释放信号量（已结案）、表遍历卡点作废、全局临界区假设被证伪、FN-WATCH 是个测量盲区

---

### 117.1 客机从未调用释放信号量 —— 已结案

**上一轮的判据是错的。** 判据是「直接 grep 日志里的字符串 `ReleaseSemaphore`」，得到 14 / 14 / 31 次命中。
**那些命中一个都不是调用**，它们是**静态调用清单**：

```
sub_82474F98   entries=0         fnw55: calls __imp__NtReleaseSemaphore
```

这是 census 打印的「哪些客机函数引用了这个 import」的**静态列表**，不是运行时的调用记录。
把它读成「客机释放了 14 次」就是典型的 **「看到的字段 ≠ 判据读的字段」**。

**正确的运行时行**在 SDK 里（`src/system/xsemaphore.cpp:57`）：

```cpp
REXKRNL_DEBUG("[ReleaseSemaphore] handle={:08X} count={} ok={} prev={}", uint32_t(handle()),
              int32_t(release_count), int32_t(success ? 1 : 0), int32_t(previous_count));
```

所以目标串必须是 `[ReleaseSemaphore] handle=` —— 它**不可能**匹配上上面那条 census 清单。

**仪器是活的（阳性对照）**：同一个宏（`REXKRNL_DEBUG`）、同一 krnl 分类、同一条日志通道的另外两行每轮都在跳。

| 角色 | 判据串 | 14 轮（fnwH2-01..08、fnwM1-01..06）的读数 |
|---|---|---|
| **目标** | `[ReleaseSemaphore] handle=` | **0 次（每一轮都是 0）** |
| 对照 1 | `[XEvent::Set] handle=` | 每轮 **8 ~ 18** 次 |
| 对照 2 | `NtAlloc guest base_ptr=` | 每轮 **5 ~ 116** 次 |
| （假阳性来源） | `calls __imp__NtReleaseSemaphore` | 14 ~ 55 次（**静态清单**） |

工具：`eden-test/_scratch/cutDG-releasesem.py`。脚本自带阳性对照判定 —— 若两个对照也为 0，
结论只能写 INCONCLUSIVE，**不允许**写「从未调用」。

> 实测汇总（14 轮）：`total target hits over 14 run(s): 0` /
> `VERDICT: the guest never called ReleaseSemaphore in these runs (controls fired, so the channel is alive).`

**⇒ 结论（已坐实）：客机在 14 轮里一次都没有调用过 `NtReleaseSemaphore`。
因为对照在跳，所以这不是「仪器读不出来」，而是客机侧的事实：
⇒ 释放路径在客机侧是死代码，不是宿主吞掉了信号。**

**⇒ 下一步**：不再在「有没有调用 release」上花时间；
把力气转到「客机为什么没走到那条释放直线段」（§117.2 ~ §117.8）。

---

### 117.2 「卡在 40 字节步长表遍历」被推翻

**探针**（cutDG 修好之后）打在 `loc_82510AC8` —— 也就是 `sub_825109E8` 里走表循环的测试点。
该点位于函数入口之后 **0xE0 字节**处（`0x82510AC8 - 0x825109E8 = 0xE0`）。

**读数（16 轮）**：

| 轮次 | 探针格式 | 读数 |
|---|---|---|
| fnwN1-01..08（第一版探针） | `TBLWALK calls=0 neverEq=0 unaligned=0` | **8/8 轮 `calls=0`** |
| fnwO1-01..08（修好后的探针） | `TBLWALK enters=0 calls=0 neverEq=0 unaligned=0 deltaAligned=0 strideOk=0 strideBad=0 start=00000000 r20=00000000` | **8/8 轮 `enters=0 calls=0`** |

**⇒ `sub_825109E8` 根本没有走到走表循环的测试点。**

**⇒ 上一节 §116.2 的卡点「8 次小循环 = 步长 40 的表遍历、走不到表尾」作废。**
（注意 `neverEq=0 / unaligned=0 / deltaAligned=0 / strideOk=0 / strideBad=0` 全是 0，
**不是**「测出来对齐了」，而是**根本没测到任何一次迭代**。）

**同时说明**（ENTER-EXIT 真身计数）：

| 轮次 | `sub_824843E8` | `sub_825109E8` | `sub_82482E70` |
|---|---|---|---|
| fnwN1-01 / 02 / 04 / 06 | `ent=1 / ext=0` | `ent=1 / ext=0` | `ent=1 / ext=1` |
| fnwN1-08、fnwO1-06 / 07 / 08 | `ent=1 / ext=0` | `ent=0 / ext=0` | `ent=1 / ext=0` |
| fnwN1-03 / 05 / 07、fnwO1-01..05 | `ent=0 / ext=0` | `ent=0 / ext=0` | `ent=0 / ext=0` |

⇒ `sub_825109E8` 与 `sub_824843E8` 在 fnwN1-01/02/04/06 里都是 **`ent=1 / ext=0`（进入了，从不返回）**。

**⇒ 下一步（重要）**：§116.3 设计的「把 `r31` 与 `*(r20+36)` 一起打出来」这一刀已经没有意义了 ——
**表遍历不是卡点**。而且因为 `fh1_tblwalk_enter`（记起点）在 `lwz r31,32(r20)` 之后、
`goto loc_82510AC8` 之前，而 `enters=0`，
⇒ **连走表的起点都没取到**，卡点在这个函数更靠前的位置（见 §117.5）。

---

### 117.3 探针本身的两处缺陷（已修）

两处缺陷都是**读生成的代码**读出来的，不是猜的。

**缺陷一：探针插在 `// lwz r11,36(r20)` 之前**，所以读到的 `r11` 是上一次函数调用残留的垃圾值
（r11 在 PPC ABI 里是易失寄存器），不是尾指针。必须挪到 lwz 之后：

```
3483: loc_82510AC8:
3484:   // cutDE: the walk's offset vs the table's end pointer.
3485:   fh1_tblwalk_probe(base, ctx.r31.u32, ctx.r11.u32);   <-- HERE（错）
3486:   // lwz r11,36(r20)
3487:   ctx.r11.u64 = REX_LOAD_U32(ctx.r20.u32 + 36);         <-- 尾指针在这里才被载入
```

**缺陷二：对齐判据写成 `((end - cur) & 0x1F) != 0`**，那是 **mod 32**，
而走表步长是 **40**（`addi r31,r31,40` ⇒ `ctx.r31.s64 = ctx.r31.s64 + 40;`，recomp.175.cpp:3491），
必须改成 `% 40u`。在 mod-40 的格点上做 `& 0x1F`，每次迭代结果都在变，什么都判别不了。

**修复脚本**：`eden-test/_scratch/cutDG-fixwalk.py` + `cutDH-repair.py`。
cutDG 自己还有**两个编辑缺陷**（这是 cutDH 修掉的）：

* cutDG 用「文件里第一个出现该签名的位置」定位实现体 ⇒ 命中的是 `#if !FH1_CALL_CENSUS` 里的
  **census-off 桩函数**，于是它把真实现覆盖成了桩函数、而真实现原封不动
  （cutDG 自己的自检就是在这里 FAIL 的：「no mod-32 left in the tblwalk block」）；
* cutDG 用「签名之后第一个位于第 0 列的 `}`」当函数结尾 ⇒ 在函数体内撞上的是**嵌套 `if` 块的 `}`**。

结果是一个连编译都过不去的文件（桩函数和真实现都定义了 `fh1_tblwalk_probe`）。
cutDH 改成**大括号配对**定位，并靠 cutDE 的标记注释认出真实现（桩函数没有标记），
修复脚本自带自检断言。

**⇒ 下一步**：探针修好之前的所有 `unaligned` / `neverEq` 读数**一律作废**，
只有修好之后的 `enters=0 calls=0` 可以采信（§117.2）。

---

### 117.4 链接进 NRO 的 `core_threading_posix.o` 是 9/28 的旧预编译件，不是当前源码

| 文件 | 时间戳 |
|---|---|
| 预编译件 `E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\sdk-obj\core_threading_posix.o` | **2026-09-28 16:11:12** |
| 源码 `src/core/threading_posix.cpp` | **2026-10-03 13:09:35** |

该文件**既不在 `link-trace.sh` 的 REBUILD 名单里**（该文件里唯一的 `threading` 是
`kernel_xboxkrnl_threading.o` 与 `kernel_crt_threading.o`），
**也没有被 NOGPL 归档排除**（排除名单里是 `core_memory_posix.o` / `core_mman_switch.o` /
`core_filesystem_posix.o` / `core_mapped_memory_posix.o`，**没有** `core_threading_posix.o`）
⇒ **链接的确实是旧的。**

**⇒ 推论**：§116.1 的上游逐字节对照是**对着源码**做的，
二进制里跑的不完全是那份源码 ⇒ **§116.1 的前提需要修正。**

**复核**：`eden-test/_scratch/cutDJ-threading-obj.sh`（Docker 内用**同一套 flags** 重编当前源码）
+ `cutDP-final.py`（**地址归一化**的函数级精确比对）。

| 指标 | 读数 |
|---|---|
| 参与比对的函数 | **440** |
| 完全一致 | **421** |
| 真实差异 | **19** |
| 只在一侧出现 | 0 |

（`421 + 19 = 440`。草稿里写的「414 个完全一致」与 19 加不到 440，以工具输出为准。）

**等待 / 信号核心全部逐字节一致**（逐个用 `cutDP-final.py` 的 DETAIL 模式验过）：

`rex::thread::Wait`、`rex::thread::WaitMultiple`、`rex::thread::SignalAndWait`、
`PosixConditionBase::Wait`、`PosixConditionBase::WaitMultiple(std::vector<...>)`、
`PosixSemaphore::Release`、
`PosixCondition<Semaphore>::Signal` / `post_execution` / `signaled`、
`PosixCondition<Event>::Signal` / `post_execution` / `signaled`、
`PosixThread::Suspend` / `Resume`、
以及 `PosixCondition<Thread>::WaitStarted`、`Thread::GetCurrentThread`（这两个也一致）。

**⇒ §116.1「宿主没有吞 release、等待核心与上游一致」这个结论对二进制同样成立。**

**仍有 19 个真实差异**，实测清单：

| 归类 | 函数 |
|---|---|
| 互斥量 / 临界区原语 | `PosixMutant::Release`、`PosixCondition<Mutant>::Signal` |
| 线程生命周期 | `PosixCondition<Thread>::ThreadStartRoutine`、`PosixCondition<Thread>::Terminate`、`Thread::Create`、`Thread::Exit` |
| TLS | `AllocateTlsHandle` |
| 批量等待 | `PosixConditionBase::WaitMultiple(std::vector<...>)` |
| Timer | `PosixTimer::SetOnceAt`、`PosixCondition<Timer>::CompletionRoutine`、`PosixCondition<Timer>::native_handle` |
| 线程杂项 | `PosixThread::set_priority`、`PosixThread::priority`、`PosixThread::set_name` |
| spdlog 格式化器 | `T_formatter<scoped_padder>`、`mdc_formatter`、`source_filename_formatter`、`source_funcname_formatter`、`source_location_formatter`（5 个） |

**⇒ 其中 Mutant 路径与 TLS 路径从未与上游对照过** —— 这两块是新的怀疑面（见「下一刀」第 3 条）。

**方法论教训（必须记住）**：函数级比对**必须做地址归一化**。
直接 diff 反汇编会把「函数整体搬家」当成差异
（cutDK 报 36 个差异、cutDM / cutDN 报 26 / 25 个，cutDO 也还剩 1 个），
正确做法是把每个地址换算成「**所在函数的起始地址 + 偏移**」，
跨函数调用写成 `<被调函数>+0x偏移`。
**`cutDP-final.py` 是最终版。**

**⇒ 下一步**：先决定 `src/core/threading_posix.cpp` 的归属（见「下一刀」第 3 条），再重做 §116.1 的对照。

---

### 117.5 全局临界区假设被证伪（LOCKPROBE）

**探针**：`sub_825109E8` 头部 `REX_CHECK_GLOBAL_LOCK()` / `REX_ENTER_GLOBAL_LOCK()` 前后各一个 stage，
外加心跳线程对**同一把锁**做 `try_lock`。
那把锁是**进程级**的 `static std::recursive_mutex`
（`rex::thread::global_critical_region::mutex()` ⇒ `include/rex/thread/mutex.h:56`、
实现 `src/core/mutex.cpp:16` 的函数内 `static std::recursive_mutex global_mutex`）。

**结果（8 轮 fnwO1）**：

```
LOCKPROBE s1=0 s2=0 casok=0 casfail=0 word=00000000 r11=00000000 region_free=41 region_held=8
```

| 指标 | 8 轮读数 |
|---|---|
| `s1`（取锁前） | **0**（每轮都是 0） |
| `s2`（放锁后） | **0** |
| `casok` / `casfail` | **0 / 0** |
| `region_free`（心跳线程 try_lock 成功 ⇒ 锁是空的） | **15 ~ 52** |
| `region_held`（try_lock 失败 ⇒ 锁被别人占着） | **1 ~ 13** |

**⇒ 两个结论**：

1. **worker 从未走到那把锁之前**（`s1=0`）⇒ **不是卡在锁上**；
2. **那把锁大部分时间是空闲的**（free 远多于 held）⇒
   **「进程级全局临界区被永久持有」这个假设被证伪。**

**（口径说明，必须分清）**：LOCKPROBE 只存在于 fnwO1 这一版构建里（fnwN1 轮没有这个探针）。
而 fnwO1 的 8 轮里 `sub_825109E8` 的 ENTER-EXIT 读数全是 `ent=0 / ext=0`
—— 那一版里卡点已经移到 `sub_82482E70`（§117.6），`sub_825109E8` 根本没被进过。
所以这一轮的 `s1=0` 与「函数没跑」是**自洽的**，
它证明的是「**这把锁不是卡点**」，而不是「函数跑了但停在锁前面」。

**顺带把阻塞点收窄了一格**：`sub_825109E8` 里在取锁之前只有两次 `sub_824EB7A8` 调用
（`recomp.175.cpp:3363` 无条件、`3384` 条件分支），
而 `sub_824EB7A8` 内部会调 `sub_82C0F6C0`（`recomp.62.cpp:2296`），
`sub_82C0F6C0` 是**尾跳 `sub_8240AC00`** 的蹦床
（FN-WATCH 标注：`sub_8240AC00 entries=6140  cycle[0] lazy-init wrapper`）
⇒ **阻塞点在 `sub_824EB7A8` 之内。**

**静态审计**（`eden-test/_scratch/cutDR-lockaudit.py`）：

| 指标 | 读数 |
|---|---|
| 扫描的 recomp TU | **233** |
| 全局锁区间（`REX_ENTER_GLOBAL_LOCK()` … `REX_LEAVE_GLOBAL_LOCK()`） | **1062** |
| 区间内的宿主调用 | **0** |
| 其中「看起来能阻塞」的调用 | **0** |

⇒ **客机自己不在持锁时调出。**

**⇒ 下一步**：不再追「全局临界区被谁永久持有」。
下一刀是「那 5 个 parked 事件到底有没有被置位过」（见「下一刀」第 1 条）。

---

### 117.6 最内层的「进入未返回」帧

**新工具**：`eden-test/_scratch/cutDT-stuckstack.py` —— **复用已有的 ENTER-EXIT 探针，无需重编**。
它列出所有 `ent > 0 && ext < ent` 的被监视函数（进了但没返回 ⇒ 还在栈上）。

**读数**：

| 轮次 | 处于「进入未返回」的被监视函数 |
|---|---|
| fnwN1-01 / 02 / 04 / 06 | `sub_824843E8 ent=1 ext=0`、`sub_825109E8 ent=1 ext=0` |
| fnwN1-08、fnwO1-06 / 07 / 08 | `sub_824843E8 ent=1 ext=0`、**`sub_82482E70 ent=1 ext=0`** |
| fnwN1-03 / 05 / 07、fnwO1-01..05 | 没有任何被监视函数处于「进入未返回」 |

**⇒ 至少存在两条不同的卡点路径：`sub_825109E8` 和 `sub_82482E70`，两者都在 `sub_824843E8` 之下。**

**（口径说明）**：`fh1_ent` / `fh1_ext` 是**进程级**原子计数
（`fh1_switch_main_extdata.cpp:1306-1318` 的 `g_ent_count[tag]` / `g_ext_count[tag]`），
**不是每线程计数** ⇒ 「`ent>0 && ext<ent`」的严格含义是「**有一个**调用悬着」。
但结合 §117.7 —— 另外 4 个客机线程都 park 在**宿主**的等待里（不在客机函数里）——
⇒ **那个悬着的调用必然在 worker 线程上。**

**⇒ 下一步**：两条路径都要一路二分到真正阻塞的那个宿主调用（见「下一刀」第 2 条）。

---

### 117.7 运行时全景：5 个客机线程全部 park 在不可告警等待上

`fh1_trace.log` 的 `stall:` 行（来自 `switch_stall_report`）：每轮 4 行。
**fnwN1 的 03 / 05 / 07 轮是 0 行**（fnwO1 的 01..05 轮是 0 行）——
这正是「压根到不了 worker」的那几轮。

`WAITPROBE in` 行给出每个 parked 线程的句柄、类型、tid、lr、signalled_before（fnwO1-08）：

| tid | handle | type | guest | lr | signalled_before |
|---|---|---|---|---|---|
| 1 | **F80003C4** | **8 = Semaphore** | — | `0x82465EF8` | -1 |
| 2 | F8000370 | 2 = Event | — | `0x82465EF8` | 0 |
| 3 | F8000414 | 2 = Event | 83296940 | `0x82A7A148` / `0x82A7A8BC` | 0 |
| 4 | F8000428 | 2 = Event | 83296930 | `0x82A7A388` | 0 |
| 5 | F800041C | 2 = Event | **833165A0 = 作业队列的 drainer 事件** | `0x82A74744` | 0 |

（同一条 `WAIT in obj=...` 行上另带 `alertable` 字段：**五个全部 `alertable=0`**，
`timeout_ms=9223372036854775807`（真无限等待）。）
（类型编号来自 `include/rex/system/xobject.h:127` 的 `enum class Type`：`Event=2`、`Semaphore=8`。）

**⇒ 本地唯一默认开的等待路径行为改动（`switch_stall_report` 把无限等待拆成 3 秒 + 无限）**
（`src/system/xobject.cpp:681-698`）
因此**只是把一次无限等待变成「3 秒有界 + 无限」两段，总时长仍然无界，可终止性不变。**

**⇒ 环状等待的形状**：主线程等信号量 F80003C4，而该信号量应由 worker 在 `sub_8255AE10` 尾部释放
（`DEFINE_REX_FUNC(sub_8255AE10)` 在 `recomp.133.cpp:3593`；
FN-WATCH 标注：`sub_8255AE10 entries=1  fnw55 thread entry: its ONLY job is to release the semaphore`）；
worker 自己却 park 在一个事件上；那几个事件本应由别的线程置位。

**作业队列里还积着 2 个 job**：

```
RING-COUNT 83439954 = 2
SLOT[0] job=00000002 len=F8000378
SLOT[1] job=00000003 len=F80003E8
SPIN-FLAG 83439949 = 0   <== 0: producers may proceed
```

drainer（tid=5）却在等 drainer 事件 `0x833165A0`
⇒ **「入队 + KeSetEvent」这一侧出了问题**（队列里有活、drainer 却没被叫醒）。
（`SPIN-FLAG = 0` ⇒ 生产者还可以继续入队，不是被背压卡住。）

**⇒ 下一步**：直接去查那 5 个 parked 事件的 Set 计数（见「下一刀」第 1 条）。

---

### 117.8 FN-WATCH 的 `entries` 不是「这个函数跑没跑」的判据

**机制（已从源码坐实）**：

* census 的 `FH1_PC_SAMPLE(#name, base)` 打在 `DEFINE_REX_FUNC` 生成的**弱转发器**里
  （`pinyon_shift_pch.h:188`，转发器本体在 176-190 行），
  因此它只统计「**客机代码真实调用了**该函数」；
* 而 `fh1_ent` / `fh1_ext` 打在 `__imp__` 真身里
  （例如 `pinyon_shift_recomp.6.cpp:1230` 的 `fh1_ent(base, 13);`
  紧跟在 `DEFINE_REX_FUNC(sub_82482E70) {` 之后），
  **dispatch 重入也会被计数**。

⇒ **两个计数器量的根本不是同一件事。**

**实测（30 轮 fnwH2 / fnwM1 / fnwN1 / fnwO1）**：

| 读数 | `sub_8255AE10` | `sub_824843E8` |
|---|---|---|
| FN-WATCH `entries=0` 的轮数 | **12 / 30** | 12 / 30（**与左边始终相等**） |
| FN-WATCH `entries=1` 的轮数 | 18 / 30 | 18 / 30 |
| 那 12 轮里 ENTER-EXIT 的读数 | — | `ent=0 / ext=0`（**确实一次都没进**） |

**⇒ 在能同时读两个计数器的 22 轮里，两个计数器没有互相矛盾**：
FN-WATCH 说 0 的轮次，ENTER-EXIT 也说没进；FN-WATCH 说 1 的轮次，ENTER-EXIT 说 `ent=1 / ext=0`。
（这一条**修正**了草稿里「`sub_8255AE10 entries=0` 而 `sub_824843E8 ent=1/ext=0` 同时出现」的说法 ——
实测 30 轮里**没有**这样的轮次。）

**⇒ 但「盲区」这个结论依然成立，而且有更硬的证人**（fnwO1-08，被监视的 15 个函数）：

| 现象 | 读数 |
|---|---|
| **有 7 个被 ENTER-EXIT 监视的函数，FN-WATCH 表里根本没有这一行** | `sub_82482E70`（`ent=1/ext=0`）、`sub_825109E8`、`sub_82A7D730`（`ent=174/ext=174`）、`sub_8240D528`、`sub_82481228`、`sub_82510928`、`sub_82518390` |
| 有交集的函数上**两个计数器数值不同** | `sub_82470CB0` 25 vs 22；`sub_823E8428` 2820 vs 2817；`sub_82411478` 235 vs 232；`sub_823FD208` 4067 vs 4061 |
| 与作业队列相关的两个置位点 | `sub_82A74820 entries=0`（`job-queue producer: enqueue + KeSetEvent 0x833165A0`）、`sub_82A73840 entries=0`（`second KeSetEvent 0x833165A0 caller`） |

⇒ **一个被证明跑过的函数（`sub_82482E70` `ent=1/ext=0`）在 FN-WATCH 里连行都没有；
而两个计数器在有交集的函数上又对不上。**
⇒ **所有基于「FN-WATCH `entries=0` ⇒ 该函数没跑」的结论都不可靠，
必须用 ENTER-EXIT（真身）计数交叉验证。**

**（唯一调用点已确认）**：全工程搜索 `sub_824843E8(ctx, base)`，**只有一处** ——
`pinyon_shift_recomp.133.cpp:3646`，它在 `DEFINE_REX_FUNC(sub_8255AE10)`（同文件 3593 行）的体内。
⇒ **`sub_8255AE10` 确实在跑（worker 在跑），释放代码在它体内、但它不返回
⇒ 信号量永远不被释放**，与 §117.1 的「一次都没调用过 release」严丝合缝。

**⇒ 附带记录一条已知缺陷（「下一刀」第 3 条要用）**：
`FH1_PC_SAMPLE` 会设置 `thread_local g_cur_guest_fn`（`pinyon_shift_pch.h:229-233`），
而 `pinyon_shift_recomp.64.cpp:27213-27234` 的注释明确记录：
**宿主侧的 `thread_local` 缓冲在 worker（`sub_8255AE10`）线程上回来的是全 0**（主线程正常），
当时是靠改成宿主栈上的局部数组绕过的。
⇒ **worker 线程的 TLS 通道是有已知缺陷的**，
而 `src/core/threading_posix.cpp:1266` 正是
`thread_local PosixCondition<Thread>* current_thread_condition_ = nullptr;`。
这一条与 §117.4 里 `AllocateTlsHandle` / `Thread::Create` / `ThreadStartRoutine` 的真实差异需要一起查。

---

### 117.9 ★ 下一刀（按优先级）

**1. 查那 5 个 parked 事件到底有没有被置位过。**

`src/system/xevent.cpp` 里 `XEvent::Set` 已经有 `REXKRNL_DEBUG("[XEvent::Set] …")`（`xevent.cpp:115`），
但打印条件是 `n <= 8u || (n % 4096u) == 0u`（`xevent.cpp:114`）⇒ **只记录 1/512**。
所以**「日志里没有该句柄」不能作为「从未被置位」的证据**
（fnwO1-07 整轮只看到 F8000018 / 1C / 20 / 3B4 / 84 / 9C 这几个）。

需要：把置位记录改成**全量**（带事件的 guest 地址与置位线程），
或者把 `fh1_event_probe_note` 的观测表
（`src/system/xobject.cpp:1115` 起，记录 kSet / kReset / kPulse / kInit / kQuery）在心跳上 dump 出来。

**判据：每个 parked 事件的 Set 计数必须能读到，且要与 WAITPROBE 的 `signalled_before` 交叉比对。**
（`signalled_before` 已经在日志里了：tid=1 是 -1，其余是 0，fnwO1-07 的 tid=3 出现过 1。）

**2. 查 `sub_82482E70`（`recomp.6.cpp:1228`，tag 13）。**

它的**第一个调用**是 `sub_82479E88`（`recomp.6.cpp:1294`），之后才是 `sub_823F7808`、`sub_82D6AE08`。
`sub_82482E70` 与 `sub_825109E8` 是**两条并列的卡点路径**，
都要**一路二分到真正阻塞的那个宿主调用**（§117.5 已经把 `sub_825109E8` 那条收窄到 `sub_824EB7A8` 之内）。

**3. 查 worker 线程的 TLS 缺陷（§117.8 最后一条）。**

`thread_local` 在 SDK 创建的客机线程上返回全 0 ——
需要定位是 **newlib/devkitPro 的 TLS 对 `pthread_create` 出来的线程没配好**，
还是 **`src/core/threading_posix.cpp` 里 `current_thread_condition_` 的初始化路径有问题**。

**注意：链接的 9/28 预编译件与 10/3 源码在这条路径上不一致，必须先决定**
是「把 `src/core/threading_posix.cpp` 加进 REBUILD」
还是「按 9/28 的行为去改源码」。

**4. A/B 实验仍待做。**

* `switch_stall_report` 关掉跑一轮
  —— 这是本地唯一默认开的等待路径行为改动；**不过按 §117.7 的分析它不改变可终止性，优先级下调**。
* `src/system/xobject.cpp` 里 `XEvent::Set` **不回写客机可见的 dispatch header 的 `signal_state`**，
  而 360 上内核会保持该字最新 —— **这条差异要单独评估**。

---

### 117.10 本轮结账：哪些还站得住，哪些被推翻了

| # | 上一节（§116）的结论 | 本轮状态 |
|---|---|---|
| 1 | 主线程停在真无限等待 `F80003C4`（对象活着、从未被释放） | **仍站得住**，并补上了 5 个线程的全景（§117.7） |
| 2 | 宿主没有吞 release（上游逐字节一致） | **仍站得住** —— 且已升级成**对二进制**的逐字节对照（§117.4） |
| 3 | 释放代码是死代码 | **已坐实**（§117.1：14 轮 0 次调用，对照在跳） |
| 4 | 卡点是「步长 40 字节的表遍历」 | **被推翻**（§117.2：`enters=0 calls=0`，连起点都没取到） |
| 5 | 卡点唯一落在 `sub_825109E8` | **被推翻**（§117.6：至少两条路径，另一条是 `sub_82482E70`） |
| 6 | 进程级全局临界区被永久持有 | **被证伪**（§117.5：`region_free` 远多于 `region_held`） |
| 7 | FN-WATCH 的 `entries=0` 可以当「没跑」用 | **被推翻**（§117.8：7 个函数连行都没有，两个计数器数值还不同） |
| 8 | 探针读到的 `r11` / `unaligned` 判据可用 | **被推翻**（§117.3：探针在 lwz 之前 + mod 32 vs 步长 40） |

**⇒ 这一轮真正的收获不是「又缩小了一点」，而是「三个结论被推翻、一个测量盲区被揭穿」：
现在还站得住的只剩「客机没调用 release」+「客机在 worker 上卡住」这两条，
而下一刀已经收敛到可执行的三件事（事件置位计数 / 两条路径二分 / worker 的 TLS）。**
## 118. ★★★★★★★★ 客机死锁的完整因果链已闭合：作业队列的 drainer 永不被唤醒（生产者从未运行）

---

### 118.1 死锁全链（终版因果图）

```
主线程  永久阻塞在 NtWaitForSingleObjectEx(F80003C4)（真无限等待）
   ▲
   │  释放信号量的代码在 sub_8255AE10 尾部；sub_8255AE10 是全局唯一调用
   │  sub_824843E8 的地方（recomp.133.cpp:3646），而 sub_824843E8
   │  ent=1 / ext=0 —— 进入了，从不返回
   ▲
作业队列（回放缓冲区队列）从不排空
   ▲
drainer 线程 sub_82A746F8（tid=5，宿主 via=thread 启动）
   │  无限等 KeWaitForSingleObject(0x833165A0, NULL timeout)
   │  ⇒ 事件 0x833165A0 的宿主侧 sets=0（精确计数器，非抽样）
   ▲
唯一能给该事件置位的两个函数都从未运行：
   sub_82A74820（生产者：入队 + KeSetEvent）  ⇒ JOBQ entry=0（8/8 轮）
   sub_82A73840（置 busy=1 + KeSetEvent）      ⇒ 从未被派发
   ▲
客机整轮只调了 3 次 KeSetEvent，全部来自 sub_82A7A280（LR 0x82a7a368 /
0x82a7a128 / 0x82a7a3d4），置位的是 0x83296940 与 0x83296930
   ▲
NtReleaseSemaphore 全程 0 次（14 轮；同级别 DEBUG 阳性对照 8~116 次）
```

**⇒ 结论（已闭合）：死锁不是「宿主丢了信号」，而是「客机的生产者线程从未被创建/从未被派发」。
唯一能给 drainer 事件 `0x833165A0` 置位的两个函数（`sub_82A74820` / `sub_82A73840`）都没跑过，
所以 drainer 永远等在 `KeWaitForSingleObject(0x833165A0, NULL timeout)` 上，
作业队列永远不排空，`sub_824843E8` 永远不返回，主线程永远等不到那个信号量。**

**⇒ 下一步**：问题已经从「运行时哪里卡住」变成「**客机为什么没有启动生产者线程**」（§118.5 第 1 条）。

---

### 118.2 每一环的判据与数字

**1. `NtReleaseSemaphore` 从未被调用。**
目标串必须是 `[ReleaseSemaphore] handle=`（SDK `src/system/xsemaphore.cpp:57` 的 `REXKRNL_DEBUG`）。
先前 grep 裸串 `ReleaseSemaphore` 得到的 14/14/31 次命中全是**静态调用清单**
（`sub_82474F98   entries=0         fnw55: calls __imp__NtReleaseSemaphore`），不是真实调用 ——
这是「看到的字段 ≠ 判据读的字段」。
用 `eden-test/_scratch/cutDG-releasesem.py` 扫 14 轮：目标 **0 次**；
同宏同分类的阳性对照 `[XEvent::Set] handle=` 8~18 次/轮、`NtAlloc guest base_ptr=` 5~116 次/轮
⇒ 仪器是活的。

**2. drainer 事件从未被置位。**
`fh1_trace.log` 的 `WAITPROBE OBJ` 行给出每个句柄的精确计数。fnwO1-07：
`F800041C guest=833165A0 type=1 creates=1 sets=0 resets=0 pulses=0 queries=0 wait_enter=1 wait_ok=0 signalled=0`；
对照 `F8000414 guest=83296940 sets=2`、`F8000428 guest=83296930 sets=1`。
**没有 `WAITPROBE DUPADDR` 行** ⇒ 同一个 guest 地址不存在第二个宿主对象。

**3. `KeSetEvent` 逐次追踪。**
宿主本来就有 `ke_event_trace`（`src/kernel/xboxkrnl/xboxkrnl_threading.cpp`，
`origin=guest-import` / `origin=host-internal`）。整轮 238~536 次，
其中 **`origin=guest-import` 恰好 3 次**
（`guest=0x83296940 lr=0x82a7a368`、`guest=0x83296930 lr=0x82a7a128`、`guest=0x83296940 lr=0x82a7a3d4`）。
生产者的调用 LR 应当是 `0x82A748E4` —— **一次都没出现**。

**4. 生产者从未运行。**
新增 `JOBQ` 探针（`eden-test/_scratch/cutDV-jobq.py`），
在 `sub_82A74820`（recomp.72.cpp:18796）的四个分支各放一个计数器：
entry / busy!=0 走 STATUS_BUSY 放弃 / 快慢路径判定 / 置位前。
fnwP1 八轮读数**全部** `entry=0 busyGiveUp=0 decide=0 signal=0`。

⚠️ **探针自身的盲区也要写**：stage-1 打在 dispatch switch **之后**，
而 `sub_82A74820` 的四个 dispatch 目标（`loc_82A748A0/AC/D4/E4`）全在其后，
所以 `entry=0` 单独看只能证明「没从正常入口进」；
**结论成立是因为 stage 2/3/4 覆盖了入队与置位路径且同样为 0**。

**5. 宿主进入客机的全集。**
宿主本来就有的 `M2_PROBE guest.enter`（`src/system/function_dispatcher.cpp:102`）
给出一轮的全部宿主发起入口，**只有 6 次**：
`via=thread va=0x82a7d410`（×2）、`via=thread va=0x82a7a280`、
`via=thread va=0x82a746f8`（drainer）、`via=thread va=0x82a6fbc0`、
`via=dispatcher va=0x88050800`（xmedia facade）。
**生产者 `0x82a74820` 不在其中。**

**6. `ExCreateThread` 没有静默丢弃。**
`src/kernel/xboxkrnl/xboxkrnl_threading.cpp:172-177`，
失败会 `REXSYS_ERROR("Thread creation failed: {:08X}")` 并返回。
且 `ExCreateThread_entry` 用的是客机给的 `start_address.guest_address()` 原值（:169），
宿主不会自己挑地址。
⇒ **是客机自己从没要求启动那个线程。**

**7. 导入调用次数对不上。**
`fh1_imports.log` 的 `TOTAL` 行显示 `__imp__ExCreateThread` = **3**、`__imp__XamTaskSchedule` = **1**，
合计 4 次创建调用；而宿主启动了 **5 个**客机线程 ⇒ 差 1。

**8. 原版映像里的线程入口表。**
（`tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin`，大端，
guest_va − 0x82000000 = 文件偏移）：`0x8239D940` 起是 **(入口地址, 标志字) 对**的表，
其中 `0x8239D968 = 0x82A746F8`（drainer）、**`0x8239D970 = 0x82A74820`（生产者）** ——
两者是邻项，**生产者本来就是同一族的线程入口**。
表里 0x82A74820 共出现 11 次（含 0x832968B4..0x832968D8 连续 9 个槽位）。

**9. 按名字注册的机制。**
`0x820168B4` 处是**字符串** `"ReplayXVelBuffer"`
（附近还有 `"ReplayPosSpring"`、`"ReplayAngVelBuff"`、`"ReplayZVelBuffer"`、
`"ReplayYVelBuffer"`、`"ReplayXYZAxisBufferRadius"`）——
`recomp.20.cpp:4245-4253` 的注册代码调用 `sub_82C1A110(r4 = 0x820168B4, r5 = r31+92)`，
**按名字**登记处理器。

**10. 派发表地址（机械解码，不是手算）。**
生产者与 drainer 共用的派发表在 **0x832968C0**；
作业队列结构在 **0x83316590**（+4 自旋锁、+8 链表头、+16 事件 **0x833165A0**、
+32 busy 标志 **0x833165B0**）。

**11. 宿主的 IO 栈全是桩。**
`src/kernel/xboxkrnl/xboxkrnl_io.cpp:803-821` 的 `IoCreateDevice_entry`
只分配 0x24 暂存、在 `out+0x18` 写一个指向另 0x1000 暂存的指针就返回 SUCCESS（不创建任何设备）；
`IoCompleteRequest` / `IoAllocateIrp` / `IoCallDriver` /
`IoBuildSynchronousFsdRequest` / `IoBuildDeviceIoControlRequest` 全部是 `REX_EXPORT_STUB`。
而 drainer 的正常职责正是完成 IRP。

**12. 5 个客机线程全部 park 在不可告警等待上。**
`fh1_trace.log` 的 `WAIT in obj=… alertable=0` 与 `WAITPROBE in … timeout_ms=9223372036854775807`：
tid=1 → F80003C4（Semaphore type 8）、tid=2 → F8000370、
tid=3 → F8000414（guest 0x83296940）、tid=4 → F8000428（guest 0x83296930）、
tid=5 → F800041C（guest 0x833165A0 = drainer 事件）。
`stall:` 行每轮 4 条，**3/5/7 轮为 0 条**（那正是「压根到不了 worker」的轮次）。

**⇒ 下一步**：12 条判据串起来就是 §118.1 的因果图；
其中第 2/3/5 条是**独立于任何新增探针**的宿主侧既有仪器读数，最硬。

---

### 118.3 被推翻的结论（本轮又推翻了两条自己的）

**1. 「卡在 40 字节步长表遍历、走不到尾指针」（原 §116.2）——作废。**
走表循环的测试点 `loc_82510AC8` 在 8/8 轮读数 `TBLWALK calls=0`、`enters=0`
⇒ `sub_825109E8` 根本没走到那里，它卡在函数入口后 0xE0 字节内。

**2. 「进程级 `global_critical_region` 被永久持有」——证伪。**
`REX_ENTER_GLOBAL_LOCK()` 取的是 `rex::thread::global_critical_region::mutex()`，
一个**进程级 `static std::recursive_mutex`**。
新探针在 `sub_825109E8` 头部 CAS 重试环**前后**各放一个计数器，
心跳线程对同一把锁做 `try_lock`：
fnwO1 八轮读数 **`s1=0 s2=0 casok=0 casfail=0`**，
而 **`region_free` 15~52、`region_held` 1~13**
⇒ worker 从未走到那把锁之前，且那把锁大部分时间是空闲的。
静态审计（`eden-test/_scratch/cutDR-lockaudit.py`）：
233 个 recomp TU、**1062 个全局锁区间、区间内 0 次宿主调用** ⇒ 客机自己不在持锁时调出。

**3. `switch_stall_report` 不改变可终止性。**
它把一次无限等待拆成「3 秒有界 + 无限」两段（`src/system/xobject.cpp:681-698`），
总等待仍是无界的；`switch_poll_sleep_us` 默认 0
⇒ `AfterPollTimeout` 与上游的 `MaybeYield` 等价。A/B 实验优先级下调。

**⇒ 下一步**：不要再在「表遍历 / 全局锁 / stall_report」三条路上花时间，
它们都不是根因；根因在「生产者线程压根没被创建」（§118.5 第 1 条）。

---

### 118.4 方法论教训（本轮最有价值的沉淀）

**1. 探针必须打在「所有入口都经过」的位置。**
本轮的 JOBQ stage-1 打在 dispatch switch 之后，
而 `DEFINE_REX_FUNC` 生成的 dispatch 目标（函数体内各个 `bl` 的返回地址）全在 switch 之后
⇒ 从 dispatch 进来的调用会跳过探针。
**判据：探针要么放在函数体最开头（`REX_FUNC_PROLOGUE()` 之后、dispatch switch 之前，和 `fh1_ent` 一样），
要么覆盖每一条有意义的路径。**

**2. 地址必须机械解码，不能手算。**
recomp 里 `lis rX,N` 存的是**已解码字面量**，基址 = `literal & 0xFFFFFFFF`。
本轮手算两次出错（把 `lis r11,-31959` 当成 0x83410000，实际是 0x83290000
⇒ 派发表在 0x832968C0 而不是 0x834168C0；把 26000 当成 0x6580，实际是 0x6590）。
**教训：用脚本解码（`eden-test/_scratch/cutDX-addrs.py`），不要在脑子里做 16 位补码。**

**3. 「主机提供了哪些入口」是有现成仪器的。**
`M2_PROBE guest.enter`（`function_dispatcher.cpp:102`）给出宿主发起进入客机的**全集**，
比任何间接推理都可靠。**先取全集，再问「缺了谁」。**

**4. 原版映像是零成本的证据源。**
guest_va − 0x82000000 = 文件偏移，大端。
函数指针在映像里的位置（`eden-test/_scratch/cutDW-imageptr.py` / `cutDY-imagedump.py`）
能直接回答「这个回调注册过吗」。**比在 recomp 里搜字面量可靠得多。**

**5. 宿主侧已逐次记录的追踪要优先复用。**
`ke_event_trace`（KeSetEvent 逐次 + 调用者 LR）、
`fh1_wait_probe_dump`（`WAITPROBE OBJ` 带 sets/resets/wait_enter/wait_ok/signalled/hdr）、
`M2_PROBE guest.enter` —— 这三样本来就能回答大部分问题，之前没有用上。

**⇒ 下一步**：写新探针之前，先把上面三样既有仪器能回答的问题列成清单，
只有清单里剩下的空白才需要新增探针。

---

### 118.5 下一刀（明确、有序）

**1. 给 `ExCreateThread` 装逐次日志。**
已在做：`eden-test/_scratch/cutDZ-excreate.py` 改 `src/kernel/xboxkrnl/xboxkrnl_threading.cpp`，
`REXKRNL_WARN("[ExCreateThread] start={:#x} stack={:#x} flags={:#x} context={:#x} xapi={:#x}")`
+ 一行成功日志 + 失败日志带上 start 地址。
跑一轮后**把客机请求的 start 地址与映像里的线程入口表 0x8239D940 对账**：

* 客机请求过 `0x82A74820` 而宿主起了别的地址 ⇒ 宿主绑定错误；
* 客机压根没请求 ⇒ 客机遍历入口表时提前停了 ⇒ 去找那个遍历循环，
  看它为什么在 drainer 之后停下（drainer 是 0x8239D968，生产者是紧邻的 0x8239D970）。

**2. 解开 `4 次创建调用 vs 5 个线程` 的差。**
找出第 5 个线程入口的来源（`0x82a7d410` 出现了两次）。

**3. 评估宿主 IO 栈全桩的影响。**
drainer 的正常职责是完成 IRP（`IoCompleteRequest` 是 `REX_EXPORT_STUB`），
`IoCreateDevice` 只返回一块暂存。
**如果客机的作业队列本来就是宿主该驱动的 IO 请求队列，那么「宿主没有驱动它」就是根因**；
需要确认这个作业队列与宿主 IO 的关系（客机侧按名字注册的 "Replay*Buffer" 处理器 vs 宿主的 IO 桩）。

**4. 次要卡点帧。**
`sub_82482E70`（recomp.6.cpp:1228，第二个最内层「进入未返回」帧）
与 `sub_82CBB520` 的 `loc_82CBB540` 循环（recomp.37.cpp:27868）。

**5. A/B 实验（优先级下调）。**
`switch_stall_report` 关掉跑一轮。

**⇒ 下一步**：第 1 条是主线（决定是「宿主绑定错了」还是「客机没请求」）；
第 2、3 条是并行可做的支线；第 4、5 条等主线出结论再回来。
## 119. 截断事故收尾、四个仪器缺陷，和「死锁」这个命题本身的重定义

本节记录 2026-10-22 晚间的一轮工作。开头是上一轮遗留的截断事故的收尾；中间是四个
**仪器缺陷**——它们的共同后果是：**我们用一把只覆盖每轮前 15 秒的尺子，去量了 90 秒的
运行**；结尾是因此被推翻的一个核心命题，以及重新定义后的问题。

---

### 119.0 摘要（先看结论）

| # | 事项 | 状态 |
|---|---|---|
| 1 | `cutEN` 截断事故的精确损失 | **已量化并修复**：全树 296 个 TU，只丢了 2 个探针调用点 + 1 个缺失的声明 |
| 2 | 仪器缺陷①：`WatchEmit` 自己只有 512 字节缓冲 | **已修**（8192） |
| 3 | 仪器缺陷②：每拍全量转储各环 ⇒ heartbeat 追不上 | **已修**（全部封顶） |
| 4 | 仪器缺陷③：`fh1_mark` 没有线程归属 | **已修**（`t<N>=<count>@<tid>`） |
| 5 | 仪器缺陷④：两个 TU 共用 mark tag 0..7 | **已修**（recomp.72 迁到 48..55） |
| 6 | 「客机死锁」这个命题 | **被推翻**：客机不是死锁，是**无限重试循环** |
| 7 | §118 的「drainer 等 0x833165A0 / 生产者从未运行」 | **部分推翻**：那是从 15 秒窗口里读出来的 |
| 8 | 客机 worker 的真实位置 | **已定位到函数级**：`sub_825109E8`（`ent=1 ext=0`，tid 对上 worker） |

---

### 119.1 截断事故的精确损失（全树探针清单对照）

上一轮 `cutEN-bisect.py` 因为「写回只写函数窗口、漏掉 `start` 之前的行」把
`pinyon_shift_recomp.6.cpp` 截断成 26,532 B。codegen 重新生成后用
`cutEO-restore.py` 还原了其余文件，但**没有人证明**究竟丢了什么。

`cutES-probeinv.cpython-311.py` 做了这件事：对 `.local/pinyon-shift/.local/generated`
下 **296 个** 客机 TU 与 `eden-test/_scratch/default-backup-20261022/` 的备份做
**逐 TU、逐探针调用点的对照**（备份目录的 `default/` 是平铺在根下的，所以键要先对齐，
否则会比出 34 处假差异——这是我第一次跑时犯的错）。

对照结果：

```
=== PER-TU PROBE COUNT DIFF (backup vs live) ===
  default/pinyon_shift_recomp.6.cpp fh1_ent(   backup= 1 live= 0  delta=-1
        LOST x1 in fn=sub_82482E70  :: fh1_ent(base, 13);
  default/pinyon_shift_recomp.6.cpp fh1_ext(   backup= 1 live= 0  delta=-1
        LOST x1 in fn=sub_82482E70  :: fh1_ext(base, 13);
TOTAL probe-call-site delta across tree: 2
```

**全树只丢了 2 个探针调用点**，都在 `sub_82482E70` 里（`ent(13)` / `ext(13)`），
外加 `pinyon_shift_funcs.6.h` 少了 `fh1_mark` 的声明（`funcs.72.h` / `funcs.175.h`
有，因为那两个 TU 早先打过标记）。其余 295 个 TU 的探针逐点一致。

`cutET-fix6.cpython-311.py` 修了这三处，**整份写回**（事故的根因就是写回只写了窗口），
并自带校验：锚点唯一、幂等、`fh1_mark` 计数 38、文件行数 > 40000、首行 include 正确、
末行是 `}`。

> **判据**：*恢复不是「看起来对」，而是「与一份已知状态的清单逐点相等」。*
> 事故之后「备份」本身也可能已经被截断过（本次的备份里 `recomp.6.cpp` 就是那个
> 26 KB 的坏文件），所以备份不能当参照物——**参照物必须是「有清单可点的重新生成物」**。

---

### 119.2 仪器缺陷①：`WatchEmit` 自己只有 512 字节

`fh1_switch_main_extdata.cpp:364` 的 `WatchEmit()` 内部有一个 `char buf[512]`：

```cpp
  char buf[512];
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  if (n > 0) {
    if (n > static_cast<int>(sizeof(buf))) { n = static_cast<int>(sizeof(buf)); }
    (void)!write(fd, buf, static_cast<size_t>(n));
  }
```

超长时它**截断**，而且**把 NUL 写进文件、同时丢掉换行符**。后果有两层：

1. 报告被从中间切断（看起来「报告到 504 字节就没了」）；
2. **下一条报告被接在同一条「行」里**，前面还夹着一个 NUL。

证据（`fnwY1-01` 的 census 日志原始字节）：

```
--- part 184  len=516  NULs=1 ---
  b' ... sub_8257C220 ent=0 ext=0  sub_8\x00MARK'
```

`MARK` 就在那里——它**不是没打印，是被 NUL 粘在了上一行的尾巴上**。
同理，「ENTER-EXIT census 在第 12 拍之后就没了」也是假的：它一直在打，
只是打完之后那一行不再以 `ENTER-EXIT` 开头，所以按前缀找「最后一条」的读法找不到它。

> **这一条直接推翻了本项目里至少三次「仪器自己死了」的结论。**
> 判据：*一个「记录消失了」的现象，先去查记录是不是被**拼接**了。*
> 打印通道要有**「我截断了」的自述**，否则「看起来完整的报告」和「被切断的报告」
> 在下游读法里长得一模一样。

修法：`buf[512]` → `buf[8192]`，并且截断时先写一行
`*** REPORT TRUNCATED AT 8191 B -- THE REST IS MISSING ***`。

---

### 119.3 仪器缺陷②：每拍全量转储 ⇒ census 只覆盖了前 15 秒

这一条最严重，因为它不是「读不出来」，而是**读出来的是错的**。

heartbeat 在 `fh1_switch_main_extdata.cpp:7497` 调用 `fh1_watch_report(...)`，
每拍把各个环里**新增的记录全部写进 SD 卡**：

* `POOLSTORE` 环：**完全无上限**（`for (i = sfrom; i < sn; ++i)`）；
* `POOLWATCH`/`POOLWX` 环：每拍上限 16384；
* `FREEPOP` 环：每拍上限 4096；
* `PC-SAMPLE` 环：整环 1024 条。

客机每拍产生数千条池记录，于是**一拍要写约 1 MB 到 SD 卡**。拍间隔从 30 ms 一路
拉长到几百 ms，到第 15 拍就再也追不上了。

证据（`fnwY1-01`）：

```
trace log: alive 1 s … alive 15 s        <- heartbeat 只跑到第 15 拍
census log 的 FN-WATCH 时间轴: 0.476 s → 1.587 s   <- census 只覆盖了 1.1 秒
census log 共 157,092 行，最后 30 行全是 POOLWATCH/POOLWX，seq=60086…60115
```

也就是说：**每一轮 90 秒的运行里，有 75 秒是完全没有 census 的**。
§117 / §118 的全部结论都建立在这个 15 秒窗口上。

> **判据**：*仪器的时间轴必须覆盖被测对象的整个生命周期。*
> 一份只覆盖前 1/6 时间的 census，不能用来断言「后半程发生了什么」。
> **「最后一次读到 X」和「全程都是 X」是两件事**，而这一节之前我们一直当同一件事用。

修法（全部封顶，计数类字段本来是累计的，不受影响）：
`POOLSTORE` 512/拍并带 carry-over、`POOLWATCH` 16384→512、`FREEPOP` 4096→256、
`PC-SAMPLE` 只打尾部 64 条并说明省略了多少。

---

### 119.4 仪器缺陷③：`fh1_mark` 没有线程归属

原来的 `fh1_mark(base, tag)` 只是一个进程级计数器，于是
「最高那个 tag」**分不清是 worker 打的还是主线程打的**。
现在 MARK 行输出 `t<N>=<count>@<tid>`，`g_mark_tid[tag]` 记下最后一次触发它的线程。

这一条立刻见效：`fnwY1-01` 里 `t10…t34` 全部是 `@2B09A080`，即 worker。

### 119.5 仪器缺陷④：两个 TU 共用 mark tag 0..7

`recomp.175`（`sub_825109E8`）用 tag 0..9，`recomp.72`（`sub_824843E8`）用 tag 0..7，
两者写进**同一个** `g_mark_count[]`，读数是两者之和，无法区分。
已把 `recomp.72` 的 8 个标记整体迁到 **48..55**，`recomp.175` 的 0..9 因此独占。

---

### 119.6 「死锁」这个命题本身被推翻

把 census 修好、并且改用**整轮 trace log**（它覆盖全部 90 秒）之后，整轮运行的计数是：

```
NtCreateSemaphore            1075
KeSetEvent                    545
NtReleaseSemaphore              0      <- 客机从不释放信号量，这条仍然成立
NtWaitForSingleObject           2
Stub XFileSectorInformation    264
Stub XFileFsDeviceInformation    3
```

**客机在整轮里一直活着、一直干活**：建信号量、分配内存、置事件、开文件、查文件信息、
关文件……一直到第 90 秒被我们杀掉。它不是「卡住不动」，而是**在无限重试**。

一轮迭代的完整形状（trace log 原样）：

```
NtCreateSemaphore: MADE handle=0xf80008d4          <- 建 3 个信号量
Added handle:F80008D8 for XObjectE
AR grant base=3026A000 ... / MMAN place-INSIDE     <- 分配 4 页内存
NtCreateSemaphore: MADE handle=0xf80008d8
Stub XFileSectorInformation!                       <- 查文件扇区信息
Removed handle:F80008DC for XFileE                  <- 关文件
KeSetEvent: origin=host-internal hostptr=0x8348683c increment=1 wait=0 lr=0x82c70e08
... 重复 264 次
```

> **判据**：*「死锁」是一个关于「不动」的断言，而「不动」必须先被证明。*
> 本项目里正确的问法是「**它的计数器还在不在涨**」。
> `t6` 在最后一拍从 128 涨到 229（+101），`matchcalls` 同步 128→229：
> **worker 在以 388 iter/s 的速度推进一个 427 次的查找循环**——它在慢，不在死。

---

### 119.7 worker 到底在哪：`sub_825109E8`

修好缓冲区之后，`fnwY1-01` 最后一条完整 ENTER-EXIT（20 个 tag 全在）：

```
sub_82470CB0   ent=192  ext=192   ok
sub_82CC1A00   ent=128  ext=128   ok
sub_823E8428   ent=2971 ext=2971  ok
sub_824843E8   ent=1    ext=0     <<< NOT RETURNED  tid=2B09A080 depth=1
sub_82CC1210   ent=128  ext=128   ok
sub_82411478   ent=11792 ext=11792 ok
sub_823FD208   ent=7235 ext=7235  ok
sub_82A7D730   ent=11118 ext=11118 ok
sub_8240D528   ent=864  ext=864   ok
sub_82481228   ent=1    ext=1     ok
sub_82510928   ent=2    ext=2     ok
sub_82518390   ent=1    ext=1     ok
sub_82482E70   ent=1    ext=1     ok        <- 本轮它返回了
sub_825109E8   ent=1    ext=0     <<< NOT RETURNED  tid=2B09A080 depth=1
```

**同一个 tid（worker）同时卡在 `sub_824843E8`（外层）和 `sub_825109E8`（内层）**，
而 `sub_82482E70` 这一轮是 **ent=1 ext=1，返回了**。

`sub_825109E8`（`recomp.175.cpp:3253`）正是项目里早就写好注释的那个函数：
**427 次迭代的查找循环，只有当查找助手 `sub_824E8968` 返回 -1（找不到）时才结束**。
它的内部标记（本轮独占）读数：

```
t6=128 → 229（+101）   t8=128 → 229   t9=127 → 228   matchcalls 128 → 229
```

⇒ **它在这个循环里稳步前进**，速率 388 iter/s，剩 198 次 ≈ 0.5 秒。

---

### 119.8 顺带被推翻的两个「结论」

**(a)「最高 tag 就是卡点」这个推断方法本身不成立。**
`fnwY1-01` 里 MARK 的最高 tag 是 34，而 `sub_82482E70` 的 35..47 看起来「没触发」。
但那条 MARK 行**是被 512 字节上限截断的**——原始字节停在 `t34=1@2B09A0`，
正好断在半个 tid 上，35 之后的内容根本没写出来。
而且 `sub_82482E70` 里**有条件分支会跳过标记**（例如 1770 行的
`if (ctx.cr0.eq) goto loc_824831B4;` 跳过 mark 15/16/17）。
⇒ 「最高 tag = 卡住的那次调用」需要**同时**满足：标记不跳、且后面确实没走到。
这两条以前都没验证。

**(b) `sub_82CBB520` 的 `loc_82CBB540` 循环不是缺陷**——读代码后确认它是
**临界区自检**：进临界区 → 写 `0x0000FFFF` 图案 → 出临界区，重复 6 次
（`r29=6`）。§118 把它列为「次要卡点帧」是误判。

**(c) `sub_82CC3458` 的循环是有界的**：`r29=127`，最多 128 次——
这与 census 里 `sub_82CC1A00 ent=128 ext=128` 完全吻合，说明那一轮它**跑完了**。

**(d) `XFileSectorInformation` 不是「返回零」**：`xboxkrnl_io_info.cpp:143` 里
它返回的是**文件路径的哈希**（`fname_hash ^ (fname_hash >> 32)`），是本项目自己的
gibbed hack，不是空实现。所以「文件扇区信息是桩 ⇒ 客机重试」这条链**不成立**，
重试的真正触发条件还在客机侧。

---

### 119.9 修正后的死锁链（按证据强度重排）

| 断言 | 证据 | 强度 |
|---|---|---|
| 客机整轮**从不**调用 `NtReleaseSemaphore` | trace log 整轮 0 次（阳性对照：同族 `KeSetEvent` 545 次） | **已坐实（整轮）** |
| 客机主线程因此永久等一个信号量 | `NtWaitForSingleObject` 整轮仅 2 次 | **已坐实** |
| 客机不是死锁，而是无限重试循环 | 整轮 1075 次建信号量 / 545 次置事件 / 持续分配 | **已坐实** |
| worker 在 `sub_825109E8` 的 427 次查找循环里 | `ent=1 ext=0` + tid + 标记与计数同步增长 | **已坐实（单轮）** |
| §118 的「drainer 等 0x833165A0 / 生产者从未运行」 | 只在 15 秒窗口里读到过 | **待复核**（窗口已修，可重测） |

---

### 119.10 工具清单（本节新增）

`eden-test/_scratch/` 下：

| 脚本 | 用途 |
|---|---|
| `cutES-probeinv.cpython-311.py` | 全树探针清单对照（备份 vs live），定位事故损失 |
| `cutET-fix6.cpython-311.py` | 修复 recomp.6 的 ent/ext + 缺失声明（整份写回 + 自检） |
| `cutEP/cutEQ/cutER/cutFR-skip` | recomp.6 版本比对、探针落点核对、控制流跳标记核对 |
| `cutFN-glued.cpython-311.py` | **按 `\n` 和 `\0` 双向切分**读取被粘连的 census 记录 |
| `cutFQ-growth.cpython-311.py` | 判「卡死 vs 慢」：计数器在拍之间还涨不涨 |
| `cutFR-timeline.cpython-311.py` | 从 FN-WATCH 头取时间轴，算迭代速率与预计剩余 |
| `cutFS-trace.cpython-311.py` | 整轮 trace log 的前缀直方图与关键事件计数 |
| `cutFT-loop.cpython-311.py` | 重试循环的形状 + `lr=` 反查客机函数 |
| `cutFP-capdumps.cpython-311.py` | 给所有环的每拍转储封顶 |
| `cutFO-instr3.cpython-311.py` | `WatchEmit` 扩容 + recomp.72 的 tag 迁移 |

> **本节最该记住的一条**：*「仪器停了」和「仪器读数不见了」是两种完全不同的事，
> 而这一节里它们长得一模一样。* 先证明输出通道无损，再谈被测对象的行为。
## 120. 死锁链的最终定位：worker 无限等待 F80003C4，以及客机那个 28 行的文件重试循环

本节接着 §119。§119 把仪器修好之后，**census 第一次覆盖了整轮运行**（3 轮 × 200 秒，
每轮 72/78/73 拍，之前的 15 拍只是开胃菜），于是「死锁链」第一次可以用**全程**数据重写。

---

### 120.1 唯一「未返回」的帧

`fnwZ1-01/02/03`（各 200 秒）最后一条完整 ENTER-EXIT（20 个 tag 全在）：

```
sub_82470CB0   ent=208    ext=208    ok
sub_82CC1A00   ent=128    ext=128    ok        <- 那个有界循环跑完了
sub_823E8428   ent=2971   ext=2971   ok
sub_824843E8   ent=1      ext=0      <<< NOT RETURNED  tid=2A89A400 depth=1
sub_82CC1210   ent=128    ext=128    ok
sub_82411478   ent=30112  ext=30112  ok
sub_823FD208   ent=12382  ext=12382  ok
sub_82A7D730   ent=17671  ent=17671  ok
sub_8240D528   ent=1640   ext=1640   ok
sub_82481228   ent=1      ext=1      ok
sub_82510928   ent=2      ext=2      ok
sub_82518390   ent=1      ext=1      ok
sub_82482E70   ent=1      ext=1      ok        <- 它返回了
sub_825109E8   ent=1      ext=1      ok        <- 它也返回了
sub_82482928   ent=1      ext=1      ok
sub_82CC3458   ent=1      ext=1      ok
sub_82A6D870   ent=141    ext=141    ok
sub_82479E28   ent=15     ext=15     ok
sub_8257C220   ent=1      ext=1      ok
sub_82CBEDE0   ent=2      ext=2      ok
```

**20 个被监视函数里只有一个 `ent>ext`：`sub_824843E8`（recomp.72.cpp:1146-7503）。**
它在 worker 线程 `2A89A400` 上，depth=1。

> 这直接推翻了 §118.13 的读法。那一版说「worker 卡在 `sub_824843E8` → `sub_82482E70`」，
> 而全程数据显示 `sub_82482E70` **返回了**（ent=1 ext=1）。当时之所以看到
> `sub_82482E70 ent=1 ext=0`，是因为 census 只覆盖了前 15 秒。

**标记读数（3/3 轮逐字一致，全部由同一个 worker 线程打出）：**

| TU / 函数 | 标记 | 读数 |
|---|---|---|
| recomp.175 / `sub_825109E8` | t0 t2 t3 t5 | 各 1 |
| | t4 t6 t8 t9 | 各 **524**（循环体，427 次上限还没到） |
| recomp.6 / `sub_82482E70` | t10…t47 | **全部各 1**（38 个全过） |
| recomp.72 / `sub_824843E8` | t48 t49 t50 t52 t53 t55 | 各 1 |
| | **t51 t54** | **从未触发**（被分支跳过） |

⇒ `sub_82482E70`、`sub_825109E8`、`sub_8257C220`、`sub_82CC3458` **全部走完了**。
worker 的停点在 `sub_824843E8` 内部，**t55 之后**。

---

### 120.2 PC 环冻结 ⇒ worker 真的停住了

因为每拍的 PC 转储已经封顶到尾部 64 条，最后两拍可以直接对比：

```
fnwZ1-01  block@203162 与 block@205862 逐字相同
fnwZ1-02  block@219138 与 block@221579 逐字相同
fnwZ1-03  block@201521 与 block@204221 逐字相同
```

三轮的**最后一条**都是同一个函数：

```
... sub_82A72E08 → sub_823E91C0 → sub_82465EB8 → sub_82465EC0 → __savegprlr_28 → sub_82A7C200
```

> **注意一个陷阱**：worker 的 PC 环冻结**只能证明它没有再进入新的客机函数**，
> 不能直接证明它「卡在」最后那个函数里——如果循环体只调宿主导入，环同样会冻结。
> 下面两步就是排除这个歧义。

**`sub_82A7C200`（recomp.91.cpp:19152）是个不可能阻塞的叶子函数**：

```cpp
DEFINE_REX_FUNC(sub_82A7C200) {
  REX_FUNC_PROLOGUE();
  if (r4 == -1) { r3 = 0; return; }        // 「无超时」⇒ 返回空指针
  r11 = (uint32)r4 * -10000;                 // 毫秒 → 100ns（负数 = 相对超时）
  store_u64(r11, r3);
  return;
}
```

没有调用、没有回边 ⇒ **它一定返回了**。

**它的调用者 `sub_82465EC0`（recomp.24.cpp:823）才是真正的地方**：

```cpp
DEFINE_REX_FUNC(sub_82465EC0) {        // r3 = 句柄，r5 = 模式
  r31 = r3;  r28 = r5;
  r3 = &local;
  sub_82A7C200(&local, r4);            // 算超时；r4 == -1 ⇒ 超时指针为空
  r30 = r3;  r29 = r28 & 0xFF;
loc_82465EE4:                           // ← 重试循环
  __imp__NtWaitForSingleObjectEx(r3=r31, r4=1, r5=r29, r6=r30);
  if (r3 < 0)       { sub_82A72E08(); r3 = -1; return; }   // 出错
  if (r28 == 0)     return;                               // 模式 0：直接返回
  if (r3 == 257)    goto loc_82465EE4;                     // STATUS_TIMEOUT → 重试
  return;
}
```

**这是 Xbox 360 上标准的「带超时等待，超时就重试」写法。**

---

### 120.3 宿主把客机的超时读成了「无限等待」

trace log 里同时有 import 侧的记录和 wait 侧的探针，两边对上了：

```
NtWaitForSingleObjectEx: handle=0xf80003c4 type=8 name='' alertable=0 timeout=0
NTWAIT ENTER seq=696252897 handle=0xf80003c4 ctx=yes lr=0x82465ef8
NTWAIT PRE-WAIT seq=696252897 handle=0xf80003c4 type=8 raw_timeout=0 -> ms=-1
```

* `lr=0x82465ef8` **正是** `sub_82465EC0:872` 那次 `NtWaitForSingleObjectEx` 的返回地址
  ⇒ **两行确实说的是同一次调用**（不是「看起来像」）。
* `type=8` 是信号量；`0xF80003C4` 正是 §118 里主线程等的那个信号量。
* `ms=-1` 的来源（`xboxkrnl_threading.cpp:1211`）：

```cpp
timeout_ptr ? static_cast<long long>(timeout < 0 ? (-timeout / 10000) : 0) : -1LL
```

  `ms=-1` ⇒ **`timeout_ptr` 是空指针**。而客机在 `r4 == -1` 时正是让
  `sub_82A7C200` 返回空指针的（见上），**所以客机要的就是「无限等待」**。
* 宿主侧 `xobject.cpp:557`：`timeout_ms = opt_timeout ? ... : milliseconds::max()`，
  空指针 = 无限。**行为一致，没有语义偏差。**

**⇒ 结论：worker 是在一个信号量上「按客机要求无限等待」，而那个信号量整轮
`NtReleaseSemaphore` 一次都没有被释放。**

---

### 120.4 客机那个 28 行周期的重试循环（全程数据）

trace log 整轮（200 秒）：

```
NtCreateSemaphore            1075
KeSetEvent                    545      (其中 545 是 origin=host-internal)
NtReleaseSemaphore              0
NtWaitForSingleObject / KeWaitForSingleObject   2 / 3
Stub XFileSectorInformation    264
Stub XFileFsDeviceInformation    3
```

一轮迭代（原样）：

```
NtCreateSemaphore: MADE handle=0xf80008d4
Added handle:F80008D8 for XObjectE
AR grant base=3026A000 ...  /  MMAN place-INSIDE addr=0x13026a000     ← 4 页内存
NtCreateSemaphore: MADE handle=0xf80008d8
NtCreateSemaphore: MADE handle=0xf80008dc
Stub XFileSectorInformation!                       ← NtQueryInformationFile(class 26)
Removed handle:F80008dc for XFileE                 ← 关文件
KeSetEvent: origin=host-internal hostptr=0x8348683c increment=1 wait=0 lr=0x82c70e08
```

两次桩之间**恰好 28 行**（263 个间隔里 211 个是 28）⇒ 一个紧凑的固定周期。

> **一处必须纠正的读法**（来自子 Agent 的交叉核对）：这个循环里的
> `KeSetEvent ... origin=host-internal` **不是客机在置位事件**。
> `origin=host-internal` 意味着这是**宿主自己的临界区派发头**在释放
> （`xboxkrnl_threading.cpp:634-652`）；整轮 545 次里只有 **3 次**是客机导入。
> 把它读成「客机在喂队列」是错的。

---

### 120.5 `XFileSectorInformation` 到底是什么（子 Agent 纠正）

`xboxkrnl_io_info.cpp:143`：

```cpp
case XFileSectorInformation: {
  REXKRNL_DEBUG("Stub XFileSectorInformation!");
  auto info = info_ptr.as<uint32_t*>();
  size_t fname_hash = rex::memory::hash_combine(82589933LL, file->path());
  *info = static_cast<uint32_t>(fname_hash ^ (fname_hash >> 32));
  out_length = sizeof(uint32_t);
  break;
}
```

* 它**不是**「扇区读取」——Xbox 360 的文件 API 里根本没有「读扇区」这个原语，
  文件内容只走 `NtReadFile`。`XFileSectorInformation` 是一次 **4 字节元数据查询**：
  `FILE_SECTOR_INFORMATION { ULONG SectorNumber; }`，即该文件首个数据簇的卷 LBA。
* 它**也不是**返回零——它返回**文件路径的哈希**（本项目自己的 gibbed hack）。
  所以「客机读不到数据 ⇒ 重试」这条链**不成立**。
* 关键未知：**发起 class-26 查询的代码不在已重编译的客机里**。
  全部 949 个生成文件里 `__imp__NtQueryInformationFile` 只有 6 个调用点，
  用的 class 是 34/34/14/17/34/14，**没有 26**；xmedia facade 自己注册了一个
  `NtQueryInformationFile` thunk（`generated/xmedia/pinyon_shift_init.cpp:22317`）
  但找不到调用者。⇒ 调用者在 facade 的原始 PPC blob 里，或在某个未重编译的客机函数里。

---

### 120.6 宿主侧真实存在的三个缺口（子 Agent 的全树审计）

| 缺口 | 位置 | 事实 |
|---|---|---|
| **没有 `\Device\Image` 设备** | `runtime.cpp:406+` 的 `SetupVfs` | 客机要它，`X_STATUS_NO_SUCH_FILE` |
| **`DiscImageDevice` / `StfsContainerDevice` 编了但从未挂载** | `src/filesystem/devices/` | 类都在，`CMakeLists` 里也在，`SetupVfs` 不注册 |
| **`StfsCreateDevice` / `StfsControlDevice` / `IoDismountVolume*` / `IoSynchronousDeviceIoControlRequest` 全是返回 SUCCESS 的空桩** | `xboxkrnl_io.cpp:823-851` | 客机以为卷挂上了，其实什么都没发生 |
| 客机自己注册了 `\??\cache:` → `\Device\cache1`，而 **`\Device\cache1` 没有设备** | trace log 3105 / 2693 | `VFS: '\Device' -> [no device]` |
| `NtSetInformationFile` 的 default 分支 **返回 SUCCESS 但什么都不做** | `io_info.cpp:341-345` | 静默成功的危险区 |

**⇒ 合起来是一条完整的「卷挂载失败 ⇒ 客机不停重试 ⇒ 启动流程卡住 ⇒
信号量 F80003C4 永远不被释放 ⇒ 所有等它的线程全部无限等待」的链。**

---

### 120.7 本节确立 / 推翻的清单

| 断言 | 状态 | 依据 |
|---|---|---|
| 客机整轮从不释放信号量 | **已坐实（全程）** | trace log 200 秒 0 次 `NtReleaseSemaphore`（阳性对照：同族 `KeSetEvent` 545 次） |
| worker 无限等待信号量 `0xF80003C4` | **已坐实** | `NTWAIT PRE-WAIT handle=0xf80003c4 type=8 raw_timeout=0 -> ms=-1`，`lr=0x82465ef8` 与源码逐字对上 |
| 客机的等待是**故意**无限的，不是超时被误读 | **已坐实** | 客机 `r4 == -1` ⇒ 超时指针为空 ⇒ 宿主 `milliseconds::max()`，两边一致 |
| worker 停在 `sub_824843E8` 内、t55 之后 | **已坐实（3/3 轮）** | 唯一 `ent>ext`；PC 环三轮逐字冻结 |
| `sub_82482E70` 是卡点 | **推翻** | 它 ent=1 ext=1，返回了 |
| `sub_825109E8` 是卡点 | **推翻** | 它 ent=1 ext=1，返回了（只是 427 次循环还没跑完） |
| 客机在循环里「置事件喂队列」 | **推翻** | 545 次 `KeSetEvent` 里 545 次是 `origin=host-internal`（宿主自己的临界区派发头） |
| `XFileSectorInformation` 是「扇区读取桩」导致没数据 | **推翻** | 它是 4 字节元数据查询，且返回路径哈希不是零 |
| 客机死锁 | **推翻** | 客机全程在干活（重试循环 + 分配 + 建句柄），只是永远等不到那个信号量 |

---

### 120.8 下一步（按性价比排序）

1. **一条宿主诊断就能定位重试循环的主角**（已实施，见 §120.5 的未知项）：
   在 `XFileSectorInformation` 桩处打印 **句柄 + 路径 + 客机 lr**，
   并把 `NtCreateFile` 的日志从 `REXKRNL_IMPORT_TRACE`（NOISY_TRACE，被
   `level=debug` 吞掉）提到 **DEBUG 且按路径去重**。
   **一次运行**就能回答：客机反复打开的是哪个文件、class-26 查询由哪个客机函数发起。
   （`cutFW-xfilediag.cpython-311.py`；注意 `xboxkrnl_io*.cpp` 必须进
   `link-trace.sh` 的 `REBUILD` 名单，否则改了也不会重编。）
2. **给 `\Device\cache1` 一个真实设备**（客机自己注册的符号链接指向它），
   或者让 `SetupVfs` 注册 `DiscImageDevice` / `StfsContainerDevice`，
   至少把 `StfsCreateDevice` / `IoSynchronousDeviceIoControlRequest` 从
   「返回 SUCCESS 的空桩」改成诚实的失败，让客机走它本来就会走的错误分支。
3. **回答「谁该释放 F80003C4」**：§118 指向 `sub_82A74820`（生产者），
   而它在客机侧**没有调用者**，只出现在派发表里 ⇒ 它是按名字注册的回调。
   需要在客机侧找出「谁应该调用它」而它没被调。
4. `sub_830B2320` 是个**空 `blr` 桩**（recomp.149.cpp:37927），
   而 `sub_831EAB70` 用同一个临界区指针去尾调它 ⇒ 原函数很可能是 xmedia 的
   跨模块 thunk，重编译把它丢成了空操作。**这一条很可能是真正的「缺的那一块」。**
## 121. 死锁的完整等待图（4 个线程互等）与客机的文件访问全貌

§120 定位到了 worker 的等待点；本节加上宿主侧新加的诊断，把**四个参与死锁的线程**
和**客机在文件层面到底要什么**一次性说清。

---

### 121.1 四个线程，四把「永远不会到来的」锁

host 侧 `WAITPROBE OUTSTANDING`（`fnwA1-01`）：

```
WAITPROBE OUTSTANDING seq=1 handle=F8000370 guest=00000000 type=2 thread=F8000374 tid=2 signalled_before=0 lr=82465EF8 timeout_ms=9223372036854775807
WAITPROBE OUTSTANDING seq=1 handle=F80003C4 guest=00000000 type=8 thread=F8000014 tid=1 signalled_before=-1 lr=82465EF8 timeout_ms=9223372036854775807
WAITPROBE OUTSTANDING seq=1 handle=F800041C guest=833165A0 type=2 thread=F8000410 tid=5 signalled_before=0 lr=82A74744 timeout_ms=9223372036854775807
WAITPROBE OUTSTANDING seq=2 handle=F8000428 guest=83296930 type=2 thread=F800040C tid=4 signalled_before=0 lr=82A7A388 timeout_ms=9223372036854775807
```

| 线程 | 等的东西 | 类型 | 谁该唤醒它 | 实况 |
|---|---|---|---|---|
| tid=1 **主线程** | **信号量 `F80003C4`** | 8 = 信号量 | 某个会 `NtReleaseSemaphore` 的线程 | `creates=0 sets=0 wait_enter=1 wait_ok=0` |
| tid=2 **worker** | 事件 `F8000370` | 2 = 事件 | ？ | `creates=0 sets=0 wait_enter=1 wait_ok=0` |
| tid=5 **drainer** | 事件 **`0x833165A0`** | 2 | 作业队列生产者 `sub_82A74820`（§118：从没跑过） | `creates=1 sets=0` |
| tid=4 **XAM task** | 事件 `0x83296930` | 2 | ？ | `creates=1 sets=1 wait_enter=2 wait_ok=1` |

四把锁的 **`timeout_ms` 全是 `9223372036854775807`（INT64_MAX = 无限）**，
两个 `lr=82465EF8` 正是 §120 认出的 `sub_82465EC0`（带超时等待、超时重试）。

**⇒ 这是一张环形等待图，不是活锁。**
主线程等一个从不被释放的信号量；而唯一会去释放它的那个线程
（作业/事件的生产者）自己正卡在「等另一个事件」上。

> **判据**：*「活锁」和「死锁」在快照上很像，但可以被「快照之间有没有变化」区分。*
> 本项目两种形状都观测到了：
> * `fnwZ1-01/02/03`（200 s）：worker 的 PC 环**逐字冻结**在 `sub_82A7C200` ⇒
>   它停在一个无限等待里；而**另一个**线程在跑那个 28 行的文件重试循环。
> * `fnwA1-01/02`：worker 的 PC 环**在旋转**
>   （`sub_82453060 / sub_824530B8 / sub_82453190 / sub_82453198 / sub_824530B0 /
>   sub_82453098 / sub_82A84980`）⇒ 它在忙转。
> 同一张环形等待图，快照落在谁身上取决于时序。

---

### 121.2 客机在文件层面到底要什么（宿主诊断上线后的第一手读数）

在 `xboxkrnl_io_info.cpp` 的 `XFileSectorInformation` 桩处打印
**句柄 + 路径 + 客机 lr**，并把 `NtCreateFile` 的日志从
`REXKRNL_IMPORT_TRACE`（`NOISY_TRACE`，被 `level=debug` 吞掉）提到 **DEBUG 且按路径去重**。
一次运行（`fnwA1-01`）就得到全部清单：

```
line 2726  lr=0x82a67480  disp=0x1  \Device\Image
line 2736  lr=0x82a7a598  disp=0x1  \Device\Harddisk0\partition0
line 2752  lr=0x82a7cfa4  disp=0x1  \Device\Harddisk0\Cache1
line 2768  lr=0x82a79d40  disp=0x1  \Device\Harddisk0\Cache1\
line 2797  lr=0x82a7cc30  disp=0x1  cache:\
line 3453  lr=0x82a7017c  disp=0x1  game:\Media\tracks\Colorado\Ribbon_00\Colorado_00.pvs
line 4160  lr=0x82a7017c  disp=0x5  game:\memoryStats.csv

[NtCreateFile] FAILED: path='\Device\Image'          -> 0xc000000f   (NO_SUCH_FILE)
[NtCreateFile] FAILED: path='cache:\'                 -> 0xc000000f   (NO_SUCH_FILE)
[NtCreateFile] FAILED: path='game:\memoryStats.csv'   -> 0xc0000022
```

**⇒ 客机在做三件事：**

1. **挂载「光盘镜像」设备** `\Device\Image` —— 宿主上**根本没有这个设备**。
2. **挂载「缓存卷」** `cache:\` —— 客机自己注册过符号链接
   `\??\cache:` → `\Device\cache1`，而 **`\Device\cache1` 没有设备**
   （trace log：`VFS: '\Device' -> [no device]`）。
3. **读游戏自己的音乐数据**：
   `game:\Media\tracks\Colorado\Ribbon_00\Colorado_00.pvs` —— **它在加载游戏媒体！**

**⇒ 这解释了一切**：客机启动要建「光盘卷 + 缓存卷」并读自己的 Media，
宿主这边两样都没有（`DiscImageDevice` / `StfsContainerDevice` 编了但**从未挂载**，
`StfsCreateDevice` / `StfsControlDevice` / `IoDismountVolume*` /
`IoSynchronousDeviceIoControlRequest` 全是**返回 SUCCESS 的空桩**），
所以客机一次次重试，初始化流程永远走不完 ⇒ 那个闸门信号量 `F80003C4` 永远不被释放。

---

### 121.3 一条还没查、但嫌疑很大的线索

`sub_830B2320`（`recomp.149.cpp:37927-37932`）的函数体是：

```cpp
DEFINE_REX_FUNC(sub_830B2320) {
  ctx.dispatch_address = 0;
  // blr
  return;
}
```

**一个空 `blr`。** 而 `sub_831EAB70`（`recomp.170.cpp:40047`）用**同一个临界区指针**
`0x8349FF3C` 去尾调它。⇒ 原函数极可能是**跨模块（xmedia）的 thunk**，
重编译把它丢成了空操作。
另外 `sub_82482E70` 的 mark 16 调的也正是它。

> **⇒ 这是「重编译丢了一块」的最强候选**，而且它正好在
> `sub_82482E70` 的临界区作用域里（mark 17 进、mark 21 出）。

---

### 121.4 修复方向（按「改动量 / 收益」排序）

| # | 动作 | 预期 | 风险 |
|---|---|---|---|
| 1 | **给 `\Device\cache1` 一个真实设备**（客机自己把 `cache:` 指向它），或让 `SetupVfs` 注册 `DiscImageDevice` / `StfsContainerDevice` | 客机的缓存卷/光盘卷挂载握手能成功 ⇒ 初始化流程能走完 ⇒ `F80003C4` 被释放 | 中（需要 CD 上的镜像/缓存目录） |
| 2 | **把 `StfsCreateDevice` / `StfsControlDevice` / `IoDismountVolume*` / `IoSynchronousDeviceIoControlRequest` 从「返回 SUCCESS 的空桩」改成诚实的失败** | 客机走它本来就会走的错误分支，而不是被「假成功」骗进无限重试 | 低 |
| 3 | **查 `sub_830B2320`**：对照原版映像（`guest_va − 0x82000000` 大端）看 `0x830B2320` 原本是什么 | 若原是跨模块 thunk，补上它可能直接补掉一整块缺失逻辑 | 低（只读对照） |
| 4 | `NtSetInformationFile` 的 default 分支返回 SUCCESS 但什么都不做 | 改成诚实失败 | 低 |
| 5 | `XFileSectorInformation` 返回**稳定的非零**扇区号（而不是被折叠过的哈希） | 语义正确 | 低 |

**验收标准（与本项目一贯做法一致）：**
* 一轮 ≥ 8 次的有效运行 + 一轮「关掉修复」的对照；
* **census 必须覆盖整轮**（现在可以了：72–78 拍 / 200 s）；
* 判据 = `NtReleaseSemaphore` 次数 **> 0**（现在恒为 0）、
  且 `WAITPROBE OUTSTANDING` 里 **tid=1 不再出现**。

---

### 121.5 本节引用的新工具

| 脚本 | 用途 |
|---|---|
| `cutFW-xfilediag.cpython-311.py` | 宿主诊断补丁：桩处打印 handle+path+lr；`NtCreateFile` 提到 DEBUG；并把两个 IO TU 加进 `REBUILD` |
| `cutFZ-diag.cpython-311.py` | 读 `XFileSectorInformation:` / `NtCreateFile:` 行，并把客机 lr 映射回客机函数 |
| `cutFV-pctail.cpython-311.py` | 读最后一拍 PC 环尾部 64 条，按 tid 分组（注意新增的「省略提示行」） |
| `cutFU-markfull.cpython-311.py` | 读完整 MARK 记录（不截断），按 TU 分组、列出每个 tag 的触发线程 |
| `cutFY-append.cpython-311.py` | 通用追加（字节级校验：原文必须是精确前缀、delta == payload、纯 LF、无 BOM） |
## 122. 对照原版映像：`sub_830B2320` 的空 `blr` 是忠实的——缺口在宿主，不在转译

§121.3 留了一条「`sub_830B2320` 是空 `blr`，疑为转译丢了一块」的线索。
用原版 Xbox 360 映像（`tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin`，
大端，`file_offset = guest_va − 0x82000000`）逐条对照，**结论是这条线索被推翻**。

### 122.1 对照结果

| 客机地址 | 原版映像里的机器码 | 含义 | 与重编译是否一致 |
|---|---|---|---|
| `0x830B2320` | `4E800020` | **`blr`**（后面紧跟 `00000000` 终止字） | ✅ **一致**：原版就只有一条 `blr`，重编译的「空壳」是忠实的 |
| `0x82465EC0` | `7D8802A6` / `48617F45` / `9421FF80` / `7C7F1B78` | `mflr r12` / `bl` / `stwu r1,-128(r1)` / `mr r31,r3` | ✅ 一致：128 字节栈帧、`r31 = r3 = 句柄` |
| `0x82465EF8` | `2C030000` / `41800018` | `cmpwi r3,0` / `blt` | ✅ 一致：**正是 §120 认出的「返回码 < 0 ⇒ 出错」分支** |
| `0x82A74820` | `7D8802A6` / `9181FFF8` / `FBC1FFE8` | `mflr r12` / `stdu r1,-8(r1)` / `stfd f1,-24(r1)` | ✅ 标准序言（作业队列生产者） |
| `0x82A73840` | `7D8802A6` / `9181FFF8` / `FBE1FFF0` / `9421FFA0` | 同上 + `stwu r1,-96(r1)` | ✅ 标准序言（作业队列消费者） |
| `0x831EAB70` | `3D60834A` / `386BFF3C` / `4BEC77A8` | `lis r11,0x834A` / `addi r11,r11,-196` / **`bctr`** | ✅ **`0x834A0000 − 0xC4 = 0x8349FF3C`** ⇒ 独立印证了 §121 里那个临界区对象的地址；`bctr` = 经 CTR 的间接尾调 |

**⇒ 两条结论：**

1. **`sub_830B2320` 的「空 `blr`」不是转译缺陷。** 原版二进制里它就是一条 `blr`。
   结合 `sub_831EAB70` 用 `mtctr` + `bctr` 去调它，这是一条**运行期被改写的跨模块 thunk**
   ——原版 360 上这个槽位的真实目标由模块加载器在运行时填上。
   **⇒ 缺的不是「客机代码」，而是宿主侧那次运行期改写（facade/thunk 表的落地）。**

2. **等式链闭合**：`sub_831EAB70` 里 `lis r11,0x834A` + `addi r11,r11,-196`
   = `0x8349FF3C`，与子 Agent 从 `sub_82CBC7D0`（`lis r11,-31926` + `addi r31,r11,-196`）
   推出的那个临界区对象**独立算出同一个地址**。两个互不相干的推导互相印证，
   这个地址不用再怀疑。

### 122.2 这对修复方向的影响

§121.4 的表格里，「查 `sub_830B2320`」那一项的**性质变了**：
不是「找一段丢失的客机代码」，而是「**宿主有没有执行原版那次运行期 thunk 改写**」。

* 如果原版 360 上 `0x830B2320` 的槽位在模块加载时被填成某个真实函数，
  那么宿主侧必须做同样的事，否则客机调用它只会原样返回 `r3`。
* 反过来说：**`sub_830B2320` 的调用者拿到的返回值恒等于传进去的值**，
  客机若指望它「做点什么」，那一段逻辑就整体失效了。
  而 `sub_82482E70` 的 mark 16 调的正是它，**而且是在临界区作用域内**（mark 17 进、mark 21 出）。

⇒ **下一步最划算的验证**：在宿主侧把 `0x830B2320` 这个槽位的**原版运行期目标**找出来
（原版映像里它是 `blr`，所以目标必然来自一张运行期表），
再决定是「宿主补写这个 thunk」还是「客机侧本来就不依赖它」。

### 122.3 本节用到的工具

`cutGB-orig.cpython-311.py` —— 按 `guest_va − 0x82000000` 从原版映像取大端字，
识别 `blr` / `bctr` / `bl` 等常见 PPC 指令，用来回答
「**重编译的这段代码和原版二进制是不是一回事**」。
本项目里凡是「客机行为可疑」的地方，最终都应该能被原版映像一词一句地对上；
对不上才是转译缺陷，对得上就得往宿主侧找。
---

## 8. 2026-10-22 晚：仪器修好后，问题被重新定义（详见会话日志 §119–§122）

> 本节是**索引 + 结论摘要**。完整证据、逐条推翻过程与工具清单在
> `docs/FH1-SESSION-2026-10-05-evening.md` 的 **§119 / §120 / §121 / §122**。

### 8.1 为什么 §117/§118 的结论需要重看

那一轮我们用来读数的那把尺子**只覆盖每轮运行的前 15 秒**。原因有两个，都是仪器缺陷：

1. `WatchEmit()` 自己只有 `char buf[512]`：超长报告被截断，**并且丢掉换行符**，
   于是下一条报告被 **NUL 粘在上一行后面**。
   「ENTER-EXIT census 在第 12 拍之后就没了」是假象——它一直在打，
   只是那一行不再以 `ENTER-EXIT` 开头。
2. heartbeat 每拍把各环**新增记录全量**写进 SD 卡（一拍约 1 MB），
   第 15 拍之后 heartbeat 追不上 ⇒ **census 再也没跑过**。

两处都已修（缓冲 8192 + 截断时自述；各环每拍封顶 512/256/64）。
修完之后 census 覆盖整轮（200 s ⇒ 72–78 拍），结论随之改写。

### 8.2 现在的结论（按证据强度）

| 断言 | 状态 |
|---|---|
| 客机**整轮从不** `NtReleaseSemaphore`（200 s 内 0 次；阳性对照：同族 `KeSetEvent` 545 次） | 已坐实 |
| 主线程无限等待**信号量 `F80003C4`**（`type=8`，`raw_timeout=0 -> ms=-1`，`lr=0x82465EF8` 与 `sub_82465EC0:872` 逐字对上） | 已坐实 |
| 这是**环形等待**：tid=1 主线程 / tid=2 worker / tid=5 drainer（等作业队列事件 `0x833165A0`）/ tid=4 XAM task，**四把锁的 `timeout_ms` 全是 INT64_MAX** | 已坐实 |
| `sub_82482E70` 是卡点 | **推翻**——它 `ent=1 ext=1`，返回了 |
| `sub_825109E8` 是卡点 | **推翻**——它也返回了（只是 427 次循环没跑完） |
| 客机在循环里「置事件喂队列」 | **推翻**——545 次 `KeSetEvent` 全是 `origin=host-internal`（宿主自己的临界区派发头） |
| `XFileSectorInformation` 是「扇区读取桩」 | **推翻**——它是 4 字节元数据查询（首个数据簇的 LBA），返回的是路径哈希而非零 |
| `sub_830B2320` 的空 `blr` 是转译丢了一块 | **推翻**——原版映像 `0x830B2320` 就是 `4E800020`（`blr`），转译忠实；缺的是宿主侧那次**运行期 thunk 改写** |

### 8.3 客机在文件层面要什么（宿主诊断上线后的读数）

```
\Device\Image                              -> NO_SUCH_FILE   (宿主没有这个设备)
\Device\Harddisk0\partition0 / Cache1 / Cache1\
cache:\                                     -> NO_SUCH_FILE   (客机自己 symlink 到 \Device\cache1，而它没有设备)
game:\Media\tracks\Colorado\Ribbon_00\Colorado_00.pvs   <- 客机在读游戏自己的音乐
game:\memoryStats.csv                       -> 0xc0000022
```

⇒ **客机启动要建「光盘卷 + 缓存卷」并读自己的 Media；宿主两样都没有**
（`DiscImageDevice` / `StfsContainerDevice` 编了但**从未挂载**；
`StfsCreateDevice` / `StfsControlDevice` / `IoDismountVolume*` /
`IoSynchronousDeviceIoControlRequest` 全是**返回 SUCCESS 的空桩**）
⇒ 初始化流程永远走不完 ⇒ 闸门信号量 `F80003C4` 永远不被释放。

### 8.4 下一条决定性方向（替代 §7.3）

1. **给 `\Device\cache1` 一个真实设备**（或挂载 `DiscImageDevice` / `StfsContainerDevice`）。
2. **把 STFS / IOCTL 的空桩改成诚实失败**，让客机走它本来就会走的错误分支，
   而不是被「假成功」骗进无限重试。
3. **查宿主侧那次运行期 thunk 改写**：原版 `0x830B2320` 是 `blr`，
   真实目标来自一张运行期表；`sub_831EAB70` 用 `mtctr`+`bctr` 去调它。
4. **验收判据**（≥8 轮有效 + 一轮关掉修复的对照）：
   `NtReleaseSemaphore` 次数 **> 0**（现在恒为 0），且 `WAITPROBE OUTSTANDING`
   里 **tid=1 不再出现**。
### 123. 收尾说明：本文末尾 `## 8.` 段落的去向

本节末尾有一段标题为 `## 8. 2026-10-22 晚：仪器修好后，问题被重新定义` 的内容。
它原本是写给 **`docs/INVESTIGATION-STATUS.md`** 的索引副本（追加时目标路径写死了，
落到了本文档），同一份内容**也已经追加到 `INVESTIGATION-STATUS.md` 的末尾**，
那里才是它该在的位置。

正文与完整证据在本文档的 **§119 / §120 / §121 / §122**；本节末尾这段只是摘要。

**本文档的最终状态**：680,833 B → 722,495 B（13,163 → 13,935 行），
全程只追加（每次追加都做字节级校验：原文必须是精确前缀、delta == payload 字节数、
纯 LF、无 BOM），`git diff --numstat` 对本文件始终是 **纯插入、零删除**。
## 125. 完整死锁链、已修的宿主卷缺口，以及一个更要紧的怀疑：**它可能不是死锁，是慢启动**

§124 修了三处宿主卷缺口并跑通；本节把「死锁链」补完整，
并给出一个**可能推翻整个前提**的新证据。

---

### 125.1 宿主卷缺口已修（宿主自己的日志为证）

| 客机访问 | 修之前 | 修之后 |
|---|---|---|
| `cache:\` | `NO_SUCH_FILE`（设备与符号链接都没建） | **成功** |
| `game:\memoryStats.csv`（写） | `ACCESS_DENIED 0xC0000022`（游戏根只读） | **成功** |
| `devkit:\memoryTimeline.csv`（写） | `NO_SUCH_FILE`（无 devkit 卷） | **成功** |
| `\Device\Image` | `NO_SUCH_FILE` | `NO_SUCH_FILE`（**客机自己容忍**：失败就 `NtClose` root 句柄并跳过整块） |

`fnwD1-01` 的验收读数（`cutGR-accept.cpython-311.py`）：

```
[1] cache: open failures : 0
    all NtCreateFile failures: 1
       [NtCreateFile] FAILED: path='\Device\Image' -> 0xc000000f
```

**⇒ 宿主侧的文件面已经干净了。**

---

### 125.2 死锁链（完整版）

**worker 的入口函数** `sub_8255AE10`（recomp.133.cpp:3593）：

```cpp
sub_8255AE10:
  r3 = 712;  sub_8240AC00(r3);                       // 初始化
  if (r3 == 0) r3 = 0; else sub_824839E8();          // XamLoaderGetLaunchDataSize
  store r3 at 0x832E...                              // 存起来
  sub_824843E8();                                    // ← 外层卡点帧，从不返回
  r3 = load(...); sub_823ED888(r3);
  r3 = load(...); sub_824866F0(r3);
  sub_82C00E50(0x832E93D4, 1);                       // ← 闸门释放点
     └─ sub_82474F98 → __imp__NtReleaseSemaphore     //   永远到不了
```

**⇒ 闸门信号量 `F80003C4` 是 worker 的入口函数在收尾时释放的，
而它在 `sub_824843E8` 里永远出不来 ⇒ 主线程（tid=1）永远等不到。**

**四个线程的等待（`WAITPROBE OUTSTANDING`，`timeout_ms` 全是 INT64_MAX）：**

```
tid=1  主线程   等信号量 F80003C4   (type=8)   creates=0 sets=0
tid=2  worker   等事件   F8000370   (type=2)   creates=0 sets=0
tid=3  XAM      等事件   0x83296940 (type=2)
tid=4  XAM      等事件   0x83296930 (type=2)
tid=5  drainer  等事件   0x833165A0 (type=2)   ← 作业队列事件
```

**⇒ `F8000370` 和 `F80003C4` 的 `sets=0`：从来没有人置位/释放过它们。**

**等待是「故意无限」的，不是超时被误读**：
客机的等待助手 `sub_82465EC0`（recomp.24.cpp:823）在超时参数为 −1 时
让 `sub_82A7C200` 返回**空指针**，宿主收到空指针后走 `milliseconds::max()`。
两边语义一致（`raw_timeout=0 -> ms=-1` 就是「空指针」的自述）。

---

### 125.3 worker 自旋环的真相：它是**二分查找**，不是「打开文件的循环」

`fnwD1-01` 最后的 PC 环（worker 线程，64 条尾部）：

```
sub_82C020B8 → sub_82A6F590 → sub_82A7C560 → sub_82A6F6F0 → sub_82A70018 → (回到 sub_82C020B8)
```

读 `sub_82C020B8`（recomp.187.cpp:23834）后确认：**它是一个二分查找**
（`r31 = (end-begin) >> 3`，每轮折半，比较回调 `sub_82A6F590` → `sub_82A7C560` 字符串比较），
而 `sub_82A70018` 正是**客机的通用文件打开器**（§124.3）。

**⇒ worker 在「按清单逐个打开文件 + 二分查找」的循环里。**

**而这次宿主日志（加了每路径计数器后）直接给出了答案**：

```
=== fnwF1-01 : 418 open log lines, 413 distinct paths ===
x4  \Device\Harddisk0\partition0
x4  \Device\Harddisk0\Cache1
x2  \Device\Harddisk0\Cache1\
x1  \Device\Image
x1  cache:\
x1  game:\Media\tracks\Colorado\Ribbon_00\Colorado_00.pvs
x1  game:\memoryStats.csv
x1  devkit:\memoryTimeline.csv
x1  game:\media\zipmanifest.xml
x1  game:\media\aiopenworld.zip
x1  game:\media\animatedobjects.zip
...
（410 个不同路径各开一次）
```

**⇒ 同一个路径从不被开第二次 ⇒ worker 不是卡在某个文件上。**

---

### 125.4 关键发现：**客机在按清单加载 524 个资产 zip，180 秒只走了 404 个**

`game:\media\zipmanifest.xml`（66,224 B）：

```xml
<ZipFiles version="3">
<Zip version="1" path="game:\media\aiopenworld.zip" priority="95" dirstart="1965060" dirsize="3978" direntries="46" />
<Zip version="1" path="game:\media\animatedobjects.zip" ... />
...
```

* 清单里 **524 个 `<Zip>` 条目**，路径**全小写**；
* 卡上 `media/` 目录里也是 **524 个 zip**，但文件名是**混合大小写**（`Livery.zip`、`UI.zip`、`cars/ALF_8C_08.zip`…）；
* **客机开的正是清单里的小写路径，靠宿主的大小写不敏感查找命中了卡上的混合大小写文件**；
* 客机 180 秒里开了 **404 个**，最后停在 `game:\media\wheels\lot_2eleven_09.zip`；
  清单里还剩约 **120 个**没轮到。

**⇒ 这意味着：客机不是死锁，而是「启动极慢」。**
按 2.2 个文件/秒算，剩下的 120 个还要 ~55 秒。

**⇒ 之前所有的「死锁」判据都建立在一个太短的运行窗口上**：
90 秒的运行里客机连资产都没加载完，自然还没到「释放闸门信号量」那一步。

---

### 125.5 一个被顺带发现的硬事实：内存预算被打满

Eden 日志末尾（t=180.65 s）：

```
HW.Memory <Error> Unmapped Write64 @ 0x000000220DF03FF0 = 0x0000000000000001
HW.Memory <Error> Unmapped Read64  @ 0x000000220DF04010
HW.Memory <Error> Unmapped Write64 @ 0x000000220DF04010 = 0x000000212AE3C3A0
```

* `0x220DF0400` **正好是页边界** ⇒ 客机在跨页边界访问；
* trace 里反复出现 `MMAN place ... [budget used 0x3a000000 / 0x3a000000]`
  ⇒ **928 MiB 的客机 arena 预算被打满**
  （`mman_switch.cpp:196`，`REX_GUEST_ARENA_BUDGET`，链接行可用 `-D` 覆盖）。

**⇒ 客机一边加载资产一边分配，最后把 arena 用光，然后走进了未映射页。**
这是「慢启动 + 无界分配」的后果，也是需要单独处理的第二个宿主侧缺口。

---

### 125.6 被排除的支线（省下的力气）

| 支线 | 结论 |
|---|---|
| `XamCache*` / `XamContent*PackageFile*` 共 19 个空桩 | **客机一个都没导入**（只导入 `XamContentGetLicenseMask` / `XamLoaderGetLaunchDataSize` / `XamTask*` 五个）⇒ 与死锁无关 |
| `\Device\Image`（DVD 设备） | **客机容忍失败**（关掉 root 句柄并跳过整块）⇒ 不是拦路虎 |
| `sub_830B2320` 的空 `blr` | **原版映像里就是 `4E800020`（blr）** ⇒ 转译忠实，缺的是宿主侧那次运行期 thunk 改写 |
| 全局临界区 / `REX_ENTER_GLOBAL_LOCK` | 已证伪（§117） |
| `NtReleaseSemaphore` 一次都没被调用 | **不是缺陷**：客机的释放点在 worker 入口函数收尾，而那个函数到不了（§125.2） |

---

### 125.7 修正后的验收判据

**旧的判据（用于找「死锁」）会给出假阳性**，因为它假设客机已经跑完启动流程。
新的判据分两级：

| 级别 | 判据 | 通过条件 |
|---|---|---|
| L1 启动完成 | 清单 524 个 zip 全部打开，且**闸门信号量被释放** | `NtReleaseSemaphore` ≥ 1 且 `F80003C4` 的 `sets>0` |
| L2 真正死锁 | L1 已达成，但 `F80003C4` 仍 `sets=0` | ⇒ 才是环形死锁，需要继续查置位者 |
| L1 未达成 | 资产还没加载完 | **不是死锁，是慢启动** ⇒ 该问的是「为什么每个资产要 450 ms」 |

**⇒ 这一节的结论：目前连 L1 都没到。所以「死锁」这个前提本身还没有被证明。**
下一步的**唯一**决定性实验是：**把运行时限拉到 600 秒以上**，
看客机能不能走完 524 个资产并释放闸门信号量。

---

### 125.8 本节新增工具

| 脚本 | 用途 |
|---|---|
| `cutHA-reopenlog.cpython-311.py` | 宿主侧：每路径打开计数器（按 2 的幂报），让「被反复打开的路径」显形 |
| `cutHG-reopens.cpython-311.py` | 读上面的计数器输出：哪些路径被重复打开、哪些只开一次 |
| `cutHK-manifest.cpython-311.py` | 数清单条目、数卡上的 zip、对比客机开了哪些、还差多少 |
| `cutHF-loopbody.cpython-311.py` | 读 worker 自旋环上各函数的正文（确认二分查找） |
| `cutHI-cutae.cpython-311.py` | 读 cutAE 仪器（CTOR-HANG）与 `sub_8255AE80` 的正文 |
| `cutHD-diffio.cpython-311.py` | 把改过的 SDK 文件与 SDK 自己的 git 基线逐行对照，证明只改了预期的那一处 |
## 126. 找到了一个**系统性**的宿主缺陷：客机可见的状态字从不写回

§125 结束时，客机侧的事实已经齐了：主线程在一个**带计数器的自旋环**里（600 秒后
`r30=0xC005`，49157 次），worker 无限等事件 `F8000370`，闸门信号量 `F80003C4` 永不释放。
本节找到的，是这一切背后的**一个宿主缺陷**，而且宿主自己的注释就写着它。

---

### 126.1 缺陷本身

360 上，**内核负责把对象状态写回客机可见的那块内存**：

```c
struct X_DISPATCH_HEADER { uint32_t type; uint32_t signal_state; flink; blink; };
struct X_KSEMAPHORE      { X_DISPATCH_HEADER header; uint32_t limit; };
struct X_KEVENT          { X_DISPATCH_HEADER header; };
```

* **事件**：`header.signal_state` = 「是否已置位」；
* **信号量**：`header.signal_state` **就是计数**
  （`XSemaphore::InitializeNative` 直接拿它当初始计数读：`Semaphore::Create(semaphore->header.signal_state, semaphore->limit)`）。

而宿主这边：

| 位置 | 行为 |
|---|---|
| `xthread.cpp:745,793` | **写回**：`thread->header.signal_state = 1;` ✓ |
| `xevent.cpp` `Set()` | **不写回** —— 而且注释明说了：<br>「*NOTE WHAT IS NOT HERE: the guest's dispatch header. Set() does not mirror the new state back into guest memory, so the guest's own copy of "this event is signalled" stays whatever it was at initialisation. **On the 360 the kernel keeps that word current.***」 |
| `xevent.cpp` `Reset()` / `Clear()` | 同样不写回 |
| `xsemaphore.cpp` `ReleaseSemaphore()` | 同样不写回 |

**⇒ 客机轮询那个字，永远看到「未置位」/「计数 0」⇒ 永远不往前走。**

**证据（宿主自己的观测表）**：WAITPROBE 的每一行都打印客机侧的头：
`hdr=[00000001 00000000 524558...]` —— 类型字 1（自动复位事件）、**`signal_state` 恒为 0**，
哪怕宿主侧已经置位过。而 CTOR-HANG 那一行里 `sem=00000000` 也是同一个症状。

**⇒ 而且宿主的探针其实已经把这个状态算对了**：
`xobject.cpp` 的等待路径里有
```cpp
if (type_ == Type::Event && obj_slot->manual.load(...) == 0) {
  obj_slot->signalled.store(0, std::memory_order_relaxed);   // 自动复位：消费信号
}
```
**探针知道「已置位/已消费」，只是那份知识留在了探针的表里，没进客机内存。**

---

### 126.2 修法：三处镜像，**都不改头文件**

改 SDK 头文件会让全部预编译对象失效（链接脚本里写明「改头文件要 `FORCE_REBUILD=1`」），
代价是一次 ~35 分钟的全量重编。所以三处镜像全部放在**已经在 REBUILD 名单里**的 `.cpp` 里：

| 文件 | 改动 | 链接脚本里的对象 |
|---|---|---|
| `src/system/xevent.cpp` | `Set()` 写 `signal_state = 1`；`Reset()`/`Clear()` 写 `0` | `system_xevent_marks.o` ✓ |
| `src/system/xsemaphore.cpp` | `ReleaseSemaphore()` 写 `signal_state = previous_count + release_count` | `system_xsemaphore_marks.o` ✓ |
| `src/system/xobject.cpp` | 等待成功时：自动复位事件（头部 type 字 `0x01`）写 `0`；信号量计数减 1 | `system_xobject.o` ✓ |

**怎么判断自动复位还是手动复位？不用新状态** ——
`XEvent::InitializeNative` 就是读 `header->type`：
`0x00` = EventNotificationObject（手动复位），
`0x01` = EventSynchronizationObject（自动复位，信号会被等待消耗）。
等待路径里据此决定要不要清零。

---

### 126.3 效果：客机行为**确实变了**

`fnwH1-01`（120 秒）与修复前的 `fnwD1-01` 对比：

| 指标 | 修复前 | 修复后 |
|---|---|---|
| `NtCreateFile` 失败数 | 1（`\Device\Image`，客机容忍） | **0** |
| census 里 `ent>ext` 的帧 | `sub_824843E8` | **none** |
| 永不满足的等待（OUTSTANDING） | 79–209 条、4 个线程 | **2 条，只剩 worker 一个** |
| 主线程 | 等闸门信号量 / 在媒体加载环里 | **换到了新的位置**（`sub_83157DF8` → `sub_831DA108` → `sub_82A7E6B0`） |
| 心跳覆盖 | 15 拍 | **72 拍（跑满）** |

**⇒ 主线程第一次不再等闸门信号量，也不再卡在被监视的函数里；
它走到了一个新的、更靠后的位置。**

**⇒ 但死锁还没解开**：
* worker 仍然无限等 `F8000370`；
* `CTOR-HANG handle_field=832E6404 -> handle=00000000` **仍然是 NULL**；
* `NtReleaseSemaphore` 仍然是 0 次。

**⇒ 所以「状态字不写回」是**必要**条件，但不是全部。**
它把客机推前了一段，暴露出了下一个真正的缺口：**`0x832E6404` 这个句柄字始终没有被写。**

---

### 126.4 下一个缺口：`0x832E6404` 从来没被写过

`CTOR-HANG` 仪器（一直都在 `fh1_crash.log` 里，只是**没人读**）：

```
CTOR-HANG handle_field=832E6404 -> handle=00000000  object=832E6450
              step1arg=8201D564 step4arg=8255AE10 ctor=8255AE80
CTOR-HANG handle still NULL -- the guest would be waiting on a null object
```

* `0x832E6404` 是**客机要等的那个句柄**；
* `0x832E6450` 是它初始化的那个对象；
* `step4arg = 0x8255AE10` = **worker 的入口函数**；
* `ctor = 0x8255AE80` = 那个构造函数。

**⇒ 客机在等一个 NULL 句柄。** 这和 §125.2 的链条完全吻合：
worker 入口 `sub_8255AE10` 的最后一步是 `sub_82C00E50 → NtReleaseSemaphore`（释放闸门），
而闸门句柄本该由 `sub_8255AE80`（构造函数）写进 `0x832E6404` —— **它没写成。**

**⇒ 下一刀**：找出 `sub_8255AE80` 为什么没写（或谁该写），以及 `0x832E6404` 的写入者
（`sub_831D6E38` 有 `stw r11,-6404(r10)`、`sub_831A1B18` 有 `stw r3,-6404(r11)`，
两者都需要确认 `r10`/`r11` 的基址是不是 `0x832EA408`）。
**注意**：地址要**用脚本解**（`lis` 立即数是已解码字面量，基址 = `literal & 0xFFFFFFFF`），
不要在脑子里做 16 位补码。

---

### 126.5 本节新增工具

| 脚本 | 用途 |
|---|---|
| `cutHS-mirror.cpython-311.py` | 事件 Set/Reset/Clear 与信号量 Release 的状态写回 |
| `cutHT-waitmirror.cpython-311.py` | 等待成功时的「消费」写回（自动复位清零、信号量减一） |
| `cutHP/cutHQ-dispatch*.py` | 找到 `X_DISPATCH_HEADER` / `X_KSEMAPHORE` 布局与所有 `signal_state` 写入点 |
| `cutHR-sem.py` | 读 `XSemaphore::ReleaseSemaphore` 与 `XObject::guest_object<T>()` |
| `cutHO-stackmap.py` | 把 crash log 里的客机栈地址映射回客机函数名 |
## 127. 第五个仪器缺陷：CTOR-HANG 读的是**错的地址**，§126.4 的结论要撤回

§126.4 说「`0x832E6404` 这个句柄字始终没有被写」。**这一条是错的**：
不是客机没写，是**仪器读错了地址**。

---

### 127.1 机械解码的结果

客机侧真正写/读那个字的地方（用脚本解码，不手算）：

| 客机函数 | 指令 | 基址（`lis` 已解码字面量 & 0xFFFFFFFF） | 实际地址 |
|---|---|---|---|
| `sub_831A1B18`（recomp.29.cpp:41542） | `stw r3,-6404(r11)` | `lis r11,-31951` ⇒ **0x83310000** | **0x8330E6FC**（写） |
| `sub_8279E9E0`（recomp.105.cpp:11748） | `lwz r5,-6404(r11)` | 同上 | **0x8330E6FC**（读） |
| `sub_831D6E38`（recomp.181.cpp:41883） | `stw r11,-6404(r10)` | `lis r10,-31924` ⇒ 0x834C0000 | 0x834BE6FC（**另一个**对象，与本处无关） |

而 cutAE 仪器里写死的是：

```cpp
constexpr std::uint32_t kHandleField = 0x832E6404u;  // *(u32*) waited on
constexpr std::uint32_t kObject      = 0x832E6450u;
```

**⇒ `0x832E6404` 不等于上面任何一个地址。**
它的来历大概是「`kObject` 减 0x4C」——一个**推测**，从来没验证过。

（`sub_8255AE80` 自己的对象确实是 `0x832E6450`：`lis r11,-31954` ⇒ 0x832E0000，
`addi r31,r11,25680` ⇒ 0x832E6450 ✓。所以 `kObject` 是对的，`kHandleField` 是错的。）

**⇒ 撤回 §126.4 的结论。** 「`CTOR-HANG handle still NULL`」测的是一个**不相关的地址**，
它为 0 **不能证明**客机没写句柄。

---

### 127.2 真正的写者与读者

```cpp
// sub_831A1B18  (recomp.29.cpp)
  lis  r11,-32246 ; addi r3,r11,-2108
  bl   sub_82CA7538          // ← 返回一个句柄
  lis  r11,-31951
  stw  r3,-6404(r11)         // ← 句柄存进 0x8330E6FC
```

```cpp
// sub_8279E9E0  (recomp.105.cpp)
  lis  r11,-31951
  lwz  r5,-6404(r11)         // ← 从 0x8330E6FC 读回那个句柄
```

**⇒ 客机「等哪个句柄」的那一行，地址是 `0x8330E6FC`；写它的是 `sub_831A1B18`。**

---

### 127.3 这也修正了 §126 的一个推论

§126 说「客机轮询那个字 ⇒ 无限自旋」。这条**仍然成立**，但对象要改：
worker 等的事件 `F8000370` 在 WAITPROBE 里显示 **`guest=00000000`**
⇒ 那个事件**没有客机侧对象**，客机轮询不到它；
真正被轮询的是 `0x8330E6FC` 那个字（一个**句柄值**，不是事件状态字）。

**⇒ 于是「状态字不写回」的因果链要重新表述：**
* **事件/信号量的 `signal_state` 不写回**（§126）——**是真的缺陷**，而且效果已经测到
  （主线程从「等闸门信号量」挪到了新位置，`ent>ext` 从有到无）。
* 但**闸门信号量没被释放**这件事，与 `0x8330E6FC` 这个字直接相关：
  客机要等的句柄是从 `sub_831A1B18` 存进去的；
  **如果 `sub_831A1B18` 没跑到（或它返回的句柄是 0），客机就会等一个空句柄。**

---

### 127.4 下一步（很具体）

1. **把仪器改对**：`kHandleField` 从 `0x832E6404` 改成 **`0x8330E6FC`**；
   再跑一轮，看那个字到底是不是 NULL。
2. **给 `sub_831A1B18` 打一个标记**（`fh1_mark`，新 tag），看它**有没有被调用过**；
   顺便给 `sub_82CA7538`（它返回句柄的那个调用）也打一个。
3. 如果 `sub_831A1B18` 跑了而字仍是 0 ⇒ `sub_82CA7538` 返回了 0 ⇒ 查它；
   如果 `sub_831A1B18` 根本没跑 ⇒ 客机没走到那一步 ⇒ 回到「主线程的自旋环」。

**⇒ 判据**：修复后，`0x8330E6FC` 必须非 0，且 `NtReleaseSemaphore` ≥ 1，
且 `WAITPROBE OUTSTANDING` 里 **tid=1 消失**（这三件事要一起成立，不能只看一件）。

---

### 127.5 本节新增工具

| 脚本 | 用途 |
|---|---|
| `cutHX-addr.cpython-311.py` | 全树扫 `lis`+`addi` 组合，解出「哪条指令真的访问了 0x832E6404」 |
| `cutHY-store.py` | 打印候选 store/load 点的上下文（基址寄存器从哪来）与其调用者 |
| `cutHZ-decode.py` | **机械解码**：把 `lis` 立即数按「已解码字面量，基址 = literal & 0xFFFFFFFF」还原成真实地址，并与仪器里写死的地址逐一比对 |

> **本节再次印证了那条老判据**：*「仪器读的那个地址，必须由代码证明它是对的，不能靠推测。*
> *一个硬编码的地址如果没有和客机代码里的 `lis`+`addi` 对过账，它就只是一个猜测。*
## 128. 轮间方差、arena 预算，以及「单轮结论不可信」这条纪律

§127 之后又跑了几轮，出了一个**比死锁本身更麻烦的事实**：**同一个 build，客机的进展差 16 倍。**

---

### 128.1 同一个 build 的四轮，方差是数量级的

| 轮次 | census 拍数 | trace 行数 | 客机打开的文件数 | `sub_824843E8` 进入次数 |
|---|---|---|---|---|
| fnwH1-01 | 71 | 235,820 | **0** | 0 |
| fnwH1-02 | 34 | **1,029,113** | **188** | 1 |
| fnwJ1-01 | 68 | 77,042 | **0** | 0 |
| fnwK1-01 | 59 | 62,022 | **0** | 0 |

**⇒ 同一个二进制，有的轮次客机打开了 188 个资产文件，有的**一个都没开**，
而且后者的 WAITPROBE 只有 `tracked=3`（客机总共才造了 3 个对象）。**

**⇒ 这是竞态的签名，不是「稳定地卡在同一个地方」。**

**⇒ 于是 §126–§127 里那些「某一轮看到 X」的结论，强度都要打折**：
它们描述的是**一种可能的形状**，不是必然。

> **判据（这一节最该记住的）**：*在方差未知的系统里，单轮观测不能支撑任何结论。*
> 本项目本来就要求「≥8 轮有效 + 一轮关掉修复的对照」，这条纪律在**这一轮之前**其实
> 一直没有被执行 —— 前面几十轮很多结论都是**一轮**得出的。
> **⇒ 现在必须先量出方差，再谈「修好了没有」。**

---

### 128.2 「跑得动」的那一轮里，arena 预算被打满了

`fnwH1-02` 的 trace 末尾：

```
AR collapse? heap_base=0x00000000 heap_size=0x40000000 pages=262144 | asked low=0x30000000 ...
MMAN place-INSIDE addr=0x130324000 want=0x1000 got=0x1000 rc=0 [budget used 0x3a000000 / 0x3a000000]
AR grant base=30324000 size=00001000 pages=1 ...
```

**⇒ 客机一直在分配，直到把 928 MiB 的 arena 预算正好用光。**
而 Eden 日志的末尾是：

```
[180.65] Unmapped Write64 @ 0x000000220DF03FF0 = 0x0000000000000001
[180.70] Unmapped Write64 @ 0x000000220DF04010 = 0x000000212AE3C3A0
```

`0x220DF0400` **正好是页边界** ⇒ 客机在跨越一个**没有映射**的页。

**⇒ 新的工作假设**：客机正在把 **524 个资产包整个读进内存**
（`game:\media\zipmanifest.xml`），而 928 MiB 的 arena 预算**装不下** ⇒
它在预算上限处反复分配/释放 ⇒ 启动流程永远走不完 ⇒
`sub_8255AE10` 的收尾（`NtReleaseSemaphore` 释放闸门）永远到不了。

**⇒ 这个假设可以用一行改动验证**：预算本来就是**链接行可覆盖**的
（`mman_switch.cpp:190` 的注释：`The budget is overridable from the link line`），
所以在 `link-trace.sh` 的 `SDK_INC` 里加了
`-DREX_GUEST_ARENA_BUDGET=0x80000000ull`（**928 MiB → 2 GiB**），
并 `touch` 了 `src/core/mman_switch.cpp` 让它单独重编（避免 `FORCE_REBUILD=1` 的全量重编）。

**⇒ 验证判据**：客机是否还在 `[budget used 0x80000000 / 0x80000000]` 处打转；
是否越过 `Unmapped Write64 @ 0x220DF0400`；`NtReleaseSemaphore` 是否 ≥ 1。

---

### 128.3 两个假设的关系

| 假设 | 解释了什么 | 怎么判 |
|---|---|---|
| **A. 竞态** | 轮间方差 16 倍；有的轮次客机几乎没启动 | 需要量出方差分布（≥8 轮），并定位决定「走哪条路」的那个同步点 |
| **B. arena 预算不够** | 「跑得动」的那轮里客机把预算用光、在页边界撞墙 | 提高预算后，看客机是否越过 `0x220DF0400` 并释放闸门 |

**⇒ 两者不互斥**：B 可能是 A 的**表现形式**（客机走到了资产加载，但内存不够 ⇒ 每次都退回去重来 ⇒
下一轮有时又被别的线程抢在前面 ⇒ 看起来像方差）。

**⇒ 下一轮的验收（按这个顺序）**：
1. 2 GiB 预算下，客机是否越过 `Unmapped Write64 @ 0x220DF0400`；
2. `NtReleaseSemaphore` 是否 ≥ 1（现在恒为 0）；
3. `WAITPROBE OUTSTANDING` 里 **tid=1 是否消失**；
4. **8 轮**里达到上述三条的轮次占比（不是一轮）。

---

### 128.4 这一轮新增的工具

| 脚本 | 用途 |
|---|---|
| `cutIC-markhandle.cpython-311.py` | 给 `sub_831A1B18`（写句柄）与 `sub_82CA7538`（产句柄）打标记（tag 56/57） |
| `cutIB-fixhandle.cpython-311.py` | 修正 cutAE 仪器读错的句柄地址（§127） |
| `cutIE-budget.cpython-311.py` | 在链接行上覆盖 `REX_GUEST_ARENA_BUDGET` |
| `cutHZ-decode.py` | 机械解码 `lis`+`addi`，得到真实地址（§127 的依据） |
## 129. 2 GiB 预算试过：退化形状没有改变；句柄确实还是 0

§128 提了两件事：把 arena 预算从 928 MiB 提到 2 GiB，以及「同一 build 的轮间方差」。
本节是这次实验的结果。

---

### 129.1 实验

* `link-trace.sh` 的 `SDK_INC` 加 `-DREX_GUEST_ARENA_BUDGET=0x80000000ull`（2 GiB）；
* `touch src/core/mman_switch.cpp` 让它单独重编（避免 `FORCE_REBUILD=1` 的全量重编），
  链接日志确认 `core_mman_switch.o OK`；
* 跑 4 轮 × 180 秒。

### 129.2 结果

| 读数 | 值 |
|---|---|
| `fnwL1-01` trace 行数 | 2,838 |
| 客机打开的文件数 | **0** |
| `[budget used …]` | **一次都没出现**（客机没走到分配阶段） |
| `NtReleaseSemaphore` | **0** |
| `0x8330E6FC`（改对地址后的句柄字） | **仍是 0** |

**⇒ 这一轮是「退化形状」**（客机总共只造了 3 个对象就停住），
所以它**既没有证伪也没有支持**预算假设——**客机根本没走到需要内存的那一步**。

**⇒ 但有一个结论是硬的**：**用改对之后的地址读，那个句柄字确实一直是 0。**
这不再依赖任何推测：**`0x8330E6FC` 就是客机写/读的那个字（`sub_831A1B18` 写、
`sub_8279E9E0` 读，机械解码确认），而它从头到尾是 0。**

---

### 129.3 现在的画面（把 §125/§126/§127/§128 合起来）

```
客机启动
 ├─ 主线程：要么停在极早期（只造 3 个对象），要么走进资产加载
 │          （zipmanifest.xml 的 524 个 zip），并把 arena 预算用光后
 │          在页边界 0x220DF0400 撞上未映射页
 ├─ worker：sub_8255AE10 → sub_824843E8 → 无限等事件 F8000370（sets=0）
 │          入口收尾的 sub_82C00E50 → NtReleaseSemaphore（闸门 F80003C4）永远到不了
 ├─ drainer：无限等作业队列事件 0x833165A0
 └─ XAM tid=3/4：等 0x83296940 / 0x83296930

客机要等的那个句柄：0x8330E6FC —— 全程是 0
```

**⇒ 剩下的最后一块，就是回答：「`sub_831A1B18` 为什么没跑（或它产的句柄为什么是 0）」。**
tag 56/57 的标记已经打好了（`sub_831A1B18` = 写者，`sub_82CA7538` = 产句柄者），
下一轮直接读 MARK 行即可。

---

### 129.4 下一轮的读法（不用再猜）

```
MARK 行里：  t56 = ?   （sub_831A1B18 被调用过吗）
             t57 = ?   （sub_82CA7538 被调用过吗）
```

| 读数 | 含义 | 下一步 |
|---|---|---|
| `t56=0` | 写者从没跑 | 客机没走到那一步 ⇒ 回到「主线程停在哪」，且要解释方差 |
| `t56≥1, t57=0` | 写者跑了，但产句柄的没跑 | 查 `sub_82CA7538` 的调用条件 |
| `t56≥1, t57≥1`，句柄仍 0 | 产句柄的跑了却返回 0 | 查 `sub_82CA7538` 内部 |
| `t56≥1, t57≥1`，句柄非 0 | 句柄正常 | 回到「谁该置位事件 F8000370」 |

**⇒ 无论哪种情况，下一步都是单点的、可判定的。**

**⇒ 同时必须遵守的纪律（§128 的教训）**：
**一次运行**给不出结论，**至少 8 轮 + 一轮关掉修复的对照**；
而且要先量出「有进展的轮次占比」这个基线，再谈修复效果。
## 130. 标记给出了答案的一半：句柄**不是**拦路虎；真正的拦路虎是「两种形状」

§129 的下一步是「读 tag 56/57」。读出来了。

---

### 130.1 四轮（2 GiB arena，180 s/轮）的读数

| 轮次 | trace 行 | 打开文件 | `0x8330E6FC` | **t56**（`sub_831A1B18` 写者） | **t57**（`sub_82CA7538` 产句柄者） | `NtReleaseSemaphore` |
|---|---|---|---|---|---|---|
| fnwL1-01 | 2,838 | 0 | 0 | — | — | 0 |
| fnwL1-02 | 3,115 | 0 | 0 | — | — | 0 |
| **fnwL1-03** | 16,181 | **366** | **0x000029E2** | **1** | **3921** | 0 |
| **fnwL1-04** | 15,718 | **352** | **0x000029E2** | **1** | **3921** | 0 |

**⇒ 三个结论：**

1. **句柄被正常写进去了**（`0x000029E2`，一个像样的客机句柄值），
   **写者 `sub_831A1B18` 跑了 1 次，产句柄的 `sub_82CA7538` 跑了 3921 次。**
   ⇒ **§127/§129 怀疑的「客机在等一个 NULL 句柄」在有进展的轮次里**不成立**。
   （在退化轮次里它是 0，但那是因为客机**根本没走到**写它的地方。）
2. **产句柄者被调了 3921 次，写者只被调了 1 次。**
   ⇒ 这两个函数**不是一对一**：`sub_82CA7538` 是通用调用，
   `sub_831A1B18` 才是「把句柄存进 `0x8330E6FC`」的那一次。
3. **闸门信号量仍然一次都没被释放**（`NtReleaseSemaphore` = 0，4/4 轮）。

---

### 130.2 两种形状（同一 build，PC 环签名）

**形状 A（有进展）**：worker 的 PC 环
```
sub_82A6F590 → sub_82A7C560 → … → sub_82A70018 → …
```
（= 打开文件 + 二分查找，也就是媒体加载。180 秒走到 366/524 个资产。）

**形状 B（退化）**：**只有一个线程**在跑，PC 环是
```
sub_82C5F950 → sub_82CFCED0 → sub_82C074E8 → sub_824E6E48 → sub_82CFCC28 → sub_82C06AD8 → …
```
⇒ **完全不同的代码族**（0x82C0xxxx / 0x82CFxxxx / 0x824Exxxx），
   客机总共只造了 3 个对象、**没有任何等待**（`WAITPROBE: outstanding=0`），
   也不打开任何文件。

**⇒ 所以「客机卡在哪」这个问题本身就是错的**：它有两个互斥的形状，
形状 B 里客机在**极早期**就停住了，形状 A 里它在**正常加载资产**。

---

### 130.3 现在的判断

| 形状 | 现象 | 判据 |
|---|---|---|
| **A** | 客机在加载 524 个资产（180 s 走到 366 个），写好了句柄，但**闸门信号量始终没释放** | 要么 worker 还没跑到 `sub_8255AE10` 的收尾，要么释放路径根本没被执行 |
| **B** | 客机在极早期（3 个对象）空转，**无等待、无文件操作** | **竞态**：某个线程没有起来，或者某个信号没被送到 |

**⇒ 两条都要查，但 B 更致命**（B 里客机连资产都不加载）。
**⇒ 而 §128 已经量到：** 同一个 build，4 轮里 2 轮是 B。

---

### 130.4 下一步（两个都便宜）

**B 优先**：
* 在 `sub_82C5F950` / `sub_82C074E8` / `sub_824E6E48` 这条初始化链上打标记，
  看它是不是**在等某个信号**（B 形状的 `outstanding=0` 说明它没在等**内核对象**，
  那它就是在**轮询某个字**——和 §126 的 `signal_state` 是同一类问题）。
* 特别注意：`sub_824E6E48` 这个地址在 §125 的 600 秒轮次里也出现在主线程的栈上。

**A 顺带**：
* worker 到底有没有走到 `sub_8255AE10` 的收尾（`sub_82C00E50`）：
  **FN-WATCH 已经监视着 `sub_82C00E50` 和 `sub_82474F98`**，读 census 的 FN-WATCH 行即可
  （它们的 `entries` 现在是 0）。

**⇒ 判据仍然是那三条**：
`NtReleaseSemaphore` ≥ 1 ∧ `WAITPROBE OUTSTANDING` 里 tid=1 消失 ∧ **8 轮里达标轮次的占比**。
## 131. 两种形状统一了：**不是死锁，是客机太慢**；以及慢的根源（大小写不敏感查找是 O(目录大小)）

§130 把 4 轮读数摆出来后，把主线程的栈一映射，**两种形状其实是同一件事的两个阶段**。

---

### 131.1 形状 A（有进展）：主线程已经走到构造函数，在等闸门

`fnwL1-03`（2 GiB arena，180 s）的线程栈：

```
tid=1  主线程
  lr 82465EF8 -> sub_82465EC0      ← ★ 在等（无限）
     823E91D4 -> sub_823E91C0
     8255AEE4 -> sub_8255AE80      ← ★ 构造函数（CTOR）就在栈上
     82A7C7F0 -> sub_82A7C738
     8255EB74 -> sub_8255AE08
     82A6FD50 -> xstart            ← 客机入口

tid=2  worker   lr 82465EF8 -> sub_82465EC0   （在等事件 F8000370）
tid=3  XAM      lr 830EBC38 -> sub_830EBC08
tid=4  XAM      lr 82A7A388 -> sub_82A7A280
tid=5  drainer  lr 82A74744 -> sub_82A746F8
```

**⇒ 形状 A：主线程在 `sub_8255AE80`（构造函数）里调用等待助手，等闸门信号量。**
和 §125.2 的链条一致：worker 的入口函数跑完就会释放那个信号量，
但 worker 还在 `sub_824843E8` 里（等事件 F8000370）。

---

### 131.2 形状 B（退化）：主线程还没走到构造函数，卡在一次字符串比较里

`fnwL1-01`（同 build）：

```
tid=1  主线程
  lr 824E6E94 -> sub_824E6E48      ← ★ 里面有一句 __imp__RtlEnterCriticalSection
     82CFCF10 -> sub_82CFCED0      ← ★ stricmp 的调用者
     82CFCC88 -> sub_82CFCC28
     8240AC5C -> sub_8240AC00
     ...
```

顺着读下去：

```cpp
// sub_82CFCED0 (recomp.54.cpp:26561)  —— 一次哈希表查找
  r28 = IN[8]                                    // hash
  r30 = IN[10] ; r29 = IN[12]
  sub_82C074E8(...)                              // 一次性惰性初始化（建表）
  sub_824E6E48(r4=r28)                          // ★ 进临界区：cs = base + (hash & 0xF) * 28 + 256
  sub_82CFCC28(r3=out, r4=out, r5=r29, r6=r30)

// sub_82CFCC28 (recomp.82.cpp:27161)  —— 比较
  sub_82C06AD8(...)   // 算 hash
  sub_82C01D80(...)   // 查桶
  sub_82CFC648(r3=r30, r4=r29, r5=r28)          // ★ stricmp
```

而 `sub_82CFC648`（recomp.123.cpp:27108）就是 **MSVC 的 `_stricmp`**：
它调用 `sub_82A81080`（isalpha）、`sub_82A810A0`（islower）、`sub_82A83318`（toupper）
——**PC 环里那三个函数在轮流出现，就是这一个字符循环**。

**⇒ 形状 B：主线程在一个 16 桶哈希表的查找里，持有桶锁，做一次大小写不敏感比较。**

---

### 131.3 两个形状的统一解释：**客机还没跑完启动**

* 形状 A：客机已经走完一大段（构造了句柄、开了 366 个资产），**在等闸门**；
* 形状 B：客机还在更早的初始化（哈希表查找）里。

**⇒ 两者都不是「卡死」，而是「还没到」。** 而客机**慢得离谱**：

| 指标 | 实测 |
|---|---|
| 资产打开速率 | **约 2 个/秒**（180 s 走 366 个，清单共 524 个） |
| 单个资产耗时 | ~450 ms |
| 目录规模 | `media/` 524 个 zip；`audio/cars/Engines/Soundbanks/LOD1` **937** 项；`wheels` 297；`cars` 180 |

**⇒ 而 450 ms/个 的来源找到了：宿主的大小写不敏感查找是 O(目录大小)。**

* 清单里 524 个路径**全小写**；卡上的文件是**混合大小写**（`Livery.zip`、`UI.zip`、`cars/ALF_8C_08.zip`…）；
* 所以每次打开都**精确匹配失败** ⇒ 宿主走 `GetInfo()` + **`ListFiles()` 全目录列举**
  （最多 937 项，每项还要 stat 取时间戳）⇒ 几百次 SD 卡访问。

**⇒ 修法（`cutIP-lookupfix.py`）**：宿主内存里的目录树**本来就含有该目录的全部条目**
（`PopulateEntry()` 在 Initialize 时已枚举过），所以**大小写不敏感匹配可以在树里做**，
**完全不碰文件系统** ⇒ 从 O(目录大小) 变成 O(1)。

**⇒ 这一条修的不是「死锁」，是「客机跑不完启动」。**

---

### 131.4 这一节推翻了 §125 的一个说法

§125 说「客机不是死锁而是慢启动」，但同时又给出了一条**完整的死锁链**，
并把「worker 在 `sub_824843E8` 里等事件 F8000370」当成死锁本身。

**⇒ 更准确的说法是**：

```
客机启动极慢（宿主侧的 O(目录大小) 查找 + 928 MiB arena 预算）
  ⇒ 客机走不到「worker 释放闸门信号量」那一步
  ⇒ 主线程在构造函数里无限等闸门
  ⇒ 看起来像死锁
```

**⇒ 「死锁链」是真的，但它不是第一因；第一因是慢。**
（这正是 §126 的镜像修复带来的现象：客机被推前了一段。）

**⇒ 验收判据也要跟着改**：不再是「谁没释放信号量」，而是
**「客机在 240 秒内能不能走完 524 个资产并释放闸门」**。

---

### 131.5 下一步

1. **跑长一点**：资产清单 524 个，按 2 个/秒需要 ~260 秒；
   修完 O(1) 之后应该快两个数量级。
   ⇒ 跑 **3–4 轮 × 240 s**，读「打开的文件数」和 `NtReleaseSemaphore`。
2. **如果还是慢**：下一个嫌疑是 **arena 预算**（已提到 2 GiB）和
   **宿主每次写的 SD 同步**（每页一次 `MMAN place`）。
3. **形状 B 也要治**：它是哈希表查找里的 stricmp，说明客机在**某个字符串比较上花了 180 秒**——
   要么比较的是超长字符串，要么它在**线性扫描一个表**（524 个条目逐个 stricmp ⇒ O(n²)）。
   **⇒ 这一条在宿主修好查找之后可能会自己消失**（因为那正是「按名字逐个比对」的场景）。
---

## 132. 2026-10-23 上午：死锁链终版 + 推翻两条旧结论

本节的每一条都带证据出处。**「已确认 / 大概率 / 推测」分开标注**，不要混用。

### 132.1 「O(1) 查找」修好了「慢」这一层 —— 已确认

`cutHA-rate.py` 读 fnwM1 三轮：

| 轮次 | 时长 | 客机打开的 `game:` 路径 | 速率 |
|---|---|---|---|
| fnwM1-01 | 88 s | 2 | — |
| **fnwM1-02** | **60 s** | **518** | **≈8.6 个/秒** |
| fnwM1-03 | 20 s | 0 | — |

修之前（§131）实测是 **2 个/秒**。⇒ **慢了 4.3 倍**，不是两个数量级。
`cutHA-rate.py` 在 `eden-test/_scratch/`。

### 132.2 「客机在 60 秒后停了」是假象 —— 已确认（重要）

fnwM1-02 的 `fh1_trace.log` / `fh1_call_census.log` / `fh1_crash.log` **同时停在 60 秒**，
看起来像客机死了。**但 Eden 自己的日志证明客机活到了 240.9 秒**：

* `eden_log.RUN.txt` 最后一条时间戳 `[240.902053]`；
* `/fh1_trace.log` 的 `GetFileTimeStampRaw` 调用**从 60 秒一直持续到 240 秒**
  （`cutHE-edentime.py`：每 10 秒 490–680 次，直到最后）；
* Eden 日志里 60 秒之后**只剩两类事件**：`HW.Memory Unmapped` 和 `Service.FS` 的 stat。

**⇒ 结论：客机没死。是宿主自己的心跳线程 wedge 了**（它同时负责 flush
`fh1_trace.log`、写 census、写 crash 心跳），所以「读数消失」不是「客机停止」。

**⇒ 这条必须写进判据**：**`alive N s` 不是墙钟。**
`fh1_switch_main_extdata.cpp` 的心跳按「循环次数 / 30」计数，每轮睡 1/30 s；
线程被饿死时这个计数**落后于真实时间**。fnwM1-02 打印 60 s，实际跑了 240 s。
**⇒ 「alive 60 s」不能当作「客机在 60 秒时停了」的证据。**

### 132.3 死锁链终版 —— 已确认（与 §125/§130 的版本不同）

客机侧代码（机械解码，见 `cutFD-body`）：

```
sub_8255AE80  (构造函数, recomp.186.cpp:3992)
  ...
  4064  addi r3,r11,25604      // r3 = 0x832E6404   ← 闸门句柄槽
  4066  bl 0x823e91c0         → sub_823E91C0
sub_823E91C0 (recomp.175.cpp:3)
  23    lwz r3,0(r3)           // r3 = *(0x832E6404) = F80003C4
  25    bl 0x82465eb8          → sub_82465EC0 → NtWaitForSingleObjectEx(F80003C4,1,-1)
```

```
sub_8255AE10 (worker 入口, recomp.133.cpp:3593)
  3644  bl 0x824843e8          // 巨型初始化，ent=1 / ext=0，从不返回
  3664  addi r3,r11,25604      // r3 = 0x832E6404
  3666  bl 0x82c00e50          → sub_82474F98 → __imp__NtReleaseSemaphore(F80003C4)
```

**⇒ 主线程在构造函数里等 worker；worker 要先做完 `sub_824843E8` 才去释放那个信号量。**
`NtReleaseSemaphore` 至今 **0 次**（每一轮都是）。

**⇒ 所以「死锁」的真正内容只剩一条**：`sub_824843E8` 为什么不返回。

### 132.4 ★推翻 §130：闸门句柄槽是 0x832E6404，不是 0x8330E6FC

§130 写的是「句柄 0x8330E6FC 实际写入 0x29E2（不是 NULL）」，并把
`0x832E6404` 当成「仪器猜错的地址」。

**⇒ 这个修正是反的。** 用**原版 360 映像**（`fh1_image_82000000.bin`，大端）
做机械交叉引用扫描（`cutHI-origcmp.py`，扫全部 5,799,936 条指令，跟踪
`lis rA,SIMM` 基址）：

```
target guest VA 832E6404   hits=4
   @ 8255AE60   addi->... r3,r11,25604     ← 构造函数：sub_823E91C0 的实参
   @ 8255AEDC   addi->... r3,r11,25604     ← worker 尾部：sub_82C00E50 的实参
   @ 8315E8C0 / 831DB91C  同样的 addi
target guest VA 8330E6FC   hits=2
   @ 8279EB50   lwz r5,-6404(r11)
   @ 831A1B34   stw r3,-6404(r11)         ← 另一个句柄变量
```

**⇒ 0x832E6404 是「被当作指针传给函数」的槽（不是直接 stw），0x8330E6FC 才有真正的写者+读者。**
两个都是真实变量，但**闸门是 0x832E6404**。

**⇒ 宿主读数（`cutHJ-slot.py`）证实**：

```
fnwM1-02:  SLOT 832E6404 = F80003C4   x46     （前 13 拍是 0，之后一直是 F80003C4）
fnwM1-01:  SLOT 832E6404 = F80003C4   x76
fnwM1-03:  SLOT 832E6404 = F80003C4   x7
```

**⇒ 句柄槽 == 主线程等的那个句柄 F80003C4，一模一样。管道是对的。**
**⇒ §130 那条「句柄不是 NULL」的结论虽然对，但说的不是闸门那个句柄。**

### 132.5 两个候选阻塞点被排除 —— 已确认

| 候选 | 判据 | 读数 | 结论 |
|---|---|---|---|
| `sub_824843E8` 里对字节 **0x8321F804** 的自旋（`fh1_spinflag_report`） | 该字节是否变成非零 | **每一拍都是 1**（fnwM1-01/02/03 全同） | **不是阻塞点** |
| `sub_825109E8` 的表遍历（步长 40，出口 `*(r20+36)`） | `fh1_tblwalk_probe` | **`TBLWALK enters=0 calls=0`** | **根本没进去** |

### 132.6 真正的热循环：惰性初始化环 + 4854 次 `_stricmp` —— 已确认

census 最后一拍（fnwM1-02，59 拍）的函数计数：

```
sub_8240AC00  entries=14386   cycle[0] 惰性初始化包装
sub_8240AA48  entries=14386   cycle[1]
sub_8240A9D8  entries=33817   cycle[2]
sub_8240ACB0  entries=14352   cycle[3]
sub_8240A7E8  entries=24066   cycle[4] 守卫：读写 0x8330F004
sub_82410630  entries=14352   cycle[5] 每趟 RtlEnter/RtlLeave
sub_8240A2F0  entries=24066   cycle[6] TLS 取值
sub_82C0F6C0  entries=14384   cycle[12] 尾跳回 cycle[0]
sub_82CC6478  entries=1       被守卫的那份真正的工作（35x244 临界区初始化表）
--- 字符串比较 ---
sub_82A81080  entries=105080  isalpha
sub_82A810A0  entries=96170   islower
sub_82A83318  entries=49408   toupper
sub_82CFC648  entries=4854    _stricmp（每次约 21 次 isalpha + 20 次 islower + 10 次 toupper）
sub_82C01D80  entries=758     已知调用者：查桶
sub_82C06AD8  entries=454
```

**⇒ 客机一分钟里做了 4854 次 `_stricmp`，每次约 50 次字符分类调用。**
**⇒ 而 Eden 日志同期报出 13,552 次 `Unmapped Read8`，地址正好是 0x1,0x2,…,0x10**
（`cutHC-eden.py`：每个地址各 847 次，t=36.9 s 起持续到结束）。

**⇒ 客机在拿两个无效指针比较字符串。**

### 132.7 哈希表布局（机械解码，可被宿主直接读）

* `sub_82C06A58`（建表，recomp.184.cpp:23837）：清 **16 个桶 × 16 字节**，
  再在 `base+256` 起初始化 **16 个 28 字节临界区**。
* `sub_82C01D80`（查桶，recomp.203.cpp:25591）：
  `entry = chain + (hash & 0xFFF) * 12` ⇒ **表项步长 12 字节**，表项 +0 是 key 指针。
* 表基址：`sub_82C074E8` 的 `lis r11,-31932` + 11080 ⇒ **0x83442B48**。
  初始化标志 `lis r10,-31932` + 11784 ⇒ **0x83442E08**。

**⇒ 这张表在宿主侧可以直接读**（`mem->TranslateVirtual`），不需要改客机 TU。

### 132.8 本轮动作：加宿主侧 `HASHTBL` 探针

问题只有两个，答案不同则修法不同：

* **表是空的**（每个查找都 miss ⇒ 客机无限重试）；
* **表满了但 key 指针是垃圾**（每个查找都在比较无效内存 ⇒ 就是 0x1..0x10）。

`fh1_hashtable_report()` 每拍打印：16 个桶的 `count:chain`、第一个表项的
`key` 指针及其**是否可映射**、以及初始化标志。

**⇒ 探针只读，不写；每拍约 40 次 TranslateVirtual，成本可忽略。**

### 132.9 本节结论

* **死锁本身仍未打破**：`NtReleaseSemaphore` 至今 0 次。
* **但链条已经缩到一条**：`sub_824843E8` 不返回。
* **两个曾经的头号嫌疑（0x8321F804 自旋、表遍历）已排除。**
* **新的头号嫌疑：名字→位置哈希表为空或 key 指针是垃圾。**
* **上一轮「慢」这一层已经解决**（2 → 8.6 个/秒），**它不是死锁的第一因了**。


---

## 133. 哈希表：布局解码 + 探针第一次读错字段

### 133.1 第一个 HASHTBL 探针的读数（fnwN1-01，60 拍）

```
init-flag values : {'00000000': 13, '00000001': 47}
distinct bucket rows: 2
   x13   0:00000000 ×16          ← 前 13 拍表还是空的
   x47   771801568:2E00C2C4 ...  ← 之后 16 个桶全部非空
```

**⇒ 表确实被建起来了**（初始化标志 0 → 1），**16 个桶全部有链**。

### 133.2 ★但这一版的字段映射是错的

第一版探针把 `bucket+8` 当成链头、`entry+0` 当成 key 指针，于是读出「key = 0x00000000」
（看起来像 NULL key）。**这个结论是错的**，必须按客机代码重新解码。

**插入函数 `sub_82C06AD8`（recomp.180.cpp:24761）**：

```
24803  bl 0x82cfc530        // r31 = hash = 解析器(字符串)
24811  if (hash == 0) → *(u16*)r22 = 0; 直接返回      ← 哈希为 0 就不插
24830  r9 = hash & 0xF                                  ← 桶号
24834  r11 = r9 * 28 ; r27 = table + r11 + 256          ← 桶的临界区
24852  r11 = (hash << 4) & 0xF0 ; r29 = table + r11      ← 桶地址
24862  lwz   r9,4(r29)        → bucket[+4] = 末项指针
24864  lwzx  r11,r11,r28      → bucket[+0] = 首项指针
24866  subf  r9,r11,r9
24868  divw  r25,r9,r6        → r25 = (末-首)/12 = 表项数
24875  lwzx  r8,r6,r11        → r8  = 表项[+0] = 哈希
24892  lhz   r8,6(r9)         → r8  = 表项[+6] = key 长度
24900  lwz   r9,8(r9)         → r9  = 表项[+8] = **key 指针**
24904  lbz   r7,0(r9) / lbz r5,0(r8)   ← 逐字节比较 key 与传入串
```

**查表/释放函数 `sub_82C01D80`（recomp.203.cpp:25591）**：

```
25657  r11 = (hash << 24) & 0xFFFFF0        ← 桶偏移 = 桶号 * 16
25659  r10 = (hash & 0xFFF) * 12
25661  lwzx r11,r11,r31                     → bucket[+0] = 首项指针
25663  add   r11,r11,r10                    ← **直接按下标取表项**
25665  lhz   r10,4(r11)                     → 表项[+4] = 引用计数
25667  addis/addi/clrlwi/sth                → 引用计数减 1 并写回
25677  if (计数 == 0) → sub_82C01C90(table, 字符串)   ← 这里才做字符串比较
```

**⇒ 表项布局（12 字节）**：

| 偏移 | 含义 |
|---|---|
| +0 | 哈希（u32） |
| +4 | 引用计数（u16） |
| +6 | key 长度（u16） |
| +8 | **key 指针** |

**⇒ 桶布局（16 字节）**：`+0` = 首项指针，`+4` = 末项指针，表项数 = (末−首)/12。

### 133.3 ★由此得到的新嫌疑：查表按下标直接取，**没有边界检查**

`sub_82C01D80` 用 **`(hash & 0xFFF) * 12`** 作为**字节偏移**直接索引桶内的表项数组。
**它不检查这个下标是否落在桶的实际表项数内。**

**⇒ 如果某个桶的表项数少于 `(hash & 0xFFF) + 1`，查表就会读到数组之外的内存**，
把它当成表项，于是 `表项[+8]` 是一个**垃圾指针** ⇒ `_stricmp` 拿它去比较
⇒ Eden 报的 `Unmapped Read8 @ 0x1..0x10` 正是这种形状。

**⇒ 两个必须量出来的数**：
1. 每个桶**实际**有多少表项（探针现在打印首/末指针 ⇒ 表项数）；
2. 客机算出的 `hash & 0xFFF` 有没有超过这个数。

### 133.4 另一条并列嫌疑：插入被「哈希为 0」挡住

`sub_82C06AD8` 里 **`hash == 0` 就直接返回、一个表项都不插**。
而哈希来自 `sub_82CFC530`（客机自己的**字符串解析器**）。
STRPROBE 读数：解析器被调用 **980 次、参数非 NULL、涉及的页全部可读**
⇒ 解析器不是崩在空指针上，但**它返回 0 的比例**还没有量。

**⇒ 两个嫌疑都需要「桶的表项数 + 哈希值分布」才能分开。**
**⇒ 探针第二版（已编进 NRO）打印：每桶的表项数与首/末指针、表项[+0] 的哈希、
表项[+6] 的长度、表项[+8] 的 key 指针，以及 key 字符串本身（前 48 字节的可见字符）。**

### 133.5 顺带修掉的仪器缺陷：构建脚本的假失败

`cutHM-build.sh` 原来用 `strings -a ... | grep -q 'HASHTBL'` 判断探针是否进了 NRO，
在 `set -o pipefail` 下 **`grep -q` 命中即退出 ⇒ `strings` 收到 SIGPIPE ⇒ 整条管道返回 141**
⇒ **脚本报告「探针没进 NRO」，而探针其实就在里面**（用 `cutHN-nrostr.py` 二次独立核对才发现）。
改成「先重定向到文件，再 grep 文件」。
**⇒ 这已经是本项目第三次栽在「管道的退出码不是最后一个命令的退出码」上**（前两次在 §101/§116）。


---

## 134. HASHTBL 探针读数：哈希表建起来了，但查表命中的是**空槽**

### 134.1 读数（fnwP1-01，89 拍；探针第二版，字段映射已按客机代码修正）

```
init-flag values : {'00000000': 9, '00000001': 80}
e0@2E00C1E0 hash=00000000 len=0 key=820DC960 keymapped=1 keytext=""
b: 18:2E00C1E0-2E00C2B8   14:2E00C5A0-2E00C648   20:2E00E3F0-2E00E4E0
   16:2E00C4B0-2E00C570   12:2E00B3C0-2E00B450    9:2E007070-2E0070DC
   13:2E00B0A0-2E00B13C   12:2E00B000-2E00B090   15:2E00C0F0-2E00C1A4
   22:2E00E150-2E00E258   16:2E00C870-2E00C930   22:2E00E2A0-2E00E3A8
   16:2E00C3C0-2E00C480   19:2E00C780-2E00C864   28:2E00E000-2E00E150
   16:2E00C2D0-2E00C390
```

**⇒ 表确实建好了**（初始化标志 0 → 1，第 9 拍之后一直为 1）。
**⇒ 16 个桶每个只有 9–28 个表项**（合计 ≈ 288 个）。
**⇒ 桶 0 的首项 `hash = 0`、`len = 0`** —— 按插入函数的规则，
**`hash == 0` 的槽是「从未被写入的空槽」**（插入时 `hash==0` 直接返回，一个都不插）；
而它的 `+8` 字段却是个野指针 `0x820DC960`，指向一个**空字符串**。

### 134.2 ★根因形状（已确认到「机制」层）

`sub_82C01D80` 的取项方式：

```
entry = bucket[(hash>>12)&0xF].first + (hash & 0xFFF) * 12
```

**⇒ 下标由哈希的 12 位决定（0–4095），而桶里只写入了 9–28 个表项。**
**⇒ 绝大多数查表会落到一个从未被写入的槽**：那里的 `hash` 字段是 0、
`+8` 字段是野指针。客机随后拿这个野指针去做字节比较 ⇒
**Eden 报的 `Unmapped Read8 @ 0x1..0x10` 正是这个形状**。

**⇒ 至此，因果链是完整的**：

```
客机要查一个字符串 → 该字符串的哈希槽从没被写过（表里没有它）
  → 拿到野 key 指针 → 逐字节比较走到未映射内存
  → 比较永远不匹配 → 客机无限重试
  → sub_824843E8 永不返回
  → worker 永远到不了 NtReleaseSemaphore
  → 主线程在构造函数里永久等闸门
```

### 134.3 剩下的问题变成一句话：**那个字符串为什么没被插进表里？**

两条并列候选，必须分开：

* **(A) 插入被「哈希为 0」挡住**：`sub_82C06AD8` 里 `hash == 0` 直接返回。
  哈希来自客机自己的解析器 `sub_82CFC530`。STRPROBE 读数：
  解析器被调 **980 次、参数非 NULL、涉及的页全部可读**
  （样例：`STR[0] ptr=820062E4 len=22 site=82C06AF8`，`site` 正是
  `sub_82C06AD8` 调解析器的那一点，字符串首 9 字节 `49 41 43 48 49 45 56 45 4D`
  = `"IACHIEVEM"`，取自原版映像）。
  **⇒ 但「解析器返回 0 的比例」始终没有量过。**
* **(B) 字符串根本不在客机的数据里**（例如它来自 DVD 的目录/内容索引，
  而宿主的 `\Device\Image` 从来没有注册过）。

### 134.4 一条被顺手纠正的自我错误

用「重编译的第 N 条指令 = 原版基址 + 4N」去和原版映像逐条比对是**无效的**：
重编译的函数体按编译器布局发射，**块顺序不等于原版地址序**（`loc_` 标签只覆盖跳转目标）。
§132.4 的地址终审没有踩这个坑，因为它是**整映像扫描 + 基址追踪**（与排版无关）。
**⇒ 今后比对具体指令，必须先拿到那条指令的原版地址**（从 `ctx.lr` / `loc_` 标签反推），
或者干脆用整映像扫描。

### 134.5 下一步（按代价从低到高）

1. **量解析器的返回值分布**（最便宜）：在 `sub_82CFC530` 的返回点加一个
   客机侧探针，打印返回的哈希值与是否为零；若绝大多数是 0 ⇒ (A) 成立。
2. **量查表的下标与桶内实际表项数**：在 `sub_82C01D80` 打印
   `(hash & 0xFFF)` 与 `bucket.last - bucket.first`，若下标 ≥ 表项数 ⇒ 确认越界命中空槽。
3. **给 `\Device\Image` 注册真实卷**（若 1、2 指向 (B)）：
   宿主已有 `StfsContainerDevice`（完整 STFS 读取器）与 `DiscImageDevice`，
   编了但 `Runtime::SetupVfs` 从不注册；`default.XEX` 就是 XEX2 容器。


---

## 135. fnwP1 三轮：哈希表读数 **3/3 逐字相同**

| 轮次 | 结局 | HASHTBL 拍数 | 表状态 |
|---|---|---|---|
| fnwP1-01 | TIMEOUT 240 s | 89 | init 0→1；16 桶：18,14,20,16,12,9,13,12,15,22,16,22,16,19,28,16 |
| fnwP1-02 | **EXIT=0 @191.9 s** | 54 | **完全相同** |
| fnwP1-03 | **EXIT=0 @194.4 s** | 55 | **完全相同** |

**⇒ 三轮的桶计数、桶首/末地址、首个表项的 `hash=0 / len=0 / key=820DC960` 全部逐字相同。**
**⇒ 这不是随机波动，是确定性行为**（对比 §131 的「同 build 轮间方差是数量级」——
本轮换了探针之后，读数反而完全确定，说明**卡住的位置是确定的**，
之前看到的「方差」很可能来自仪器/观察窗口，不是客机行为）。

**⇒ 另记**：第 2、3 轮客机在 **192–194 秒自行退出**（EXIT=0），第 1 轮跑满 240 s。
**⇒ 这个「客机自己退出」是新的可观测事件，必须查**（退出码 0 ⇒ 可能是
客机走到了自己的退出路径，也可能是模拟器侧的问题）。Eden 日志里对应时刻的
`GetFileTimeStampRaw` 与 `Unmapped` 计数要读一遍。


---

## 136. 哈希函数本体：它是 CRC-32，表是完好的；顺带撤回一个我自己提出的错误警报

### 136.1 `sub_82CFC530` 是一段 CRC-32 式的散列

客机侧代码（recomp.15.cpp:27647）：

```
27658  fh1_str_probe(r3 的字符串, 48, 调用点 lr, 环)      ← 已有钩子
27663  r8 = r3
27667  if (r3 == 0) return;                             ← 返回 0
27669  r10 = *(int8*)r8        （首字符，符号扩展）
27670  r11 = -1                                     （种子）
27677  r9 = 0x832B0000 - 6200 = 0x832AE7C8          ← 字符分类表（字节）
27684  r5 = (r11 << 24) & 0xFFFFFF = r11 >> 8
27686  r6 = r9 - 1024 = 0x832AE3C8                  ← 256 项 u32 随机化表
27692  r11 = ctype[ch] ^ r11
27697  r11 = (r11 << 2) & 0x3FC                      ← (r11 & 0xFF) * 4
27699  r11 = TABLE[r11]                             ← 查 256 项 u32 表
27701  r11 = r11 ^ r5
27707  r3 = ~r11                                    ← 返回值
```

**⇒ 空串的返回值是 `~(-1) = 0`**（首字符为 0 时直接跳到结尾，种子保持 -1）。

### 136.2 随机化表 = 标准 CRC-32 表（完好）

机械解码（`cutHT-hashaddr.py`，逐行数据流）：

```
r9 = 0x832B0000 → addi -6200 → 0x832AE7C8   （字符分类表）
r6 = r9 - 1024          → 0x832AE3C8   （256 项 u32 表）
原版映像 0x832AE3C8: 00000000 77073096 EE0E612C 990951BA 076DC419 706AF48F
                      E963A535 9E6495A3 ...      256 槽中 255 非零
```

**⇒ 这是教科书式的 CRC-32 (IEEE 802.3) 查找表。**
**⇒ 散列的两张表都是好的，客机的散列函数没有坏。**

**⇒ 重要推论**：CRC-32 的低 12 位是均匀分布的。
而查表 `sub_82C01D80` 用 **`(hash & 0xFFF) * 12`** 作为**字节偏移**去索引桶内的表项数组，
**桶里却只有 9–28 个表项** ⇒ **约 99% 的查表会落到数组之外**。

**⇒ 这与 §134 的读数完全自洽**：桶 0 首项 `hash=0 / len=0 / key=820DC960`，
正是「一个从未被写入、只残留了野指针的槽」。

### 136.3 ★撤回一个我自己提出、并且差点当真的错误警报

我在 §134 之后提出过：「**重编译器的 `clrlwi` 语义反了**」——
理由是客机代码里 `clrlwi r28,r4,20` 被编译成 `r4 & 0xFFF`（保留低 12 位），
而 PPC 架构规定 `clrlwi rA,rS,n` = `rlwinm rA,rS,0,n,31`（保留**高** n 位）。

**⇒ 用原版映像审计（`cutHW-clrlwi-audit.py`）后，这个警报不能成立，撤回。**

审计结果：9 个 TU 里 1282 个 `clrlwi` 站点中，
**397 处「原版 = 保留低位 ⇒ 重编译忠实」**、79 处「原版 = 保留高位 ⇒ 疑似反转」、
802 处「两种编码都找不到」、4 处歧义。

**⇒ 但这个判据本身有缺陷**：它**只按 32 位字在全映像里搜，不带地址**，
所以「79 处反转」是**假阳性**（那些 KEEP-TOP 的字在别处也存在）；
「802 处找不到」则是因为**重编译的寄存器分配与原版不同**。
**⇒ 这个审计无法区分，必须先拿到每条指令的原版地址。**

**⇒ 全局直方图（原版）**：
`rlwinm sh=0` 中 `me=31`（保留高位）形式 329 处，
`mb=0`（保留低位）形式 709 处，`mb=0,me=0`（保留最低 1 位）598 处（最常见）。
**⇒ 原版两种形式都在用，比例也不支持「单边反转」的指控。**

**⇒ 结论：没有证据表明重编译的 `clrlwi` 有问题。这条线到此为止。**
（教训与 §132.4 同源：**「仪器/读数与客机代码对不上」时，先证明是客机错、还是自己错。**）

### 136.4 下一个决定性实验（只改 2 个客机 TU）

要判「查表下标越界」是不是真的，**必须由客机自己说**：

| 探针 | 位置 | 打印什么 | 能判什么 |
|---|---|---|---|
| P1 | `sub_82C06AD8`（recomp.180） | 散列 r31、字符串指针、**表项实际写入的地址** | 插入是「追加到末尾」还是「写到 `first + (hash&0xFFF)*12`」 |
| P2 | `sub_82C01D80`（recomp.203） | 散列实参、算出的下标、算出的表项地址、`bucket[+0]`/`bucket[+4]`、表项的 hash/len/key | 下标是否越界、越界后读到什么 |

**⇒ 两种结果的含义完全不同**：
* 若插入**写到 `first + (hash&0xFFF)*12`** ⇒ 桶数组本就是 4096 槽预分配，
  `bucket[+4]` 不是「已用末尾」⇒ §134 的「表项数 9–28」读数要重新解释，
  **问题变成「为什么槽里没写进去」**；
* 若插入**追加到末尾** ⇒ 查表的下标与插入方式**根本不匹配**，
  ⇒ 查表读到的必然是数组外的内存 ⇒ **根因确立**，
  而修法是查清「原版为什么不会这样」。


---

## 137. 哈希表的完整设计解开了；★再撤回一次「越界」理论

### 137.1 三个函数的分工（机械解码）

| 函数 | 作用 |
|---|---|
| `sub_82CFC530`（recomp.15） | **散列函数**：CRC-32 式，种子 −1，返回 `~seed`；空串 ⇒ **返回 0** |
| `sub_82C06AD8`（recomp.180） | **插入** |
| `sub_82C01D08`（recomp.92） | **按组合值定位槽并把引用计数 +1** |
| `sub_82C01D80`（recomp.203） | **按组合值把引用计数 −1**，归零时回调 `sub_82C01C90` |

**插入（`sub_82C06AD8`）**：

```
hash = 散列(字符串)            ← site 0x82C06AF8
if (hash == 0) → 直接返回，**一个表项都不插**
桶号 = hash & 0xF
槽号 = 桶内扫描（槽 1..count-1）找到的第一个 hash 字段为 0 的空槽
     或 hash 与字符串都相同的已有槽
entry = bucket[+0] + 槽号*12
entry[+0] = hash ; entry[+4] = 引用计数 ; entry[+8] = key 指针
返回值 = (桶号 << 12) | 槽号        ← 组合值
```

**定位（`sub_82C01D08(table, 组合值)`）**：

```
槽号   = 组合值 & 0xFFF
桶偏移 = ((组合值 >> 12) & 0xF) * 16
若 槽号 == 0 → **直接返回，什么都不做**（槽 0 是保留槽）
entry  = bucket[+0] + 槽号*12
entry[+4] += 1                     （引用计数）
```

### 137.2 ★撤回「查表下标越界」理论

§134/§136 我推断：查表用 `(hash & 0xFFF)`（0–4095）去索引只有 9–28 个表项的桶，
所以几乎必然越界。

**⇒ 这是错的，撤回。** 解析函数的实参**不是 CRC-32 散列**，
而是插入函数返回的**组合值 `(桶号<<12)|槽号`**；
**槽号是插入时扫描得到的槽位，不是散列的低 12 位。**
⇒ 插入与定位**用的是同一个槽号**，**结构上自洽**。
⇒ §136 那条「CRC-32 低 12 位均匀 ⇒ 99% 越界」的推论，**前提就是错的**。

**⇒ 这已经是本项目第三次「自己的读数与客机代码对不上」**：
第一次（§118）把 15 秒窗口当成整轮；第二次（§132.4）把两个句柄变量搞反；
第三次（这里）把「组合值」当成了「散列」。
**⇒ 共同教训：客机的数据流必须整条读完（读一半必然读错），而且**要读的那一段
必须包含「这个值是谁算出来的」**。

### 137.3 桶描述符其实有**三个**指针

`sub_8261E660`（recomp.30，桶数组的增长/扩容函数）同时读 `bucket[+4]` 与 `bucket[+8]`：
`+0` = 首项指针、`+4` = 已用末端、`+8` = **很可能是分配末端（容量）**。
**⇒ 我第一版探针只读了 `+0`/`+4`，于是把「已用数 9–28」当成了「桶容量 9–28」**
—— 又是同一种「猜布局」的错。探针第二版已改为打印 `used/capacity`。

### 137.4 现在真正的嫌疑：按字符串查表的那条路

插入时比较字符串是**逐字节、区分大小写**的（24904–24922）；
而 FN-WATCH 记录的 `_stricmp` 风暴在**按字符串查找**那条路上
（`sub_82C01C90`，由 `sub_82C01D80` 在引用计数归零时回调）。

**⇒ 与此同时，有一个已经确认的机制性缺口**：

```
空串 ⇒ 散列 = ~(-1) = 0 ⇒ 插入被「hash==0 直接返回」挡住 ⇒ 空串永远进不了表
⇒ 每次查空串都必然失败 ⇒ 客机无限重试
```

**⇒ 而客机确实在反复查一个空串**：`STR[]` 环里重复次数最高的一行是
`ptr=820DC960 len=0 site=82C06AF8`（×1554）。
原版映像该处是 `00000000`，紧跟着才是 `"XTS Transport"`
（`0x820DC964`）—— **客机递给散列函数的是一个指向零字的指针**。

**⇒ 三个候选（必须分开验）**：
1. **空串本身就是那张表的合法 key**（表里有一个 key 指向 `0x820DC960` 的槽，
   见 §134：桶 0 首项 `key=820DC960`）⇒ 客机在查它，
   而**散列为 0 ⇒ 插入被拒 ⇒ 永远查不到** ⇒ **这是一个自相矛盾的死结**。
2. 客机把**指针指错了 4 字节**（本该是 `0x820DC964` 的 "XTS Transport"，
   实际传了 `0x820DC960` 的零字）⇒ 那是**客机侧的表项数据错误**，
   指向「这张表的某个字段没有被正确填上」。
3. 桶数组容量不足（`used/capacity` 一读便知）。

**⇒ 下一步读数**：`bucket[+8]`（容量）＋ 16 个桶的 `used/capacity`
（探针已改好并在本轮构建中）。若容量远大于 used，
则候选 3 出局，**候选 1/2 变成主线**：要么空串的 key 本该指向
`0x820DC964`（4 字节错位），要么这张表的 key 字段是宿主没填的。


---

## 138. ★第一因浮出水面：`XFileSectorInformation` 是个用**路径哈希冒充 LBA** 的 stub

### 138.1 热循环正中间的那个函数

fnwQ1-01 的线程快照（60 拍）：

```
tid=3（worker，入口 0x8255AE10）
   hb#16..hb#58  lr=830EBC38  r31 = 2E019180 → 2E02FA80 → … → 2E08D780
   hb#59         lr=82A6DD08  r30=00FFFFFF
```

**⇒ worker 90% 的拍数停在 `0x830EBC38` = `XFileSectorInformation` 的调用点；
`r31` 每个资产前进一格（0x2E019180 → 0x2E08D780，43 秒 43 个 ⇒ **约 1 个/秒**）。**

**⇒ 524 个资产要 ~520 秒，而一轮只有 240 秒 ⇒ `sub_824843E8` 走不完
⇒ worker 永远到不了 `sub_82C00E50`
⇒ `NtReleaseSemaphore` 恒为 0
⇒ 主线程在构造函数里永久等闸门
⇒ 「死锁」。**

**⇒ 这一层又是「慢」，不是「死锁」。**

### 138.2 那个 stub（宿主侧，`xboxkrnl_io_info.cpp:156`）

```cpp
case XFileSectorInformation: {
  // cutFW: WHICH file, and WHICH guest function asks.  Once per handle: the
  // guest issues this query 264 times on the same file inside its retry
  // loop, and the caller is not in the recompiled guest, so the lr is the
  // only handle we have on it.
  REXKRNL_DEBUG("Stub XFileSectorInformation!");
  auto info = info_ptr.as<uint32_t*>();
  size_t fname_hash = rex::memory::hash_combine(82589933LL, file->path());
  *info = static_cast<uint32_t>(fname_hash ^ (fname_hash >> 32));
  out_length = sizeof(uint32_t);
  break;
}
```

**⇒ 语义上 `XFileSectorInformation` 应当返回「首个数据簇的 LBA」；
宿主返回的是**路径哈希**。**
**⇒ 客机拿这个值当位置用 ⇒ 位置错 ⇒ 读到的不是它要的东西 ⇒
客机**在同一个文件上重试 264 次**（cutFW 自己的注释）⇒ 每个资产 ~1 秒。**

**⇒ 这就是第一因：一个可以修的宿主 stub。**

### 138.3 这一轮同时把三个候选排除了

| 候选 | 读数 | 结论 |
|---|---|---|
| 哈希表「查表下标越界」 | 桶容量实测 **9–28 槽**（1.5× 增长），槽号来自插入时的扫描 ⇒ 解析函数用组合值 `(桶<<12)\|槽` 取槽 ⇒ **结构自洽** | **出局** |
| 「key 指针越界」 | 合法区间机械解码 = **[0x80000000, 0x8BFFFFFF]**（192 MiB）⇒ 映像串全部合法，客机堆 0x2E000000 在其上 ⇒ **该 free 的 free、该留的留** | **出局** |
| 「惰性初始化守卫不触发」 | 守卫 `sub_8240A7E8` 是正确的 test-and-set（读 0x8330F004 → 置 bit0 → 干活），而 `sub_82CC6478 entries=1` ⇒ **确实只干了一次** | **出局** |

**⇒ 并且阻塞点**前移**了**：`sub_825109E8` 在 fnwQ1-01 里 **ext=1（已返回）**，
现在唯一不返回的是 `sub_824843E8`（而它不返回的原因就是资产遍历太慢）。

### 138.4 修法（按代价从低到高）

1. **先量**：客机拿这 4 个字节之后做什么？加一个客机侧探针（在 `0x830EBC38` 的返回点）
   打印**收到的值**与**它随后用于的操作**。
   **（诊断优先：值可能只被用作「存在性检查」，也可能是 seek 基准，处置完全不同。）**
2. **再修**：把 stub 换成**诚实的首簇 LBA**。
   * 若文件来自 `default.XEX`（STFS 容器）⇒ 用真实的簇号；
   * 若是 SD 卡上的普通文件 ⇒ 给一个**稳定**的簇号
     （例如按簇大小与文件长度算出，与 `XFilePositionInformation` 的
     `file->position()` 语义一致），**而不是路径哈希**。
   **⇒ 关键不是「更像真的」，而是「稳定且自洽」**：客机会拿它做
   「读回的位置是否等于我期望的位置」这类校验，路径哈希不满足任何单调性。
3. **验收**：资产速率从 ~1/秒 变成 ~8.6/秒（fnwM1-02 打开 518 个 zip 用 60 秒）
   ⇒ 524 个资产 ~60 秒 ⇒ 一轮 240 秒足够 ⇒ **闸门应当被释放**
   ⇒ `NtReleaseSemaphore ≥ 1` ∧ `OUTSTANDING` 里 tid=1 消失。
   **⇒ 同时量「同一个 handle 的 XFileSectorInformation 次数」：应当从 264 降到 1。**

### 138.5 附带记录

* fnwQ1-01 出现了一个**新线程 tid=6**（入口 `0x82E217A0`，等 `F80014C8`），
  fnwM1 各轮里没有。**⇒ 线程拓扑本身随轮次变化，要持续跟踪。**
* worker 在 `NtCreateSemaphore`（`0x82A6DD08`）处的 r30：fnwM1-02 是 `0x7FFFFFFF`，
  fnwQ1-01 是 `0x00FFFFFF`（信号量的 limit 参数）⇒ **同一个调用点的实参在变**，
  值得单独看。
* fnwM1-01 里 97.9% 的散列落在合法区间（映像串），
  fnwP1-02 里只有 20.5%（客机堆上的串，site `0x82C716AC` = 按字符串查表那条路）
  ⇒ **两轮卡在不同阶段**，「形状 A / 形状 B」的本质是这个阶段差。


---

## 139. 修正 §138 的机制描述，并找到「为什么每个资产都去查扇区信息」

### 139.1 客机侧调用链（静态读出，recomp.5.cpp:25095–25155）

```
sub_825109E8 → sub_82C70B50 → sub_82C04248(路径, …) → 返回句柄 r29
  r11 = *(r20 + 28736)          ← 一个**全局**，记作「期望句柄」
  if (r11 != r29) → 普通路径:  *(r31+248) = 0            （不查扇区信息）
  else          → 特殊路径:  sub_82C02730(handle) →  *(r31+248) = 返回的 LBA
                        然后 sub_82C022A0(handle) 关闭文件
```

**⇒ ★修正 §138**：扇区信息**不是「每个资产查一次」**，
而是**只有当新开的句柄与那个全局相等时才查**。
**⇒ 客机为什么会对 264 个资产都走特殊路径？⇒ 因为宿主会复用句柄值。**

### 139.2 宿主确实复用句柄值

`fh1_handle_census.log`（fnwM1-01）：

```
REL   seq=2367 handle=F8001478 slot=1310   kind=File(3)
ALLOC seq=2368 handle=F8001478 slot=1310   kind=Semaphore(8)   ← 同一个句柄值，不同对象
```

**⇒ 句柄是对象表的下标，释放后会被立刻复用（这是正常语义）。**
**⇒ 客机手里那个全局保存的是「我期望的那个文件的句柄」；
一旦那个文件被关掉、槽被复用给下一个文件，客机比较的就是
「新文件的句柄 == 我记忆里的旧句柄」⇒ **偶然相等 ⇒ 误判成特殊文件。**
**⇒ 于是每个资产都去查一次 XFileSectorInformation。**

### 139.3 于是 §138 的第一因描述修正为

```
宿主关闭文件后立刻复用句柄值
  → 客机的「期望句柄」全局变成陈旧值
  → 客机把后续每一个新文件都误判成「期望的那个文件」
  → 每个资产都走 XFileSectorInformation 这条路
  → 而宿主这个查询返回的是**路径哈希**（不是簇 LBA）
  → 客机拿到假 LBA ⇒ 读回的位置不对 ⇒ 校验失败 ⇒ 重试 264 次
  → 资产遍历速率塌到 ~1 个/秒（thread dump：tid=3 的 PC 90% 停在
     0x830EBC38，r31 43 秒只走 43 个资产）
  → 524 个资产要 ~520 秒 > 240 秒的窗口
  → sub_824843E8 走不完 ⇒ NtReleaseSemaphore 恒为 0 ⇒ 闸门永不释放
```

**⇒ 两个宿主缺陷叠加**：
**(a) 句柄复用 ⇒ 客机的「期望句柄」比较产生误判；**
**(b) `XFileSectorInformation` 返回路径哈希而不是首簇 LBA。**

### 139.4 下一步（两条都便宜，且互相独立可验）

1. **量 (a)**：在 `sub_82C70B50` 的比较处（recomp.5.cpp:25127）加一个客机侧探针，
   打印 `*(r20+28736)`、新句柄 r29、两者是否相等、以及**全局那个句柄对应的是哪个文件路径**。
   **⇒ 若「相等」的比例很高（≈每个资产都相等），(a) 立即坐实。**
2. **量 (b)**：在 `sub_830EBC08` 的返回点（recomp.90.cpp:39024）打印**客机收到的 4 字节**
   与**它随后用它做什么**（`sub_82C70B50` 只把它存进 `r31+248`，真正的用法在更上层）。
3. **候选修法**：
   * (a) 让宿主的句柄**不复用**（单调递增的句柄值），或至少在语义上区分
     「已释放」与「仍有效」；**代价：句柄空间变大、可能与客机的假设冲突**。
   * (b) 让 `XFileSectorInformation` 返回**稳定且自洽**的首簇 LBA
     （STFS 用真簇号；SD 文件用按簇大小算的稳定值），而不是路径哈希。
   **⇒ 两个改动都要先量后改，各自可独立验收。**

### 139.5 附：本轮用到的两个免费工具

* `cutHZ-ataddr.py`：**给定一个客机地址，反查包含它的客机函数并 dump 函数体**
  （遍历 296 个 TU 的 `DEFINE_REX_FUNC` 取最大 ≤ 目标的地址）。
  **⇒ 「某个 lr 属于哪个函数」从此不必再靠 `cutFF-callers` 猜。**
* `cutHY-keyrange.py`：机械解码客机自己的「合法 key 区间」常量，
  并统计客机所有字符串指针落在区间内外的比例。
  **⇒ 它纠正了我手算错的区间（0x8200FFFF vs 0x8BFFFFFF）。**


---

## 140. ★又一次撤回 §139：扇区信息查询是**每个资产一次**，不是「误判」也不是「重试」

### 140.1 测量（无需重编译，直接用已有日志）

`cutIA-reuse.py` 读 fnwQ1-01 / fnwQ1-03 的 trace + handle census：

```
NtCreateFile calls            : 531
XFileSectorInformation calls  : 524
distinct (handle,path) logged : 524
calls per logged handle       : 全部 = 1
handle census: 1356 个不同句柄，529 个携带过 >1 种 kind（句柄值确实被复用）
```

**⇒ 三件事同时被钉死：**

1. **每个资产恰好查一次扇区信息（524/524）** ⇒ 这是**客机的正常设计**，
   不是异常分支 ⇒ §139 的「句柄复用导致客机误判成特殊文件」**不成立**。
2. **每个句柄只查一次** ⇒ **不存在「同一文件重试 264 次」**。
   `cutFW` 注释里那个「264 times」是**早期某轮**的观测，不是现在的行为 ⇒ §138 的
   「重试 264 次 ⇒ 校验失败」也**不成立**。
3. **句柄值确实被复用**（529/1356）——但它**没有**造成这里的误判。

### 140.2 于是第一因收敛为一条

```
客机为每个资产查一次「首簇 LBA」（设计如此，正常）
  → 宿主这个查询是 stub：返回**路径哈希**（xboxkrnl_io_info.cpp:170）
  → 客机拿到一个与真实位置无关的数
  → 客机拿它去定位/校验该资产的数据
  → 位置不对 ⇒ 每个资产多花时间（读、seek、失败重试路径）
  → 524 个资产在 240 秒窗口内走不完
  → sub_824843E8 不返回 ⇒ NtReleaseSemaphore 恒为 0 ⇒ 闸门永不释放
```

**⇒ 剩下的唯一嫌疑就是这个 stub 返回的值。**
**⇒ 修法方向也随之收窄：让这个值「稳定且自洽」**
（STFS 容器用真簇号；SD 卡上的普通文件用按簇大小算出的稳定值），
**而不是路径哈希**（路径哈希不满足任何单调性/范围约束，客机拿它做位置校验必然失败）。

### 140.3 但「走不完」这个说法本身还要再核一次

thread dump 显示 tid=3 的 r31 在 43 秒内从 0x2E019180 走到 0x2E08D780，
**且这个终点在 fnwM1-02 与 fnwQ1-01 两轮里完全相同** ⇒ r31 指向的是一个
**固定长度的列表**（≈478 KB），而不是「当前资产」。
**⇒ 「r31 每个资产前进一格」这个解读可能是错的**（§138 写的「1 个/秒」同受此影响）。

**⇒ 下一步要量的不是 r31，而是：每个资产的实际耗时。**
宿主侧就能量：eden 日志里 `GetFileTimeStampRaw` 的时间戳序列，
配合 trace 里 `NtCreateFile` / `Stub XFileSectorInformation!` 的出现顺序，
可以算出「相邻两次打开之间隔了多久」以及「时间花在打开前还是打开后」。

### 140.4 一个必须记住的元教训

**这一轮我连续两次提出「结构性解释」并两次被自己的测量推翻：**

| 轮次 | 我的说法 | 被什么推翻 |
|---|---|---|
| §138 | 每个资产都查扇区信息，失败后重试 264 次 | 计数：每个句柄恰好 1 次 |
| §139 | 句柄复用 ⇒ 客机误判成特殊文件 | 计数：524/524 资产都查 ⇒ 那是正常设计 |
| §136 | 重编译的 `clrlwi` 语义反了 | 原版映像直方图 |
| §134/137 | 查表下标越界 | 桶容量实测 9–28 槽 + 组合值解码 |

**⇒ 四次里四次都是「读数与客机代码对不上，我先怀疑客机或编译器」。**
**⇒ 正确顺序永远是：先把**计数**做出来（它不需要理解语义，只需要数），
再去找结构。** 计数是硬的，结构是猜的。**


---

## 141. 速率上限的真正位置：宿主每开一个文件要做 **~30 次同步 FS 操作**

### 141.1 硬数字

| | fnwQ1-01（240 s） | fnwM1-02（60 s） |
|---|---|---|
| 客机打开的文件数（trace 的 NtCreateFile） | 531 | 518 |
| trace 日志行数 | 22,379 | 21,577 |
| Eden 的 `GetFileTimeStampRaw`（= 宿主 FS 操作数） | **16,111** | 15,532 |
| Eden 日志总行数 | 35,056 | 35,406 |
| 被 stat 过的不同文件数 | 2,437 | 2,437 |

**⇒ 每开一个客机文件，宿主要做 ≈ 30 次同步 FS 操作**
（16,111 / 531 ≈ 30.3）。
**⇒ 其中约 16,000 次里的每一次，都会再往 `eden_log.txt` 写一行**
（Eden 的 `GetFileTimeStampRaw` 警告），于是 eden 日志本身有 35,056 行。

**⇒ 换算：67 次 FS 操作/秒。整轮 240 秒只能做 ~16,000 次，
而 524 个资产光打开就需要 ~16,000 次 ⇒ 资产遍历刚好在窗口边缘上走不完。**

**⇒ 之前所有「慢」的怀疑（散列、句柄、表）都在**客机**侧，
而这一层在**宿主**侧：一次客机 open ⇒ 30 次同步 FS 往返，
外加每次都往两个日志文件写。**

### 141.2 怎么降这 30 次

* **宿主侧**：目录树已经全在内存里（`PopulateEntry` 枚举过），
  完全可以**不再 stat**。目前 16,111 次里有多少是「同一个文件被反复 stat」
  需要再数一次（`distinct files stat-ed = 2,437`，总次数 16,111 ⇒ 平均每个文件被 stat 6.6 次）。
* **Eden 侧**：`GetFileTimeStampRaw` 是 Eden 的**警告级**日志，
  16,000 行 × 一次真实主机文件操作 ⇒ 模拟器自己也在拖后腿。
  **⇒ 评估把 `log_filter` 里的 `Service.FS` 降级 / 关掉，看 Eden 侧的收益。**
  （注意：这是**模拟器配置**，不是移植代码；改之前要有对照轮。）

### 141.3 还有一个必须单独验证的数

`distinct files stat-ed = 2,437`，而总 stat 次数 16,111 ⇒ **平均每个文件被 stat 6.6 次**。
**⇒ 这是「同一文件被反复 stat」的直接证据**，也解释了 30 次/打开里的大部分。
**⇒ 下一步：把 stat 按文件路径分组，打印「每个文件被 stat 了几次」的前 10 名。**
如果某个文件被 stat 几百次 ⇒ 那里有个**重试循环**（而且很可能是真凶，
因为 `XFileSectorInformation` 的 cutFW 注释就提到过「同一个 handle 上 264 次」）。

**⇒ 这是一个纯日志分析，不需要重编译。**


---

## 142. 修正 §141：FS 操作的构成（stat 直方图）

`cutIB-assetcost.py` 之后补做的直方图（fnwQ1-01 的 eden 日志，16,111 次 stat）：

```
12,546  /fh1_trace.log            ← 78%
     4  /switch/fh1/media/aiopenworld.zip
     4  /switch/fh1/media/camera.zip
     4  /switch/fh1/media/gamemodes.zip
     4  ...（每个媒体文件都恰好 4 次）
     4  /switch/fh1/default.XEX
distinct files: 2,437      total stat calls: 16,111
```

**⇒ §141 写的「每个文件被 stat 6.6 次」是错的**（那是被 12,546 次
trace-log stat 拉高的平均值）。真实情况是：

| 文件类别 | stat 次数 | 说明 |
|---|---|---|
| `/fh1_trace.log` | **12,546** | **宿主在写客机自己的 trace 日志**（每写一行都要 stat 一次） |
| 每个媒体 zip | **恰好 4** | 正常打开所需的固定开销，**没有重试** |
| 其余 ~2,400 个 | 各 1–4 | 启动期的目录枚举 |

**⇒ 「同一个文件被 stat 几百次」不成立** ⇒ `XFileSectorInformation` 那个
「264 次重试」的旧观测**在当前 build 上已经不复现** ⇒ 宿主侧的扇区信息 stub
虽然**仍然返回一个语义不对的值**（路径哈希而非簇 LBA），
但它**不是**当前速率的瓶颈。

### 142.1 于是速率上限变成一个纯粹的「日志自噬」问题

```
22,379 行 trace 日志
  → 每行都要写进 /fh1_trace.log（模拟的 FS ⇒ 一次 stat + 一次写）
  → 12,546 次 stat + 12,546 次写
  → 每次 Eden FS 操作又往 eden_log.txt 写一行 ⇒ eden 日志 35,056 行
  ⇒ 宿主自己的日志成了最大的 FS 负载
```

**⇒ 这一层是「测量行为改变了被测行为」**：客机跑得越久、日志越多、FS 越慢、
日志更多。**⇒ 它的直接后果是**客机启动后期明显变慢**，
这与「fnwM1-02 前 60 秒 8.6 个/秒、fnwQ1-01 整轮只有 2.2 个/秒」的观察一致。

### 142.2 可动的三处（都只影响测量，不改行为）

1. **Eden 的 `Service.FS` 警告降级**：`GetFileTimeStampRaw` 是 Warning 级，
   16,000 行 × 一次真实主机文件操作。改 `log_filter`（模拟器配置）⇒ 纯收益。
   **⇒ 改动前必须有对照轮。**
2. **宿主 trace 日志的写入批量化**：现在是一行一次写；改成缓冲批量写。
3. **诊断期限流**：项目纪律本来就要求「探针不刷屏」；这轮日志量已经超标。

**⇒ 但要注意：这三处都不能算「修复」**。它们只是把测量噪声拿掉。
**⇒ 真正的验收判据仍是**：`NtReleaseSemaphore ≥ 1` ∧ `OUTSTANDING` 里 tid=1 消失。
⇒ 拿掉日志噪声后，如果客机仍走不完 524 个资产，
**那才说明还有一个真缺陷**，而那时量到的速率才是可信的。


---

## 143. 两个判决实验：Eden 日志过滤（无效）＋ trace 文件常开（已实施）

### 143.1 实验 A：只改 Eden 的 `log_filter`（零代码）

把 `Service.FS` 从日志里掐掉（`*:Info,Service.FS:Critical,HW.Memory:Critical`），
看客机速率是否变化。**同 build、同 240 s 窗口、只改模拟器配置。**

```
对照（默认 filter）  wall=182.9  opens=531  sector=524  traceLines=22379  edenFSops=16111  rate=2.90/s
Service.FS 过滤     wall=188.1  opens=531  sector=524  traceLines=22265  edenFSops=16021  rate=2.82/s
Service.FS 过滤     wall=240.5  opens=533  sector=524  traceLines=24748  edenFSops=17615  rate=2.22/s
Service.FS 过滤     wall=240.6  opens=  0  sector=  0  traceLines= 4309  edenFSops= 5862  rate=0.00/s
```

**⇒ 判定：Eden 的日志不是瓶颈（2.90 vs 2.82，噪声内）。**
**⇒ 原因：`GetFileTimeStampRaw` 是 Eden 的**内部行为**（它 open 文件时要 stat 路径），
过滤掉那行**警告**并不减少那次 stat。**
**⇒ ⇒ 「掐掉日志就能提速」这条路是错的。**

**⇒ 顺带两件事**：
* **修正我自己的数**：对照轮 fnwQ1-01 的真实墙钟是 **182.9 秒**（不是 240），
  速率 2.90/s。此前 §138/§142 用的 240 s 是**跑批的 timeout**，不是客机实际跑了多久。
* **同一系列里出现了一个 opens=0 的「形状 B」轮**（fnwR1-03），
  且 eden 日志行数在系列内 35,056 → 35,936 → 53,479 → 64,036 剧烈波动。
  **⇒ 「客机有多慢」这个量本身，被宿主自己的日志量污染。**

### 143.2 实验 B：trace 文件**常开**（已实施，代码改动）

**机制**（这一节是可以算出来的，不需要猜）：

```
fh1_setup_trace(一行)                →  sd_puts + sd_flush()
sd_flush_locked()                     →  fopen("sdmc:/fh1_trace.log","a") + fwrite + fclose
16,800 行日志 × (open + write + close) ≈ 63,000 次**模拟** FS 操作
（其中 12,546 次表现为 Eden 的 GetFileTimeStampRaw）
对照：客机自己的 531 次文件打开，只值 ~4,000 次 FS 操作
```

**⇒ 宿主自己的日志，是客机自己文件 I/O 的十几倍。**

**改动**（`projects/nro-slimming/src/fh1_trace.h`，**宿主标题自己的头**，
SDK 的预编译件不包含它 ⇒ 只重编标题的 26 个 TU，不触发全量重编）：

```cpp
inline std::FILE*& sd_file() { static std::FILE* f = nullptr; return f; }

inline void sd_flush_locked() {
  const std::size_t n = sd_len();
  if (n == 0) return;
  sd_len() = 0;
  std::FILE*& f = sd_file();
  if (!f) {
    f = std::fopen(kPath, "a");
    if (!f) return;          // 失败就丢弃这一批，和原来一样（不重试）
  }
  std::fwrite(sd_buf(), 1, n, f);
  std::fflush(f);            // 立刻落到卡上：进程通常是被杀而不是退栈
}
```

**⇒ 每一行**仍然**落盘**（`fflush` 显式调用，不靠 stdio 自己的缓冲），
所以「进程被杀时尾部不丢」这条保证**完全保留**；
**只有 open/close 那一圈被去掉**：每行从 ~4 次 FS 操作降到 1 次写。
`sd_truncate()` 同步改成先关掉缓存句柄再以 `"w"` 重开（否则旧的 append 句柄
会把本轮的行写到截断之后）。

**⇒ 预期：16,111 次 eden FS 操作降到 ~3,500；速率应当显著上升。**
**⇒ 验收看三样**：① eden FS 操作数；② 资产速率；③ **`NtReleaseSemaphore ≥ 1`**
与 **`OUTSTANDING` 里 tid=1 消失**（前两样只是变快，第三样才是真的通了）。

### 143.3 这一轮的元教训（第二次了）

**⇒ 「改变测量条件后现象变了」不能当成「找到根因」。**
实验 A 就是反例：我把 Eden 的日志掐掉 16,000 行，**速率几乎没变**，
说明那些日志行**不是**成本的来源（stat 是内部行为）。
**⇒ 下结论前必须先问：这个改动到底改变了哪个物理量？**
（实验 A 改的是**日志的可见性**，实验 B 改的是**FS 操作的次数**——只有后者能动速率。）


---

## 144. 「形状 B」的真面目：客机还停在**初始化**阶段

### 144.1 形状 B 的线程轨迹（fnwS1-01，主线程 tid=1，161 拍）

```
hb#0      lr=82A7E69C
hb#1..33  lr=82CC5E9C                    ← 同一个 PC 连续 33 拍
hb#34     lr=82CC6280
hb#35     lr=82CBB4EC
hb#36..50 lr=82CBB560  r30=0000FFFF  r31 每次 +0x238   ← 逐格走一个对象数组
hb#51     lr=82CC64DC
hb#52-53  lr=82CBB560
hb#54     lr=82A7E69C
hb#55     lr=8240AAA0  r30=2E002000
hb#56     lr=82A7E5C0
hb#58     lr=82CC6094
hb#59     lr=82A7E69C
hb#60     lr=82676CB8
hb#61     lr=82CFC6B4  r30=00000045  r31=820062E8   ← stricmp
hb#62     lr=824966E8
hb#63     lr=82CFC6B4  r30=00000048  r31=820062CA   ← stricmp
```

**⇒ 形状 B 的主线程在干三件事：**
1. **在 `0x82CC5E9C` 的一个循环里待了 33 拍**（≈33 秒）；
2. **在 `0x82CBB560` 上逐格前进**，`r31` 每拍 +0x238（568 字节）⇒
   **在初始化一个 568 字节/个的对象数组**；
3. **在 `0x82CFC6B4`（`_stricmp`）里，拿映像内的字符串比**
   （`0x820062E8`、`0x820062CA` 都在合法 key 区间内）。

**⇒ 关键判据：161 拍里主线程一次也没停在闸门等待 `0x82465EF8` 上。**
**⇒ ⇒⇒ 形状 B 里客机「压根没走到构造函数」——它还停在初始化阶段。**

**⇒ 于是「形状 A / 形状 B」的区别被重新定义了**：
* **形状 A**：主线程已过初始化、等在构造函数的闸门上；worker 在做资产遍历。
* **形状 B**：主线程还在初始化（长循环 / 对象数组 / 字符串查表），连闸门都没到。

**⇒ 这一条把 §131 那个「极早期空转、无等待无文件操作」的模糊描述变成了可测量的东西：
「主线程在初始化里走到第几步」。**

### 144.2 顺带修正两个我混谈的量

**① eden 日志行数 ≠ Eden FS 操作数。**
fnwS1-01（形状 B）：eden 日志 **66,214 行**，但 FS 操作只有 **2,464 次**。
**⇒ 日志行绝大多数来自别处（unmapped 访问、Vulkan 等），不是 FS 操作。**
（§142/§143 把这两件事放在一起谈过，这里分开。）

**② 对照轮 fnwQ1-01 的真实墙钟是 182.9 秒，不是 240 秒。**
240 是**跑批的 timeout**，不是客机实际跑了多久。
**⇒ 凡是拿 timeout 当墙钟算速率的数都要重算。**

### 144.3 「文件常开」这个改动的效果：还没测到

fnwS1-01 恰好是**形状 B**（opens=0、traceLines 只有 4,576）⇒ **不能用来评判改动**。
fnwS1-02/03 在跑。

**⇒ 评判标准（三样，缺一不可）**：
1. `edenFSops` 从 16,111 掉到 ~3,500（这一条直接检验「open/close 去掉了吗」）；
2. 资产速率上升；
3. **`NtReleaseSemaphore ≥ 1`** ∧ **`OUTSTANDING` 里 tid=1 消失**
   （前两条只是变快，第三条才是真的通了）。

### 144.4 下一步

1. **把 fnwS1-02/03 的数读出来**（若也是形状 B，则需要专门造「形状 A」的轮次来评判改动）。
2. **给形状 B 定位**：在 `0x82CC5E9C`（33 拍的循环）、`0x82CBB560`（568 字节对象数组）、`0x82CFC6B4`（stricmp）三处各打一个客机侧标记，
   读出**它初始化到第几个对象、卡在哪个字符串上**。
   **⇒ 这三处是「客机还差多远才到构造函数」的直接坐标。**
3. **形状 A/B 的占比是基线**：同一个 build 3 轮里出现过 2 轮形状 B（fnwR1-03、fnwS1-01）。
   **⇒ 按项目纪律，动手之前先把这个占比量出来（≥8 轮）**，否则分不清「改动有效」还是「这一轮形状好」。


---

## 145. ★「文件常开」修好了「慢」这一层，阻塞点第一次被压到一条逻辑上

### 145.1 效果（同一台机器、同一 build 家族、每轮 240 s 上限）

| 轮次 | 墙钟 | 打开文件 | eden FS 操作 | trace 行 | 资产速率 | NtReleaseSemaphore |
|---|---|---|---|---|---|---|
| 对照 fnwQ1-01 | 182.9 s | 531 | **16,111** | 22,379 | 2.90/s | 0 |
| fnwS1-02 | **85.2 s** | **531** | **3,567** | 21,882 | **6.23/s** | 0 |
| fnwS1-03 | 100.3 s | 531 | 3,567 | 22,037 | 5.30/s | 0 |
| fnwS1-01 | 240.6 s | 0 | 2,464 | 4,576 | — | 0（**形状 B**） |

**⇒ Eden FS 操作数 16,111 → 3,567（正好落在预测的 ~3,500）。**
**⇒ 资产速率 2.90 → 6.23/s（+115%）。**
**⇒ 531 个资产**全部**打开，日志一行没丢（21,882 行 vs 22,379 行）。**
**⇒ 「太慢」这一层第一次被真正解决**（这是本项目第一次靠**宿主侧改动**让客机快一倍多）。

### 145.2 ★阻塞点第一次被压到一条具体的逻辑上

fnwS1-02 的 census 最后一拍：

```
sub_825109E8   ent=1  ext=1     ← 资产查找，已经返回
sub_824843E8   ent=1  ext=0     ← 唯一 never-returned
sub_82411478   ent=27293        ← 热循环：表项字符串赋值
sub_82A7D730   ent=16478        ← memcpy（16,478 次）
sub_823FD208   ent=12139        ← 释放旧串
```

**⇒ 30 拍里 27,293 次字符串拷贝（≈900 次/秒）⇒ 客机在以极高的频率反复插入字符串。**
**⇒ 而插入函数 `sub_82C06AD8` 的第一条规则就是 `hash == 0 ⇒ 直接返回，一个表项都不插`。**
**⇒ §140 已经量到：客机反复哈希的正是那个**空串**（映像 0x820DC960，散列 = 0）。**
**⇒ ⇒⇒ 链条闭合**：

```
客机要插入的串，其散列 = 0（空串，0x820DC960）
  → sub_82C06AD8 拒绝插入（hash==0 直接返回）
  → 客机认为没成功 ⇒ 重试
  → 无限重试 ⇒ 900 次/秒的字符串拷贝
  → sub_824843E8 永不返回
  → NtReleaseSemaphore 恒为 0
  → 主线程在构造函数里永久等闸门
```

### 145.3 下一步：一个 TU 的探针就能定性

**在 `sub_82C06AD8`（recomp.180.cpp:24809 附近）的 `hash == 0` 分支上加客机侧标记**：
打印 ① 散列值、② 字符串指针、③ 字符串前 32 字节的可见字符、④ 该分支被取了多少次。

**⇒ 若是「空串 + 巨量次数」⇒ 根因坐实**，随后的修法有两个方向（必须分清）：
* **客机侧**：那个空串指针（0x820DC960）本该指向 0x820DC964 的 `"XTS Transport"`
  ⇒ **4 字节的指针/表项错位**，要查它是从哪张表算出来的；
* **宿主侧**：若原版 360 上同一个串散列不为 0 ⇒ 说明**散列函数的输入不同**
  （例如原版传入的是 "XTS Transport" 而不是那个零字）⇒ 又是**宿主加载的映像与原版有 4 字节级别的差异**。

**⇒ 两种修法完全不同，所以必须先有这个探针。**

### 145.4 纪律

**⇒ 动手前先量「形状 A / 形状 B」的占比**：同一个 build 家族里，fnwR1-03、fnwS1-01
都是形状 B（opens=0），fnwS1-02/03、fnwQ1-01 都是形状 A。
**⇒ 形状 B 占比不低（观测到 5 轮里 2 轮）**，
**⇒ 任何「改动有效」的结论都必须在 ≥8 轮上量，并且要分形状统计。**


---

## 146. ★把客机的散列函数完整重实现，离线判定「散列 = 0」只可能是空串

### 146.1 散列函数（从原版映像的两张表 + 机械解码，可离线复算）

```
ctype（256 字节）在 guest 0x832AE7C8
TABLE（256 项 u32）在 guest 0x832AE3C8
散列(串)：
    seed = -1
    if (首字节 == 0) → 直接返回 ~(-1) = 0        ← 空串
    每个字符：seed = ctype[ch] ^ seed
              seed = TABLE[seed & 0xFF] ^ (seed >> 8)
    返回 ~seed
```

**⇒ 实测（`cutIE-hash.py`）：**

```
""                             hash=0x00000000   ← 唯一能产生 0 的输入
"XTS Transport"                hash=0x60F05142
"Main/Flags"                   hash=0xA37BFF3D
"ACHIEVEMENT_NOTORIOUS"        hash=0xB4DA00FD
"HeadTracking/ClipBackground"  hash=0x64D0F0EB
```

**⇒ 原版映像前 1 MiB 内 493,145 个可打印字符串中，散列为 0 的：0 个。**
**⇒ 「散列 = 0」在这个游戏里是**从未发生**的状态，唯一能产生它的是空串。**

### 146.2 ★「4 字节错位」理论作废

我曾怀疑：客机递给散列函数的 `0x820DC960` 本该是 `0x820DC964`（"XTS Transport"）。

**⇒ 扫描整个原版映像：**
```
0x820DC960  x55     ← 55 处指针指向它
0x820DC964  x0      ← 0 处
```
**⇒ 再看这 55 处的上下文（`cutIG-nameptrs.py`）：**
```
0x820D4124 : "stream error" "file error" ...
0x820D415C : 820DC960 820D413C 820D412C 820D4120 ...   ← 28 字节步长的表
0x820D4178 : 820DC960 00000000 00000010 00000011 ...
0x820D4194 : 00000007 00000009 00000006 0000000A ...   ← 1..15 的置换表
0x820D41E8 : "invalid bit length repeat" "too many length or distance symbols" ...
```

**⇒ 这是一张 **zlib / inflate 的错误消息表**（"stream error"、"invalid bit length repeat"、
"too many length or distance symbols" 都是教科书级的 zlib 串）。**
**⇒ `0x820DC960` 是这张表里某个字段的合法值，不是字符串指针。**
**⇒ 「客机把指针算错了 4 字节」这个解释被推翻。**

### 146.3 ⇒ 剩下的唯一问题被精确地重新表述

> **客机是从哪里得到 `0x820DC960` 这个指针、并且把它当成字符串去散列的？**

三种可能，**探针能一次分开**：
1. **客机从一张「名字 → 指针」表里读到了这个值** ⇒ 那是**zlib 表被当成了字符串表**
   （类型混淆，只可能因移植而发生）；
2. **客机自己算出了这个地址**（base + offset），而 **base 算错了** ⇒ 重编译侧的地址错误；
3. **客机确实想散列一个空名字**（合法），而**插入函数拒绝 hash==0 是移植侧的语义偏差**
   ⇒ 修 `sub_82C06AD8` 的 hash==0 分支。

**⇒ 探针位置：`sub_82C06AD8`（recomp.180.cpp:24809）的 `hash == 0` 分支。**
打印：① 散列值、② 字符串指针、③ 该指针前 32 字节、④ **该指针是从哪个全局/表读出来的**
（`sub_82CFCC28` 的 r4 是字符串指针，它的调用者给出了来源）。

### 146.4 顺带把「查表」那条路也读通了

`sub_82CFCC28`（recomp.82.cpp:27161）是标准的「按字符串查表」：

```
if (r4 == 0) → 跳过插入                       ← 空指针不查
r27 = *(u16*)(node + 8)
sub_82C074E8(node)                            ← 惰性建表
sub_82C06AD8(&out, node, string)              ← 插入（hash==0 ⇒ 拒绝）
*(u16*)(node + 8) = *(u16*)out                 ← 取槽号
sub_82C074E8(node)
sub_82C01D80(r27)                             ← 释放引用（引用计数-1）
sub_82CFC648(string, r29, r28)                ← ★_stricmp 比较★
*(u32*)(node + 4) = result
```

**⇒ 它同时出现在「形状 B」的线程栈里（§144）⇒ 形状 B 就是在反复走这条查表路径。**


---

## 147. ★运行时数据直接给出答案：客机 intern 的 8 个串里有一个是空串

### 147.1 那 8 个串（census 的 STR 环，`distinct-addr=8`）

```
STRPROBE call sites: 1 distinct in this window (cap 16)
  SITE 82C06AF8 rows=256  distinct-addr=8 (truncated):
       820DC960  82005E74  82005E5C  82005E44  82005E28  82005E0C  82005DF4  82005DDC
```

**⇒ 客机反复 intern 的字符串**只有 8 个**：
7 个是 `ACHIEVEMENT_*`（0x82005DDC…0x82005E74，连号），
**第 1 个是 0x820DC960 —— 那个全零字，也就是空串。**

**⇒ §146 的离线判定在这里得到运行时确认**：空串散列 = 0，
`sub_82C06AD8` 的 `hash == 0 ⇒ 直接返回` 拒绝它，
**⇒ 第 8 个名字永远 intern 不进去 ⇒ 客机无限重试**
（实测 30 拍 27,293 次字符串拷贝 ≈ 900 次/秒）
⇒ `sub_824843E8` 永不返回 ⇒ `NtReleaseSemaphore` 恒为 0 ⇒ 闸门永不释放。

### 147.2 调用链已经全部读通（静态）

```
sub_8250D260 (recomp.98.cpp:3828/3860/3890/3920)   ← 一次 intern 4 个名字
  → sub_824E2E48 (recomp.218.cpp:2282)              ← 「把字符串 intern 成槽号」
      2317  *(u16*)(node+0) = 0
      2321  sub_82C074E8(node)                      ← 惰性建表
      2331  sub_82C06AD8(&out, node, string)        ← ★插入（hash==0 ⇒ 拒绝）★
      2336  slot = *(u16*)out ; *(u16*)node = slot

sub_82CFCC28 (recomp.82.cpp:27161)                 ← 「按字符串查表」
      27199 if (str == 0) skip
      27213 sub_82C06AD8(&out, node, string)
      27227 sub_82C01D80(ref)                       ← 引用计数-1
      27237 sub_82CFC648(str, ...)                  ← _stricmp 比较
```

**⇒ level-0 的 SITE 记录也对上了**：`0x824E2E80 calls=204`
（= `sub_824E2E48` 调插入器的次数），`0x82C06AF8 calls=454`（散列调用点），
`0x82C716AC calls=513→487→460→…`（查找路径，每拍涨 ~27）。

### 147.3 ⇒ 剩下的问题只剩一个，而且很具体

> **客机的那张「8 个名字」表里，第一项的 name 指针为什么是 0x820DC960？**

**⇒ 0x820DC960 在原版映像里被引用 55 次，且落在 **zlib/inflate 错误消息表**里**
（旁边就是 "stream error"、"invalid bit length repeat"、1..15 的置换表）。
**⇒ 一张「成就/设置名」表的第一项，指向 zlib 错误表的某个字段值 —— 这不可能是游戏原意。**
**⇒ ⇒⇒ 结论指向：客机读的那张表（或它的基址/下标）不对。**

**⇒ 三条候选，下一步探针一次分开**：
1. **表的基址算错**（重编译侧地址错误）⇒ 客机读到了相邻的数据（zlib 表）；
2. **表的项布局理解错**（下标/步长）⇒ 读到的是别的字段；
3. **游戏本来就这样**（第一项是占位符，稍后填充）⇒ 填充逻辑没跑到。

**⇒ 探针落点已定**：`sub_8250D260`（recomp.98.cpp:3828/3860/3890/3920）——
打印它 intern 的 4 个字符串的**指针 + 前 32 字节**，
并打印**那张表是从哪个全局读出来的基址**。
**⇒ 若基址指向 zlib 表附近 ⇒ 候选 1；若基址正确而项内容是 zlib 值 ⇒ 候选 2。**


---

## 148. ★名字指针是代码里的**字面量** ⇒「表读错」出局；探针落点收窄到 intern 函数入口

### 148.1 `sub_8250D260`（recomp.98.cpp:3820–3890）的 intern 调用

```
3820  lis r11,-32255      → base 0x82010000
3824  addi r4,r11,15156   → r4 = 0x82013B54      ← intern(0x82013B54)
3852  lis r11,-32256      → base 0x82000000
3856  addi r4,r11,22580   → r4 = 0x82005834      ← intern(0x82005834)
3882  lis r11,-32256      → base 0x82000000
3886  addi r4,r11,22564   → r4 = 0x8200582C      ← intern(0x8200582C)
```

**⇒ 被 intern 的字符串指针是**编译进指令里的字面量**，不是从任何表读出来的。**

**⇒ ⇒⇒ §147 的候选 1（表的基址算错了）与候选 2（项布局/下标理解错）**直接出局**：
字符串根本不经由表。**

### 148.2 ⇒ 那 8 个散列地址是**另一组**

运行时 STR 环的 8 个不同地址：`820DC960` + `82005DDC…82005E74`（7 个 ACHIEVEMENT_*）。
上面这些字面量是 `0x82013B54` / `0x82005834` / `0x8200582C` 之类（`Main/*`、`ControllerOptions/*`）。

**⇒ ⇒⇒ 空串 `0x820DC960` 是由**另一个调用者**传给 intern 函数的。**

### 148.3 ⇒ 探针落点最终确定（一个 TU、一个调用点）

`sub_824E2E48`（intern 函数，recomp.218.cpp:2282）有 4 个调用者：
`sub_82BCE8D0`（2 次）、`sub_824F2698`（1 次）、`sub_8284C1B8`（2 次）、`sub_8250D260`（4 次）。

**⇒ 在 `sub_824E2E48` 的**入口**打一个标记，打印它的 r4（字符串指针）+ 调用点 lr + 前 32 字节：**
- 指针 = `0x820DC960` 且 len=0 ⇒ **点名了那个调用者**（lr → 函数），
  而那个调用者就是**空串的来源**；
- 打印的字符串内容还能立刻看出「本该是什么」。

**⇒ 这一个探针同时回答「谁传的」和「传的是什么」，且不需要动任何表结构。**

**⇒ 附带（已经确定、无需再验）**：空串散列 = 0 ⇒ 插入被拒 ⇒ 无限重试。
**⇒ 所以剩下要查的只有「为什么会有一个空串被拿去 intern」，
以及它**本该是什么**（对照同组 7 个 ACHIEVEMENT_* 的地址 0x82005DDC…0x82005E74，
它们在映像里是连号的字符串池 ⇒ 客机本该 intern 的是**同一片池**里的串）。**


---

## 149. ★把「哪个调用点 intern 了哪个串」对上了

### 149.1 STR 环按 site 分组（fnwS1-02）

```
site=0x82C06AF8  n_ptrs=215  ← 插入函数内部调散列
      820DC960, 82005E74, 82005E5C, 82005E44, 82005E28, 82005E0C, 82005DF4, 82005DDC, …
      （这 8 个是映像里的串：7 个 ACHIEVEMENT_* + 1 个**空串**）
site=0x82C716AC  n_ptrs=438  ← 查找路径
      700AE1C0, 700AE1E0, 2E01DA60, 2E01DA20, 2E01DB00, …（几乎全是**堆上/栈上**的串）
site=0x82C602F4  n_ptrs=2
```

**⇒ 8 个映像串（含空串）全部走**插入路径**；438 个堆串走**查找路径**。**

### 149.2 插入函数的热调用者（level-0 SITE）

```
0x82C716AC calls=513    ← 查找路径
0x82C06AF8 calls=454    ← 插入函数内部的散列点
0x824E2E80 calls=204    ← sub_824E2E48（intern 函数）调插入
0x82CFCC64 calls=150    ← sub_82CFCC28（查表）调插入
0x82CFC614 calls=100    ← sub_82CFC5E0 调插入
0x82496788 calls=50     ← sub_82496708/8 调插入
0x8250D294/D2C4/D2F0 calls=1  ← sub_8250D260 → intern（level 1）：**只调了一次**
```

**⇒ 修正 §148 的一个误读：`sub_8250D260` 并不是热路径的 intern 调用者
（level-1 读数显示它只调了 1 次）。**
**⇒ 热路径的 intern 是 `sub_824E2E48` 自己的 204 次调用，以及
`sub_82CFCC28` / `sub_82CFC5E0` / `sub_82496708` 这几条查表路径。**

### 149.3 ⇒ 只剩最后一步（**不需要重编译**）

**把 0x82C716AC / 0x82CFCC64 / 0x82CFC614 / 0x82496788 这几个 site
用 `cutHZ-ataddr.py` 映射到函数，再看 0x82C06AF8 那个 site 的 8 个串
是在哪个调用点被插进去的。**

**⇒ 「空串从哪来」的答案已经缩到：它是
`sub_824E2E48` / `sub_82CFCC28` / `sub_82CFC5E0` / `sub_82496708`
中某一个的**入参**，而那个入参在原版 360 上本该是 7 个 ACHIEVEMENT_* 之一
（地址 0x82005DDC…0x82005E74，映像里连号的字符串池）。**


---

## 150. site → 函数 映射完成（免重编译的最后一步）

| site | 属于函数 | TU | 角色 | 调用次数 |
|---|---|---|---|---|
| 0x82C716AC | `sub_82C715F8` | recomp.48.cpp:26008 | 查找路径 | 513 |
| 0x82C06AF8 | `sub_82C06AD8` | recomp.180.cpp:24761 | 插入函数**内部**调散列 | 454 |
| 0x824E2E80 | `sub_824E2E48` | recomp.218.cpp:2282 | intern 函数调插入 | 204 |
| 0x82CFCC64 | `sub_82CFCC28` | recomp.82.cpp:27161 | 查表 | 150 |
| 0x82CFC614 | `sub_82CFC5E0` | recomp.8.cpp:28670 | 查表 | 100 |
| 0x82496788 | `sub_82496708` | recomp.114.cpp:1524 | 查表 | 50 |
| 0x82C602F4 | `sub_82C60250` | recomp.203.cpp:26891 | — | 4 |

**⇒ 8 个映像串（7 个 ACHIEVEMENT_* + 空串）走「插入路径」；438 个堆串走「查找路径」。**
**⇒ 于是「空串从哪来」的候选被压到 5 个函数**：
`sub_82C715F8` / `sub_82CFCC28` / `sub_82CFC5E0` / `sub_82496708` / `sub_82C60250`
（它们都**从入参**拿到字符串）。

**⇒ 最后一步（需要一次重编，但只改一个 TU）**：
在**插入函数 `sub_82C06AD8` 的入口**加一个探针，打印
① 字符串指针（r5）② **调用点 lr** ③ 前 32 字节。
**⇒ 这一行同时给出「空串是哪个调用者传的」和「传的是什么」。**
（`sub_82C06AD8` 的入口现在只有 `fh1_call_probe(0u, ctx.lr)`，它只记了调用点、
**没有记字符串**；把两者合起来就够了。）

**⇒ 备选（免重编译）**：读 `sub_82CFCC28` / `sub_82CFC5E0` / `sub_82496708` /
`sub_82C60250` / `sub_82C715F8` 这 5 个函数的**调用者**，
看谁传的 r4 是 0x820DC960 —— 纯静态，也许一行都不用改。

---

## 151. ★★「503 处 vs 1 处」的不对称就是答案

### 151.1 机械搜索：哪条指令算出了这些地址

`cutIN-findaddr.py` 扫全部 233 个客机 TU，找 `lis`+`addi` 配对算出目标地址的地方：

```
target 0x820DC960 : 503 instruction sites     全部是 (lis r11 + addi -13984)
        sub_82701F60, sub_82830BF0, sub_82C30620, sub_82C711D8(×2), sub_830EAEA8, …

target 0x82005DDC :   1 instruction site      recomp.125.cpp:3824, sub_824967D8
```

**⇒ `0x820DC960` 是**全游戏 503 个函数都引用的同一个全局对象**的地址
（`lis` 基址 0x83210000，`addi -0x36A0`）。**
**⇒ 而 7 个 `ACHIEVEMENT_*` 各自只被**一处**指令算出（集中在一小片代码里）。**

### 151.2 那个全局对象长什么样（原版映像 0x820DC950 起）

```
0x820DC950 = 00000001
0x820DC954 = 00000000
0x820DC958 = 82A959A4      ← 函数指针
0x820DC95C = 00000000
0x820DC960 = 00000000      ← 「名字指针」字段 = 0  ⇒ 空名
0x820DC964 = "XTS Transport" ← 名字的**内联缓冲**，在 +0x1C
```

**⇒ 名字指针字段是 0（空），而真正的文字就内联在它后面 28 字节。**

**⇒ ⇒⇒ 现在的画面**：
503 个函数引用同一个「当前条目」全局；
客机拿它的**名字指针**去 intern；
**那个指针是 0 ⇒ 空串 ⇒ 散列 0 ⇒ 插入被拒 ⇒ 无限重试。**

**⇒ 剩下的问题变成一个非常具体的读数**：
**这个全局的名字指针字段为什么是 0，而它后面的内联缓冲里明明写着 "XTS Transport"？**
- **若原版 360 上该字段也指向 0x820DC964（内联缓冲）** ⇒ **客机/重编译侧把「内联」当成了「指针」**，
  也就是**这个结构的布局理解错了**（字段偏移错位）⇒ 那就是重编译的地址/偏移问题；
- **若原版上该字段本来就指向别处** ⇒ 客机是在等某个**填充流程**把它写上，而那个流程没跑到。

**⇒ 判据**：原版映像里 `0x820DC960` 这个 4 字节**本来就是 0**（我们已证），
所以**问题不是「映像被改坏」，而是「客机读到的名字指针是 0 却仍去 intern 它」**。
**⇒ ⇒⇒ 两条修法**：
1. **客机侧**：这个条目本来就没有名字（0 是合法的），
   **那么 `sub_82C06AD8` 拒绝 hash==0 就是移植侧的语义偏差** ——
   原版的插入函数**也许不拒绝 0**（0 只是「空槽」标记，插入时用别的判据）。
   **⇒ 这是现在最可疑的一点：原版怎么区分「空槽」和「散列 0 的合法键」？**
2. **宿主侧**：这个全局的「名字」由**宿主/运行时**在初始化时填上（它是宿主可写的全局），
   而填写的那个流程没跑到。

**⇒ 下一步（一个 TU 的探针）**：在 `sub_82C06AD8` 的 `hash == 0` 分支上打印
① 散列值 ② 字符串指针 ③ 前 32 字节 ④ **调用点 lr** ⑤ 命中次数；
并在 `sub_824967D8`（那 7 个 ACHIEVEMENT_* 的唯一算出点）打印它读的那个结构体的 0x10 字段。
**⇒ 两者合起来就能判定是「布局理解错」还是「填充流程没跑」。**

---

## 152. ★★客机确实把 0x820DC960 当 C 字符串读，而那里是空串

### 152.1 接收它的函数 `sub_82450F48`（recomp.110.cpp:511）

```
536  mr r30,r4              ← r30 = 0x820DC960
544  bl sub_82411478(r3,r4=0,r5=0)   ← 复位一个字符串对象
548  mr r11,r30             ← r11 = 0x820DC960
551  lbz r10,0(r11)         ← ★从第 0 字节开始读★
553  addi r11,r11,1
555  cmplwi cr6,r10,0       ← 扫到 NUL 为止
```

**⇒ 客机把 0x820DC960 当作 C 字符串读（逐字节到 NUL）。**
**⇒ 那里第一个字节是 0 ⇒ 长度 0 ⇒ 空串。**
**⇒ 真正的文字 `"XTS Transport"` 在 **+4 字节**处（0x820DC964）。**

### 152.2 那 8 个名字来自映像里**两个不同的区域**

```
0x82005DDC … 0x82005E74   ← 7 个 ACHIEVEMENT_*（连号的字符串池，在映像前部）
0x820DC960                 ← 第 1 个（唯一异类，落在 zlib/inflate 区域）
```

**⇒ 形成 503 处引用的模式是 `lis rX,0x820E` + `addi rX,rX,-0x36A0`（= 0x820DC960）。**
**⇒ 503 个函数都引用这一个全局对象**；而那 7 个成就名各自只被 1 处指令算出。

### 152.3 ⇒ 剩下的问题只剩两个互斥的解释

**① 那个对象是 `{u32 name_ptr; char inline[28]}`，name_ptr = 0 表示「用内联缓冲」，
而取名的代码没有走这个 fallback ⇒ 读成空串。**
**⇒ 判据：原版 360 上同一个字段也是 0（我们已证），所以 360 上也会读到空串**
**⇒ ⇒ 除非原版的取名代码有 fallback 而重编译丢了它。**
**⇒ 查 `sub_82450F48` 之外的取名路径，或原版映像 0x820DC960 附近的代码**，
看原版是否在读之前判断过 `*(u32*)obj == 0`。

**② 这个名字本来就是空的（合法），而插入函数拒绝 `hash == 0` 是移植侧的语义偏差。**
**⇒ 判据：原版 360 的插入函数是否也拒绝 0**（查原版 0x82C06AD8 对应位置的指令）。

**⇒ 两条都能用原版映像直接判**（`cutHI-origcmp.py` 的那套方法：扫原版指令、看掩码/分支），
**⇒ 都不需要重编译。**


---

## 153. ★「从映像取字面量 → 拷进缓冲 → intern 缓冲」的模式

`sub_824967D8`（recomp.125.cpp:3818–3838，唯一算出 0x82005DDC 的地方）：

```
3818  lis r11,-32256        → 0x82000000
3822  li r5,32
3824  addi r4,r11,24028     → r4 = 0x82005DDC      ← 映像里的字符串**字面量地址**
3826  addi r3,r1,784        → r3 = &buf
3828  bl sub_82CFCE88(r3=&buf, r4=literal, r5=32, r6=0)   ← 拷进栈缓冲
3832  mr r4,r3
3834  mr r3,r31
3836  bl sub_82496708(r3=obj, r4=&buf)                    ← intern 缓冲里的串
```

**⇒ 客机的惯用法是：从映像取一个字符串字面量 → 拷进栈缓冲 → 把缓冲 intern 进表。**
**⇒ 那 503 处 `lis 0x820E` + `addi -0x36A0`（= 0x820DC960）就是这种「字面量地址」的用法。**
**⇒ 0x820DC960 处的内容是 4 个零字节 ⇒ 拷出来是空串 ⇒ 散列 0 ⇒ 被拒 ⇒ 无限重试。**

**⇒ ⇒⇒ 下一问（很具体）**：原版 360 上 `0x820DC960` 处**应该**是什么？
* 若原版那里是 `"XTS Transport"`（而不是 4 个零字节）⇒ **我们的映像在这一处偏了 4 字节**
  ⇒ 要查的是**映像提取**（XEX 解包）而不是客机代码；
* 若原版那里也是零字节 ⇒ 这个字面量**本来就是空的**，客机在 360 上也不该 intern 它
  ⇒ 缺陷仍在「谁把这段列表交给客机」这一层。

**⇒ 判据是纯离线的**：在 `fh1_image_82000000.bin`（原版解压映像）与 `default.XEX`（XEX2 容器）
里对比偏移 0xDC960 处的字节。**⇒ 一条命令就能判。**

---

## 154. ★终审推翻：§147/§151 的「空串 ⇒ 插入被拒 ⇒ 无限重试」不是死锁根因

上一轮把「客机 intern 了一个空串、散列 0 被插入函数拒绝 ⇒ 无限重试」定为根因。本轮用三个独立手段做了终审，**结论是原版游戏做的正是同一件事**，所以这条线与死锁无关。

### 154.1 原版映像全扫描（Agent A）

工具 `cutIQ-final.py`（整映像 **5,799,936 条指令**，两遍：Sweep A 每函数重置常量表；Sweep B 按 PPC EABI 保留 callee-saved r13–r31）。
`bl` 目标解码经 capstone 校验 **3979/3979 一致**；函数归属用 recomp 函数表（76,265 条）与原映像 prologue 扫描（`0x9421xxxx`）交叉验证，**56,387/56,403 一致**。

对 `0x820DC960`（及 950/954/958/95C/964/96C/968）：

| 类别 | 结果 |
|---|---|
| **store（写入者）** | **0 条**（索引 store、内存常量传播、跨过程 callee 重扫均为 0） |
| **4 字节读** | **0 条** |
| **1 字节读** | **1 条**：`0x83086058  lbz r11,0(r24)`，紧接 `cmplwi r11,0` + `beq 0x83086244` ⇒ **原版读到 0 就跳过，不解引用** |

503 处只是把**地址本身**当 `const char*` 物化后传参（`lis 0x820E` + `addi -0x36A0`）。真正碰它的两个 callee：`sub_823E0A40`（strncpy 型，dest r3 / count r4 / src r5）与 `sub_82A7F710`（strlen 型，`lbzu r6,1(r4)`）。

> ⇒ **0 是正确初值；原版镜像内没有任何填充函数。原版游戏在运行时看到的就是 0。**

### 154.2 原版 PowerPC 逐字节核对（Agent B）

原版 `.text` 就在我们自己的 flat image 里（file offset = VA − 0x82000000），可直接解码比对：

| 原版地址 | 机器码 | 语义 |
|---|---|---|
| `0x82CFC608` | `38ABC960` | `addi r5,r11,-13984` ⇒ **0x820DC960** |
| `0x82A959EC` | `386BC960` | `addi r5,r11,-13984` ⇒ 0x820DC960 |
| `0x8284C1E8` | `3BC9C960` | `addi r8,r9,-13984` ⇒ 0x820DC960 |
| `0x82A95A10` | `38AAC964` | `addi r5,r11,-13980` ⇒ **0x820DC964** |
| `0x82C06AFC` | `40820010` | `bdnzt CR0[2]`（hash==0 拒绝） |
| `0x82450F74` | `894B0000` | `lbz r10,0(r11)` |

**原版没有 SSO 分支、没有 null 检查**；`0x820DC964` 在整个重编译里只有 1 处引用（`sub_82A959F8`，无条件当 strcpy 的源，不是兜底）。

### 154.3 我们的重编译与原版语义一致

```
sub_82C06AD8 (插入):
  mr. r31,r3          ; 散列值
  bne 0x82c06b0c      ; 散列 != 0 才继续
  li r11,0 ; sth r11,0(r22) ; b 0x82c06cb4   ; 否则 *out = 0，返回失败
```
与原版 `mr. r31,r3` + `bdnzt CR0[2]`（EQ 位）**语义完全相同**：散列为 0 ⇒ 拒绝、写 0、返回。

### 154.4 顺带修正两处读数

* `"XTS Transport"` 在 **0x820DC964**（= +0x04），**不是** `0x820DC96C`（那里是 `"spor"`）。上一轮记的「+0x1C」也错了 8 字节（相对 0x820DC950 应为 **+0x14**）。
* `sub_82450F48` 的真身是「带长度的字符串拷贝」辅助（`r30 = arg1(src)`、`r31 = arg0(dest)`、strlen 循环后调 `sub_8240D528(dest, src, len)`），**不是取名函数**。

> **判决：§147 / §151 的根因撤回。** 这条线与死锁无关，本轮不再追。

---

## 155. ★载入器逐字节正确：排除了「映像提取偏差」这条假设

### 155.1 先纠正一个循环论证

`tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_image_82000000.bin` 的时间戳是 **2026-10-23 08:22:37**，落在 `fnwS1-03`（08:22:12 起）运行区间内；写它的是 `xex_module.cpp:1041-1061` 的 `FH1_DUMP_IMAGE`。

> ⇒ **它是「我们端口 loader 写出的产物」，不是独立提取的原始映像。**
> 此前所有「与原版映像逐位一致」的结论，都是拿我们自己的产物当基准 ⇒ 属循环论证。

### 155.2 独立复现（Agent C）

从 `default.XEX`（XEX2 容器，AES-128-CBC + BASIC 压缩，header 0x4000）**独立**解密重建整张 flat image（`cutIS-xex-decrypt.py`）：

```
0 差异 / 23,199,744 字节    vs  fh1_image_82000000.bin
```

**⇒ 载入器正确，映像提取没有偏差。**

### 155.3 PE 节表 ⇒ `0x820DC960` 在只读的 .rdata 里

| 节 | vaddr | vsize | rawptr | rawsize |
|---|---|---|---|---|
| `.rdata` | 0x00000600 | 0x003667FC | 0x00000600 | 0x00366800 |
| `.pdata` | 0x00366E00 | 0x0006F938 | 0x00366E00 | 0x0006FA00 |
| `.text` | 0x003E0000 | 0x00E0E634 | 0x003D6800 | 0x00E0E800 |
| `.data` | 0x011F0000 | 0x0031E3C8 | 0x011E5E00 | 0x000EF000 |

`.rdata` 的 vaddr == rawptr ⇒ file offset == RVA，**0x820DC960 的字节没有任何映射歧义**。

> ⇒ **0x820DC950 落在 .rdata（只读）⇒ 原版运行时那里必然也是 0，不可能被运行期填充。**
> 客机运行时实测字节 `00 00 00 00 58 54 53 20`（census `STR[0] d0=`）与映像逐字节一致。

### 155.4 附带结论

`lis` 解码全量审计（`cutIZ-lis.py`）：**138,873 / 138,873 精确匹配**（`stored == (imm&0xFFFF)<<16`），**无系统性地址偏移**。

---

## 156. ★仪器冻结：上一轮「worker 卡在 sub_824843E8」只描述了 t=1.8 s

`fh1_call_census.log` 的最后一行是：

```
FN-WATCH cumulative entries beat=36 t=1.819 s (never forgets, all entry paths):
```

此后各拍内容**逐字相同**（`CHAIN ... total_calls=454 / 204 / 100` 每拍不变，`THREAD-WATCH sub_824843E8 tid=2AE39EE0 entries=1 of 1` 也再没变）。
而运行本身一直走到 **t = 100.273 s**（Eden 日志末行时间戳）。

> ⇒ **「worker 停在 sub_824843E8」是 t=1.819 s 的快照，不是结束态。** 上一轮基于它的判决（以及「无限重试 900 次/秒」）全部失效。

**判据补充（第三次踩同一族）**

> ⇒ **仪器的读数停止 ≠ 被测对象停止。**
> 本轮再次命中：census 停在 1.8 s，但 `fh1_trace.log` 一直写到最后一行的 `KeSetEvent` / `NtWaitForSingleObjectEx` / `NtAlloc`。
> ⇒ 任何以 census 为唯一来源的「线程在哪」结论，**必须先证明 census 活到了结束**；否则它只能描述它自己停下的那一刻。

---

## 157. 运行时真相（全部来自文件，不含推测）

### 157.1 闸门：无人释放

```
NtCreateSemaphore: from lr=0x82a6dd08 count=0 limit=16777215
NtCreateSemaphore: MADE handle=0xf80003c4
NTWAIT ENTER seq=702546785 handle=0xf80003c4 ctx=yes lr=0x82465ef8
WAITPROBE OBJ why=changed handle=F80003C4 ... creates=0 sets=0 resets=0 pulses=0
             queries=0 wait_enter=1 wait_ok=0 wait_to=0 signalled=-1 auto=1
stall: guest thread 1 still waiting after 3s on handle F80003C4 type 8
```

`NtReleaseSemaphore` 全程 **0** 次。闸门 `F80003C4` 由 `count=0` 创建，**`sets=0`** ⇒ 从头到尾没有任何人 signal 过。

### 157.2 客机是活的，而且在狂转

| 指标 | 读数 |
|---|---|
| `NTWAIT ENTER seq` | **738,411,617**（等待辅助函数被进入 7.38 亿次，≈7.4M/s） |
| 参与的句柄 | F8000370 / 03C4 / 14C8 / 14CC / 14F0 / 14FC，**全部在同一个 `lr=0x82465ef8`** |
| `KeSetEvent` | **793** 次，全部来自 `thread_seq=2` ⇒ 唯一在推进的线程只有 **~8 次/秒** |
| `NtCreateFile` | **537** 次 |

### 157.3 资产阶段已经跑完

客机逐个打开 `game:\media\wheels\*.zip`，最后一个是 `zen_turbo2.zip`（trace 行 21,416），随后才进入等待/自旋。
⇒ **资产加载不是卡点。**

### 157.4 两个冻结线程

`fh1_waiter_search.log` 的 12 个 `WAITER-SEARCH` 块交替记录：

| 线程 | 等的句柄 |
|---|---|
| `F8000014`（主线程） | `F80003C4`（闸门信号量） |
| `F8000374` | `F8000370`（事件，`NtCreateEvent type=1 initial=0`） |

---

## 158. ★Eden 未映射访问量化（此前从未被量化）

`cutJB-eden-unmapped.py` 解析 `eden_log.RUN.txt`：

```
unmapped events: 16283        wall span 0.017 .. 100.273 s
   Read32  0x1160FF250   3834      <- 伴随 Write64 @ 同址 = 1（读-改-写）
   Read8   0x1 .. 0x10   各 719    <- 从 NULL 页读 C 字符串
   Read64  0x2216199FE0     98
   Write64 0x2216199FE0     88
每 10 秒分桶：t=20 s 起稳定 ~2,000 次/10 s，一直持续到结束
首个事件 t=3.409   Read64 @ 0x1160FF250 / Write64 @ 0x1160FF250 = 1
```

> ⇒ **客机在 3.4 s 之后就在空指针/未映射页上跑**：对一个未映射页做读-改-写（3,834 次），以及从 NULL 页读字符串（各 719 次）。
> 这是本轮**唯一有独立证据、且此前从未被量化**的真凶方向。

---

## 159. 撤回一条探针伪像结论：哈希表「4 个 NULL 桶」

`fh1_waiter_search.log` 里写过：

```
dir[ 3] @83442B54 = 00000000  NULL: bucket never allocated
VERDICT: only 12 of 16 buckets are backed. A key whose high nibble selects a
      different bucket will fault, and the guest will keep walking.
```

**这条结论是探针自己的错。** 客机代码 `sub_82C06AD8` 里桶指针的取法是：

```
rlwinm r11,r31,4,24,27     ; r11 = (hash>>4) & 0xF0
add   r29,r11,r28          ; r29 = table + 偏移
lwzx  r11,r11,r28          ; r11 = *(u32*)(table + 偏移)
```

⇒ **桶槽步长是 16 字节**（16 个桶占 `table+0x000..0x0FF`），探针按 4 字节步长读 `dir[]`，把槽内的别的字段当成了桶指针。
表头 704 B 也因此解释得通：**256 B 桶目录 + 448 B（16 × 28 B）临界区**（临界区索引是 `hash & 0xF`，与桶索引 `(hash>>4) & 0xF` 取的是不同的位）。
`INVESTIGATION-STATUS.md` §11.3 早已写明「16 档 × 16 字节」——**探针的布局假设没有跟客机代码对齐**。

> **判据教训（新增）**
> ⇒ **探针读出来的字段布局，必须由客机代码反推，不能由探针自己假设。**
> 探针写错步长 ⇒ 造出一个「4 个桶没分配」的伪缺陷。同族：「『我看到的』≠『判据读的』」「工具自报成功不算证据」。

---

## 160. 本轮小结与下一步

### 160.1 已确证（本轮新增）

1. **载入器逐字节正确**（独立解密 `default.XEX`，0 差异 / 23,199,744）⇒ 不存在映像提取偏差。
2. **`0x820DC960` 在只读 .rdata，原版运行时同样是 0，且原版读到 0 就跳过** ⇒ §147/§151 的「空串」根因**撤回**。
3. **重编译在整条 intern 链上与原版 PowerPC 逐条一致**；`lis` 解码 138,873/138,873 全对。
4. **census 在 t=1.819 s 冻结** ⇒ 上一轮所有基于它的「线程在哪」结论只描述 1.8 s。
5. **客机活着、狂转**（等待辅助 7.4M 次/秒），闸门 `F80003C4` 的 `sets=0`，资产阶段已跑完。
6. **Eden 侧每 10 s 约 2,000 次未映射访问**，热点是一个未映射页的读-改-写（3,834 次）+ NULL 页读串（各 719 次）。
7. **「4 个 NULL 桶」是探针伪像，撤回。**

### 160.2 已派工（后台进行中）

* **A. 活体线程状态探针** —— 先查清 census 为什么在 1.8 s 停摆，并加一个能跑到结束的宿主侧线程状态探针（每线程 ~1 s 一行），把「worker 到底在哪」从 1.8 s 的快照升级成结束态的观测。
* **B. worker → `NtReleaseSemaphore` 的调用链** —— 定位释放点与「永不退出」的那个循环。

### 160.3 待查

* Eden 未映射访问 `0x1160FF250` 的来源：是客机算出的坏指针，还是宿主/模拟器侧。
* `sub_82C0F6C0`（插入时复制 key 的分配器）与 48 KB 桶分配的宿主实现。

### 160.4 验收判据（不变）

L1 = 启动完成 ∧ 清单走完 ∧ **`NtReleaseSemaphore ≥ 1`** ∧ `OUTSTANDING` 里 tid=1 消失；**且 ≥8 轮 + 一轮「关掉修复」的对照**。
进度数字一律用 **Eden 日志的真实时间戳**核对，不用客机自己的心跳。

---

## 161. 客机 VA → 宿主地址的换算，与宿主内存映射全表（本轮新增的基础事实）

### 161.1 换算公式（重编译侧唯一入口）

`pinyon_shift_pch.h`（`.local\pinyon-shift\.local\generated\default\`）：

```c
253  #define REX_PHYS_HOST_OFFSET(addr) (((u32)(addr) >= 0xE0000000u) ? 0x1000u : 0u)   // Win32 / Mac-ARM64
255  #else
256  #define REX_PHYS_HOST_OFFSET(addr) 0u                                             // 本目标（Switch）
359  #define REX_RAW_ADDR(x)   (FH1_SWEEP(x), FH1_PRAW(x), base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
398  #define REX_LOAD_U16(x)   ... base + (u32)(x) + REX_PHYS_HOST_OFFSET(x) ...
416  #define REX_LOAD_U8(x)    *(volatile u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
418  #define REX_LOAD_U32(x)   __builtin_bswap32(*(volatile u32*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
429  #define REX_STORE_U8(x, y)  ... base + (u32)(x) + REX_PHYS_HOST_OFFSET(x) ...
434  #define REX_MEMORY_SIZE 0x100000000ull
```

* `base` = `memory->virtual_membase()`（`xthread.cpp:875`）= `mapping_base_`（`xmemory.cpp:510/514-518`，取 `1ull << n`）；`physical_membase_ = mapping_base_ + 0x100000000ull`。
* ⇒ **宿主地址 = base + 客机 VA**（本目标 `REX_PHYS_HOST_OFFSET` 恒为 0）。
* ⇒ **客机 VA = Eden 日志里的地址 − base**。

> ⚠️ **重要性质：重编译的访存是「裸指针」，没有缺页处理。**
> `REX_LOAD_*` / `REX_STORE_*` / `REX_RAW_ADDR` 直接解引用 `base + x`。
> ⇒ **客机页若没被宿主 backing，写进去就直接落进 Eden 的未映射区**，而不是像真机那样由 OS 缺页处理提交。

### 161.2 宿主内存映射全表（`xmemory.cpp:542-560`）

| 堆 | 客机 VA 范围 | 类型 | 粒度 |
|---|---|---|---|
| `v00000000` | 0x00000000 – 0x40000000 | kGuestVirtual | 4 KiB |
| `v40000000` | 0x40000000 – 0x7EFFFFFF | kGuestVirtual | 64 KiB |
| `v80000000` | 0x80000000 – 0x90000000 | kGuestXex | 64 KiB |
| `v90000000` | 0x90000000 – 0xA0000000 | kGuestXex | 4 KiB |
| `physical` / `vA0000000` / `vC0000000` / `vE0000000` | 物理半区 0x00000000 起 | kGuestPhysical | — |

**预置窗口**（`link-trace.sh:163-164` 的编译宏，`mman_switch.cpp:219-260` 的 `PrePlace` 机制消费）：

| 窗口 | 宿主地址 | 大小 | 覆盖客机 VA |
|---|---|---|---|
| 1 | `0x182000000` | `0x01620000` | 0x82000000 – 0x83620000（XEX 映像） |
| 2 | `0x183620000` | `0x01C40000` | 0x83620000 – 0x85200000（函数表） |

**除这两个窗口外，客机虚拟区的页都靠 heap 按需 commit。**

### 161.3 缺页路径

`xmemory.cpp:622-624` 安装处理器：

```cpp
mmio_handler_ = runtime::MMIOHandler::Install(
    virtual_membase_, physical_membase_, physical_membase_ + 0x100000000ull,
    HostToGuestVirtualThunk, this, AccessViolationCallbackThunk, this);
```

`membase_end = physical_membase_ + 0x100000000` ⇒ **客机虚拟半区在受理范围内**，缺页应该会走到 `access_violation_callback_`。
`mmio_handler.cpp:371-424`：不在 `mapped_ranges_` ⇒ 调 `access_violation_callback_`（`xmemory.cpp:1105` 的 thunk）。

---

## 162. ★Eden 未映射访问的来源定位：客机 VA 0x160FF250 从未被 commit

### 162.1 换算

`base` = `virtual_membase()` = `0x100000000` ⇒

```
宿主 0x1160FF250  →  客机 VA 0x160FF250
```

### 162.2 事实链

1. `0x160FF250` 落在 `heaps_.v00000000`（客机 0x00000000–0x40000000）内。
2. **它不在任何预置窗口**（窗口 1/2 只覆盖 0x82000000 以上）。
3. ⇒ 它必须由 heap 按需 commit；而 Eden 连续 3,969 次访问它却始终未映射 ⇒ **那一页从未被 commit**。
4. **重编译树里没有任何一处能算出客机 VA 0x160FF250**（`cutJE-guestva.py` 扫全部 233 个 TU 的 `lis`+`addi` 组合，0 命中）⇒ **这个访问不是客机代码算出来的**，是宿主/SDK 侧（或宿主交给客机的指针）造成的。
5. 形态是**读-改-写**：

```
t=3.408758  Unmapped Read64  @ 0x1160FF250
t=3.412838  Unmapped Write64 @ 0x1160FF250 = 0x0000000000000001
```

⇒ **一个标志位/原子量写不进去**（写被丢弃）⇒ **等待它的一方永远自旋**。
这与「闸门信号量 `sets=0`、等待辅助每秒 7.4M 次」完全吻合。

### 162.3 同型故障的既有修法（代码里已经写死了）

`mman_switch.cpp:228-231`：

```
// Window 2 is the function table that Memory::InitializeFunctionTable places at
// guest image_base + image_size = 0x83620000, 0x1C40000 bytes.  Without it the
// table is never backed and the SDK's 8-byte-at-a-time zeroing of it turns into
// ~3.7 million "Unmapped Write64" log lines, which reads exactly like a hang.
```

⇒ **「客机区没被 back ⇒ 未映射写 ⇒ 读起来像挂死」这一类故障，本仓库已经踩过一次并用「预置窗口」修好了。**
本轮是**同一类故障的另一个实例**，落在 `v00000000` 堆里而不是映像/函数表区。

### 162.4 另一条独立缺陷：宿主侧 NULL 解引用

Eden 同时记录了 `0x2 .. 0x10` 各约 **719** 次、`0x8` **794** 次、`0x10` **737** 次的未映射读。
**这些不可能是客机访问**（客机访问必经 `base + x`，绝不会落在 0x2 这种地址）⇒ **这是我们宿主代码在解引用空指针**（例如把 null 的 `char*` 交给 `std::string_view` / `strlen`）。这是与 §162.2 **不同的**一条缺陷，本轮只定位不修。

### 162.5 已派工

* **C. 缺页按需 backing**：查清 `Memory::AccessViolationCallback` 为什么没有为 `kGuestVirtual` 的未 commit 页做 backing，然后**优先实现通用的「缺页时按需提交该页并重试指令」**；若不通用，则按既有范式扩展预置窗口。判据（构建前登记）：`Unmapped @ 0x1160FF250` 三轮均降为 **0**；次要判据 `NtReleaseSemaphore ≥ 1`；回归看 `NtCreateFile`/`KeSetEvent`/`NtAlloc` 计数与基线同量级（基线 537 / 793 / 322），墙钟一律用 Eden 日志时间戳。
* **A. 活体线程状态探针**（census 为什么 1.8 s 停摆 + 能跑到结束的宿主侧线程探针）。
* **B. worker → `NtReleaseSemaphore` 调用链**与永不退出的那个循环。

### 162.6 新增判据

> ⇒ **重编译的访存宏是裸指针，没有缺页处理** ⇒ **宿主必须保证「客机能碰到的每一个页」要么已 commit，要么缺页时能按需补上**。
> ⇒ 「未映射访问」这一类 Eden 日志，**不是噪声，是「客机碰了一个我们没 back 的页」的直接证据**；`Write = 1` 的读-改-写形态尤其致命（标志位写不进去 ⇒ 无限自旋）。
> ⇒ **判据**：任何「客机自旋/像挂死」的现象，先查 Eden 日志里的 `Unmapped Read/Write` 计数与地址形态，再看客机代码。
> 同族：「跨界的 struct 布局必须与客机一致」「跨界的写入长度也必须按客机那一份」——这次是**「跨界的页必须由宿主提供」**。

---

## 163. ★三个并行方向的结果（2026-10-23 上午～中午）

本节汇总三个后台方向（活体线程探针 / 释放链 / 缺页 backing）的结论。三者互相咬合，**指向同一条链**。

### 163.1 方向 A：census 为什么在 t=1.819 s 停摆 —— 是**宿主**死了，不是客机

**CONFIRMED**：census **没有自己的线程**。它的 beat 号就是 applet 主循环自己的帧计数 `frames / 30u`（`fh1_switch_main_extdata.cpp:8164`），而 trace 里的 `alive N s` 用的是同一个计数器（`:8102`、`:8106`）。在 `fnwS1-03` 里**两者都停在 beat 36** ⇒ 「census 停了」和「心跳停了」是**同一件事**；不存在被饿死的 census 线程，也不可能有 u32/环下标溢出（全程只有 1080 轮）。

**CONFIRMED**：beat 36 的 census 段本身是**完整的**（结尾在 `CHAIN` 块，`:4713`，由 `fh1_str_report` 写，是一拍里最后一个写者，调用点 `:8251`）。跟在 beat 35 的 `CHAIN` 之后的那组（`CALL-CENSUS/INDIRECT-TARGETS/XSTART-ENTRY-PROBE/CTORWALK-ENTRY-PROBE`）其实是 **beat 36 的开头**，在 EOF 处不存在。⇒ **宿主线程死在 beat 36 的 census 工作之后、`alive 37 s` 之前** —— 就在持有 `svcSleepThread`（`:8093`）和 stdout `fprintf/fflush`（`:8102`）的那 ~33 ms 窗口里。`consoleUpdate` 是空操作（`:114`）。

**CONFIRMED（来自文件）**：客机活着。Eden 日志（独立墙钟）连续记到 t=100.273 s —— 比 census 最后一拍晚 **≥97 秒**；之后等待计数又涨了 **+35,864,832**、`KeSetEvent` **+20**，还多出 48 个内核句柄。全程唯一的 `std::terminate` 出现在**运行末尾**，不在 1.8 s。
证据脚本：`eden-test\_scratch\cutJD-proof-census-stop.ps1`。

> **判据**：**「仪器的最后一拍」不等于「被测对象的最后一拍」。**
> 本轮再次命中：census 与心跳共用同一个计数器 ⇒ 两者同时停 ⇒ 单看任一个都会误判成「客机停了」。
> ⇒ **凡是要用「某个计数器停在哪」来界定「被测对象到哪了」的地方，必须先确认那个计数器与被测对象不是同一条命脉。**

### 163.2 方向 A（续）：新的活体线程探针

新探针写在 `sdmc:/fh1_thread_state.log`（常开句柄 + 每行 flush）。**它没有自己的线程**：它**挂在 SDK 的日志槽上**，因此**跑在客机的线程上**，能活到 applet 结束。

**四种「自己开线程」的设计在 Eden 上全部失败**（这些是可直接复用的避坑清单）：

| 设计 | 失败原因 |
|---|---|
| `std::this_thread::sleep_for` | `nanosleep` 在 libsysbase 里是 **ENOSYS 桩** → 未捕获 `std::system_error` → `std::terminate` → 进程死 |
| `svcSleepThread(1 s)` | 在**非主线程**上阻塞 |
| `armGetSystemTick()` | 绑在**被模拟的 CPU** 上；多核下推进不均 |
| `clock_gettime`（宿主时钟） | 在 Eden 会停调度的那个线程上挂死 |

**SDK 不保存客机 PC**：重编译代码没有 PC，`pc=` 只能是 `PPCContext::dispatch_address`。探针因此改为记录：句柄、客机 `X_KTHREAD` id/起始地址、LR、SP、r12/r30/r31（r31 = 所等句柄）、栈字和**按代码区间过滤的栈回溯**。

**探针揭示的（比冻结的 census 多得多）**：运行 `cutJD4-20261023-112235` —— **14 个客机线程，9 个停在 `lr=0x82465EF8`，等 9 个不同的句柄**（含 worker，`start=8255AE10`，等 `F8001544`）。
⇒ 冻结的 census 只看到 **5 个线程、1 个句柄** —— **又一个「仪器只看到了真相的一角」**。

产物：`out\fh1-cutjd\fh1-switch-cutjd.nro`（163,348,536 B，11:46）。报告：`eden-test\_scratch\cutJD-thread-probe.md`。
探针 diff：`cutJD-probe-only.diff.txt`（+442 / −5）。`fh1_trace.h` 未动。

### 163.3 方向 B：释放链与自旋点（CONFIRMED）

**`NtReleaseSemaphore` 在全部 233 个 TU 里只有一个调用点**：`sub_82474F98`（recomp.6.cpp:1018，guest 返回地址 `0x82474FA8`）。
（另一个信号量导入只有 `__imp__NtCreateSemaphore`，recomp.174.cpp:19928。）

```
sub_8255AE10     recomp.133.cpp:3668   ctx.lr=0x8255AE68   ← worker 线程入口
 └─ sub_82C00E50  recomp.187.cpp:23820  ctx.lr=0x82C00E70
     └─ sub_82474F98  recomp.6.cpp:1018   ctx.lr=0x82474FA8
         └─ __imp__NtReleaseSemaphore
```

`sub_8255AE10` 的直线流：`:3624 sub_8240AC00` → **`:3646 sub_824843E8()`** → `:3652/:3658` → `:3668 sub_82C00E50(0x832E6404,1)`。
**`:3646` 与 `:3668` 之间没有任何分支** ⇒ `sub_824843E8` 不返回，释放就永不执行（与实测 `sub_82C00E50` = 0 次吻合）。

**次要释放路径已排除**：`sub_824843E8` 内另有 `recomp.72.cpp:2276 → sub_82C84920 → sub_82C827C8 → sub_82E4AC00 → sub_82E4A4E0(recomp.115.cpp:30089) → sub_82C00E50`，但 `sub_82E4A4E0` 传的是 `r31+92`（recomp.115.cpp:30085），**不是** `0x832E6404` ⇒ 释放的是另一个信号量。

**自旋点（CONFIRMED）**：`sub_82CBCC58`（recomp.64.cpp:27334）里的**客机 free-list 链遍历**：

| guest PC | 含义 |
|---|---|
| `0x82CBCD64` | 循环头 |
| `0x82CBCD38` | 回边 `bne`（recomp.64.cpp:27736-27737） |
| `0x82CBCD78` | 循环体 |

**重编译自己的注释（recomp.64.cpp:27686-27693）**写明：只有两个出口 —— `f2 == 0xFFFF`（尾哨兵）与 `f6 >= r4`；**没有自环检测、没有跳数上限** ⇒ **哨兵一旦被写成 0，遍历就成环**。

运行时：`THREAD-WATCH sub_82CBCC58 tid=2AE39EE0 entries=5746 of 9788`；全部 2254 条 `spin=1` 都在 `sub_82CBCC58`；`tid=2AE39EE0` 就是 worker（它进过 `sub_8255AE10` 和 `sub_824843E8`）。

`0x832E6404` 访问表：物化 4 处（都当指针传）：recomp.133.cpp:3665（释放者）、recomp.160.cpp:40691（创建者 `sub_8315E8A8`）、recomp.176.cpp:43147、recomp.186.cpp:4065（等待者 `sub_8255AE80`）；**直接内存访问 = 0**（读走 `sub_82C00E48`，写走 `sub_82C00E10`）。`0xF80003C4` 不是客机字面量（全 recomp 0 命中），是宿主 `NtCreateSemaphore` 返回的句柄。

### 163.4 方向 C：缺页 backing —— 根因是「Eden 拥有 fault」

**CONFIRMED**：客机 VA `0x160FF250` 在 `heaps_.v00000000` 内但**从未被 commit**（该轮 placement 日志里**零条**对应记录）。
**关键机制**：我们的 SDK 自己的缺页处理**在 Switch 上是空实现** —— `rexglue\src\core\exception_handler_switch.cpp:43-46` 的 `ExceptionHandler::Install` 是 no-op ⇒ **fault 由 Eden 拥有**：读返回 0、写被丢弃。
⇒ 客机「往标志位写 1」的动作**永远丢** ⇒ 轮询永不结束。

**修法**（只动 `xmemory.cpp` 一个 TU，无头文件改动）：
* (a) `kPreCommitRanges`（xmemory.cpp:1659）增加一段被清零的 64 MiB，覆盖 `0x14000000-0x18000000`；
* (b) `Memory::AccessViolationCallback` 新增对 `kGuestVirtual` 页的**按需 backing**（`BackGuestVirtualPage`，xmemory.cpp:968、1026）—— 通用形式，但在 Switch 上因为缺页处理是空实现而**不生效**。

**三轮实测**（NRO md5 `F9A6A2E4…`，10:59:17）：

| | r1 | r2 | r3 | A/B 对照（关掉修复，同一棵树） | 08:22 基线 |
|---|---|---|---|---|---|
| `Unmapped @ 0x1160FF250` | **0** | **0** | **0** | 0（地址变了） | 3,969 |
| `NtReleaseSemaphore` | 0 | 0 | 0 | 0 | 0 |
| 未映射总数 | 111 | 96 | 95 | 149 | 16,283 |

**判别证据是 fault 的「形态」**：修复开 = `Write64=6 Read64=6`（6 次尝试后写入落地、自旋结束）；对照 = `Read64=62 Write64=57 Read32=14`（写被丢弃、自旋继续）。

**闸门仍未打开**（三轮与对照都是 `NtReleaseSemaphore` = 0）。

### 163.5 ★方向 C 带出的新线索：那个坏地址**每次构建都在变**

```
0x160FF250 → 0x115D313D0 → 0x14DFD3D0 → 0x1609F3D0 → 0x162693D0
```

* 每次都是 **32 位量**，都落在**客机堆的空洞**里，**每次都从未被 commit**。
* ⇒ **INFERRED：这是宿主/客机堆分配器发出一个「从未 commit 的客机 VA」**，而不是 guest 自己算出来的常量。
* ⇒ **64 MiB 预置窗只是碰巧盖住了当前这一个地址**；地址一变就可能漏。
* ⇒ **真正的修法必须是「宿主发出去的每一个客机 VA 都必须已经 commit」**，预置窗只是止血。

### 163.6 由此得到的根因假设（正在验证）

```
客机的 free-list 链里有一个「从未 commit 的客机 VA」
   ⇒ sub_82CBCC58 遍历它时既找不到 0xFFFF 哨兵，又没有自环检测/跳数上限 ⇒ 成环
   ⇒ worker 线程永远自旋 ⇒ sub_824843E8 永不返回
   ⇒ sub_82C00E50(0x832E6404,1) 永不执行 ⇒ NtReleaseSemaphore = 0
   ⇒ 闸门永不释放 ⇒ 主线程永久等待
```

**已派工**：方向 D 去坐实「那个坏 VA 是谁发出去的、为什么没 commit」，并给出最小修法与一个可判别的运行时实验。
**已派工**：方向 E 出**干净基线**（只含页面 backing 修复、不含新探针），跑 **≥8 轮 + 1 轮对照**。

> **判据（新增）**
> ⇒ **探针不能改变被测行为**：新探针挂在 SDK 日志槽上 ⇒ **它跑在客机线程上** ⇒ 它本身是「改变时序」的嫌疑犯。方向 E 必须先证明探针开/关的差异，再谈任何数据。
> ⇒ **并发构建会互相踩**：另一个会话同时在 `out\fh1-trace\` 构建并覆盖产物 ⇒ 产物必须放到**私有目录**，每轮记录 NRO 的 SHA-256。
> ⇒ **Eden 上的线程模型**：`nanosleep` 是 ENOSYS 桩（非主线程 `svcSleepThread` 会挂、`armGetSystemTick` 绑被模拟 CPU、`clock_gettime` 在被停调度的线程上会挂）⇒ **在 Eden 上要拿到贯穿全程的观测，就不能自己开线程，要挂在已经活着的线程上（SDK 日志槽）**。

---

## 164. ★★根因锁定：客机用 `RESERVE`（无 `COMMIT`）申请竞技场，我们的 SDK **从不真正 backing**

### 164.1 客机侧的申请（重编译代码，逐条可查）

```
sub_82CC5E58 → sub_82CC5CF0 → __imp__NtAllocateVirtualMemory
   recomp.0.cpp:27346-27368 → recomp.15.cpp:26784 → recomp.57.cpp:38046-38057
   flags: xtypes.h:121-132
```

**flags = `0x00902000` = `X_MEM_RESERVE | X_MEM_TOP_DOWN | X_MEM_NOZERO`**
**⇒ 没有 `X_MEM_COMMIT`。**

这在真机 360 上完全合法：先保留地址空间，**客机自己按需 commit**（写一页即触发 OS 提交）。

### 164.2 宿主侧：RESERVE 被当成「已经映射过了」

`rexglue\src\system\xmemory.cpp`：

```
BaseHeap::AllocRange   (~2184-2210)
    if (allocation_type == kMemoryAllocationReserve) {
        // "Reserve is not needed, as we are mapped already"      ← xmemory.cpp:2184-2186
        ... 跳过 commit ...
    }
    #if REX_PLATFORM_SWITCH
        ... 唯一真正 backing 的地方 ...                            ← xmemory.cpp:2204-2210
    #endif
BaseHeap::AllocFixed   (~2004-2018)   ← 同型路径
    守卫 ~2007 / ~2211：commit 被跳过时，页仍可能被标成 COMMITTED
xboxkrnl_memory.cpp:183                ← BaseHeap::Alloc 的 bool 返回值没被检查
```

**⇒ 客机拿到一段「地址空间预留」但宿主页从未 backing。**
客机往里写自己 commit 的页 ⇒ 宿主页未映射 ⇒ **Eden 拥有 fault**（Switch 上 `ExceptionHandler::Install` 是空实现）⇒ **读返回 0、写被丢弃**。

### 164.3 丢失的是什么

竞技场的 cell 链接偏移：

| 操作 | 位置 |
|---|---|
| push（写 next-offset） | `recomp.64.cpp:27469` |
| pop（读回） | `recomp.137.cpp:539` |

写被丢弃 ⇒ 读回恒为 0 ⇒ **`pool[].f4` 塌成 0** ⇒ 页链不一致 ⇒ **`sub_82CBCC58` 的 free-list 遍历成环**。

cell 地址的构成：`G + (page<<12) + pool[page].f4`（`recomp.137.cpp:534-539`）。
**实测的低 12 位恰好等于 `pool[].f4`**（6 次测量里 5 次是 `0x3D0`）⇒ **是结构化的客机地址，不是被截断的宿主指针**。
**⇒ 修正上一轮的说法**：那个坏值**不是**「宿主指针泄漏」，而是**「一个从未被 commit 的客机 VA」**。

### 164.4 ★A/B 把因果做实（11 轮 + 1 对照，方向 E）

| | 修复轮（每轮） | 对照轮（关掉 band-aid） |
|---|---|---|
| 该轮 flag 地址上的 fault 数 | **12** | **12,003** |
| 形态 | 6 Read64 + 6 Write64，**零 Read32** | **11,868 Read32** 轮询风暴 + 70 Read64 + 65 Write64 |
| 轮询是否结束 | **结束**（写落地了） | **不结束**（写被丢） |

⇒ **同一个现象的两端**：写落地 ⇒ 循环结束；写被丢 ⇒ 无限轮询。
⇒ 这就是「客机自旋」的直接机制。

### 164.5 修法（一句话）

**在 `BaseHeap::AllocRange`（xmemory.cpp:2184-2210）和它的孪生 `BaseHeap::AllocFixed`（:2004-2018）里，对 `MEM_RESERVE` 的申请也要真正 commit（back）宿主内存，并且不要在 commit 被跳过时把页标成 COMMITTED；同时检查 `xboxkrnl_memory.cpp:183` 那个未被检查的 bool。**

**注意**：当前树里那个 64 MiB 预置窗（`kPreCommitRanges` 加 `0x14000000-0x18000000`）是**同症状的 band-aid**，它恰好盖住了当前这一个地址（地址每次构建都在变：0x160FF250 → 0x115D313D0 → 0x14DFD3D0 → 0x1609F3D0 → 0x162693D0 → 0x164A93D0）。
⇒ **验证真修法时必须把 band-aid 关掉**，否则测的是 band-aid。

### 164.6 探针有没有改变被测行为？（方向 E 的 (A)）

**CONFIRMED：没有。**
* 那一次 29.19 s 的早死发生在**探针可证明未激活**的一轮（`fh1_thread_state::Start()` 从未被调用、日志从未被截断）⇒ 客机死在探针存在之前。
* 探针 OFF 的构建反而产生**更多**饥饿轮（3/8），探针 ON 是 0/3。
* 探针 ON 的轮次客机做活最多（每客机存活秒 241.7 / 223.0 trace 行 vs OFF 的 241.0 / 245.8 / 230.2 / 159.0 / 160.8）⇒ **日志槽回调对客机无可测量的代价**。
* 「1% 时钟」和「Eden 停调度」没有复现：探针时钟跑到墙钟的 87.5% / 65.9%，采样间隔中位数 1014/1036 ms。

### 164.7 干净基线（方向 E 的 (B)）

| 轮次 | 变体 | 墙钟(s) | 死亡(s) | flag fault | trace 行 | NtCreateFile | NtRelSem |
|---|---|---|---|---|---|---|---|
| A-on-1 | 探针 ON | 240.64 | 154.31 | 12 | 37,301 | 542 | 0 |
| A-on-2 | 探针 ON | 29.19 | 29.19 | 12 | 370 | 0 | 0 |
| A-on-3 | 探针 ON | 99.07 | 99.06 | 12 | 22,086 | 537 | 0 |
| B-clean-1..8 | 探针 OFF | 241.05 / 91.74 / 89.80 / 95.70 / 240.85 / 240.78 / 139.79 / 137.82 | … | 各 12 | 6,431 / 22,109 / 22,075 / 22,035 / 6,841 / 6,477 / 22,230 / 22,160 | 13 / 537 / 537 / 537 / 13 / 13 / 537 / 537 | 0 |
| **C-ctl-1** | **对照（关掉修复）** | 240.66 | 130.22 | **12,003** | 5,722 | 13 | 0 |

* 干净 NRO：`E:\AI\FH1_SWITCH\out\fh1-clean\fh1-switch-probe-off.nro`，163,344,440 B，SHA-256 `2285603754039155E82BD193F04F51FCA38A9371CABB5D063B42445654AB7BD6`。
* 共享文件与 SDK 的 sha256 未变；对照构建用完把共享 `out\fh1-trace` 的对象**逐字节还原**。

### 164.8 闸门仍未打开 ⇒ 链上还有第二处损坏

**SECONDARY 判据未达成**：12 轮全部 `NtReleaseSemaphore = 0`。
⇒ 链上至少还有另一处损坏。两条候选（方向 D 给出，均待验）：

1. **初始化差一**：`sub_82CC5E58` 的初始化循环（`recomp.0.cpp:27387-27401`）跑 **8191** 次却留下 `pool[8191].f2` 未写 ⇒ 若它读回 0，链就是一个 **8191 长的环**（独立的第二个自旋源）。
2. **三次 u32 覆盖**：`cutX-u32pool.py` 测到某个池项被三次 u32 写覆盖，把 `f0/f2/f4/f6` 全清零（历史记录见 §84/§85）⇒ **很可能就是同一个「写被丢弃/被覆盖」缺陷的另一种表现**，需独立验证。

> **判据（新增）**
> ⇒ **「客机申请了地址空间」≠「宿主给了它内存」。** 客机在真机上可以只 RESERVE 然后自己按需 commit；宿主若把 RESERVE 当成「已经映射」，客机随后的 commit 写入就会**静默丢失**（Eden 拥有 fault ⇒ 写被丢）。
> ⇒ **凡是要改「分配/commit」语义，先问：客机拿到的是什么（地址空间？页？），以及客机自己会不会再 commit 一次。**
> ⇒ **A/B 的判别力来自「形态」不是「数量」**：同一地址上 `6 Read64 + 6 Write64`（写落地、循环结束）vs `11,868 Read32`（写被丢、轮询不结束）⇒ 一眼可分。
> ⇒ **band-aid 必须能被关掉**：预置窗盖住了症状；验证真修法时要把它关掉，否则测的是 band-aid。

---

## 165. ★★修正根因：宿主把客机地址放在「客机指针解析不到的空间」里

### 165.1 上一轮（§164）的根因被推翻

我给出的假设是「32 MiB 竞技场用 RESERVE 申请、SDK 从不 backing」。**实测否定了它**：

```
MMAN place addr=0x12e000000 want=0x2000000 got=0x2000000 rc=0
MMAN place-INSIDE addr=0x12e000000 want=0x1000 …
```

⇒ **竞技场今天是有 host backing 的**（`xmemory.cpp:2204-2210` 的 `#if REX_PLATFORM_SWITCH` 块确实做了），而且**竞技场内部的 push/pop 是好的**（run 自带探针）：

```
CBCC58-S … gva=2E01DA40 host=000000012E01DA40 val=0A20 back=0A20 arena_base=2E000000
         off_in_page=A40 IN-ARENA … state=00000003 prot=00000003 committed=1 readable=1
```

⇒ **竞技场不是受害者。真正的缺陷在下一层。**

### 165.2 ★真缺陷

* 重编译的客机把**每一个**客机指针解析到 `virtual_membase_ + guest_address`（vmbase = **0x100000000**）。run 的探针自己就这么说：
  `vmbase=0000000100000000 translate=000000012E01DA40  for gva=2E01DA40`。
* 客机通过 `MmAllocatePhysicalMemoryEx`（`xboxkrnl_memory.cpp:424-440`）申请**物理**内存 ⇒ `PhysicalHeap::AllocRange`，其宿主基址是 `heaps_.physical` 的 **`physical_membase_` = 0x200000000** ⇒ 310 MiB 落在 **host 0x20a870000**。
* **客机随后用指向那块物理内存的指针，而重编译代码把它解析到 vmbase + guest_address ⇒ host 0x115C51350，那里什么都没有**：

```
guest asks  NtAlloc … *base=00000000 *size=02000000 type=00902000   (32 MiB, RESERVE)
            -> MmAllocatePhysicalMemoryEx -> 310 MiB physical at 0x0A870000, host 0x20A870000
guest uses  guest VA 0x15C51350 (inside that allocation)
            -> host 0x115C51350  ->  UNMAPPED
            -> 11,868 Read32 polls + 65 dropped Write64 = 1, spanning the whole run
```

⇒ **宿主把客机的地址放在了客机够不着的地方。** 写 `1` 被丢、轮询看不到标志位 ⇒ 客机整整一轮都在自旋。

**为什么 64 MiB band-aid「修好了」症状**：那个标志位地址在每个构建里都落进了 `0x14000000-0x18000000` 窗口（0x147D7350 … 0x164A93D0 全在内），而预置该窗口会在 `vmbase+VA` 处放一个真页 ⇒ **刚好落在客机指针解析到的位置**。**band-aid 盖住了症状，没碰缺陷。**

### 165.3 修法（已实现并构建）

> **宿主把地址交给客机时，必须在「客机自己的指针解析到的地址」(`vmbase + guest_address`) 上 backing，而且绝不能把没 backing 的范围报成成功。**

| 项 | 内容 |
|---|---|
| 主修 | `PhysicalHeap::Alloc` / `AllocFixed` / `AllocRange`：把物理范围**同时 alias** 到 `vmbase + guest_address` |
| 附带 1 | `BaseHeap::AllocRange` 的 RESERVE 分支**丢弃了宿主调用的返回值**（xmemory.cpp:2206-2208）⇒ 放置不足也会报成功 ⇒ 现在检查 |
| 附带 2 | `BaseHeap::AllocFixed` 孪生路径的 RESERVE **完全没有 host backing**（xmemory.cpp:2005-2006，空注释）⇒ 补上 |
| 附带 3 | commit 被跳过时仍把页标成 COMMITTED（`AllocRange`/`AllocFixed` 的 `page_size_ >= system_page_size_` 守卫之后）⇒ 修 |
| 附带 4 | `xboxkrnl_memory.cpp:183` 的 `heap->Alloc(...)` bool 未检查（失败时地址为 0 ⇒ 报 `X_STATUS_NO_MEMORY`，只是丢了原因）⇒ 修 |
| 头文件 | **未改任何头文件** ⇒ `link-trace.sh` 的 REBUILD 只重编了 `system_xmemory_marks.o` + `kernel_xboxkrnl_memory.o`，无全量重编 |
| band-aid | **64 MiB 预置窗已从树里移除** |

产物：
* fix：`out\fh1-fix\fh1-fix.nro`，163,352,632 B，sha256 `F60B407E00A61D0D8F5BB6762324D1AECECB6D7AA927430CF975FA8678F13C80`
* control：`out\fh1-fix\fh1-ctl.nro`（同一棵树**只回退**本轮 8 个 hunk；生成脚本 `cutJJ-make-control.py` 逐 hunk 断言命中、并断言 band-aid 不存在）

### 165.4 两个「剩余损坏者」的裁定

| 候选 | 裁定 |
|---|---|
| `sub_82CC5E58` 初始化跑 8191 次 ⇒ `pool[8191].f0` 未写 | **差一 CONFIRMED**（差一是真的），但**「8191 长环」理论被推翻**：初始化对**任何**记录都没写 f2/f4/f6；f4 对每条都从 0 开始 ⇒ **这是终止遍历，不是成环**。且 f0 是客机侧生成 TU 里的缺陷 ⇒ **只报告不修补** |
| 「三次 u32 写把 f0/f2/f4/f6 清零」 | **推翻**：三处候选全是**误判**（写的是 4 字节表 / 调用者的槽 / 页索引变量，都不是池）；而且**被丢弃的写会保留旧值，不可能把非零清成 0** ⇒ 那次观测是**探针索引伪像**（4 字节表正好在池前三个 12 字节项之前，表相对下标会落进池的头几项） |

### 165.5 ★那到底是什么让闸门关着（实测）

即使在 band-aid 轮次里（标志位的写落地了、轮询结束、fault 只有 12 次），**12 轮全部 `NtReleaseSemaphore = 0`**，worker 仍停在它的闸门句柄上（thread-state 探针 `r31=F80003C4*`）。

⇒ **标志位自旋只是一个症状；释放路径本身是另一处缺陷。**

线索（历史提交 `4474716`，2026-10-19）：「**信号量被创建了两次，释放路径读的是那个槽**」——
`sub_82C00E10` entries = 2、其唯一传槽的调用者 `sub_8315E8A8` entries = 2 ⇒ 槽 `0x832E6404` 上创建了两次信号量；主线程在第一次创建后读了槽并阻塞在 `F80003C4`；槽随后被覆盖成 `F8000404`；worker 的释放路径 `sub_82C00E50(0x832E6404, 1)` **读槽** ⇒ 只能释放第二个 ⇒ **主线程等的是一个没人会释放的句柄**。

（该结论在 2026-10-20 曾被标记为「已消除 / 已作废」，需要用当前树重新验证。）

### 165.6 正在做

* **方向 K**：把 alias 修复**测出来**（≥8 轮 + 1 轮对照；band-aid 已移除）+ 用 thread-state 探针给出 **worker 在运行末尾的确切位置**。
  判据：P1 修复轮该轮 flag 地址上的 fault = 12 或 0 且对照轮 >1,000（Read32 风暴）；P2 `NtReleaseSemaphore ≥ 1` 且 worker 不再停在闸门句柄；P3 trace/`NtCreateFile` 不回归；P4 对照复现风暴。
* **方向 L**：静态坐实 `sub_824843E8` 里**哪一个回边包含 `sub_82CBCC58` 的调用点**、返回值如何参与循环条件、以及「链成环」与「返回值用错」该如何用一个廉价运行时实验区分。

> **判据（新增）**
> ⇒ **「宿主给了客机一段内存」不等于「客机能用」**：客机指针解析到 `vmbase + guest_va`，宿主却把那段内存放在**物理堆的宿主空间**（`physical_membase_ + off`）⇒ 客机够不着 ⇒ 写被丢 ⇒ 自旋。
>   ⇒ **凡是把「地址」交给客机的宿主路径，都要问一句：「客机的指针会解析到哪个地址？那里有页吗？」**
> ⇒ **「预留」和「已映射」是三件事**：地址空间被保留 ≠ 宿主页被 backing ≠ 客机指针能解析到。上一轮的教训（RESERVE vs COMMIT）是这条的近亲，但真正的层次更深：**不是 commit 漏了，是放在哪儿错了。**
> ⇒ **band-aid 能「修好」症状而完全没碰缺陷**：本轮那个 64 MiB 预置窗恰好把「放错空间」的页挪到了客机解析得到的位置 ⇒ 症状消失、缺陷原样。⇒ **判据必须能区分「症状消失」和「缺陷被修」**：关掉 band-aid 再测。
> ⇒ 同族已在库：「跨界的页必须由宿主提供」「重编译的访存是『裸指针』⇒ 宿主必须按需 backing 客机页」「Eden 拥有 fault：Switch 上 `ExceptionHandler::Install` 是空实现」「RESERVE 与 COMMIT 的语义分离」。

---

## 166. ★alias 修复已实现并测量：P1 未达成 / P2 未达成 / P3 无回归 / P4 达成

### 166.1 逐轮结果（8 轮 fix + 5 轮 control，0 跳过）

wall = `eden_log.RUN.txt` 的末行时间戳；flag 地址**逐轮从日志推导**（它每次构建都在变）。

| 轮次 | flag 客机 VA | fault 总数 | Read32 | Read64 | Write64 | 310MiB? | alias? | flag 在已 back 范围内? | NtRelSem | trace/NtCreateFile |
|---|---|---|---|---|---|---|---|---|---|---|
| fix-5 | 0x15DB1450 | 569 | 422 | 76 | 71 | yes | **yes** | **yes** | 0 | 22,200 / 537 |
| fix-8 | 0x1666F450 | 590 | 443 | 76 | 71 | yes | **yes** | **yes** | 0 | 22,279 / 540 |
| fix-1,2,3,4,6,7 | — | 150–4,350 | 15–4,203 | 76 | 71 | **NO** | no | no | 0 | 饥饿（0–13 个文件） |
| ctl2-1 | 0x161FB3D0 | **9,917** | 9,782 | 70 | 65 | yes | **no** | **no** | 0 | 30,779 / 540 |
| ctl2-2 | 0x160D73D0 | **3,448** | 3,313 | 70 | 65 | yes | **no** | **no** | 0 | 21,937 / 537 |
| ctl2-3 | 0x152D33D0 | **8,089** | 7,954 | 70 | 65 | yes | **no** | **no** | 0 | 33,867 / 542 |

**判据裁定**

| 判据 | 结果 |
|---|---|
| **P1** 修复轮 fault = 12 或 0 | **未达成**：有效修复轮是 569 / 590（Read32 仍占多数） |
| **P2** `NtReleaseSemaphore ≥ 1` 且 worker 不再停在闸门句柄 | **未达成**：全部 0 |
| **P3** trace / `NtCreateFile` 不回归 | **达成**（有效轮 22,200 / 22,279 行、537 / 540） |
| **P4** 对照轮复现风暴 | **达成**（3,448–9,917，Read32 为主） |

六轮 fix 属于**退化轮**（客机在 310 MiB 分配发生前就饿死了 ⇒ 根本没有物理 flag），**报告但不计入**。
cutJJ 自己用**同一个 NRO** 跑的 8 轮再补 4 个有效 fix 样本（553–3,752 fault、406–3,605 Read32）⇒ **结论一致**。

### 166.2 ★alias 确实生效了 —— 但 Eden 仍然说「未映射」

```
MMAN place addr=0x114000000 want=0x9ea0000 got=0x9ea0000 rc=0      （t=0.480 s）
```

（请求区间 `0x10A870000…0x11DEA0000` 的**头段已被 back**，所以尾段落在 `0x114000000`。）

**⇒ flag 地址在每一个有效修复轮里都落在这个已 back 的范围内，fault 依然发生，写 `1` 依然被丢。**

⇒ **Eden 的「未映射」判定 consult 的不是我们做的那个 placement。**（同一轮里两条记录互相印证：**CONFIRMED** 是「判定与 placement 不一致」这件事；**INFERRED** 是它究竟 consult 了什么。）
⇒ alias 把轮询速率降了约 **8–20 倍**（9,917 → 569），但**没有修好**。
⇒ 关键观察：**cutJJ 的 alias 是「第二份拷贝」，不是「同一批物理页的共享映射」**。

### 166.3 ★worker 的确切阻塞链（终于拿到了）

**不是 free-list 遍历 `sub_82CBCC58`** —— 那是**主线程**在 t≈11–12 s 的位置。

```
worker（tid=3，入口 sub_8255AE10，guest 线程 start=8255AE10）
  → sub_824843E8   （巨型初始化，recomp.72.cpp:1146）
    → sub_825A6328
      → sub_8240AC00
        → sub_823E91C0     （等待包装）
          → NtWaitForSingleObjectEx(handle, type=8, timeout=∞)
   lr=82465EF8   r12=823E91D4   r31=F8001544*（第 4 轮） / F8001540*（第 7 轮）
```

**⇒ worker 从未到达释放点 `sub_82C00E50(0x832E6404, 1)` ⇒ `NtReleaseSemaphore` 恒 0。**
**⇒ worker 等的句柄每轮都在变（F8001544 / F8001540），而主线程稳定等 `F80003C4`。**

### 166.4 句柄事实

| 项 | 值 |
|---|---|
| 槽 `0x832E6404` 的值 | **F80003C4**（与主线程所等**一致** ⇒ 句柄管道正确） |
| 主线程 | `WAITPROBE in seq=1 handle=F80003C4 thread=F8000014 tid=1 timeout_ms=∞`；`wait_enter=1 wait_ok=0 signalled=-1` |
| worker | 停在**另一个**句柄上（`r31=F8001544*` / `F8001540*`） |

⇒ **「信号量被创建两次、槽被覆盖」那条历史结论（提交 `4474716`）在当前树上不成立**：槽与主线程所等一致。

### 166.5 产物与验证（可复核）

| 产物 | 大小 | sha256 |
|---|---|---|
| `out\fh1-fix\fh1-fix.nro` | 163,352,632 B | `F60B407E00A61D0D8F5BB6762324D1AECECB6D7AA927430CF975FA8678F13C80` |
| `out\fh1-fix\fh1-ctl.nro` | 163,348,536 B | `8210218E8F2A41C4ACBFF46A753E8F21896C004D0D0274AC30662E35901776F0` |

* **内容级证明**：fix NRO 含全部 6 个 cutJJ 标记，control NRO 一个都不含。
* **共享构建目录已逐字节还原**：还原构建的 sha256 = `f60b407e…f13c80`（与被测 fix NRO 相同 ⇒ 构建是确定性的，目录回到 fix 状态）。
* 报告：`eden-test\_scratch\cutJK-alias-measure.md`；cutJJ 报告的 §4/§5 已补齐。

### 166.6 下一轮（已派工两个方向）

* **方向 M（Eden 语义）**：**Eden 的「未映射」判定到底 consult 什么？** 按 goal 的指示去 GitHub 找 Eden/xenia 的 `core/memory.cpp`（`Unmapped Read` / `Unmapped Write` / `HW.Memory` 标签），读出 624/645 行的代码路径，解释「明明已 back 却报未映射」，并给出「端口要怎么做才能满足 Eden 的检查」。
* **方向 N（客机侧）**：**worker 等的 `F8001544` 到底是什么？** 是 event / semaphore / **线程句柄**（trace 里 `Added handle:F800153C for N3rex6system7XThreadE` 说明线程句柄就在 F80015xx 段）？谁创建、谁应该 signal、为什么没发生；判定是「死锁」「等完成」还是「丢失唤醒」；并给出一个能判别的廉价运行时实验。

> **判据（新增）**
> ⇒ **alias（第二份拷贝）≠ 共享映射**：同一段虚拟地址有两个映射时，Eden 的判定与我们的 placement 不一致 ⇒ **要让它认可，必须让「客机指针解析到的那个地址」本身就是那份映射，而不是它的副本**。
> ⇒ **「fault 数下降」不等于「修好了」**：alias 把 9,917 降到 569（8–20×）看着像进步，但 Read32 风暴仍在 ⇒ **判据要看 fault 的形态与绝对量级，不能看降幅。**
> ⇒ **退化轮必须单独标注**：6 轮 fix 因为客机在关键分配发生前就饿死而无效 ⇒ 「310 MiB 分配是否发生」是**每轮的前置判据**，不是可选项。
> ⇒ 同族已在库：「『卡死』与『太慢』要用计数器的增长率来判」「判别『两个实现是否等价』要看 fault 的形态」。

---

## 167. ★死锁结构完整闭合（三层），并锁定到宿主侧的间接分派

### 167.1 完整结构（全部有运行时证据）

```
tid=13  线程体 sub_825A6208（入口 0x825A6320 → 纯尾跳 `b 0x825a6208`，recomp.168.cpp:4144-4149）
        "[ExCreateThread] OK start=0x825a6320 tid=13"
        ★ 它是**唯一**会 NtReleaseSemaphore(obj+2272) 的线程（recomp.195.cpp:5353-5357）
        ★ 它卡在宿主侧的间接调用里，被调函数**从未进入**（见 167.2）
   ↓
tid=3   worker（sub_8255AE10）阻塞在 NtWaitForSingleObjectEx(F8001544)
        —— 一个自动重置信号量（NtCreateSemaphore count=0 limit=0xFFFFFF，guest lr=0x82a6dd08
           → sub_82A6DCB8，recomp.174.cpp:19926-19928；obj+2272 由 sub_825A6328 写，recomp.33.cpp:4889-4893）
        ⇒ 等的就是 tid=13 要释放的那一个
   ↓
        sub_824843E8 因此永不返回 ⇒ sub_82C00E50(0x832E6404, 1)（recomp.133.cpp:3660-3668）永不执行
   ↓
tid=1   主线程阻塞在 NtWaitForSingleObjectEx(F80003C4) = 闸门（全局槽 0x832E6404，
        由 sub_8315E8A8 创建，recomp.160.cpp:40684-40698；等点在 sub_8255AE80，recomp.186.cpp:4060-4068）
        ⇒ 死锁
```

`__imp__NtReleaseSemaphore` 在全部 233 个 TU 里**只有一个调用点**：`sub_82474F98`（recomp.6.cpp:1016-1018）。

### 167.2 tid=13 卡在哪：宿主侧，被调函数体从未开始（五个独立证据）

| 证据 | 内容 |
|---|---|
| 1 | `ctx.dispatch_address` = **0x823F3650**，**仍被置着**。被调函数的序章会清掉它（recomp.158.cpp:46-48），宏在调用返回后也会清掉（pch.h:659）⇒ **被调函数体从未开始** |
| 2 | census（`kPcSampleStride=1`，每次客机入口都采样）最后一拍停在 `i=1022 sub_82CBEC18 / i=1023 __savegprlr_24`，计数器在 beat 101→104 冻结在 `entries=38783128`；**`sub_823F3650` 在 302,607 行里出现 0 次** |
| 3 | `lr=82CBECC4` = recomp.75.cpp:25527 在 `bctrl` 前存的值；`r12=82CC1E44` = `sub_82CBEC18` 保存的 LR；**`r30=1`（循环计数器）从不移动 ⇒ 不是自旋** |
| 4 | 最后一次宿主调用是 `WAITPROBE … tid=13 signalled_before=1` ⇒ **不是卡在 import** |
| 5 | 不在等待表里、无临界区；其他线程都停在 `lr=82465EF8` 且 `r31` 像句柄，**只有 tid=13 的 `pc != 0`、`r31=832AAC34`** |

⇒ **卡点就在 `pch.h:657`（写 dispatch_address）与 `pch.h:658`（发起调用）之间。**

### 167.3 ★新的根因假设：分发表的「未写槽」不是 0，而是垃圾指针

```c
// pinyon_shift_pch.h:558-559
#define REX_LOOKUP_FUNC(x, y) \
  (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))
// pch.h:641-660
rex_indirect_func_ = REX_LOOKUP_FUNC(base, target);   // :649
if (!rex_indirect_func_) {                             // :653   ← 只有「读到 0」才走兜底
  ctx.last_indirect_target = target;
  rex_indirect_func_ = rex::runtime::ResolveIndirectFunction(target);  // :655
}
ctx.dispatch_address = target;                         // :657
rex_indirect_func_(ctx, base);                         // :658
```

* 表基址（客机 VA）= `REX_IMAGE_BASE + REX_IMAGE_SIZE` = **0x83620000** —— 正是**预置窗口 2**（`link-trace.sh:164`：`REX_GUEST_PREPLACE2_ADDR=0x183620000ull SIZE=0x01c40000ull`）。
* 槽步长 **2 字节**，却按 **8 字节指针**读；客机函数起点在 PPC 里 4 字节对齐 ⇒ 槽距 8 字节 ⇒ 互不重叠（这部分是设计意图）。
* 最大可达槽字节偏移 = (0xE0F59C + 0x10000) × 2 = 0x1C3B38，+8 读指针 = 0x1C3B40 < 0x1C40000 ⇒ **表放得下**。
* **⇒ 致命点：若某个槽从未被填过，它读到的不是 0，而是预置窗口里的残留内容 ⇒ 非空 ⇒ `if (!rex_indirect_func_)` 兜底永不触发 ⇒ 宿主直接调用垃圾地址 ⇒ 线程跳飞、`dispatch_address` 永远清不掉。**
* **这与 167.2 的观测完全吻合。**

**⇒ 已派工两条**：一条实现修复（确保每个可达槽要么是有效指针、要么是 null）并做 ≥3 轮 + 1 轮对照；一条做覆盖度普查（表由谁填、覆盖哪些目标、缺口有多少、0x823F3650 的槽里到底是什么）。

### 167.4 Eden 的「未映射」判定语义（上游源码已读）

* **Eden 是 yuzu 血统**（本地二进制里带 yuzu CI 路径 `D:/a/Workflow/Workflow/src/`）。
* 上游：**`eden-emulator/mirror` @ tag `v0.2.1`**，`src/core/memory.cpp` ——
  <https://github.com/eden-emulator/mirror/blob/v0.2.1/src/core/memory.cpp>
* `:566-600` `GetPointerImpl` **只 consult `current_page_table`**（被模拟的 Switch 标题进程的 4 KiB 页表）；
  `:39-42` `AddressSpaceContains`；`:50-51` `current_page_table = &process.GetPageTable().GetImpl()`；
  **`:624`（Read）与 `:645`（Write）就是 `Unmapped Read{}` / `Unmapped Write{}` 的 LOG_ERROR —— 行号与格式与我们的日志逐字吻合**。
* **判定规则**：该页的表项必须持有**非零宿主指针**且类型为 `Memory`/`DebugMemory`/`RasterizerCachedMemory`。
  **Eden 从不问操作系统这个宿主地址是否被映射，不看 `PROT_*`，没有尺寸阈值。**
* **⇒ 我们的「backing」与 Eden 的「mapping」是两件事。** 端口的 Switch shim（`mman_switch.cpp:448`）做的是
  `svcMapMemory(dst=guestVA, src=heapPtr, size)`，而 Eden 的 `svcMapMemory` 是 **alias/move**：
  它把源**解除映射**，再把源的物理页映射到 `dst`（`k_page_table_base.cpp:1003-1088`，尤其 `:1052-1059`）。
  **`rc=0` 只说明 SVC 返回成功，并不证明 `dst` 上存在 `Memory` 型条目。**
* 只有走到 `OperationType::Map` → `Memory::MapMemoryRegion` → `MapPages` 才会建条目，而宿主指针来自
  **Eden 的 DRAM + 客机「物理」地址**（`memory.cpp:551`）⇒ **任何宿主 `mmap`/`AllocFixed`/`aligned_alloc` 都无法满足 Eden。**
* 本地反证：`cutJJ-fix-6` 把 `0x114000000`+`0x9ea0000` 放好（rc=0，2430 次 placement，**0** 次 `place-FAIL`），
  随后 Eden 仍报 `Unmapped Read64 @ 0x1151EB450` **×15001** —— **地址就在已 back 的范围内**。
* 决定性实验：把 `user\config\sdl2-config.ini` 的 `HW_Memory` 设为 `Debug`，比�� `Mapping {phys} onto {va_start}-{va_end}`（`memory.cpp:532`）与 `Unmapped` 行。

### 167.5 撤回一条：free-list 遍历不是自旋点

* `sub_82CBCC58`（recomp.64.cpp:27334）的 **3 个调用点全在 `sub_82449608`**（直线代码、0 回边），
  其唯一调用者 `sub_8240A848` 也是直线代码且**没有直接调用者**（只能间接派发到达）。
* `sub_82449608` **在三处都丢弃了返回值** ⇒ **它不是循环条件**。
* 运行时：worker 进过 `sub_82CBCC58` 5746 次（fnwS1-03）/ 2 次（cutJJ-fix-8）；
  4044 / 9826 次池观测里 `f2` 有 100% / 70% 是 `0xFFFF`，**从未观测到 `f2 == 0`**。
* ⇒ **遍历会正常返回，不成环**；`pool[8191].f0` 未写的差一是真的，但它**不是**自旋原因（`f0` 是链的**前驱**，遍历的出口只测 `f2`/`f6`）。
* ⇒ **之前把主线程在 t≈11–12 s 的位置当成 worker 的位置，是把两条线程混了。**

### 167.6 探针纪律（Eden 上的线程模型，四个坑全灭）

| 设计 | 失败原因 |
|---|---|
| `std::this_thread::sleep_for` | `nanosleep` 在 libsysbase 是 **ENOSYS 桩** → 未捕获 `std::system_error` → `std::terminate` → 进程死 |
| `svcSleepThread(1 s)` | 在**非主线程**上阻塞 |
| `armGetSystemTick()` | 绑在**被模拟的 CPU** 上，多核推进不均 |
| `clock_gettime`（宿主时钟） | 在 Eden 会**停调度**的那个线程上挂死 |

⇒ **解法：不要自己开线程，挂 SDK 的日志槽**（日志槽跑在客机线程上，因而活到运行结束）。
⇒ 附带限制：**SDK 不保存客机 PC**（重编译代码没有 PC，`pc=` 只能是 `PPCContext::dispatch_address`）——
**而这一次，那个 `dispatch_address` 恰好成了最关键的证据。**

> **判据（新增）**
> ⇒ **「槽位表」类查表结构，未写项必须读作 0**：查表拿到**非零但无效**的指针，比拿到 0 危险得多 ——
>   0 会触发兜底路径，垃圾指针会直接被调用。
> ⇒ **判别「宿主调用了坏指针」的最强证据是 `dispatch_address` 之类的「意图」寄存器仍被置着**：
>   被调方会清它、调用方返回后也会清它 ⇒ 它仍被置着 ⇒ **被调方从未开始**。
> ⇒ **「自旋」与「跳飞」必须分开**：`r30=1` 这类循环计数器不动 ⇒ 不是自旋；是**跳到了别处**。
> ⇒ **多线程的观测必须按 tid 对齐**：主线程与 worker 可以在同一段代码里分别呈现「像自旋」的采样。
> ⇒ 同族已在库：「『卡死』与『太慢』要用计数器的增长率来判」「仪器的计数器可能与被测对象同源」「在模拟器上要拿到贯穿全程的观测就不能自己开线程」「『我看到的』≠『判据读的』」。

---

## 168. ★分发表假设被两个 Agent 一致否证；新探针指出真正的阻塞点是宿主文件 I/O

### 168.1 「未写槽 = 垃圾指针」假设 **REFUTED**（两个 Agent 独立得出同一结论）

| | 结论 |
|---|---|
| Agent Q（覆盖度普查） | `0x823F3650` **是已登记函数**（`pinyon_shift_init.cpp:1916` → `sub_823F3650`）。槽 = 客机 `0x83646CA0` / 宿主 `0x183646CA0`（偏移 0x26CA0），值 = `&sub_823F3650`。运行期日志：`fh1_trace.log:183` "Registered 419524 recompiled functions (0 duplicates, 0 rejected)" |
| | **3,702,119** 个可达槽里 **3,282,595** 个未写（88.67%），**419,524** 个已写（+17 个 thunk 槽）；离线统计与运行期普查**完全一致** |
| | 未写槽**读作 0**：预置窗口用 `aligned_alloc` 的**未初始化**缓冲，但 loader 随后 `memset` 了 `0x1C3EB38` 字节（`xmemory.cpp:1325` `Zero(table_base, table_size)`）⇒ 未写 ⇒ NULL ⇒ `ResolveIndirectFunction` ⇒ **记录在案的 trap，而不是垃圾调用** |
| | 全部 3 张表 4.6M 格的普查：**foreign=0、lost=0**；`indirect.unregistered` 在每份日志里都是 **0 次** |
| | 跨 30 轮 / 约 10,000 个线程采样：**0** 个样本的 `pc` 落在已写集合之外、**0** 个 `indir!=0` |
| Agent P（实现 + 测量） | 探针读出 `raw=0000000083AD4F00 … matches=true … verdict=OK-REGISTERED`；相邻的**未登记** `0x823F3654` 读出 `0000000000000000` → `NULL-UNREGISTERED` ⇒ **兜底路径工作正常**。`DTAB-BACKING nonzeroBytes=0` ⇒ 窗口确实是全 0 |

**⇒ 撤回「未写槽读作垃圾指针」。** 教训：查表结构的「未写项语义」是**必须实测**的，不能从「窗口是未初始化内存」推出来。

**Agent P 顺带做的加固（行为中性）**：预置窗口创建时就清零（`core/mman_switch.cpp:485`，开关 `FH1_DTAB_ZERO_BACKING`）、`SetFunction` 读回校验、整表普查探针（`function_dispatcher.cpp` `ProbeSlot`/`AuditDispatchTable`）、由 SDK 线程驱动的 beat 探针（`kernel_state.cpp`）。
**没有改 `pinyon_shift_pch.h`**（避免 233 个 TU 全量重编）。`src\system\kernel_state.cpp` 曾被一次 PowerShell 切片失误弄坏，已从另一份 checkout 重建并逐行 diff 校验。

### 168.2 ★但新探针直接指出了真正的阻塞点

```
tid 3 卡在  0x831EDB9C  =  __imp__NtCreateFile
           0x831EDB6C  =  __imp__NtQueryInformationFile
```

**⇒ worker 线程停在文件 I/O 的导入 thunk 上 ⇒ 宿主侧的 `NtCreateFile` / `NtQueryInformationFile` 没有返回。**

**先前被判为「非瓶颈」的嫌疑重新变成头号嫌疑**：`rexglue\src\kernel\xboxkrnl\xboxkrnl_io_info.cpp:156-174` 的 **`XFileSectorInformation` 是一个桩，返回路径哈希而不是真正的簇 LBA**。客机打开 ZIP 后要靠扇区信息定位 EOCD（中央目录结尾）；返回值不对 ⇒ ZIP 读不出来 ⇒ 反复重入文件 I/O 路径。
基线里每次开档都紧跟一行 `XFileSectorInformation: handle=… path='media\wheels\….zip' lr=0x830ebc38`（`sub_830EBC08`，recomp.90.cpp）。

**⇒ 已派工**：先判定故障形态（宿主侧阻塞 vs 客机侧重试循环），再定位确切的路径与宿主函数，然后实现正确的 `XFileSectorInformation`（**先读客机怎么消费那个结构**再定语义，不许猜），≥3 轮修复 + 1 轮对照。

### 168.3 两条线程链的最终形状

```
tid=3  worker ──► 卡在宿主 __imp__NtCreateFile / __imp__NtQueryInformationFile（文件 I/O 不返回）
        └─ 同时也是等 F8001544（等 tid=13 释放 obj+2272）的那条等待链上的线程
tid=13 sub_825A6208 ──► 唯一会 NtReleaseSemaphore(obj+2272) 的线程
tid=1  主线程 ──► 等闸门 F80003C4
```

**⇒ 两条链必须同时解开才能开闸门**：tid=13 要走到释放点，tid=3 要从文件 I/O 里出来。

### 168.4 运行基线漂移（必须知道）

同一棵树、同一二进制，两轮之间的客机进度**差异极大**（trace 6,431–22,230 行、`NtCreateFile` 13–537）。22,038/537 那条基线**在当前树上两个构建都复现不了** ⇒ 漂移是**既有的**，不是本轮修复造成的。
⇒ **判据的「无回归」带必须重新测量，不能沿用旧数字**；每轮都要报自己的数。

> **判据（新增）**
> ⇒ **「查表结构的未写项是什么」必须实测，不能从「那块内存是未初始化分配的」推出来。**
>   本轮两个 Agent 都独立测出「未写槽 = 0，兜底正常」，我基于「窗口未初始化」的推断是错的。
> ⇒ **一条死锁链上可能同时有两条独立的阻塞**：本例 tid=3 既在等 tid=13 的信号量，又卡在宿主文件 I/O。
>   **解开一条不等于解开死锁。**
> ⇒ **运行基线会漂移**：判定「无回归」要用同树同构建的当轮对照，不能拿历史数字比。
> ⇒ 同族已在库：「『我看到的』≠『判据读的』」「查表结构的未写项语义」「判别『两个实现是否等价』要看 fault 的形态」「多执行体的日志必须能归属到具体执行体」。

---

## 169. ★又否证一条：「宿主文件 I/O 不返回」是假象；真正的拦路者是**早期挂死**，而当前树是**双峰**的

### 169.1 「客机停在 `__imp__NtCreateFile`」是采样假象

* `pc=0x831EDB9C` **确实**意味着「正在宿主调用里」：`REX_CALL_INDIRECT_FUNC` 在调用前写 `ctx.dispatch_address`、返回后清（pch.h:657-659），而 `HostToGuestFunction`（`rex/ppc/function.h:406`）不碰它。
* **但那个调用会返回。** 插桩构建：**539/539 次开档、524/524 次扇区查询全部完成**，每次 11–12 ms。
* 在归档的 `cutJK-ctl2-2` 轮里，tid 3 的 PC 在 tick 25/51/70/72 **会离开那个 thunk**。
* **⇒ 原因是探针骑在 SDK 日志槽上，而开档路径正是客机打日志的地方 ⇒ 采样恰好落在那里。**
* 另一条同型陷阱：`NtWaitForSingleObjectEx` / `KeSetEvent` 等**也是**客机打日志的地方 ⇒ **「PC 停在某个 import 上」不能推出「卡在那个 import 里」。**

### 169.2 Agent R 实际做的修复（方向正确，判据诚实）

* `XFileSectorInformation` 由「返回路径哈希」改成 **`ceil(file_size/1024)`**（语义取自客机的消费端：`sub_830EBC08` → 对象 +0xF8 → `(v & 0x3FFFFF) * 1024`，recomp.51:23784 = 1024 字节扇区数；本工程没有实现 `XFileStandardInformation`，所以这是客机唯一的 size 通道）。
* `xboxkrnl_io_info.cpp` / `xboxkrnl_io.cpp` 里两处**函数内 `std::map`/`std::set` 无锁**改为加锁。
* 产物：`out\fh1-io\fh1-switch-fix.nro`，163,377,208 B，SHA-256 `D274A9DF926C1A3B52CA307E80D124F2665B8DA65274DB4BBBEC182B8C0CFF91`；基线 `fh1-switch-base.nro` 163,369,016 B，`86D00C27…`；回滚脚本 `cutJR-revert.py --apply`。

**判据结果**：P1 不成立（两个构建的槽位相同，无区分力）；P2 在 fix-1 达成（539 次开档、528 个不同 `game:` 路径、最后一个 `game:\media\audio\Radio\`，**已越过 wheels**）但对照轮也达成 ⇒ 无区分力；**P3 失败：9 轮全部 `NtReleaseSemaphore = 0`**；P4 无回归。

### 169.3 ★真正的拦路者与最要紧的新事实

* **真正的最内层阻塞点：客机的惰性初始化单例 `sub_8240AC00`（worker tid 3，`lr=0x8240AC08`）**，经 VFS 构造函数 `sub_8255AE80` 进入，**在任何文件 I/O 之前**。
* **★ 当前树是双峰的：9 轮里 7 轮在早期就挂死**（修复开与修复关**都**如此）。⇒ **在双峰被解释清楚之前，任何修复都无法被验证。**
* 22,038/537 那条旧基线在当前树的**两个**构建里都复现不了 ⇒ 漂移是**既有的**，不是今天这些修复造成的。

### 169.4 两个头号嫌疑（已派工 bisect）

1. **今天被大改的 tracked 文件**（`git diff --stat`）：
   `fh1_switch_main_extdata.cpp` **+4,485**、`kHostTable_speech.cpp` **+6,717**、`kHostTable_xmedia.cpp` **+3,200**。
   后两个是 **facade 模块函数表** —— 本项目**已经被 facade 符号撞车坑过一次**（`INVESTIGATION-STATUS.md` §〇）。
   ⇒ **A/B：把这三个文件 revert 到 HEAD 构建并对比早期挂死率**（保存副本 → revert → 构建 → **立即还原并用哈希验证**）。
2. **`kernel_state.cpp` 是手抄重建的**：20:35 被重写（68,645 B），而磁盘上唯一的另一份是 **2026-09-15 的 50,983 B** ⇒ 差 **17.6 KB**，需要逐项分类「今天的探针新增」与「**被丢掉的原有功能**」。该文件持有内核对象/句柄状态，丢代码会造成「有时早期挂死」。

> **判据（新增）**
> ⇒ **「PC 停在某个 import 上」不能推出「卡在那个 import 里」**：import 路径往往正是客机打日志的地方，采样会天然落在那里。
>   ⇒ **要证明「卡在宿主调用里」，必须证明「该调用的返回标记/计数器不前进」**（本例用 539/539 完成计数否证）。
> ⇒ **「插桩能采到」与「对象真的在那儿」是两件事**；采样的**机制性偏好**（日志点、指令边界）会系统性偏置观测。
> ⇒ **双峰/偶发故障必须先给出可复现率**，否则任何单轮结论都不成立；修复的验收必须用「≥N 轮 + 对照」并比较**率**，不是比较某一轮。
> ⇒ **重建过的文件要按「差异分类」审计**，不能只看 diff 好不好看：今天的探针新增 vs **原有功能丢失**，后者是回归。
> ⇒ 同族已在库：「『我看到的』≠『判据读的』」「判别『两个实现是否等价』要看 fault 的形态」「仪器自报成功不算证据」。

---

## 170. ★双峰归因：**不是源码回归，是竞态**；两个头号嫌疑全部否证

### 170.1 嫌疑一：facade 今天被改过 —— **否证**

* `git diff` 比的是 **HEAD（10-19）**，不是今天：`kHostTable_speech.cpp` mtime = **2026-10-20 21:15**、`kHostTable_xmedia.cpp` = **2026-10-20 21:13**；`out/fh1-facade/*` **自 10-20 起从未重建** ⇒ **08:22 基线与今天每一轮链接的是同一份 facade 字节**。
* `kHostTable[]` 数组与 HEAD **逐字节相同**（6714 / 3197 项，无一项位置变化）。那 +6.7k / +3.2k 行只是把 `#include "pinyon_shift_funcs.h"` 换成**内联 `DECLARE_REX_FUNC`** 展开 —— 是 `docs/INVESTIGATION-STATUS.md:86-88` 记录的**刻意修复**。
* `build-facades.sh:226` 会**重新生成**这两个文件 ⇒ revert 活不过一次 facade 重建；`link-trace.sh:489` 直接复制 10-20 的 `.o`（SHA `c16472dd…`/`f8954cca…`，各轮 REUSED）。
* 「把标题 revert 到 HEAD」**根本编不过**：今天 04:00 重编的客机对象需要 `fh1_pool_store_probe`/`fh1_ent`/`fh1_ext`/`fh1_copy_tick`/`fh1_copy_done`，只有当前标题定义。

### 170.2 嫌疑二：`kernel_state.cpp` 手抄重建丢了代码 —— **否证**

* 磁盘上还有一份**派工单里漏掉的** `kernel_state.cpp.bak-20261005-0725`（10-02，同血统）。
* **10-02 → 当前：丢失符号 0、丢失行 0**；新增只有今天的探针（`DtabNowMs`(:1376)、`DtabProbeThreadEntry`(:94)、`StartDispatchTableProbe`(:108)、`ProbeDispatchTable`(:1382)）＋ `SnapshotThreads` 的重排版。
* **09-15 → 当前：丢失符号 0**；8 行差异全部落在**变大了的 6 个函数内部**（+2322/+2441/+2431 B）⇒ **没有要恢复的东西。**

### 170.3 A/B（各 6 轮交错跑，避免机器漂移偏置）

| 变体 | GOOD | PARTIAL | HANG | 早期挂死率 |
|---|---|---|---|---|
| `ctl` 当前树 | **0** | 3 | 3 | **100 %** |
| `poff` 标题探针关（只差 1 行） | **4** | 2 | 0 | 33 % |
| `ksoff` `kernel_state` 探针关 | **3** | 3 | 0 | 50 % |

Fisher p：ctl/poff 0.061、ctl/ksoff 0.182、poff/ksoff 1.000。
**独立复现**（12:18 probe-on vs 12:25 probe-off，只差一行）：**1/3 vs 1/3，p = 1.000** ⇒ **探针假设 UNPROVEN**（不是已否证，只是没证据）。

### 170.4 ★★新的框架：这是**竞态**，不是回归

* **同一份二进制**既产出 GOOD 也产出 HANG ⇒ **竞态**。
* **每一个挂死轮都停在 `DTAB-BEAT threads=1`** ⇒ **worker 线程根本没被创建**（`sub_8255AE80` → 惰性单例 `sub_8240AC00` 之前），**在任何文件 I/O 之前**。
* 08:16 的挂死轮与 08:20/08:22 的 GOOD 轮**共用同一个二进制**（marker 序列一致、`fh1_trace.h:283` 指纹一致）⇒ **双峰早于今天的任何改动**。
* **10:11–11:46 有一段 100 % 失败期**，也早于当天所有改动。
* **`NtReleaseSemaphore == 0` 在 GOOD 轮里也一样** ⇒ **它不是闸门的判别式**（此前一直当它是，必须撤回）。
* 挂死轮的签名彼此差异极大（分别停在创建信号量、创建 XObject、只剩 1 个线程）⇒ **非确定性早期失败**的典型形态。

### 170.5 已派工：抓这条竞态

* 用**已有的 18 轮**做逐轮刻画（线程数序列、冻结前最后几行 trace、唯一存活线程的 PC/LR/它等的句柄、那个句柄有没有人能 signal）。
* ★**先查模拟器侧**（最便宜、证据指向它）：每一轮 `eden_log.RUN.txt` 里 **applet 生命周期事件**（`Service.AM` `SetFocusHandlingMode`、`SetOutOfFocusSuspendingEnabled`、`Suspend`/`Resume`）出现的时间点 —— 在已知 GOOD 的 `fnwS1-03` 里它们只出现在**拆机时**（t≈100.2）⇒ **挂死轮里它们是不是出现在 t≈25？即 Eden 是否把标题切到后台/挂起？**
* 再查宿主侧启动顺序（`ExCreateThread` 依赖哪个 host 状态、有没有锁）。
* 验证：**修复 10 轮 + 对照 10 轮**交错；**预先登记判据：修复的 GOOD 轮率必须严格高于对照**，并给出原始计数与显著性（若不显著就照实说并给 p 值）。

> **判据（新增）**
> ⇒ **「同一份二进制有时好有时坏」= 竞态**，这时**不要去改源码语义**，要找**顺序/可见性/外部状态**（模拟器的焦点与挂起、宿主的启动握手、锁）。
> ⇒ **「探针开着就更差」这种直觉要靠独立复现证伪**：本轮 `ctl` 0/6、`poff` 4/6，但换一对二进制复现是 1/3 vs 1/3（p=1.000）⇒ **小样本下的 0/6 vs 4/6 完全可能是噪声**。
>   ⇒ **任何「比率差」的结论必须在另一批二进制上复现**，否则只能写 UNPROVEN。
> ⇒ **一个判据如果在同一份数据里 GOOD 轮也成立，它就不是判据** —— `NtReleaseSemaphore == 0` 在 GOOD 轮里同样是 0 ⇒ 撤回它作为「闸门没开」的判据，改用**资产是否全部打开 + 线程数 ≥ 2**。
> ⇒ **「探针的启停开关」必须只改一行**，否则 A/B 混进了别的变量（`poff` 正是这样做的：只差 `FH1_THREAD_STATE_PROBE_ENABLED 1`→`0`）。
> ⇒ **变体隔离优先用 docker bind-mount 覆盖，不要动共享树**（本轮 18 轮全程未 revert 任何 tracked 文件，`git status` 始终 ` M`）。
> ⇒ 同族已在库：「同一实现的不同轮次可能因未初始化内存而不同」「『我看到的』≠『判据读的』」「回归与一直如此要靠跨归档比」「新增检查必须能变红」。

---

## 171. ★竞态抓到：客机自旋在**未映射的客机页**上写 1；Eden 已否证；下一击 = **宿主指针漏进客机内存**

### 171.1 冻结点的确切形状

* 客机主线程循环 `create event → KeSetEvent → NtAllocateVirtualMemory`（LR `0x82CBB560` → `0x830ED194`，即 `__imp__NtAllocateVirtualMemory` 之后的返回地址，recomp.57.cpp:38056），随后**永远自旋在一个未映射的客机页上**，往 `base + 0x…7D0` 写 1。
  **低 12 位恒为 `0x7D0`，高位每轮/每构建不同。**
* 没人能置它：**VFS worker `0x8255AE10` 从未被创建**。
* 更浅的挂死轮里线程都停在 **auto-reset event（`signalled_before=0`）** 与**没人释放的信号量**上：drainer `0x82A746F8` 等事件 `0x833165A0`，其生产者从未被创建（`xboxkrnl_threading.cpp:172-183`）。

### 171.2 ★Eden 不是元凶（CONFIRMED，已否证）

18 轮里 applet 生命周期在挂死轮与 GOOD 轮**完全一致**：启动时一次 `SetFocusHandlingMode`、**零** Suspend/Resume、`background=true` 只出现在干净退出的轮里。**不存在焦点/挂起分叉。**（此前「Eden 把标题切到后台」的假设被数据否掉。）

### 171.3 机制（INFERRED）：宿主侧仪器跑在客机自己的线程上，与客机争宿主锁

| 危险 | 位置 |
|---|---|
| 分发表普查**持着 `dispatch_mutex_`**（客机间接调用自己也要拿的那把锁，`GetFunction`，function_dispatcher.cpp:303）**走 4.6 M 格** | `function_dispatcher.cpp` `AuditDispatchTable` |
| 该普查经 `SnapshotThreads` → 标题探针 → SDK 日志槽 ⇒ **跑在客机线程上** | `kernel_state.cpp` `ProbeDispatchTable` |
| 标题探针**每行 flush 一次模拟 SD 卡**，而那在客机热路径上 | `fh1_switch_main_extdata.cpp` `Emit()` |

### 171.4 修法（纯宿主侧：不碰客机 TU、不碰 PCH）

1. `function_dispatcher.cpp:535` —— 普查**锁内拷元数据、锁外遍历**。
2. `kernel_state.cpp` —— 普查移出客机线程（`MaybeAuditDispatchTable()`，只由专用宿主探针线程驱动）。
3. `fh1_switch_main_extdata.cpp` —— `Emit()` 不再逐行 flush，改为**每样本一次** `FlushLog()`。

产物：`out\fh1-race\fh1-fix.nro`，163,377,208 B，SHA-256 `b95058ac023ccf77017e63a0a36a22b61f8b819b6d0cced0370975b26f774718`；对照 `out\fh1-bisect-nro\fh1-ctl.nro`（SHA `d274a9df…`）。

### 171.5 A/B（21 轮交错）+ 又一条判据被推翻

| | GOOD（537 文件里程碑） |
|---|---|
| fix | **2/11（18.2 %）** |
| control | **0/10（0 %）**（含归档轮共 0/16） |

* 预登记判据（修复率严格更高 + 对照低）**达成**，但**不显著**：单边 Fisher **p = 0.262** ⇒ **修复「不证明有效，只证明不有害」。**
* **`NtReleaseSemaphore` 在全部 21 轮（连两个 GOOD 轮）都是 0 ⇒ 它根本不是闸门**（此前一直当它是，必须撤回）。
* `DTAB-BEAT threads ≥ 2` 在 fix 7/11、ctl 6/10 出现 ⇒ **必要不充分**。
* **唯一能区分 GOOD 的判据 = 537 文件里程碑。**

### 171.6 ★★下一击：端口把**宿主指针**漏进了客机内存

客机寄存器里握着**被截断的宿主指针**：`r31 = 0x832DF610`、`0x832E0FF4`…，它们是从**客机内存**里读出来的。
本端口的换算是 `host = base + guest_va`，**base = 0x100000000** ⇒ 一个宿主指针 `0x1_83xxxxxx` 截断成 32 位正好是 `0x83xxxxxx` ⇒ **这些值就是「写进客机内存的宿主指针」的低 32 位。**
⇒ 客机把它当客机 VA 解引用 ⇒ **落到未映射页 ⇒ 正是客机自旋的那个地址的形状。**

**⇒ 已派工**：枚举所有「把宿主地址写进客机可见内存」的位置（`TranslateVirtual` 结果、XObject/`kernel.objects`（客机 0x3001AFF0 一带）、事件/信号量/线程结构、dispatch 表里的 `PPCFunc*`、线程创建路径），匹配观测到的值，定位客机侧消费者，给出「宿主写 ⇒ 客机读 ⇒ 未映射访问 ⇒ 自旋」完整链，并做 ≥24 轮 A/B（判据：537 文件里程碑率严格更高，给 Fisher p 值）。

> **判据（新增）**
> ⇒ **「客机自旋在未映射地址上」要先问「这个地址是怎么算出来的」**：低 12 位恒定 ⇒ 地址 = 某个被读出的值 + 固定偏移 ⇒ **那个被读出的值不是客机 VA**。
> ⇒ **宿主指针写进客机可见内存 = 客机必然拿它当客机 VA 用**：本端口 `host = base + guest_va`（base = 0x100000000）⇒ 截断后的 32 位宿主指针长得**就像**一个客机映像地址（0x83xxxxxx 在映像范围内）⇒ **极具迷惑性，不会被任何范围检查抓住**。
> ⇒ **「pre-registered 判据达成但 p 不显著」要照实写成「不证明有效，只证明不有害」**，不能写成「修好了」。
> ⇒ **一个判据在 GOOD 轮里也成立 ⇒ 它不是判据**（`NtReleaseSemaphore == 0` 在 GOOD 轮里也是 0；`threads ≥ 2` 必要不充分）⇒ **当前唯一有效的判据是 537 文件里程碑。**
> ⇒ 同族已在库：「同一份二进制有时好有时坏 = 竞态」「『我看到的』≠『判据读的』」「跨界的指针必须跨边界转换」。

---

## 172. ★再撤回一次「宿主指针泄漏」；自旋地址来自「错误的地址空间」——**物理地址被当虚址发布给客机**

### 172.1 撤回：`r31 = 0x832DF610` 那些值**不是**宿主指针

Agent 用 **SDK 自己的探针**证明：`XObjProbeDump`（`system/xobject.cpp:964-971`）打印的是 `(unsigned)(uintptr_t)native_ptr`，而 `native_ptr` 恒等于 `TranslateVirtual(guest_va) = vmbase + guest_va`（vmbase = 0x100000000）⇒ **截断后的低 32 位就是客机 VA**。
trace 里那个 `host=` 标签**才是误导**。同轮的 `XOBJ POST host=0x832df104` 也是客机自己的事件对象。

> ⇒ **我上一轮把「标签里的 host=」当成了证据。教训：日志字段的**名字**不是证据，字段**背后的代码**才是。**

### 172.2 但另有一类**真**的宿主指针泄漏（仍未知）

66 个归档轮里 **46 轮**自旋在 `0x21xxxxxxFE0` —— 这是 **`PPCContext` 寄存器组的 8 字节步长形状**（寄存器按 8 字节排布）。
`X_KPCR::host_stash`（`xthread.cpp:592`）是第一个，且已修；**第二个位置仍未知**。

### 172.3 ★自旋地址来自「错误的地址空间」

三个宿主点把**物理地址**发布给客机，客机当虚址用：

| 位置 | 说明 |
|---|---|
| `Memory::GetPhysicalAddress` | `rexglue\src\system\xmemory.cpp` |
| `MmAllocatePhysicalMemoryEx_entry` | `rexglue\src\kernel\xboxkrnl\xboxkrnl_memory.cpp:396-457` |
| `XmaDecoder::Setup` | `rexglue\src\audio\xma_decoder.cpp:108-112` |

**机制（除第一环外 CONFIRMED）**
* 自旋是 `vmbase + <页对齐基址> + 0x7D0` 处的**一个 64 位字**。
* 基址每轮在 `0x14761000..0x163D9000`（28 MiB）内变动；**偏移 `0x7D0` 在 12 个独立轮里完全相同**。
* 该轮完整的 `AR grant` 列表在 `0x14000000..0x18000000` **没有任何分配** ⇒ **该基址不是客机虚存**。
* Eden 模拟这个 fault（读→0、写→丢弃，`xmemory.cpp:1005-1013`）⇒ 客机的「发布标志 = 1」被丢弃 ⇒ 轮询永远看不到 ⇒ 循环永不结束 ⇒ **`ExCreateThread` 永不到达**。
* **INFERRED（强）**：基址是**物理地址**。**UNKNOWN**：是哪个点发布的 —— **该轮一个 `Mm*` 符号都没导入**。

### 172.4 free-list 遍历**再次被证伪**（Agent L）

* `sub_82CBCC58` 的 **3 个调用点全在 `sub_82449608`**（recomp.82.cpp:462/:497/:540），该函数 **0 回边**；其唯一调用者 `sub_8240A848`（recomp.223.cpp:356）**0 回边**，且**没有任何直接调用者**（只能经 `REX_CALL_INDIRECT_FUNC` 到达）。
* **返回值被丢弃**（三处都是 `mr r3,r28` / `lwz r3,80(r1)`）⇒ **它不是循环条件**。
* 遍历**只有一个出口**；成环则永不返回 —— 但**实测它会返回**（fnwS1-03 里 5746 次、cutJJ-fix-8 里 2 次）；4044/9826 次池观测中 `f2` 有 **100%/70% 是 `0xFFFF`**，**从未观测到 `f2 == 0`**。⇒ **遍历不是自旋源。**
* **但发现了一个「造环器」**：`f0` 是**前驱链接**，却在 recomp.64.cpp:27645-27654 被**当作下标**用（`pool[pool[page].f0].f2 = …`）⇒ **垃圾 `f0` 会造出环。**
* 往 `f2` 写 `0xFFFF` 的只有三处：遍历自身（**仅在哨兵出口，成环时不可达**）、`sub_82CC5F48`（:23589-23593）、`sub_82CBCDC8`（:27788-27789）。`sub_82410630` 只写页号（:474-479），**从不写 `0xFFFF`**。
* **真正的重复在 13 函数的调用环**（`sub_8240AC00→…→sub_82C0F6C0`），回边在 `sub_82410630`（recomp.137.cpp:438→577）、`sub_82C02CB8`（:22335→22460）、`sub_824CEE68`（6）、`sub_824CA238`（2）、`sub_8240AA48`（:321→394，**有界到 100**）。

### 172.5 一个方法论坑：现有扫描器**结构上看不见**这类

`fh1_hostptr_scan` 的扫描下限是 `0x200000000`，**大于**我们的竞技区 `0x100000000`；区间又跳过 `0x14000000-0x18000000`。
⇒ **它「查不到」不代表「不存在」。** 同族：「『我看到的』≠『判据读的』」。

### 172.6 已派工：最决定性的一击

**问题（用代码回答，不用猜）**：客机从 `NtAllocateVirtualMemory` 的出参拿到的基址，**当虚址用还是当自己的结构下标用？** 我们的宿主 `NtAllocateVirtualMemory_entry` **写进客机出参的到底是客机 VA 还是物理/宿主地址？** 三个候选点各自发布什么、客机怎么用？

**实验**：在这四处（`NtAllocateVirtualMemory_entry` + 三个候选点）各加一条有界诊断，打印「交给客机的地址值 / `vmbase + 该值` / 该宿主地址当前是否被 back」，跑 2–3 轮。
**预登记判据**：诊断必须对客机自旋的那个地址（`vmbase + base + 0x7D0`）打印「`vmbase + base` 是否被 back」——**被 back ⇒ 泄漏在别处；没被 back ⇒ 那个地址从来就不是客机 VA**。两种结果都是决定性的。

**⇒ 未跑 A/B**：没有确认的修复点，跑 A/B 只会量噪声。预登记判据已写进报告：修复的 537 文件里程碑率必须严格高于对照，并给 Fisher p 值。

> **判据（新增）**
> ⇒ **日志字段的名字不是证据，字段背后的代码才是**：`host=` 这个标签让「客机 VA 的截断值」被误读成「宿主指针」。
> ⇒ **探针的扫描范围本身会制造「不存在」的假象**：下限比被测空间还高 ⇒ 必然查不到 ⇒ **先核对扫描范围覆盖被测对象，再引用它的阴性结果**。
> ⇒ **「成环则永不返回」不等于「它成环了」**：必须同时有「从未返回」的正面证据（本例：它返回了 5746 次、`f2` 从未为 0）。
> ⇒ **「前驱链接」被当作下标用，是一类隐蔽的造环机制**：值本身合法（是个小整数），但语义错了。
> ⇒ 同族已在库：「『我看到的』≠『判据读的』」「阴性/红性对照不能指向会被修复动作吃掉的状态」「跨界的指针必须跨边界转换」。

---

## 173. ★★自旋的第一缺陷被修掉（spin 0/8 vs 8/8，p = 0.0002），但暴露出下一个缺陷：`PPCContext*` 宿主指针泄漏

### 173.1 四个（实为五个）发布站点，各自给的是物理还是虚址（CONFIRMED，代码 + 运行）

| 站点 | 给客机的是什么 | 判定 |
|---|---|---|
| `NtAllocateVirtualMemory`（`xboxkrnl_memory.cpp:68`，写 `:272`） | **客机 VA**（实测 32 MiB pool 落在 `0x2E000000`） | **CLEAN** |
| `MmAllocatePhysicalMemoryEx`（`:418`） | 物理堆 **view 里的客机地址**（物理空间另有 alias） | **CLEAN** |
| `Memory::GetPhysicalAddress`（`xmemory.cpp:917`） | **物理地址** | 可疑 |
| `XmaDecoder::Setup`（`xma_decoder.cpp:116`） | 往 XMA 寄存器写 **物理地址** | 可疑 |
| **`MmMapIoSpace_entry`（`xboxkrnl_memory.cpp:664`）** | **原样返回物理地址** | 新发现 |

### 173.2 ★★真正成因：arena 的 host view 有一个 **448 MiB 的空洞**

诊断读数：`ADDRKIND BAND lo=14000000 hi=18000000 committed_ranges=0`；
Eden 侧 `Unmapped Write64 @ 0x116243BD0 = 1`（**写被丢弃**）。
宿主四个站点**都没有发布过那个地址**（`MATCH (none)`）⇒ **它是客机自己算出来的**。

**arena 的 host view 只覆盖客机 `0x0-0x14000000` 与 `0x30000000-0x31000000`；`0x14000000-0x30000000` 这 448 MiB 完全没有映射。**
客机的 flag 地址 16 次观测**全部**落在 `0x14761000-0x163D9000` —— 正好在这个洞里。

### 173.3 修复（`rexglue\src\system\xmemory.cpp`）

* (A) 恢复并 **zero** 那段 64 MiB 预提交窗口 `0x14000000-0x18000000`；
* (B) 把物理 alias **记进客机虚存堆的页表**（此前它被 reconcile pass 当成 `kNoAccess` 收走，实测只活了 **10 秒**）。
两者都是**非虚成员函数**，**无 class layout 变更**。

### 173.4 A/B（干净的 8+8，两臂各自单一 build）

| 判据 | fix | baseline | p |
|---|---|---|---|
| **spin 是否出现** | **0/8** | **8/8** | **0.0002** ✔ |
| band fault 数 | **每轮恰好 12** | 191–742 | — |
| **537 文件里程碑率** | 1/8（12.5%） | 0/8（0%） | **1.0000（不显著）** |

**⇒ 第一缺陷修掉了（spin 彻底消失），但闸门仍未开。**

### 173.5 ★下一个缺陷浮出水面：泄漏进客机内存的 `PPCContext*`

537 不再上升，是因为客机**改卡在下一个缺陷**：自旋地址形状变成 **`0x21xxxxxxFE0`** —— 正是 **`PPCContext` 寄存器组的 8 字节步长**。
⇒ **宿主把「客机线程的 `PPCContext`（或其寄存器数组）的指针」写进了客机可见内存；客机把它当客机指针用 ⇒ 落到未映射页 ⇒ Eden 丢弃写 ⇒ 客机的「发布」永远不落地 ⇒ 无限循环。**
同类缺陷的**第一个实例已被修过**：`X_KPCR::host_stash`（`xthread.cpp:592`）⇒ **第二个位置仍未知**。

**⇒ 已派工**：枚举所有「把宿主指针写进客机可见内存」的位置（线程创建/交接、`X_KPCR`/`KTHREAD` 结构、dispatch 表、等待/事件路径、`host_stash` 的所有同型兄弟），用 run 日志里的 `MMAN place` 匹配出宿主分配地址与观测值对应，找出客机侧消费者，修复，并做 ≥12+12 轮交错 A/B（判据：P1 = `PPCContext` 形状的未映射访问在修复轮为 0、baseline 轮 > 0；P2 = 537 里程碑率显著更高）。

产物：`out\fh1-addr\fh1-addrkind.nro`，163,385,400 B，SHA-256 `dac8ca6ccbccf5485d11b97c2fbfd249818d3bec83d6710896ecc75aade6afa8`；报告 `eden-test\_scratch\cutJV-addr-kind.md`（38.7 KB）。控制 NRO `out\fh1-bisect-nro\fh1-ctl.nro` 哈希未变；另一项目的 `rr3-native-rehost.nro` 进程全程未被触碰。

> **判据（新增）**
> ⇒ **「未映射访问的地址形态」本身就是线索**：`0x21xxxxxxFE0` 的 8 字节步长 = 寄存器组；低 12 位恒定 = 「某个被读出的值 + 固定偏移」；`committed_ranges=0` = **宿主根本没把它 commit**。
> ⇒ **修好一个缺陷会让下一个缺陷显形**：本轮 spin 消失后，537 里程碑不再上升是因为客机**换了个地方卡** ⇒ 「指标没动」不等于「修复无效」，要看**下一个卡点是否变了**。
> ⇒ **A/B 要同时报「缺陷消失」与「目标指标」两条线**：本例前者显著（p=0.0002）、后者不显著（p=1.0000）⇒ 正确表述是「**这一层修好了，还差下一层**」。
> ⇒ **预置窗口/预提交区要在「重建/回收」流程里被显式登记**，否则它活不过 reconcile pass（本例只活了 10 秒）⇒ **「back 了」≠「还 back 着」**。
> ⇒ 同族已在库：「跨界的指针必须跨边界转换」「『我看到的』≠『判据读的』」「判别『两个实现是否等价』要看 fault 的形态」。

---

## 174. 第二个缺陷的形态测实了：**客机在跟着一个指向宿主 `PPCContext` 的指针链走**

### 174.1 故障地址是**宿主地址**（三个独立论据）

| 轮次 | 主导故障地址 | 次数 |
|---|---|---|
| `cutJV-fix-1` | `0x21F851FFE0` | 180 |
| `cutJV-fix-3` | `0x220EDEBFE0` | 188 |
| `cutJV-fix-5` | `0x22144BDFE0` | 13,434 |
| `cutJV-fix-7` | `0x21E2243FE0` | 13,115 |
| `cutJV-fix-8` | `0x2208F05FE0` | 13,138 |

1. **量级**：0x2208F05FE0 ≈ **136 GiB** —— 32 位客机地址不可能这么大。
2. **每轮都在变**（ASLR），而**低 12 位恒为 `0xFE0`**。客机派生的量（物理地址、相对 `virtual_membase_` 的偏移）应当**跨轮恒定**；只有宿主堆分配会随 ASLR 变。
3. **宿主自己的堆就在同一段**：`fh1_trace.log` 里 `XT Create step=spawned id=1 host=0x212ad32b80`、`XT Execute enter this=0x212ad01800` ⇒ 与故障地址同为 `0x21…`/`0x22…` 宿主堆段。

### 174.2 客机在那个地址上做什么

偏移相对故障地址的访问形态（`cutJW-shape.py`）：

```
+0x000 Read64 ×12343   Write64 ×773
+0x010 Read64 ×20      Write64 ×20
+0x018 Write8 ×1
+0x028 Read32 ×20      Write32 ×20
+0x030 Read64 ×60      Write64 ×40
+0x038 Read64 ×40      Write64 ×40
+0x040 Write64 ×40
+0x048 Read64 ×20      Write64 ×40
```

**8 字节步长的 64 位读写链**，其偏移集合 `{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}` 与**重编译 PCH 早就记录过的同一类故障逐字节相同**（`pinyon_shift_pch.h:348-352`：「Eden logged 30,962 unmapped accesses clustered on base+{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}」，当时就判定这是「**一条指针链，不是一个直接字段**」）。

`PPCContext`（`include/rex/ppc/context.h:223`）是 `alignas(0x40)`，开头是 `+0x00 r3, +0x08 r0, +0x10 r1, +0x18 r2, +0x20 r4, +0x28 r5, +0x30 r6, +0x38 r7, +0x40 r8, +0x48 r9`。
⇒ **客机在读一个宿主 `PPCContext` 的寄存器组。** `+0xFE0` 落在它的 FPR/向量半区（64 字节对齐 ⇒ 指向它的指针低 12 位必为 `0x020,0x060,…,0xFE0` 之一）。

### 174.3 ★泄漏点枚举：15 个「宿主→客机」写入点**全部已归类**，但**没有一个**发布宿主 `PPCContext*`

| # | 站点 | file:line | 落进客机内存的东西 | 判定 |
|---|---|---|---|---|
| L1 | `Memory::SetFunction` 分派表 | `xmemory.cpp:1422-1454` | 宿主**代码**指针（实测锚 `0x8A7CEAC0`） | **设计如此**（`REX_LOOKUP_FUNC` 要读回来当宿主指针调用）；且它**低于宿主指针下限** `0x100000000` ⇒ 不可能是故障值 |
| L2 | `X_KPCR::host_stash` | `xthread.cpp:592` | 原为 `thread_state_->context()`（宿主 `PPCContext*`），**现已改成 `pcr_address_`** | **已修**（实测 `XT PCR … host_stash=0x3001a000`，是客机 VA） |
| L3/L4/L5 | `GetPhysicalAddress` / `MmAllocatePhysicalMemoryEx_entry` / `XmaDecoder::Setup` | — | **物理**地址 | 另一类（物理≠宿主指针），存疑 |
| L6–L15 | `XObject`、`XThread::InitializeGuestObject`、`X_KPCR`、`XAPC`、`X_FIBER_CONTEXT`、`X_KSEMAPHORE/X_KEVENT`、`X_KPRCB/X_KTHREAD`、自旋锁、APC、`SaveContext/LoadContext` | — | 全是客机 VA / 32 位客机值 / 寄存器**副本** | **CLEAN** |

⇒ **泄漏点还没找到。**

### 174.4 已派工：最决定性的一击

**直接在宿主里扫客机内存，找那个泄漏指针的值。** 宿主拥有整个客机竞技区 ⇒ 只要在客机内存里搜到 `0x2208F05FE0` 这个 8 字节值，**它所在的客机 VA 就直接指出了持有它的结构**，进而指出写它的宿主代码。

实验：加一个有界宿主诊断，当看到低 12 位为 `0xFE0`（或落在竞技区宿主段内）的故障地址时，**扫描已 commit 的客机区域**找该值的 8 字节出现处（只扫已 commit 区、命中 N 个即停），报告每个命中的客机 VA + 周边字节 + **该 VA 属于哪个宿主结构**（用 `Memory::LookupHeap` / `BaseHeap` 区间 / 页表 / 已知全局：`kernel.objects` 客机 `0x3001AFF0` 一带、分派表 `0x83620000`、映像 `0x82000000-0x83620000`、`.data`、KPCR/KTHREAD/KPRCB 全局）。
拿到客机 VA ⇒ 找到持有它的结构 ⇒ 找到写它的宿主代码 ⇒ 修它（宿主绝不能让客机拿到宿主指针；需要不透明句柄就给客机 VA 或索引），再跑 ≥12+12 轮交错 A/B（P1 = `PPCContext` 形状的未映射访问在修复轮归零、baseline 轮 >0；P2 = 537 里程碑率显著更高，给 Fisher p 值）。

> **判据（新增）**
> ⇒ **宿主拥有那块内存 ⇒ 就能在里面搜到那个值** ⇒ **「泄漏到哪」不该靠猜结构，应该靠「搜那个值」。** 泄漏类缺陷的定位，**先搜值、再定结构**，比逐个结构审计快且不会漏。
> ⇒ **访问形态本身就是指纹**：8 字节步长的 64 位链 + 恒定的低 12 位 ⇒ 「指向某结构内部的某个偏移的指针」；而**跨轮恒定**（客机派生）与**跨轮变化**（宿主分配）是区分「客机算的」与「宿主给的」的决定性判据。
> ⇒ **PCH 注释里记录的旧故障形态就是现成的指纹库**：同一个偏移集合在两个不同轮次复现 ⇒ 同一个缺陷类。
> ⇒ 同族已在库：「跨界的指针必须跨边界转换」「『我看到的』≠『判据读的』」「事实基线若读取了另一个产物」。

---

## 175. ★客机在解引用一个**已死线程**的宿主 context —— 扫描把泄漏点缩到「生命周期」这一层

### 175.1 扫描结果（`cutJX-scan-20261024-120651`，`fh1_ctxleak.log`）

宿主在客机内存上扫了宿主带 `0x2100000000..0x2300000000`（31,449 个已 commit 页 / 16,101,888 个 64 位字，2 轮），同时打印每个**活**客机线程的宿主 context：

```
CTXLEAK-OWN handle=F8000014 tid=30013018 ts=0x212af32040 ctx=0x212af32080 ctx+0x20=0x212af320a0 ctx+0xFE0=0x212af33060
CTXLEAK-OWN handle=F8000374 tid=3001D018 ts=0x212f6d7040 ctx=0x212f6d7080 ctx+0x20=0x212f6d70a0 ctx+0xFE0=0x212f6d8060
CTXLEAK-OWN handle=F8000414 tid=3004C018 ts=0x21318ab040 ctx=0x21318ab080 ctx+0x20=0x21318ab0a0 ctx+0xFE0=0x21318ac060
CTXLEAK-OWN handle=F800040C tid=30044018 ts=0x2131879040 ctx=0x2131879080 ctx+0x20=0x21318790a0 ctx+0xFE0=0x213187a060
CTXLEAK-OWN handle=F80003E4 tid=30033018 ts=0x2130740040 ctx=0x2130740080 ctx+0x20=0x21307400a0 ctx+0xFE0=0x2130741060
```

### 175.2 ★两条把 bug 钉死的推论

该轮的主导未映射访问地址 = **`0x21EDE07FE0`（306 次）**。

1. **低 12 位是 `0xFE0`** —— 与每个活线程的 `ctx+0xFE0` **完全同形**。
2. **`0x21EDE07FE0 − 0xFE0 = 0x21EDE07000` 不是任何活线程的 context**（活的是 0x212af32080 / 0x212f6d7080 / 0x21318ab080 / 0x2131879080 / 0x2130740080）。
   ⇒ **客机在解引用一个「已经不在了」的线程的宿主 context。**
3. 扫描在整条宿主带里**没有**找到 `0x21EDE07FE0`（也没有 `0x21EDE07000`）的 8 字节出现 ⇒ **客机内存里并不存着这个指针 ⇒ 它是客机自己算出来的。**

> ⇒ **这不是「指针泄漏」这么笼统 —— 这是一个生命周期缺陷：宿主让客机够得到一个随后被回收/复用的宿主 context。**

### 175.3 扫描里的其它命中是**假阳性**（别追）

XEX 映像里有一张表，每项是 `(u32 序号, u32 客机 VA)` 对，例如：

```
CTXLEAK-HIT guest=832240F8 off=0F8 value=00000022820170F0
CTXLEAK-AROUND guest=832240C0 bytes=0000001482017150000000158201714400000016820171340000001A820171280000001B8201711C0000001C820171100000001D8201710000000022820170F0
```

拆成 u32 对就是 `(0x22, 0x820170F0)`、`(0x1D, 0x82017100)` …… **高位那个 0x21/0x22 只是表项序号**，恰好落在扫描带里 ⇒ 命中但不相关。
⇒ **扫描带选得太宽 ⇒ 假阳性淹没真命中** ⇒ 下一轮要把带收窄到「与该轮 ctx 同段的窄带」，并**按 8 字节对齐、排除 (u32, u32) 表项形态**。

### 175.4 已派工：生命周期缺陷的具体位置

查清「客机是从哪个客机可见字段拿到宿主 context 指针的」：
* `X_KTHREAD` 每个字段（尤其 context/wait/TLS/APC）、`X_KPCR`/`X_KPRCB` 除已修的 `host_stash` 外的**每一个**字段、`X_FIBER_CONTEXT`（寄存器**副本**里是否含自指针）、`XAPC`/`X_KSEMAPHORE`/`X_KEVENT`/`XObject` 头；
* `SaveContext`/`LoadContext` 与**纤维切换**：客机切线程时谁保存 FPR 半区（偏移 `+0xFE0`）并存到哪；
* 任何把宿主指针**截断成 32 位**存进客机内存的地方（`static_cast<uint32_t>` / `REX_STORE_U32`）；
* 客机侧消费者：算出 `base + 0xFE0` 并解引用的重编译代码（线程切换/FPU 状态保存路径，`sub_82CC5E58` / `sub_82CC5CF0` 出现在 thread-state 回溯里）。

修法方向（择一并说明理由）：(a) **绝不把宿主 context 指针发布进客机可见内存**（改成客机可见索引/句柄）；(b) 线程退出时**清零**该客机可见字段；(c) 让 context 终身存活（昂贵，只有客机确实需要时才选）。

验证：≥12+12 轮交错 A/B；**P1 = 低 12 位为 `0xFE0` 的未映射访问在修复轮归零、baseline 轮 >0**；**P2 = 537 里程碑率显著更高**（给 Fisher p 值）；P3/P4 仅作参考。

> **判据（新增）**
> ⇒ **「context 的形状相同」不等于「是同一个 context」**：地址低 12 位一致只说明**同形**；要确认是不是活的那个，必须**把活线程的 context 逐个列出来对照**（本轮正是这么排除的）。
> ⇒ **扫描带要按「与被测对象同段」来收窄，并排除结构性假阳性**（本轮 64 位字扫描把 `(u32, u32)` 表项的高半当成了指针）。
> ⇒ **「客机内存里搜不到那个值」本身是重要信息**：说明**客机是算出来的**，不是存出来的 ⇒ 找「从哪个字段算出它」比找「谁存了它」更对路。
> ⇒ **「进程退出时清字段」和「从不发布指针」是两种不同修法**，前者依赖所有退出路径都走到 ⇒ 优先选后者。
> ⇒ 同族已在库：「跨界的指针必须跨边界转换」「泄漏类缺陷：先搜值再定结构」「事实基线若读取了另一个产物」。
---

## §176  死锁链被推翻为「阻塞点」，真阻塞点收敛到 `NtCreateFile` 内部（2026-10-24 13:xx）

### 176.1  先撤回两条被当作事实的前提

**(1) 「客机在解引用一个已死线程的宿主 context」——撤回。**

上一轮（§175 前后）把 Eden 未映射访问里「低 12 位恒为 `0xFE0`」的一簇地址解释成
「客机算出了某个已死线程的 `PPCContext*` 并解引用它」。本轮证伪：

* `rex/ppc/context.h:223` 的 `struct alignas(0x40) PPCContext` 实测布局约 `0xA60`
  （32×GPR=0x100，`lr`/`ctr`/`reserved`，`msr`+8×`cr`+`fpscr`+`vscr_sat`+2×u32，
  `f0..f31`=0x100，`v0..v127`=0x800）。
  **偏移 `0xF60` 根本不在 `PPCContext` 之内**（`f0` 在 `0x158`，`sizeof` < `0xB00`）。
  ⇒ 「ctx+0xFE0」这个形状是巧合，不是寄存器组指针。
* `pinyon_shift_pch.h:253` 的 `REX_PHYS_HOST_OFFSET` 在 Win32 上对 `>=0xE0000000` 加 `0x1000`，
  其余为 0；`REX_RAW_ADDR/REX_LOAD_*` 全是 `base + (u32)x + REX_PHYS_HOST_OFFSET(x)`，
  `base = 0x100000000`。
  ⇒ **客机的每一次访存都落在 `0x100000000` 竞技区里**，
  那簇 `0x21E5265FE0` / `0x21EDE07FE0` / `0x21F2D29FE0` / `0x2214EBFFE0`
  （共 52 个不同地址、940 次访问，4 个簇，每簇形状一致：基址 4 KiB 对齐、跨页、32/64/8 位混合读写）
  **是宿主访问已释放/未映射的堆块，不是客机访问**。
  ⇒ Eden 侧证据只能定位到「宿主」，不能归因到「客机」。

**(2) 「闸门 `F80003C4` 是 537 文件里程碑的阻塞点」——撤回（这是本轮最重要的更正）。**

* GOOD 基线轮 `eden-test\runs\fnwS1-03-20261023-082212` 的 `fh1_crash.log` 末帧里，
  **主线程 tid=1 同样停在** `lr=82465EF8 r31=F80003C4 caller_r12=823E91D4`
  （= `sub_82465EC0` 等待包装器 / `sub_823E91C0`），tid=2 同样停在 `F8000370`。
  **而那一轮开满了 536 个文件。**
* 两轮的 census 都给出 `sub_82474F98`（`__imp__NtReleaseSemaphore` 的唯一包装）
  **entries=0** ⇒ **客机从来没有调用过 `NtReleaseSemaphore`**，
  闸门信号量在两轮里都从未被释放过。
  ⇒ **「闸门是否打开」不是判据。537 文件是「进度标记」，不是「死锁解除」。**
  ⇒ 之前「死锁链已闭合」的结论仍然成立（链是真的），但它**不是里程碑的原因**。

### 176.2  真阻塞点：用「入口行 / 完成行」配对法定位

宿主给每个调用打两行：**入口行**和**无条件完成行**。没有完成行的那个入口，就是 wedge。

* BAD 轮 `eden-test\runs\cutJY-scan-20261024-130159`：
  `fh1_trace.log:4514` 有 `NtCreateFile: path=game:\media\audio\cars\engines\dsptuning.zip`
  （探针在 `xboxkrnl_io.cpp:199`），**但没有** `NtCreateFile done:`（`:254`）。
  脚本 `cutKZ-wedge.py` 确认：**全轮只有这一个开档请求没有完成行**；
  而 `NtQueryInformationFile` 的 enter/done **14/14 全成对** ⇒ 扇区信息路径被排除。
* GOOD 轮里最后一条开档是 `game:\media\wheels\zen_turbo2.zip`，**有完成行**，
  后面还跟着扇区查询、`KeSetEvent`、两个新信号量、916 行后续日志。
* ⇒ **wedge 在 `NtCreateFile_entry` 的 :199 与 :254 之间**，即
  `REX_KERNEL_FS()->OpenFile(...)`（:228）→ `new XFile(...)`（:242）→ `entry->Open()`。
* `HostPathEntry::Open`（`host_path_entry.cpp:110`）→ `FileHandle::OpenExisting`
  → `src/core/filesystem_win.cpp:206` 的**单次** `CreateFileW`，**无重试循环** ⇒ 不可能在 Win32 层挂。
* ⇒ 剩下唯一嫌疑：**`global_critical_region_`**。
  `include/rex/thread/mutex.h` 的 `rex::thread::global_critical_region` 是
  **`std::recursive_mutex` 的全进程单例**，其注释明写
  「临界区内不得做 IO，否则会阻塞其它线程」。`VirtualFileSystem::ResolvePath`
  （`virtual_file_system.cpp:106`）、`Entry::GetChild`（`entry.cpp:54`）、
  `FunctionDispatcher::GetFunction` 都拿它。
  ⇒ **任何一个宿主线程永久持有它，所有客机开档全部堵死** —— 与观测完全吻合。

### 176.3  差分分析（Agent，GOOD vs BAD 两条独立证据）

Agent `bg_904d9eab`（独立于本节的其它结论）报告：

* **BAD 是 GOOD 的严格前缀**：按类型分，`SEM_CREATE` 38/1061、`CF_REQ` 22/531、
  `THR_CREATE` 3/10、`EVT_CREATE` 5/12 的前 N 项**逐字节相同**（含句柄号与 `lr`）。
  ⇒ **客机走的是同一条路径**，只是没走完。
* 有序宿主调用序列的**最长公共前缀 = 439 个事件**，分歧点是
  `Added handle:F8000378 for N3rex6system7XThreadE`(GOOD) vs `...XObjectE`(BAD) ——
  同一个句柄槽位、不同的对象种类：客机线程 2 在宿主登记自己的 XThread 句柄**之前**就开始执行了。
* census 终值：**两轮跑过的是同一组 153 个客机函数**，23 个有差异且**全部是 GOOD > BAD**，
  没有任何一个函数只在 BAD 里跑过。
* **构建差异**：SDK 日志标签带 `file:line`，据此指纹化出**两轮之间有 8 个宿主源文件不同**
  （`xboxkrnl_io.cpp` 182/243/841 → **199/254/270**/868 等）。
  BAD 的标签与**当前** `xboxkrnl_io.cpp` 完全对上，其 mtime = 10-23 21:51，
  **晚于 GOOD 轮（10-23 08:22）、早于 BAD 轮（10-24 13:01）**。
  ⇒ **GOOD 轮编译的是改写前的 `xboxkrnl_io.cpp`，而那份源码不可恢复**
  （`.local\rexglue` 未纳入 git；唯一另一份拷贝是 09-15，早于去重特性）。
  ⇒ 「改动引入了回归」目前是**相关但未证**。

### 176.4  两个必须记住的测量学结论

1. **判据要先分清是「原因被消除」还是「症状在推进」。**
   「开了 N 个文件」属于后者：一个**同时死锁着**的进程照样能把文件开完。
   ⇒ GOOD 轮必须先验证它在判据上**表现得不一样**，否则那条判据测的是原因。
2. **census 探针本身就是巨量扰动**：Eden 日志显示两轮各有一段
   **8.6 s（GOOD 11.1 s）的空档**紧跟在 `/fh1_call_census.log` 之后
   ⇒ 4 618 822 单元的全表普查会让客机整体停摆 8~11 秒。
   ⇒ 任何**时序敏感**的判据（竞态、死锁、进度）都不能在普查正在跑的时候取样。
   ⇒ 新进度判据应改用**精确的 `NtCreateFile done:` 行数**，取代 2 的幂门控的 `N_open=537`。

### 176.5  本轮新增/修正的工具

`eden-test\_scratch\cutJZ-faults.py`（未映射访问分族）、
`cutJZ-ctxmatch.py`（故障地址 ↔ 活线程 ctx 对表）、
`cutJZ-context.py`（故障时刻的 Eden 日志窗口）、
`cutJZ-threads.py`（每拍线程表）、
`cutJZ-body.py`（recomp 客机函数体导出）、`cutJZ-resolve.py`（客机地址→函数名）、
`cutKZ-semcmp.py`（两轮关键宿主调用计数）、
`cutKZ-progress.py` / `cutKZ-beats.py`（census 逐拍推进曲线）、
`cutKZ-files.py`（两轮开档路径序列与首个分歧）、
`cutKZ-assets.py`（用 Eden 的 `GetFileTimeStampRaw` 数资产遍历进度，**比 SDK trace 更可靠**，
因为 trace 会在运行被 kill 时截断）、
`cutKZ-wedge.py`（入口/完成行配对，定位 wedge）。

### 176.6  下一步（唯一需要做的一次测量）

**给 `global_critical_region_` 的每一个 `Acquire()` 点加一个带持有者标识的探针**
（写入 `sdmc:/fh1_lock.log`：谁、线程 id、进入/退出时刻、栈上的一层返回地址），
**跑 1 轮**即可回答「谁永久持有它」。
验收：**修复轮里 `fh1_lock.log` 不得出现「进入而无退出」的那一条**；
同时 `NtCreateFile done:` 行数应当显著上升（当前 BAD 轮 = 30，GOOD 轮 = 536）。

---

## §177  wedge 定位到「宿主 stat 调用」，A/B 量化 8 倍推进；空页读是触发器（2026-10-24 15:xx）

### 177.1  撤回：wedge 不在 `NtCreateFile`，而在 `NtQueryInformationFile`

上一节（§176.2）说 wedge 在 `NtCreateFile`。**那条结论建立在被截断的 `fh1_trace.log` 上，撤回。**

决定性字段是 worker 线程快照里的 **`disp=`**：

```
F-handle=F80003E4 ... lr=830EBC38 r30=00000000 r31=2E032300 disp=831EDB6C ... tid=00000003 start=8255AE10
```

`pinyon_shift_pch.h:657-659`（源码逐字）：

```c
ctx.dispatch_address = rex_indirect_target_;   // 调用之前设置
rex_indirect_func_(ctx, base);                  // 宿主调用
ctx.dispatch_address = 0;                       // 只在返回之后清
```

⇒ **`disp` 非零，就证明客机线程还停在那次宿主调用里**（客机只在返回后才清它）。
`0x831EDB6C` = `__imp__NtQueryInformationFile` 的 thunk
（`xboxkrnl_io_info.cpp:157/201` 的注释早就记下了这两个 thunk：
`0x831EDB6C` = QIF，`0x831EDB9C` = NtCreateFile）。

⇒ **worker 卡在 `NtQueryInformationFile` 内部。**
GOOD 轮同一字段是 `disp=00000000`、`lr=82449720`（在走池遍历）⇒ GOOD 轮不在宿主调用里。

**为什么 `fh1_trace.log` 会骗人**：它是 SDK 日志槽的输出，运行被 kill 时会被截断。
BAD 轮里 QIF 的 enter/done 看起来「14/14 全成对」，其实只覆盖了前 14 次。
⇒ **用日志文件的配对数做「有没有未配对项」的判断，必须先证明日志没被截断。**
（`cutKZ-assets.py` 用 Eden 的 `GetFileTimeStampRaw` 计数，正是为了绕开这个截断。）

### 177.2  wedge 的站点：QIF 扇区分支里唯一的宿主 FS 调用

`xboxkrnl_io_info.cpp` 的 `XFileSectorInformation` 分支里，只有一处会做宿主文件系统调用：

```cpp
file->entry()->update();      // -> HostPathEntry::update() -> GetInfo() -> GetFileAttributesExW
```

**而这行是 cutJR 扇区修复新加的** —— GOOD 基线轮（10-23 08:22）编译的源码里没有它；
现在这版的 mtime 是 10-23 21:51，**晚于 GOOD 轮**。差分 Agent 独立算出
「两轮之间 `xboxkrnl_io.cpp` / `xboxkrnl_io_info.cpp` 等 8 个宿主源文件不同」，
与此吻合。

**Eden 侧的旁证**：该文件在 t=32.920（开档时）和 t=32.925（这次扇区查询）被 stat 了**两次**，
之后**整轮再没有任何 FS 流量**。

### 177.3  ★ 那个 A/B 开关从来没有真正关掉过 `update()`

`SectorInfoFixDisabled()`（`xboxkrnl_io_info.cpp:61-71`）读 SD 卡上的
`sdmc:/fh1_io_sector_fix.off`，**但 `update()` 写在 switch 的上一行，无条件执行**：

```cpp
file->entry()->update();              // <-- 无条件，两臂都跑
...
if (SectorInfoFixDisabled()) { *info = <旧桩：路径哈希>; }
else                          { *info = sectors; }
```

⇒ 那个「对照轮」**照样发了那次宿主 FS 调用** ⇒ 所谓 A/B 从来没有隔离过 cutJR 的改动。
**这是一个仪器自伤的实例：开关的语义与它想控制的代码不在同一个作用域里。**

**cutKZ 的改动**：把 `update()` 移进 fix 分支（control 臂只差这一通宿主调用），
并给 control 臂的日志行加了 `CUTKZ` 标记，好让构建脚本能证明 NRO 里确实是这版代码。
产物：`out\fh1-cutkz\fh1-cutkz.nro`，163,397,688 B，
SHA-256 `0a61c816b916e0aa6401c15c09295f44bed5c8351cf39c014fca02d76edca6f1`；
构建标记检查通过（`CUTKZ XFileSectorInformation` present + 原有探针 XT CTX / SPINFLAG /
CALL-CENSUS / TBLWALK 全在）。

### 177.4  A/B 的量化结果

**同一个二进制**，两臂只差 SD 卡上那个开关文件：

| 指标 | 旧代码（每文件 2 次 stat） | **cutKZ fix 臂（每文件 1 次 stat）** |
|---|---|---|
| `NtCreateFile done:`（精确开档数） | 30 | **243（8.1×）** |
| 停在哪 | `game:\media\audio\cars\engines\dsptuning.zip`（第 28 个） | **`game:\media\wheels\5zi_fno1rc.zip`（接近资产表末尾）** |
| Eden `GetFileTimeStampRaw` 总数 | 2544 | 3205 |
| Eden 未映射访问总数 | 3852 | 7635 |
| **其中空页（≤0x10）访问** | 3620（每个地址 225 次） | **7620（每个地址 476 次）** |
| **宿主堆簇的不同地址数** | **52** | **19（4 个簇全部消失）** |
| 最后一次空页访问 | t=33.048（wedge 前 0.1 s） | **t=67.440（wedge 前 0.15 s）** |
| worker 末态 `disp` | 831EDB6C | 831EDB6C |

**三条结论：**

1. **那 4 个「低 12 位恒 0xFE0」的宿主堆簇是空页损坏的*下游后果*，不是独立缺陷。**
   fix 臂里它们彻底消失 ⇒ §176 撤回的「死线程 context」那条线**连它的现象都是二阶的**。
2. **空页读就是触发器**：每一次 Eden stat 之后紧跟一次 16 字节空页读，
   而**最后一次空页读就在 wedge 前 0.1~0.15 秒**。⇒ 是这条读把宿主线程带进了不返回的状态。
3. **wedge 是 stat 调用本身**：少一次 stat 就多走 8 倍。但它不是「每个文件都会」——
   两轮停在两个不同的普通 zip（`DSPTuning.zip` 930,324 B / `5ZI_FNO1RC.zip` 576,817 B），
   SD 卡上也没有仅大小写不同的重名文件 ⇒ **不是文件名或大小的问题**。
   Eden 那条日志写的是 `GetFileTimeStampRaw: (Partial Implementation) called.` ——
   **「部分实现」是最可疑的地方**。

### 177.5  仍然未解：为什么某些 stat 会不返回

已排除：文件名/大小特殊性、SD 卡大小写冲突、`OpenExisting` 的 Win32 重试（没有重试）、
扇区路径的其它分支（QIF enter/done 在未截断段内全成对）。

未解的问题：**宿主发起的 `GetFileAttributesExW` 在某些文件上收不到回复。**
下一步两条：

* **在 NRO 侧定位那次 16 字节空页读的站点**（Agent 已给出站点探针补丁：
  `include/rex/string.h` 的 `trim_string`、`src/core/utf8.cpp` 的 `hash_fnv1a`、
  `include/rex/string/key.h` 的 `string_key_base::view()`；
  探针会打印宿主返回地址，可符号化）。
  ⚠️ `src/core/utf8.cpp` **不在 `$REBUILD` 列表里**（是 09-28 的预编译对象），要改必须先加进去。
* **看 Eden 侧**：`core/hle/service/filesystem/fsp/fs_i_filesystem.cpp:154` 的
  `GetFileTimeStampRaw` 是「部分实现」——它到底返回了什么、哪一部分是空的。
  Eden 源码当前不在工作区里（需要先取得 `eden-emulator/mirror` @ `v0.2.1`）。

### 177.6  本轮新增的工具

`cutKZ-wedge.py`（入口/完成行配对）、
`cutKZ-compare.py`（两轮 A/B 对比）、
`cutKZ-nullcount.py`（空页读计数 + 未映射分类）、
`cutKZ-assets.py`（用 Eden 的 stat 计数度量资产遍历进度）、
`cutKZ-thunk.py`（在重编译客机里找 import thunk 字面量所属的函数）、
`cutKZ-build.sh`（构建 + `CUTKZ` 标记校验 + 拷到私有目录）、
`cutKZ-ab.ps1`（同二进制双臂 A/B）。
⚠️ `cutKZ-ab.ps1` 的 run 目录名要带时间戳后缀，脚本里那一处取目录的写法要改。


### 178. 仪器在撒谎 —— 一次把多条历史结论推翻到根上的发现（2026-10-27 上午）

#### 178.0 一句话

**判据读的从来不是本轮的数据。** `run-eden-nro.ps1` 在跑完之后才把 SD 卡上的 `fh1_trace.log` 复制进 run 目录，
而 `cutKZ-verify.py` 的「开档数」只数这个文件里的 `NtCreateFile done:` 行。**客机如果没来得及重开这个文件，
归档进去的就是上一轮的旧文件**——于是死轮被报成好轮，历史上一批「A/B 结论」全部作废。
更严重的是：**那个运行器按进程名杀 `eden`**，会连**另一个项目**正在跑的 `E:\Eden\eden.exe` 一起杀掉。

#### 178.1 假读的实锤（不是推断，是字节同一）

```
eden-test\runs\cutKA-old-1-20261027-115455\
    fh1_trace.log      mtime = 2026/10/26 23:12:13   <-- 属于上一轮 cutKC-guard1
    eden_log.RUN.txt   4 726 B / 35 行，最后一行 t = 2.03 s
    验收报出          opens completed 540 / entered 536 / unpaired 0
```
`cutKA-old-1` 与 `cutKC-guard1` 的 `fh1_trace.log` **sha256 完全相同**（两个独立 Agent 各自用字节同一性独立复核过）。
⇒ 那轮的「540 开档」是**上一轮的成绩**，它自己只活了 2.03 秒。

同一批次里 `cutKA-new-1` 的数据是 **fresh** 的：真实开档 **13 次**（不是 0），跑了 41.19 s。

#### 178.2 被推翻的历史结论

| 结论 | 状态 | 依据 |
|---|---|---|
| 「干净卡上 old=[536,0,0] / new=[0,0,0]，两个二进制都在第一轮后全灭 ⇒ 存在跨轮状态污染」 | **作废** | old-1 的 536 是陈旧读数；该轮真实开档 0 且只活 2.03 s |
| 「`\Device\Image` 开档失败 `0xc000000f` ⇒ 坏轮特征」 | **假线索** | 好轮 `cutJS-ksoff-3`（545 开档）里 `\Device\Image` **同样失败** `0xc000000f` |
| 「第 1 轮必好、第 2 轮起必坏」 | **不成立** | 653 个 fresh 轮次里开档数在 0/1/8/9/12/13/14/16/20/30/43/52/64/93/101/156/540/544/545 之间抖动，**与轮次序号无关** |
| 「客机被 wedge 卡在 `NtQueryInformationFile`」 | **修正** | 好轮与坏轮**都终止于 `GetVibrationMasterVolume`**（好轮 t=102.3 s / 540 开档，坏轮 t=2.03 s / 0 开档）⇒ 客机是**提前退出**，不是卡死 |

#### 178.3 运行器的第二个缺陷：按进程名杀模拟器（跨项目危险）

`run-eden-nro.ps1:79`：
```powershell
Get-Process -Name 'eden','eden-cli' | ... | Stop-Process
```
`E:\Eden\eden.exe`（**另一个项目**在跑 `rr3-native-rehost.nro`）**进程名同样是 `eden`** ⇒ 用官方脚本跑一轮，
就会把邻居的模拟器杀掉。已实测到该进程存在（pid 51404 / 63104）。
⇒ 新运行器 `cutKY-run.ps1` 改为**按可执行文件路径**判断，只杀本项目 Eden 目录下的进程，并把留下的外部进程打印出来。
（老的 `run-eden-nro.ps1` 未改动，留给另一会话，但**不要**再用它做测量。）

#### 178.4 653 个 fresh 轮次的数据挖掘：stat 次数是判别器

工具：`cutKZ-correlate.py`（新鲜度过滤 + 相关性表）、`cutKZ-band.py`（判别带检验）。

```
fresh 轮次总数        : 653
好轮（opens ≥ 537）  : 18      Eden Service.FS GetFileTimeStampRaw 计数 ∈ [4091, 4099]
坏轮（opens <  537） : 635     计数 0 ~ 17 615，最大一簇 = 2460~2467（115 轮）
落在带内的坏轮        : 4      全部来自 2026-10-06/07/08 的旧 NRO 时代
                        （lowaddr / sweeplow / watch54 / vtbl）
```
⇒ **在当前 NRO 世代上，`GetFileTimeStampRaw ∈ [4091,4099]` 是完美的判别器（18/18）**，
在旧世代上不是（那 4 轮是老 NRO）。

**机制解读**：客机先**完整枚举一遍资产树**（≈2464 次 stat = 2404 个 media 文件 + 18 个 `switch\fh1\*` + 杂项），
**只有再跑第二遍（+1627 次）时才会真正开档**。坏轮停在第一遍（2464 附近）⇒ **死在「要不要跑第二遍」这个决定上**。

#### 178.5 三种失败形态（已被观测到的）

1. **客机等一个 guest 指针为 NULL 的对象**（坏轮 `wkrK3`）：
   ```
   WAITPROBE OUTSTANDING handle=F8000370 guest=00000000 type=2 thread=F8000374 tid=2
       signalled_before=0 timeout_ms=9223372036854775807
   WAITPROBE OBJ why=waited handle=F8000370 guest=00000000 creates=0 sets=0 wait_enter=1 wait_ok=0
       hdr=[00000000 ×8] hdr_stamp=0
   ```
   ⇒ **宿主侧从未为 F8000370 创建过对象**（`creates=0`），客机却拿这个句柄去等，**且没有超时** ⇒ 永久挂住。
2. **CTOR-HANG**：客机在构造函数里等一个 null 对象
   ```
   CTOR-HANG handle_field=8330E6FC -> handle=00000000  object=832E6450  ctor=8255AE80
   ```
3. **模拟器被别的实验杀掉**（`verdict: EXIT=-1`、Eden 日志 **0 行**）——这是「按进程名杀 eden」的直接受害者特征，
   也是「看起来像客机随机早退」的另一种解释。

**注意**：形态 1 在**好轮里也出现**（`wkrK1` 有 43 次同样的 F8000370 等待）⇒ 「等 null 对象」本身不是唯一原因，
差别在**谁负责唤醒它、为什么有时没被唤醒**。

#### 178.6 200 秒超时本身也是混淆项

好轮 `wkrK1`/`wkrK2` 是**被 200 s 超时杀掉的**（`unpaired=1`，未配对开档正是 `game:\Media\Audio\VO\`）。
⇒ 「未配对开档 = 0」这条验收，在好轮上会被超时**制造**出假阳性。

#### 178.7 隔离环境：Eden 的 `user/` 锚定在 exe 目录

实测：把 CWD 换到别处跑 `eden-cli.exe`，`user/log/eden_log.txt` **仍然写回 exe 旁边** ⇒ Eden 的 `user/` 树
**相对 exe 目录**解析；CLI 扫描（`eden-cli.exe` 34 MB 全字符串扫描）**没有** `--gamedir` / `--user-dir`
（只有 `-f/--fullscreen` 与 `-u/--user 0..7`），但有 `sdmc_directory` 配置键。
⇒ **唯一的隔离办法是整目录隔离**：私有 exe + 私有 `user\sdmc`。

已建：`eden-test\_scratch\eden-priv\privA`
（复制 `eden-cli.exe` + `prod.keys`；`firmware`/`keys` 做 junction；`switch\fh1\media` 做 junction 指向共享只读 media，
7.5 GB 不拷贝；`switch\fh1` 下其余 **18 个文件完整拷贝**，含 8 个 130 MB 的 `fh1-switch.nro.keep-*`——
**它们是客机第一遍枚举的一部分，省掉就改变了被测对象**）。

⇒ 由此还发现一条**实验设计冲突**：`wkrK1` 与另一个 Agent 的 `worker_repeat/round1` 是**同一批物理轮次**
（eden_log sha256 相同）⇒ 两个 Agent 一直在**同一张卡、同一个 Eden** 上交错跑轮次，互相踩。

#### 178.8 本轮新增 / 修复的工具

| 工具 | 作用 |
|---|---|
| `cutKZ-verify.py`（**已修**） | 加**新鲜度门禁**：`ROTATION-OK.txt` mtime vs trace mtime，外加 `CARDLOGS-BEFORE.txt` 的 sha256 交叉验证；陈旧轮次打印 `ROUND FRESHNESS : STALE` 并**拒报**开档数 |
| `cutKY-run.ps1`（**新建**） | 运行器：按**路径**杀本项目 eden（不碰 `E:\Eden\eden.exe`）、轮前写 `PRECONDITIONS.txt`（探针开关清单 + 卡面清单 + 进程清单 + NRO sha256）、轮前给卡面客机日志做 sha256 快照、轮后写 `FRESHNESS.txt` |
| `cutKU-inspect.py` | 单轮审计：轮次起点 / 判据输入新鲜度 / 开档数 / Eden 日志首尾 |
| `cutKU-card.py` | SD 卡树与「最新写入文件」清单 |
| `cutKW-timeline.py` | 按**服务调用时间线**（不是原始行号）对比两轮，含 FS 调用首末时间 |
| `cutKX-diffguest.py` | 对比客机自己的诊断日志（WAITPROBE / CTOR-HANG / CUTAE 标记） |
| `cutKZ-correlate.py` / `cutKZ-band.py` | 653 轮相关性与判别带检验 |
| `cutKV-isolate.ps1` / `cutKV-nros.py` / `cutKV-cliopt.py` | 私有 Eden 实例搭建 / NRO 产物 sha 与探针标记盘点 / CLI 选项扫描 |

#### 178.9 下一步（按优先级）

1. **隔离实验**：在 `privA` 上连跑 10 轮，量命中率。**若隔离后坏轮消失 ⇒ 历史上的抖动是实验互踩，不是客机不确定**；
   若坏轮仍在，则要查「客机为什么有时不跑第二遍枚举」。
2. **SDK 等待路径取证**：`NtWaitForSingleObject` 在「句柄存在但对象未创建 / 未构造完成」时返回什么；
   `xobject.cpp:691` 那条 `stall: guest thread N still waiting after 3s` 是**诊断输出**还是**控制流**；
   句柄 F8000370 是怎么被交给客机的（`creates=0`）。
3. **验收口径**：`opens ≥ 537` 之外必须加「fresh 门禁」与「超时不算未配对」，否则测量本身在骗人。


### 179. 判据数错了东西：enter ≠ done，以及 wedge 的最后一行（2026-10-27 下午）

#### 179.0 一句话

**「0 开档」从来不是一种失败，而是三种。** 判据只数 `NtCreateFile done:`（完成数），
于是把「**发起了 536 次开档、一次都没返回**」的 **wedge** 轮，和「压根没开始开档」的轮子，
和「开了一半」的轮子，统统记成同一个 `0`。
**在 654 个 fresh 轮次上重算之后，真实分类是：好轮 18 / wedge 轮 40 / 从未开始 542 / 开了一半 54。**
而 wedge 轮的 trace **最后一行**直接指向了机制。

#### 179.1 四分类（654 个 fresh 轮次）

| 类别 | 判据 | 轮数 | 特征 |
|---|---|---|---|
| **A_GOOD** | `done ≥ 537` | **18** | enter 536~541、done 540~545、unpaired 0、**`NtQueryInformationFile` 1 048 次** |
| **B_WEDGE** | `enter ≥ 100 且 done = 0` | **40** | enter 536~541、**done = 0**、unpaired = 全部、**`NtQueryInformationFile` 0 次** |
| **C_NEVER_STARTED** | `enter = 0 且 done = 0` | 542 | 客机没进开档阶段 |
| **D_PARTIAL** | `0 < done < 537` | 54 | 开了一半 |

**⇒ 历史「GOOD 基线 537」其实数的是 enter。** 例如 `fnwS1-03-20261023-082212`
（一直被称为 GOOD 基线）实际是 **enter=536、done=0 的 wedge 轮**。

**⇒ 好轮与 wedge 轮的唯一结构性差别**：好轮发出了 **1 048 次 `NtQueryInformationFile`**，
wedge 轮**一次都没有**。客机用线程池并发开档，**每个 worker 都卡在同一个宿主调用里**。

#### 179.2 wedge 的最后一行（现场）

坏轮 `fnwS1-03-20261023-082212` 的 `fh1_trace.log` 尾部，逐行原样：

```
NtWaitForSingleObjectEx: handle=0xf80014c8 type=8 name='' alertable=0 timeout=0
XOBJ PRE  host=0x83296e20 as_type=-1 type=1 signal=0x0 flink=0x52455800 blink=0xf8000018 branch=enter resolved=0
XOBJ POST host=0x83296e20 as_type=1 type=1 signal=0x0 flink=0x52455800 blink=0xf8000018 branch=reuse resolved=1
NTWAIT PRE-WAIT seq=1 handle=0xf80014c8 type=8 raw_timeout=0 -> ms=-1
KeSetEvent: origin=host-internal hostptr=0x83296e20 increment=1 wait=0 lr=0x82a7c8f0 thread_seq=2 total=793
XOBJ PRE  host=0x832e116c as_type=-1 type=1 signal=0x0 flink=0x52455800 blink=0xf8000354 branch=enter resolved=0
XOBJ POST host=0x832e116c as_type=1 type=1 signal=0x0 flink=0x52455800 blink=0xf8000354 branch=reuse resolved=1
NTWAIT ENTER seq=738411617 handle=0xf80014fc ctx=yes lr=0x82465ef8      <-- 轨迹到此为止
```

**读出来的三件事**：
1. 最后一次等待的句柄是 **`0xf80014fc`**，**`type=8` = 信号量**，`raw_timeout=0 -> ms=-1` = **无限等待**。
2. 等待方刚把 host 对象解析成 `host=0x83296e20`（`signal=0x0`，计数为 0），
   **紧接着同一个对象**被 `KeSetEvent` 置位：`increment=1`。
3. **但 `wait=0`** ⇒ 置位方扫描等待者列表时**一个等待者都没找到**。

⇒ **这就是丢失唤醒（lost wakeup）**：
「读计数=0 → 登记为等待者」与「计数+1 → 扫等待者并唤醒」**不在同一个临界区**。
等待方若在两者之间被抢跑，计数变成 1 而等待方已经在睡 ⇒ **永久沉睡**。
窗口极小 ⇒ **完美解释「同一二进制、同一张卡，有时 540 有时 0」的随机性**。

#### 179.3 判别器：Eden 媒体树 stat 次数 ≥ 4010（653 轮 100%）

把 Eden 的 `GetFileTimeStampRaw` 按**目标路径**拆桶后（Agent 独立实现两遍、互为验证）：

```
GOOD  ⇔  media_stat_count ≥ 4010   ∧  self_watch_count ≤ 40
```
653 个 fresh 轮次实测：**TP=18 / FP=0 / FN=0 / TN=635，准确率 100%**，
且在 10-04 ~ 10-27 共 17 个日期分组上**每一天都成立**。

**媒体 stat 的簇结构（整个分析的枢纽）**：

| media stat | 轮数 | 好/坏 | 含义 |
|---|---|---|---|
| **2 404** | 317 | 0 好 | 只跑完**第一遍**枚举 |
| 2 410 / 2 461… | 散 | 0 好 | 枚举到一半就死 |
| 2 803 ~ 3 247 | 每值 1~4 | 0 好 | 第二遍只跑了一部分 |
| **3 487 / 3 494** | 29 | 0 好 | 第二遍**开始了但没跑完** |
| **4 011 / 4 014 / 4 018** | **18** | **18 好** | 第二遍**跑满** |
| 4 001 | 1 | 0 好（`cutKA-old-1`，其 opens=536 是**陈旧读数**） | 第二遍差 10 次 |

#### 179.4 推翻旧结论：`[4091,4099]` 这个带是巧合

`[4091,4099]` 是**「媒体枚举计数」与「客机自轮询自己日志的次数」两个量混在一起的和**。
4 个假阳（`lowaddr` / `sweeplow` / `vtbl` / `watch54`，2026-10-06~08 老 NRO 世代）
的 media 只有 2 404/2 407，但老构建会**去 stat 自己的 `/fh1_trace.log` 约 1 640 次**
⇒ 2 404 + 1 640 ≈ 4 093~4 099 ⇒ 掉进带里。

**`fnw*` 高-stat 家族（438 轮，0 好轮）同理**：
`fnwR1-02` 总 stat 17 615 = media 3 487 + **self 14 066**（`/fh1_trace.log` 被 stat 14 050 次）。
实测 **self stat ≈ 0.50~0.65 × 客机日志行数** ⇒ 那一代 NRO 的日志写入器**写前先 stat 一次**。
**⇒ 旧的 band 成立与否取决于客机日志写入量，极其脆弱。**

#### 179.5 18 个好轮的共同点：只有「定量量」有效

穷举结论（已确认）：**所有结构性/布尔型特征（服务调用集合、WAITPROBE、stall、alive、STUCK-STRUCT、
HW.Memory、尾 20 行指纹……）虽然 18/18 覆盖好轮，但同时出现在 55%~99.7% 的坏轮里，判别力为零。**
真正分开的只有一个量：**Eden 媒体树 stat 次数**（好轮 4 011~4 018，坏轮上限 4 001）。

**⇒ 验收判据必须同时包含**：
1. **fresh 门禁**（§178.1）；
2. **enter/done 配对**（否则 wedge 轮会被当成「没开始」）；
3. **不把超时当成未配对**（好轮本身就是被 200 s 超时杀掉的，§178.6）。

#### 179.6 本轮新增工具

| 工具 | 作用 |
|---|---|
| `cutKZ-sem.py` | 653 轮上的客机侧信号量/事件/等待对照表 + 判别器扫描 |
| `cutKZ-taxo.py` | **四分类**（GOOD / WEDGE / NEVER_STARTED / PARTIAL）+ 每轮的 API 标记分布 |
| `cutKZ-signal.py` | 单轮的事件信号流量（`NtCreateSemaphore` / `KeSetEvent` / `signalled_before` 直方图） |
| `cutKZ-f370.py` | 单个句柄（F8000370）在 trace 里的出现位置与前后文 |
| `cutKZ-interference.py` | 把「客机失败」与「仪器被杀」分开（结论：635 个坏轮里只有 3 个是互踩受害者） |
| `cutKZ-master.py` / `cutKZ-fs2.py` / `cutKZ-verify2.py` / `cutKZ-rank.py` / `cutKZ-focus.py` / `cutKZ-clusters.py` / `cutKZ-final.py` / `cutKZ-portable.py` / `cutKZ-fnw*.py` / `cutKZ-openlog.py` / `cutKZ-selfpoll.py` | Agent 产出的一次流式扫描 + 拆桶 + 独立复现 + 逐日混淆矩阵 + fnw 家族取证 |

#### 179.7 下一步

1. **验证丢失唤醒假设**（已派给 SDK 取证 Agent）：
   等待路径的「读计数 → 登记等待者」与置位路径的「计数+1 → 扫等待者 → 唤醒」
   **是否在同一把锁内**；`wait=N` 的计数在等待方读到计数之后、登记之前是否存在空隙；
   以及**信号量是否被当成二值事件实现**（若 `count>1` 只唤醒一个，其余永久沉睡）。
2. **隔离实例 10 轮**（已派 Agent）：在 `eden-priv\privA` 上量命中率，
   判定随机性是「实验互踩」还是「客机侧竞态」。
3. **客机侧**（已派 Agent）：`sub_82465EC0` 到底等什么；`F80014C8/F80014FC` 这对信号量
   在好轮里是怎样被归还的。


### 180. 根因落地：扇区信息空桩（历史 wedge 全部归因）＋ 我那条丢失唤醒假设被证伪（2026-10-27 傍晚）

#### 180.0 一句话

**宿主把 `NtQueryInformationFile(XFileSectorInformation)` 实现成了空桩，返回的是「路径哈希」而不是文件真实扇区数；
客机把它当字节偏移用 ⇒ 定位不到 ZIP 尾目录 ⇒ 所有开档永远完不成 ⇒ 整轮 0 开档。**
两个独立 Agent 从不同方向（客机侧 / SDK 侧）**独立收敛到同一根因**，并各自**证伪**了我先前提出的「丢失唤醒」假设。

#### 180.1 机制

客机侧契约（重编译客机已核对）：
- `sub_830EBC08`（`recomp.90.cpp`）发出 `NtQueryInformationFile(handle, &iosb, buf, 4, 26)`，`26 = XFileSectorInformation`；
- `sub_82C02730`（`recomp.87.cpp`）把 4 字节答案存进客机对象 `+0xF8`；
- `sub_82C6B2A0`（`recomp.51.cpp`）把答案换算成字节数：**(value & 0x3FFFFF) × 1024**。

**旧 SDK（`.local\rexglue-sdk`，2026-09-15）**：
```cpp
case XFileSectorInformation: {
    REXKRNL_DEBUG("Stub XFileSectorInformation!");
    size_t fname_hash = rex::memory::hash_combine(82589933LL, file->path());
    *info = static_cast<uint32_t>(fname_hash ^ (fname_hash >> 32));   // ← 路径哈希
```
**新 SDK（`.local\pinyon-shift\.local\rexglue`，2026-10-24）**：`file->entry()->update()` → 真实 size → `*info = (size + 1023) / 1024`（真实扇区数）。

⇒ 哈希值当偏移 ⇒ 读不到 ZIP 的 EOCD ⇒ **每一次 `NtCreateFile` 都进得去、出不来**。

#### 180.2 交叉表：627 轮，零例外

| `XFileSectorInformation` 实现 | `NtCreateFile done` | 轮数 |
|---|---|---|
| **STUB** | **wedge** | **134** |
| REAL | **good** | **24** |
| REAL | mid（短跑被杀） | 8 |
| NONE（从没走到扇区查询） | wedge | 18 |
| NONE | mid | 24 |

**⇒ `STUB ⇒ 134/134 全是 wedge`；`REAL 且开档全完成 ⇒ 24/24 全是 good`。**
逐轮抽样：`fnwS1-03`（我引用的那个「丢失唤醒现场」）= **stub 524 / real 0 / done 0**；
`wkrK1` = stub 0 / real 524 / done 543。

#### 180.3 「随机性」不是竞态

- 旧带 `[4091,4099]` 的 4 个假阳、以及 `fnw*` 家族的高 stat 计数，**全部是旧 SDK 树**（stub 时代）的产物。
- 当前 SDK 里还有一个**运行时 A/B 开关**：`xboxkrnl_io_info.cpp:61-71`
  ```cpp
  static bool SectorInfoFixDisabled() {
      std::FILE* f = std::fopen("sdmc:/fh1_io_sector_fix.off", "rb");   // 存在 ⇒ 走 stub
  ```
- **实测卡上 `fh1_io_sector_fix.off` 不存在** ⇒ 当前构建走真实现。
- **实测三个当前 NRO（`fh1-cutkz` / `fh1-cutkn` / `fh1-addrkind`）都不含 `Stub XFileSectorInformation!`，
  都含 `XFileSectorInformation: handle=`** ⇒ **扇区根因在当前构建里已经修好了。**
  ⇒ `fnw*` 那一批（2026-10-23 及更早）是**修复之前的历史轮次**。

#### 180.4 ★ 我那条「丢失唤醒」假设被证伪（三条独立理由）

1. **`KeSetEvent ... wait=N` 里的 `N` 不是等待者计数**，而是**客机传给 `KeSetEvent` 的第三个参数
   `BOOLEAN Wait`**（NT 语义 `KeSetEvent(PRKEVENT, ULONG Increment, BOOLEAN Wait)`）。
   SDK 里**没有任何地方递增或读取它**，`XEvent::Set` 连参数都不用。
   **实测：好轮 17 130 行 `KeSetEvent` 的 `wait=` 100% 是 0；wedge 轮 134 683 行也是 100% 是 0。
   零个非 0 值 ⇒ 该字段在两组之间完全无判别力。**
2. **等待与置位用同一把对象级 `mutex_`**，且是标准条件变量谓词模式：
   `threading_posix.cpp:295` 取锁 → `:297` 检查 `predicate()` → `:300-302` `cond_.wait(lock, predicate)`；
   置位侧 `:442` 取**同一把**锁 → `:443` 改标志 → `:444` `notify_all()`。
   ⇒ **「检查谓词」与「进入 wait」之间没有解锁空隙 ⇒ 不存在丢失唤醒窗口。**
3. **被置位的对象与被等待的对象根本不是同一个**：
   `XOBJ … blink=0xf8000018` 是那个 host 对象（`0x83296e20`）的句柄；
   而被等的是 `F80014C8`（信号量）与 `F80014FC`（事件）。
   **句柄不同 ⇒ 不可能构成「置位了等待方持有的对象却没叫醒它」。**
   另注：**句柄值会复用**（`F80014C8` 先是 XFile，后被回收给信号量）⇒ 「同一个句柄」在不同时间点是不同对象。
4. **信号量是完整计数型**（`PosixCondition<Semaphore>` 的 `count_` / `maximum_count_` / `post_execution(){count_--;}`）
   ⇒ 「计数型信号量被当成二值事件、只唤醒一个」这条候选**不成立**。

#### 180.5 「线程 park 在 null 句柄上」是症状，不是病因

**好轮里 9 个线程停在完全相同的 `lr=82465EF8`、等完全相同的一族句柄、且永不返回**，
而好轮照样开满 543 个文件。⇒ 「worker 永久 park 在等一个没人置位的事件/信号量」
**在本游戏是好轮坏轮的常态**，不是死锁点。

同源的两处探针误读也一并纠正：
- `signalled_before = -1` 的含义是**「探针没有该句柄的事件模型」**（`-1 = unknown`），**不是**「事件已置位」；
- `creates=0` / `guest=00000000` / `hdr=0` **全是探针覆盖面问题**（`creates` 只在 `GetNativeObject` 的 create 分支自增），
  真实客机指针是 `0x3001B018`；
- `CTOR-HANG` 探针读的是 `0x8330E6FC`，而客机 ctor 实际等的是 **`0x832E6404`** ⇒
  **「客机在构造函数里等一个 null 对象」在代码上不成立**；
- 探针的 `type` 字段有**两套编码**（等待路径用 `XObject::Type`：2=Event / 8=Semaphore；
  `GetNativeObject` 路径用客机 dispatch header type：0=EventNotification / 1=EventSynchronization / 2=Mutant / 5=Semaphore）。

#### 180.6 顺带查出的其它真实缺陷（已确认，均与本次 wedge 无关，但应排期）

| 位置 | 缺陷 | 证据 |
|---|---|---|
| `xevent.cpp:53-77` `XEvent::InitializeNative` | 不设 `guest_object_ptr_` ⇒ `XEvent::Set/Reset/Clear` 里「把 `signal_state` 镜像回客机 header」的代码**全是死代码** ⇒ 客机自己的 `header.signal_state` 永远 0 | 日志：`hdr=[00000001 00000000 …]` 而模型 `signalled=1` |
| `xevent.cpp:38-51` `XEvent::Initialize` | 不写 `header->type` / `signal_state`，而 `CreateNative` 会清零内存 ⇒ `NtCreateEvent(type=1, initial=1)` 的客机头谎称「type=0、signal_state=0」 | 同上 |
| `xobject.cpp:523-554` | `GetWaitHandle()` 为空时 **`return X_STATUS_SUCCESS`**（对客机撒谎「等到了」） | 代码 |
| `xobject.cpp:502-506` `TimeoutTicksToMs` | 客机给**绝对**超时（`ticks>0`）时 `assert_always(); return 0;` ⇒ **绝对超时被当成 0 ms**，等待立刻返回 TIMEOUT | 代码 |
| `threading_posix.cpp:474` | `release_count > maximum_count_ - count_` 在 `count_ > maximum_count_` 时 **uint32 下溢** ⇒ 上限检查失效 | 代码 |
| `threading_posix.cpp:481/489` | 每次 `Release` 都 `notify_all()` ⇒ 2 124 个信号量时的**惊群** | 代码 |
| `xthread.h:416-422` | 记录了同类历史缺陷先例（wait handle 不可 signal ⇒ 永久挂死，已改用 `exit_event_`） | 源码注释 |

#### 180.7 剩下的**唯一活跃根因**

当前构建（`real=0 / stub=0 / NtCreateFile done=0`）的那 18 轮是**另一种**故障：
**主线程 F8000014 冻结在 `__imp__NtAllocateVirtualMemory` 导入调用内部**
（`ctx.lr=0x830ED194` 冻结、导入计数恒定 ⇒ **阻塞非自旋**），
因此永远走不到 `SetEvent(F8000370)` ⇒ worker 无限等待 ⇒ 客机僵死。

**已确认的可动手点**：`kernel_xboxkrnl_memory.o:src/kernel/xboxkrnl/xboxkrnl_memory.cpp`
**已在 `link-trace.sh` 的 `$REBUILD` 里**（`:227`）⇒ 改这个 `.cpp` 会被真正重编并链接。

**★ 新假设（把「空页读」与「wedge」串起来）**：
Eden 日志里紧挨着 wedge 前后有 **`Unmapped Read8 @ 0x1` 一直到 `@0x10`**（16 次连续字节读，源地址 **0x1 = null+1**，
宽度 16 字节；Eden 的 ARM64 JIT 会把未对齐 16 字节读拆成 16 次 `Read<u8>`，形状吻合）。
**若客机传给 `NtAllocateVirtualMemory` 的 out-param 指针（`base_ptr`/`size_ptr`）是个 0x1 之类的野指针，
宿主在入口解引用它 ⇒ 读客机地址 0x1 ⇒ 就地阻塞。**
⇒ 那个「16 字节 null+1 读」**很可能就是这一次调用本身**，不是无关的伴随现象。
（已派 Agent：先读 `:40~:130`，在入口最前面加日志打印 `base_ptr`/`size_ptr`，
重建后在私有 Eden 实例上跑一轮，判定指针是否合法。）

#### 180.8 本轮新增工具

`cutKZ-accept.py`（**新的正式验收判据**：新鲜度门禁 + enter/done 配对 + 宿主侧 media-stat 规则；
全量 654 轮精确复现 18 个好轮名单）、`cutKZ-taxo.py`（四分类）、
`cutKZ-sem.py` / `cutKZ-signal.py` / `cutKZ-f370.py`（客机侧信号量/事件/句柄对照）、
`cutKZ-interference.py`（区分「客机失败」与「仪器被杀」）、`cutKV-stub.py`（**一条 grep 判定 NRO 里有没有扇区 stub**）、
`cutKV-nros.py`（NRO 的 sha256 + 探针标记盘点）、`cutKV-isolate.ps1`（私有 Eden 实例）、
`cutKV-cwdtest.ps1`（实测 Eden 的 `user/` 锚定在 exe 目录）。


### 181. 阻塞点钉到行：持客机临界区锁 + 申请全局临界区（级联死锁）；我那条「野指针」假设被证伪（2026-10-27 深夜）

#### 181.0 一句话

**主线程不是卡在 `NtAllocateVirtualMemory`，而是卡在 `RtlLeaveCriticalSection` 里**：
它**在仍持有该临界区锁**的情况下调 `xeKeSetEvent` → `GetNativeObject<XEvent>` → `ObjectTable::LookupTable`
→ **申请全局临界区**；而 `RemoveHandle` 等**别处持全局临界区跨 `~XFile` 的宿主文件关闭**。
⇒ **两个线程互相等 ⇒ 级联死锁。** 失败点每轮不同，是因为**卡的是一把全局锁**，不是某一行代码。
**丢失唤醒假设被两个独立 Agent 证伪**；**我那条「空页 16 字节读 = 解引用野 out-param」假设也被证伪**。

#### 181.1 钉到行的机制（cutKV Agent 用探针实测，CS-PROBE 步骤环与客机心跳对表一致）

`src\kernel\xboxkrnl\xboxkrnl_rtl.cpp`（当前行号）：
```
839  std::unique_lock<std::mutex> lock(state.mutex);   // 拿到客机临界区的宿主锁
863  state.owner = 0;
868  CsProbeNote(5, ...)   // 「xeKeSetEvent 之前」
869  xeKeSetEvent(reinterpret_cast<X_KEVENT*>(cs.host_address()), 1, 0);   // ★ 卡在这里
871  CsProbeNote(6, ...)   // 从未到达
872  lock.unlock();       // 从未到达
873  state.cv.notify_one(); // 从未到达
```
`xeKeSetEvent` → `XObject::GetNativeObject<XEvent>` → `ObjectTable::LookupTable`
→ **`object_table.cpp:307` 的 `global_critical_region_.Acquire()`**。

⇒ **锁顺序 = 客机临界区锁 → 全局临界区**。
而 `object_table.cpp:240→267` `RemoveHandle` **持全局临界区跨越 `object->Release()`**，
`~XFile`（`xfile.cpp:38-42`）做**宿主文件关闭**（SD 卡 I/O，可能慢/阻塞）。

**⇒ 级联死锁**：持 A 要 B，持 B 要 A。

**为什么失败点每轮不同**：卡的总是同一把全局锁，但客机在那一瞬**恰好**在调 `NtAllocateVirtualMemory`
/ `NtQueryInformationFile` / `RtlLeaveCriticalSection` / 一个空循环 —— 所以每轮采样到的 `lr` 不同。
这同时解释了**隔离也救不了**（是 SDK 代码里的锁序问题，与环境无关）。

**关键证据（`ntvam2` 轮，cutKV 探针）**：
```
CS-PROBE seq=590 step=5 cs=832DFB04 owner=00000000 me=30013018   ← 「xeKeSetEvent 之前」
            ↑ 之后再没有 step=6 / step=7
'' F-handle=F8000014 run lr=82CBB560 ...   ← 客机心跳与 step=5 完全对表
```
（`lr=82CBB560` = `sub_82CBB520` 里 `bl __imp__RtlLeaveCriticalSection` 的返回标签。）

#### 181.2 ★ 我的两条假设被证伪（如实记录）

1. **「丢失唤醒」（`KeSetEvent wait=0` 是没找到等待者）—— 证伪**。
   - `wait=` 是**客机传的 `BOOLEAN Wait` 参数**，SDK 根本不读它；
     好轮 17 130 行、wedge 轮 134 683 行 **100% 都是 0**，零判别力。
   - 等待与置位**同用对象级 `mutex_`**，标准条件变量谓词模式（`cond_.wait(lock, predicate)`），
     **「检查谓词」与「进入 wait」之间没有解锁空隙**。
   - 被置位的句柄（`F8000018`）与被等的句柄（`F80014C8`/`F80014FC`）**不同** ⇒ 根本构不成「置位了却没叫醒」。
2. **「空页 16 字节 null+1 读 = 宿主解引用野 out-param 指针」—— 证伪**。
   - 好轮 `isoA2`（545 开档）也有 **847 次** `Unmapped Read8 @0x1..0x10`，横跨 24~96 s；
     坏轮只有 181 次。⇒ 它在**健康轮里更密集**，与 wedge 无关（是 Eden 对 `stat()` 的副作用）。
   - 客机传给 `NtAllocateVirtualMemory` 的 out-param 指针**是合法的**（它自己栈上的槽），
     坏轮实测 `base_ptr=7001F574 size_ptr=7001F57C *base=2E013000 *size=00001000`。

#### 181.3 隔离实验（22 轮）：随机性是内生的

- **隔离实例 privA 上**：22 轮 21 fresh，**2 轮好**（isoA2 opens 545 / stat 4099；isoB7 opens 540 / stat 4092），
  **命中率 9.5%（2/21）**；19 个坏轮里 12 个 stat **正好 = 2465**（停在第一遍枚举）。
- **隔离既没拉高命中率，也没消除抖动**：隔离 2/21 vs 历史全量 18/655 ⇒ Fisher p=0.125（不显著）。
- **互踩是真实的，但只解释 ≤1.2%**：历史 680 轮里 Eden 日志 0 字节/极小的只有 **8 轮**；
  672/680 轮模拟器跑得好好的、客机自己挂了。
- **隔离最初的坑**：`privA` 的 `sdl2-config.ini` 是共享配置的整份拷贝，
  `sdmc_directory` 等 5 条**绝对路径仍指向共享卡** ⇒ 修掉之前**隔离根本没生效**。
  修掉后共享卡 6 小时 0 写入。

#### 181.4 修法路线（Chief 已定，两阶段，尚未动语义）

| 阶段 | 位置 | 改法 | 预期现象（可证伪） |
|---|---|---|---|
| **1（先做，最小改动）** | `xboxkrnl_rtl.cpp:869` | 把 `xeKeSetEvent(...)` **移到 `lock.unlock()` 之后**（`state.owner=0` 与 `MirrorCriticalSection` 保持在锁内；唤醒顺序 `notify_one()` 不变） | 坏轮 CS-PROBE 不再停在 step=5；坏轮 media_stat 从 2465 → 4011+；好轮 `NtCreateFile done` 不回归 |
| **2（根治，风险更大）** | `object_table.cpp:240-267` `RemoveHandle` | 锁内 `Retain()` + 置空 entry、**释放锁**、锁外 `Release()` | 全局临界区不再被长期占住 |
| **配套（低风险）** | `xboxkrnl_io_info.cpp:290` | 删掉扇区分支里冗余的 `file->entry()->update()`（`HostPathEntry::Create` 在 open 时已记录 size_） | Eden 侧 `GetFileTimeStampRaw` 次数从 264/文件降到 1/文件 |

**前置约束（已确认）**：`kernel_xboxkrnl_xboxkrnl_rtl.o` **不在** `$REBUILD` 列表 ⇒
阶段 1 必须先把它加进 `link-trace.sh` 的 `$REBUILD`，否则改源码**完全不生效**。

#### 181.5 顺带钉死的其它宿主缺陷（已确认，与本次死锁无关，但应排期）

- `xevent.cpp:53-77`：`XEvent::InitializeNative` 不设 `guest_object_ptr_` ⇒ `Set/Reset/Clear` 的客机 header 镜像**全是死代码**。
- `xobject.cpp:502-506` `TimeoutTicksToMs`：绝对超时被当 0 ms（`assert_always(); return 0;`）。
- `object_table.cpp:240→267` 之外，还有 3 处「持全局临界区跨宿主 I/O」：`:289`、`kernel_state.cpp` 模块加载、`audio_system.cpp:282`。

#### 181.6 本轮新增

- **新 NRO**：`out\fh1-cutkv\fh1-cutkv.nro`（163 405 880 B，sha256 `DF04404B…3634`，
  内含 `CUTKV-NTVAM-ENTER` / `HSTEP seq=` / `THREAD-STATE tid=` 三个新标记 + 原有全部探针）。
- **新私有实例**：`eden-test\_scratch\eden-priv\privKV`（独立 SD 卡，`sdmc_directory` 已指向自己）。
- **新工具**：`cutKV-mainlr.py`（主线程停在哪个客机函数）、`cutKV-build.sh`（带标记校验的私有构建）、
  `cutKV-read.py`（读 cutKV 探针日志）、`cutKY-fix-priv.ps1`（修私有实例的绝对路径配置）。
- **文档**：§178 / §179 / §180 / §181 全部字节级校验通过（doc 已到 974 KB / 18 165 行）。

#### 181.7 下一步

1. 阶段 1 修法落地（**先把它加进 `$REBUILD`**，再改 `xboxkrnl_rtl.cpp:869`），构建，用 `cutKZ-accept.py` 在 privA 上跑 10 轮验证。
2. `bg_9918ff49` 独立复核 `cutKZ-accept.py`（进行中）。
3. `bg_4cc149ee`（已转向）复核并落地「持全局临界区跨宿主 I/O」的完整清单 + 阶段 2 修法方案。
4. `bg_2964644b` 已交付：隔离下命中率 9.5%，随机性内生。

