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
