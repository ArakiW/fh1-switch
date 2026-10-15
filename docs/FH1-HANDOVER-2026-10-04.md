# FH1 Switch 移植交接 — 2026-10-04

接替 `docs/FH1-HANDOVER-2026-10-02.md`。这一晚的全部进展、**以及被推翻的结论**。

读法：**"确证"一节可以当事实用；"已撤回"一节不要当线索用** —— 那些全部被后续测量否掉了。

> ⚠️ **小节顺序说明**：`0A.1b` 到 `0A.3` 目前排在 `0A` 标题**之前**（早前编辑时锚点选错所致）。
> 内容没问题，只是阅读顺序颠倒：先看到 `0A.1g 根因陈述`，再往下才是 `0A` 本身。

---

## 0W. 【2026-10-05 06:00 之后的四次更正】放大假象作废、探针对照作废、运行不确定

本节**推翻本文档早前多条结论**，每条都有可复跑证据。**读 `0A` / `0A.1b`–`0A.1g` / `0.1` 之前先读这一节。**

### 0W.1 【撤回】「每页 1024 次 = Eden 放大产物」——错，那是真的客机行为

早前结论：每页恰好 1024 次 fault，是模拟器把一次故障放大成 1024 行诊断读。

**证伪**（`sweepfix-20261005-054804\eden_log.RUN.txt`，300.2 秒全程；
脚本 `eden-test\_scratch\analyze-gap-sweep.py`，判据用**互异地址**而非行数）：

```
distinct guest addresses : 65615
span                     : 30026000..30066138 (262457 bytes)
touch-count histogram    : 1 次 -> 65615 个地址
monotonic runs           : 1
events-per-page          : 1024 events/page -> 64 pages
kind/width mix           : Read32=65615（100% 只读，零写）
sweep time span          : t=42.639 .. t=300.211
```

放大器会把**同一个地址**重复打印 1024 次。实测是 **65,615 个互不相同的地址**，
覆盖 `262457/4 = 65614` 个 dword 位置，每一个读到、只读一次、严格 `+4` 递增。
**这是一次货真价实的线性只读清扫。**

> ⚠️ **「整齐数字先怀疑仪器」这条判据，本项目连用两轮都套错了。**
> 1024 = 一个 4 KiB 页的 dword 数，客机确实逐字读完了每一个页。
> 判据本身没错，错在没先问「整齐的是行数还是地址」。

### 0W.2 【修正】「已登记但未提交」不对——那 68 页**从未分配**

`fh1_guest_gap.log` 的 `region=` 列是退化的：

```
30026000 ... region=30026000+0FFDA000
30069000 ... region=30069000+0FF97000      首尾相加恒等于 0x40000000
```

`xmemory.cpp:1994-2004`（逐行核实）：`state == 0` 时向前扫到第一个非空闲页并累加
`page_size_`，所以 `region_size` 是**连续空闲段长度**，不是分配大小。
`0x30026000 + 0x0FFDA000 = 0x40000000` = 客机竞技场
（`v00000000.heap`，base `0x0`，size `0x40000000`）末尾。
**这 68 页是一段约 256 MB 连续空闲区的前 272 KiB。**

### 0W.3 【作废】「窄窗口 0 命中→300 秒 / 宽窗口 5 命中→29 秒死」——变量从没改过

三次运行，**SD 卡内容逐字节相同**（NRO 126,185,528 B @ 10-05 05:47:52；
三个 `ppc_func_mappings*.bin` 与 `keep-20261005-064148` 备份 SHA-256 全部一致）：

| 运行 | 存活 |
|---|---|
| `sweepfix-20261005-054804` | 300.2 s |
| `sweepfix-20261005-064148` | 28.5 s |
| `gapsweep-20261005-065554`（本次重跑） | 120 s（撞超时） |

**同一个二进制跑出三个结果 ⇒ 移植是不确定的（nondeterministic）。**

时间戳证明「宽窗口」改动**从未编译进被运行的二进制**：pch 源码 06:05:31 改、
重编对象 06:22:19、`out\fh1-trace\fh1-switch.nro` 于 06:41:38 链接出
**125,767,736 B**，而卡上是 **126,185,528 B**——06:41 那轮**重新链接了但没部署**。

> **因此以下全部作废**：「探针开销 = 每次命中的固定开销」、0 命中 vs 5 命中、
> 以及基于这两次对比的任何因果陈述。
> **在给 build-all-aarch64.sh 加内容断言之前，不要再相信任何「改了 A 就不跑 B」的对照。**

### 0W.4 【已排除】064148 的 `Execute(88050800)` FATAL 不可复现

`[FATAL] M3_TRACE indirect.unregistered target=0x88050388` 与
`Execute(88050800): function not in function table` 在 054804 与 gapsweep 中**零命中**。
不是常态墙，是那次运行的偶发（与 0W.3 的不确定性同一根源）。

### 0W.5 【仍未定】空洞区是谁在读——**所有现有仪器都不在那条路径上**

- `WALK calls=0`（三次运行全部）——walk 探针从未被触发
- `SWEEP-TOTAL hits=0`（054804 / gapsweep）——`REX_LOAD_U32` 探针
- 唯一 5 次命中在 064148，且**全部落在已提交区**（`30006000` / `3000D058` /
  `30004000` / `30019100` / `30012164`），**没有一条落在空洞区**

**探针能在已提交区响，却对 054804 那 65,615 次空洞读一次都不响。**
⇒ 「`REX_LOAD_U32` 覆盖所有 32 位读」这个前提不成立，
**该仪器的 0 命中不能作为任何证据**（`-IgnoreMemoryAborts=false` 本轮也未产出宿主回溯）。

### 0W.6 【机制，已确证】扫描起点 = 最后一次分配的末尾

四次运行四个起点，**每次都紧贴自己那次的 bump 分配器停止位置**：

| 运行 | 最后一个 AR grant 末尾 | 扫描起点 |
|---|---|---|
| PRIOR（054804 前一轮） | — | `0x30024000` |
| `sweepfix-20261005-054804` | `0x30023FFF` | `0x30026000` |
| `gapsweep-20261005-065554` | `0x30023FFF` | `0x30024000` |
| `sweepfix-20261005-064148` | `0x3003DFFF`（XEX header 2 页） | `0x3003F0C8` |

`0x30000000` 段全部 30 个 AR grant **连续无空洞**，
且**每一个 `size == asked_size`**（调用链
`xboxkrnl_memory.cpp:177 NtAllocateVirtualMemory` → `xmemory.cpp:1370 BaseHeap::AllocFixed`）。
`xmemory.cpp:1436-1437` 原文 `// Reserve is not needed, as we are mapped already.`
—— reserve 纯属记账，commit 才是真正的宿主调用，且 `:1445-1448` 失败会返回 false。

> **宿主给的就是客机要的。客机读越界，是它自己算出来的地址。**
> 这不是宿主少给了内存，是客机按自己的元数据越过了自己申请到的边界。

### 0W.7 【新的唯一确定动作】

1. **先解决不确定性**。同二进制三次跑出 28.5 / 120 / 300 秒。
   不确定性不解决，任何单次运行的结论都不可信。查客机多线程对分配器的竞争
   （不确定性 + 「总是紧贴分配末尾」这两个事实放在一起，强烈指向竞态）。
2. **重建前先给 `build-all-aarch64.sh` 加内容断言**（`.err` 含 `error:` 即失败）。
   它现在 233 个 TU 全失败仍报 `rc=0`，不改就会再造一次「改了没编进去」的假对照。
3. **空洞区只读清扫本身不是崩溃，但它就是启动卡住的直接原因**：
   每次读吃一次硬故障（实测 3.9 ms/次），257 秒才扫完 272 KiB。

### 0W.8 【墙的真正位置·已定位并已修】facade 从来没拿到过模块范围

这一节把 0W.1–0W.7 全部推倒重写。**那些都在追启动期的次级症状；真正的墙是它后面 27 秒才撞上的那一堵。**

#### 现象与判决

每一条走到 facade 加载的运行都死在同一行，6/6 可复现：

```
SDK [error]     Execute(88050800): function not in function table
SDK [critical]  [FATAL] M3_TRACE indirect.unregistered target=0x88050388 lr=0x824813FC
```

而同一个二进制、整份运行日志里，**模块登记表只有一条记录**：

```
Function table initialized for module: code=823E0000-831EF59C, image=82000000-83620000
```

**只有主标题。xmedia（`0x88000000`）和 speech（`0x89000000`）从未被登记。**

链条（全部逐行核实）：

| 位置 | 事实 |
|---|---|
| `function_dispatcher.cpp:261` | `SetFunction` 对 `FindModuleByAddress` 覆盖不到的地址**直接拒绝**并返回 false |
| `function_dispatcher.cpp:239-247` | `FindModuleByAddress` 匹配 `module_tables_` 里的 `code_base..thunk_limit` |
| `function_dispatcher.cpp:221` | `module_tables_` 的条目**只有** `InitializeFunctionTable` 会 push |
| `kernel_state.cpp:962,967` | 整个 SDK 只有这里调 `InitializeFunctionTable` + `RegisterModule` |

**映射数据本身是好的**（`check-facade-entry-in-mappings.py`，纯数据检查，不需编译不需跑）：
`ppc_func_mappings_xmedia.bin` 里 `0x88050800` **有命中**，`0x88050388` 也有，
正控 19,268 个互异值。**它只是没有地方可登记。**

#### 根因：一行门控

```cpp
// kernel_state.cpp:887（修复前）
auto recomp = FindRecompiledModule(path);
bool wired_recomp = false;
if (recomp && !recomp->shared_lib_name.empty()) {   // ← 门控
```

而同一文件 20 行之后的注释写着：

> On Switch the recompiled module is linked into the NRO, so there is no name to hand a
> dynamic loader: the title publishes the pair in StaticModuleRegistry instead.

**Switch 上 recompiled module 编译进 NRO，本来就没有动态库可加载，因此按定义没有
`shared_lib_name`。而 `InitializeFunctionTable` 那个静态分支就在这个门里面。**

> **门控要求「有 shared_lib_name」，才能走进那段专门为「没有 shared_lib_name」写的代码。**
> 静态分支是死代码，facade 永远进不去。

#### 修复：在心跳里一次性登记 facade 的模块范围

**第一版修复是错的，而且是被自己的验收标准抓住的。** 记录下来，因为走的弯路本身就是结论。

第一版改的是 `kernel_state.cpp:887` 的门控，让它也接受「没有 shared_lib_name
但已发布在 StaticModuleRegistry」的模块。编进去了、对象比源码新、哈希也核对过，
**跑出来仍然只有 1 条模块登记，仍然 `not in function table`，仍然 27.7 秒死。**
一条 `Recompiled module` / `InitializeFunctionTable` / `overlaps existing` 消息都没有
⇒ **那个块对 facade 一次都没执行**，不是执行了失败。

两个更早的位置也都试过并否掉：

| 位置 | 为什么不行 |
|---|---|
| `kernel_state.cpp:962`（`LoadUserModule` 的接线块） | 整块被「facade 在 `recompiled_modules_` 里」门控。而那里 "recompiled module" 指的是**主标题那 233 个重编译 TU**。facade 是 UserModule XEX，没有任何条目 ⇒ `recomp` 为 null ⇒ 门开不开都无所谓 |
| `LoadFacade`（`main()` 里，t=0.003–0.004） | **太早**。trace log 自己的行序是 `opening facade dispatch tables`(0.003) → `facade tables ready`(0.004) → `Function table initialized for module`（主标题） → `GUEST MAIN THREAD LAUNCHED`(0.319)。`Runtime::Setup` 还没跑，`KernelState::shared()` 是空的 |

**最终修复在 `fh1_switch_main_extdata.cpp` 的心跳里**：`EnsureFacadeModuleRanges()`
是静态 one-shot，在 `runtime.kernel_state()` 第一次非空时给两个 facade 各调一次
`InitializeFunctionTable`。心跳在 t≈1 s 跑，客机 t≈27 s 才碰到 facade，**有 26 秒余量**。

```cpp
for (const FacadeModule* m : {&g_xmedia, &g_speech}) {
  if (fd->InitializeFunctionTable(m->image.code_base, m->image.code_size,
                                  m->image.image_base, m->image.image_size)) { ... }
}
```

// 范围是只做了一半的活。InitializeFunctionTable 只是让 SetFunction 不再拒绝这些
// 地址，它自己不往 function_table_ 里放任何东西。那是 RegisterTable 的活，
// 而 facade 路径上唯一的调用者是 kernel_state.cpp:967 那个永远跑不到的块。
fd->RegisterModule(m->xex_name, m->image.code_base, p.fn);
```

范围数不需要新测量——`FacadeModule` 里本来就有 `0x88000000/0x002B0000/0x88050000/0x001F873C`
和 `0x89000000/0x00240000/0x890A0000/0x00166C40`，是当初从 10-04 那份完好 NRO
的控制运行里抄下来的。

#### 教训：`InitializeFunctionTable` 和 `RegisterModule` 是两件事

**只做第一半会得到一个「症状相似但机制不同」的失败，这在验收里长这样：**

| 轮次 | 模块登记 | `functions registered` | `not in function table` | 客机存活 |
|---|---|---|---|---|
| 修复前 | 1（只有主标题） | 0 行 | 2 次 | 27.7 s |
| 只加 `InitializeFunctionTable` | **3** ✓ | **0 行** | **2 次** | **32.8 s** |
| **加上 `RegisterModule`** | **3** ✓ | **xmedia 19186 / speech 31749，0 拒绝** ✓ | **0 次** ✓ | **60 s 跑满超时** ✓ |

**墙已拆。** 最后一次的运行日志：

```
Function table initialized for module: code=823E0000-831EF59C, image=82000000-83620000
Function table initialized for module: code=88050000-8824873C, image=88000000-882B0000
Function table initialized for module: code=890A0000-89206C40, image=89000000-89240000
facade xmedia: module range registered, code=88050000-8824873C image=88000000-882B0000
facade speech: module range registered, code=890A0000-89206C40 image=89000000-89240000
facade xmedia: 19186 functions registered, 0 rejected
facade speech: 31749 functions registered, 0 rejected
```

50,935 个 facade 函数全部落表，**0 次 `not in function table`**，
客机第一次越过 t≈27 s 那一堵。

> ⚠️ **判据本身也会是错的，必须能被自己的验收抓住。** 这一版脚本还有一条
> criterion 4b 是去找 `RegisterModule` 内部那条 `REXLOG_INFO "Module 'X' registered N functions"`，
> 结果 FAIL。**失败的是判据不是修复**——那条是 `REXLOG_INFO`，走的日志通道
> SD sink 没捕获；真正有证据的是 `RegisterTable` 的 `tracef`。
> 判据写错和修复写错在输出里长得一模一样，**所以判据要能被复查，不能只能被执行**。

#### 墙拆掉之后露出来的那一堵

客机现在在 t=60 s 时仍在 `0x30050AFC`–`0x30050B10` 做 +4 线性扫读——
**空洞区清扫。它一直都在，只是之前被"跑到 facade 就死"这个更早的崩溃盖住了。**

trace 尾部是 XOBJ 复用热循环（与 054804 那次一致），`WALK calls=0`、
`CALL-CENSUS all_indirect=7`——**客机还没真正调进 facade**，函数表这次是备着但没用上。

中间那一行最要命：**范围已经建好了，`SetFunction` 不再拒绝，
可 `GetFunction` 依然返回 null**——因为 `function_table_` 是空的。
看起来像是"修了但没完全修好"，实际上是一个**新的、独立的**缺陷。

> **给访问器开权限 ≠ 往表里填数据。** 这类"两段式"修复里，
> 第一段的成功往往会让症状**部分改善**（客机多活了 5 秒），
> 于是很容易被读成"方向对了，再调调就行"。
> 验收标准必须为**每一段**单独设一条，否则第二段缺失会被第一段掩盖。

> **另一条：改一个「看起来显然对」的门控之前，先确认那扇门的钥匙存在。**
> `FindRecompiledModule` 对 facade 返回 `nullopt`——这不是门的问题，是根本没有条目。
> 而**「块一次都没执行」和「块执行了但失败」在日志上是完全不同的两件事**：
> 前者一条消息都没有，后者一定有 `REXLOG_ERROR`。当时没有这个判据，
> 于是把"没跑"读成了"跑了没过"。

**验收标准写在跑之前**（`verify-gatefix.ps1`，五项全过才算 PASS）：

1. 新链接出的 NRO 与卡上那份**字节不同**
2. 部署后卡上 NRO 的 SHA-256 **等于**构建产物的 SHA-256
3. `Function table initialized for module:` 出现 **3 次**
4. 存在 `functions registered, 0 rejected`
5. `not in function table` / `indirect.unregistered` 出现 **0 次**

第 2 条不是形式主义：**2026-10-05 已经有一次重链接产出 125,767,736 B 却没部署，
两次运行跑的是同一份字节，然后从"没变的变量"上读出了一整套因果结论。**

#### 这一天推翻的五条

按顺序，每一条都曾被当成定论：

| # | 曾被当作定论 | 被什么推翻 |
|---|---|---|
| 1 | Eden 故障日志有固定 1024× 放大 | 65,615 个**互异**地址，每地址一次（0W.1） |
| 2 | 「已登记但未提交」 | `region_size` 是**连续空闲段长度**，那 68 页从未分配（0W.2） |
| 3 | 「窄窗口 0 命中→300s / 宽窗口 5 命中→29s 死」 | 两次跑的是**同一份字节**，变量从没改过（0W.3） |
| 4 | 「不确定」是对半分 | FATAL 是常态 6/7；「活 300 秒」那次只是**卡得更早**（0W.7） |
| 5 | facade XEX 只 place 1 页导致 FATAL | `out\_tr4.txt`（10-02 构建）**同样的 place 形态活了 150 秒、零 FATAL** |

第 5 条的教训和前四条同源：**这份控制样本一直在工作区里，没去挖。**
推翻一个假设最便宜的办法不是找新证据，是去找一个**已知良好**的样本。

### 0W.9 墙拆掉之后：清扫是 Eden 宿主代码干的，树内探针原理上看不见

`gatefix-20261005-083831` 那一轮（修复后，哈希核对通过）：

```
facade xmedia: 19186 functions registered, 0 rejected
facade speech: 31749 functions registered, 0 rejected
not in function table / indirect.unregistered:  0 次
verdict: TIMEOUT (elapsed 60s)      ← 跑满超时，不是 27.7 秒崩溃
```

**facade 墙已拆。** 拆墙的过程中，顺手把两个仪器缺陷也找出来了。

#### 验证：用稳定文件里的相关性，不是用丢失的日志行

`Registering module:` 来自 `RegisterModule` 内部（`function_dispatcher.cpp:347`），
它出现即表示 `RegisterTable` 真的跑过。四个运行对照：

| 运行 | `Registering module:` | facade FATAL |
|---|---|---|
| `sweepfix-20261005-054804` | 0 | 0（卡得更早，根本没走到 facade） |
| `sweepfix-20261005-064148` | 0 | **2** |
| `precommit-20261005-101909` | **2** | **0** |
| `wedge-20261005-114204` | **2** | **0** |

**⇒ 注册跑了的两个运行，一个 FATAL 都没有；没注册的那次一走到 facade 就死。**
`Unregistering module` / `UnregisterModule` / `DestroyFunctionTable`
在两次注册之后均为 0 ⇒ 没有事后清空。

> ⚠️ **这条验证换过一次证据。** 最早我依据的是
> `facade xmedia: 19186 functions registered, 0 rejected` 那一行，
> 而它只在**进程还在写日志时**被读到过；进程被超时杀掉后 SD 卡缓冲没落全，
> 存档里查不到（同一文件先返回 2 行、几分钟后返回 0 行）。**证据没了，结论还在。**
> 上面的相关性表才是可复查的版本。
>
> **另一条独立佐证**（纯数据，不依赖任何日志）：
> `ppc_func_mappings_xmedia.bin` 是 (guest, host) 成对数组、无头，
> 19,188 对里有 **19,186** 对两字段都非零——**与载入器报的 "19186 mappings" 完全吻合**
> （这就是解析的阳性对照）。而
> `0x88050800 → host index 57`、`0x88050388 → host index 38`，
> **两个当时报错的地址都在表里、host 指针非零**，所以它们一定会被注册。

#### 观察一：「空洞区 68 页」是个快照，不是范围

`postwall` 那轮跑满 300 秒，t=300.2 s 时客机在 **`0x300F31E8`**——已越过 `0x3006A000` 27 KB。
速率约 3 KB/s（≈1.7 ms/读）。

> 空洞探针的窗口 `0x30026000–0x3006A000`（68 页）是从**一次被截断的运行**测出来的。
> 清扫是**无界的**。任何以「68 页」为前提的推理都要重算。

#### 观察二：这些读**不来自任何被挂探针的宏**

`pinyon_shift_pch.h` 里 32 位载入只有两条宏：

```
231: REX_LOAD_U32(x)     (FH1_SWEEP(x), ...)          ← 探针
323: REX_MM_LOAD_U32(addr)  ... : (FH1_SWEEP(addr), __builtin_bswap32(...))   ← 探针
```

**两条都挂了**（`REX_MM_LOAD_U32` 是这一轮才加的，加之前 codegen 把运行期地址的
32 位读发到它那里，而它的非 MMIO 分支是逐字节相同的裸读、此前无探针）。
结果 **`SWEEP-TOTAL hits=0`**，而客机当时正在读 `0x30030934`——**落在窗口内**。

**⇒ 这些 32 位读不来自这两条宏。**

#### 观察三：每次客机读都配一次宿主写，且偏移固定

```
Read32  @ 0x130030934
Write64 @ 0x22013D3FE0 = 0x873F1DF8      ← 宿主地址，写入的是宿主代码指针
Read32  @ 0x130030938
Write64 @ 0x22013D3FE0 = 0x873E6068
Read32  @ 0x13003093C
```

历次运行那个宿主地址都落在**同一个偏移 `...FE0`**：
`0x21DA5E5FE0` / `0x21E12E3FE0` / `0x21FD4D5FE0` / `0x21FCFBBFE0` / `0x22013D3FE0`，
而写入的值都在 `0x87xxxxxx`（Eden 自身代码区）。

**⇒ 触发这些 fault 的是 Eden 镜像里的宿主代码，不是我们的 NRO。**
**任何编译进 NRO 的探针都原理上看不见它**——这解释了 0 命中，不是探针没生效。

#### 【已撤回】`-IgnoreMemoryAborts=false` 打不出宿主回溯

本文档早前多处（以及 `run-eden-nro.ps1` 的参数注释）称这个开关能让 Eden
「为每次未映射访问打一条宿主回溯」。**这条是错的。**
`sdl2-config.ini` 里它叫 `cpuopt_ignore_memory_aborts`，位于 `[Cpu]` 段，
是**CPU JIT 选项**：设成 false 是让 CPU 尊重页故障（遇到第一个未映射访问就中止），
**不是打印回溯**。实测开着它跑 120 秒，日志里一条回溯都没有。

#### 【环境坑】Eden 的 gdbstub 这条通道从来没工作过

`eden-test/patch_eden_debug.py` 存在，`eden-test/run-eden-gdb.ps1` 会调它，
`eden-test/gdb_remote.py` 是纯 Python 的 gdb remote 客户端。**三者都存在，但这条链是断的。**

| 环节 | 实测 |
|---|---|
| `lldb`（`run-eden-gdb.ps1` 用的） | **跑不起来**，`liblldb.dll` 缺依赖，`0xC0000135`。`gdb-runs` 最新记录停在 2026-09-30 就是这个原因 |
| `patch_eden_debug.py` 写 ini | **写进去了**（读回 `use_gdbstub=true`） |
| Eden 启动 | **在启动时把 ini 改回 `false`**，不是退出时。日志第一行 `config.cpp:77:WriteToIni` 时间戳 `t=0.010868` |
| 把 ini 设成只读（挡住改写） | ini 保持 `true` 了，**但 `Get-NetTCPConnection` 显示 eden-cli 拥有 0 条 TCP 连接，6543 上什么都没有** |
| `eden-cli --help` | **无任何输出**（`cli-help.txt` 也是 0 字节），没有命令行开关可绕 |

**⇒ `use_gdbstub` 在 `eden-cli` 里无论 true 还是 false 都不启动 stub。**
不是读写顺序问题，是这个配置键在此构建中无效。

> **教训：树里有工具 ≠ 工具工作过。** `patch_eden_debug.py` 的注释里甚至写着
> 「这正是 fault 从未产生回溯的原因」，语气像是验证过的结论；
> 而 `gdb-runs` 里最新的一次尝试是**一个月前**。两者放在一起才看得出
> 「有人推断过，但从没测成」。
>
> **判据：把「这个开关应该有效」和「我验证过它有效」分开记。**

#### 【环境坑】Eden 启动时会改写自己的配置

任何「改 ini 再启动」的做法都无效——Eden 在 `t≈10ms` 就把文件按内存状态重写一遍。
必须走**命令行参数**，而 `eden-cli` 没有参数。**这条让本节所有基于 ini 的实验都不可信，
包括早前几轮里「改了 X 开关后行为变了」的结论。**

#### 这一轮还错在哪

- **MM 路径探针是条死路**：加进去 NRO 从 125.8 MB 长到 127.9 MB（+2.1 MB），
  `hits` 仍是 0。这 2.1 MB 现在是纯负担，**应当回退**。
- **criterion 6 是我的文件选错**：`functions registered` 出自 `RegisterTable` 的 `tracef`，
  写进 `fh1_trace.log`；我去 `fh1_call_census.log` 里找，于是报 FAIL。
  **facade 注册其实完好**（`19186/31749, 0 rejected`）。这与 0W.8 里那条
  「判据错了和修复错了在输出里长得一模一样」同族。

### 0W.10 【突破】客机活了 —— 794 → 549,879 次客机函数调用

`wedge-20261005-114204`，150 秒运行。这份数字是本项目第一次出现。

| 指标 | 之前 | 现在 |
|---|---|---|
| 客机函数调用（`PC-SAMPLE entries`） | 794 / 794 / 800（与运行时长无关） | **549,879** |
| 客机竞技场未映射访存 | 61,238 | **102** |
| 心跳次数 | 1 | **118** |
| 页表张数 | 1 | **24** |
| `BOOTGATE counter@0x8330FDA4` | 0（`exit2_fires=no`） | **0x4A0F = 18,959（`exit2_fires=YES`）** |
| `CALL-CENSUS all_indirect` | 7 | **34,547** |

**`0x8330FDA4` 那个计数器在此前多轮里恒为 0，本项目据此写下「`sub_8240A848` 的 exit 2 从不触发」。现在它到 18,959、exit 2 触发。**
不是计数器坏了，是客机第一次真的走到了那个函数的另一条出口。

#### 做了什么

`xmemory.cpp` 的 `BaseHeap::Initialize` 里加了一段 Switch-only 的**预提交**，
只放宿主内存、**不把页写进 `page_table_`**（`state` 保持 0），所以 bump 分配器仍能把这些页
发给客机。当前覆盖三段，合计 98 MiB / 972 MiB 预算：

```
0x02E00000-0x03000000  ( 2 MiB)
0x03000000-0x08000000  (80 MiB)
0x30000000-0x31000000  (16 MiB)
```

> **为什么不能走 `BaseHeap::AllocFixed`**：那会把这些页标成已分配，
> bump 分配器就永远不再发给客机，客机自己的 `XMemAlloc` 会开始失败。
> 单 TU 验证专门查了这一点：目标文件里只有底层
> `rex::memory::AllocFixed(void*, size_t, AllocationType, PageAccess)` 的未定义符号，
> **没有 `BaseHeap::AllocFixed`**。

#### 清扫的规律（逐次验证）

清扫起点**恒等于上一个预提交区间的下一个字节**，一格不差：

| 预提交 | 清扫起点 | 结果 |
|---|---|---|
| `0x30000000–0x31000000` | `0x02E00000` | 该段未映射 22,689 → 0 |
| `0x02E00000–0x03000000` | `0x03000000` | 该段未映射 61,238 → 102 |

**这是"客机在扫一段它没被给的内存"，不是宿主分配失败**：
`QueryRegionInfo` 回读 `claimed_committed=0`，而同一运行里 `NtAlloc *base=2E000000
path=fixed` 明确向宿主要过那一页、`MMAN place ... got=0x1000 rc=0`。

#### 【重要更正】Eden 的回溯通道一直存在

我此前判定"没有能点名责任代码的通道"——**错**。Eden 一直在
`core/arm/arm_interface.cpp:43:LogBacktrace` 自动打**客机**回溯，
只是客机从来没跑到触发它的那一步。预提交让它跑到了：

```
[29.686777] Backtrace @ PC=0000000000000004
R01=0000000087501100  R21=00000000815B6100  R30=00000000815B5F38
fh1-switch  0000007101023F38  Original 00000000815B5F38  Offset 0000000001023F38
```

`PC=4`＝拿着 NULL 指针跳；`R01=0x87501100` 在 **Eden 镜像**里，
即客机把一个宿主地址当函数指针调了。ELF 链接在 VMA 0，所以模块偏移就是 vaddr，
可直接查符号表。**但符号表只有 194,852 个符号覆盖 0x6CA9358 字节的 `.text`
（约每 573 字节一个），"最近的下方符号"经常是错的**——
`0x1023F38` 报成 `rex::thread::set_current_thread_name +0x178`，
而该函数在 Switch 上只有三行、且偏移已超出其体量，**那个名字只能当线索、不能当结论**。
能确定的是：故障落在**线程创建路径**（栈上还有 `__thread_entry`、`_EntryWrap`、
`PosixCondition<Thread>::ThreadStartRoutine`），且**它是非致命的**——
这次运行后续又跑了 120 秒、54 万次调用。

**⇒ 客机在正常执行代码，不是在打转。**

`fh1_call_census.log` 里每次心跳都 dump 一遍 PC 环，累积起来是**全程剖面**：

```
ring entries parsed      : 121,629
distinct guest functions : 700
top 1  covers  4.8%      top 3  cover 12.7%
```

**没有任何一个函数拥有这个环** —— 那是真在跑游戏代码的形状。

其中有九个函数计数几乎完全相同（2,008 / 2,009）：

```
sub_82A833D8  sub_82A8B988  sub_82A7E6B0  sub_82A7E5A8  sub_82A833D0
sub_82A8BC08  sub_82A84C38  sub_82474D18  sub_82A7E68C
```

**固定一组任务、每轮各调一次、2,008 轮** —— 每帧作业队列的形状。
另有 `sub_8240A7E8 / A9D8 / AA48 / AC00 / ACB0` 这一族，
**正是 `sub_8240A848` 所在的 `0x8240Axxx` 家族**，也就是 `exit2_fires=YES` 的那族。

`WALK calls=0` 仍然成立，**该线索作废**。

### 0W.11 【600 秒长跑】内存问题已解决，墙变成「客机从不出帧」

`longrun-20261005-115630`，600 秒，卡上就是修好的 NRO，未重建。

| 指标 | 150 秒 | **600 秒** |
|---|---|---|
| 客机竞技区未映射访存 | 61,238 | **102** |
| 出现时刻 | t=30 s 起持续 | **全部在 t=3.17–20.62** |
| 最长连续 `+4` Read32 扫描 | 61,135 次 | **0 次** |
| 故障地址数 | 22,592 | **1 个（`0x11078170`，Read64/Write64 各 51 次）** |
| Eden 回溯 | 1 次（`PC=0x4`，非致命） | **0 次** |
| 客机函数调用 | 549,879 | **645,220** |
| `AR grant` / `NtAlloc` / `NtCreateSemaphore` | — | 74 / 37 / **7** |

**那个 1,024 次/页的线性清扫一次都没再出现。内存这一块结了。**

> ⚠️ **两次统计口径错误，都记在这里**：
> ① `longrun.ps1` 里的过滤上界写成 `0x1000400000`（= 基础 + **64 MB**），
>    而客机竞技场是 1 GB，正确上界是 `0x140000000`。那个"只剩 1 个故障页"
>    是窗口太窄造成的假象。
> ② 把 Eden 的 `HW.Memory unmapped` **总行数**当成了客机竞技区的量。
>    那 256,685 行里绝大多数是**宿主侧**的（`0x2107…` 那一族），
>    客机侧只有 102。**`analyze-unmapped-runs.py` 的边界是对的，用它。**
> ③ 顺带撤回一句我口头的过度解读：「在持续创建信号量、持续分配」——
>    全程 `NtCreateSemaphore` 只有 **7 次**，`AR grant` 74 次。**没有分配循环。**

#### 现在的状态

- **内存**：解决。客机竞技区 600 秒只有 102 次未映射访存，全部在头 20 秒、一个地址。
- **函数表**：解决。facade 50,935 个函数全部注册、0 拒绝、0 次 `not in function table`、0 次回溯。
- **执行**：客机在跑。稳态（最后一次 PC 环 dump，1024 次调用）跨 **317 个客机函数**、
  top-1 仅 4.9%，九个每轮各调一次的任务函数各 17 次。
- **BOOTGATE**：`0x8330FDA4` 计数器 0 → **18,959**，`exit2_fires` 由 `no` 变 `YES`。
  此前多轮分析都据它写过「exit 2 从不触发」。

#### 下一堵墙换了类型：图形

```
Render.Vulkan   12 行   全部在 t=1.1–1.3 s（设备初始化）
Service.VI       5 行   全部在 t=2.78–2.82 s，且全是 (STUBBED) called
```

**t=2.8 秒之后，Eden 再也没有一条 VI 调用。** 客机同时以每秒上千次调用跑着
317 个函数——**它在跑逻辑，但从来没有开始出帧。**

这个 Eden 构建的 VI 服务全是 `STUBBED`
（`GetManagerDisplayService` / `GetRelayService` / `GetSystemDisplayService` /
`GetIndirectDisplayTransactionService`）。**下一个要查的是它卡在等一个不会来的
present/vsync，还是根本没走到渲染初始化。**

### 0W.12 【墙的当前形态】三个线程阻塞在 `NtWaitForSingleObjectEx`，`KeSetEvent` 一次都没被调用

`fh1_crash.log` / `fh1_waiter_search.log`（`longrun-20261005-115630`，600 秒）。

三个线程 600 秒里永远在同一个 3 循环里互相等：

```
F80003FC  lr=82465EF8  r30=00000000  r31=F80003F8   ← 等 F80003F8
F8000374  lr=82465EF8  r30=00000000  r31=F8000370   ← 等 F8000370
F8000014  lr=82465EF8  r30=00000000  r31=F80003C4   ← 等 F80003C4
```

**这正是交接文档 0A.0c 早就记下的「`sub_82CBB520` 周期-3 循环」——
那条线索一直是对的，只是此前没有任何仪器能让客机活到能看见它的程度。**

栈（`F80003FC` 与 `F8000374` **五层完全相同**）：

```
82C010E4 → 82C07088 → 82A7C8E0 → 82C07068 → 82A7D44C
F8000014 则是
823E91D4 → 8255AEE4 → 82A7C7F0 → 8255EB74 → 82A6FD50
```

`sub_82A7C8E0` 与 `sub_82A7C7F0` 相隔 `0x10`，同属一个子系统。

**归属可靠性**：以上每一个地址在 dispatch blob 里都是**精确的函数入口**（`+0x0`），
且都落在自己区间的 INSIDE 侧——这次不是稀疏符号表里的"最近下方符号"猜测。
（对照 0W.9 那次 `0x1023F38` 落在某个只有三行的函数 `+0x178`，那种才不可信。）

**为什么是死锁**：

```
[ 309] SDK [warning] Deferred dispatch worker disabled on Switch (no JIT producer)
[ 941] SDK [warning] NtWaitForSingleObjectEx: handle=0xf8000370 type=2 name='' alertable=0 timeout=0
[1309] SDK [warning] stall: guest thread 2 still waiting after 3s on handle F8000370 type 2
[1319] SDK [warning] NtWaitForSingleObjectEx: handle=0xf80003c4 type=8 ...
[1474] SDK [warning] stall: guest thread 1 still waiting after 3s on handle F80003C4 type 8
[1534] SDK [warning] NtWaitForSingleObjectEx: handle=0xf80003f8 type=2 ...
[1599] SDK [warning] stall: guest thread 4 still waiting after 3s on handle F80003F8 type 2
```

**三个工作线程在 `NtWaitForSingleObjectEx` 上永远等下去。**

#### 【更正一】「drainer 事件从未置位」不成立——探针看错了地方

本节早前写过"`0x833165A0` 的 drainer 事件一直是 0，所以是丢唤醒"。**撤回。**

```cpp
uint32_t xeKeSetEvent(X_KEVENT* event_ptr, ...)                  // xboxkrnl_threading.cpp:595
  auto ev = XObject::GetNativeObject<XEvent>(REX_KERNEL_STATE(), event_ptr);   // :596
xeKeSetEvent(reinterpret_cast<X_KEVENT*>(cs.host_address()), 1, 0);          // rtl.cpp:634 传宿主地址
```

**`KeSetEvent` 操作的是宿主侧 `X_KEVENT` 对象，从不写客机内存。**
`xboxkrnl_threading.cpp:602-608` 的注释把这个坑写得很明白：

> *"A trace attached only to the guest import entry cannot see those at all, which is
> exactly the gap that let **"the guest never sets it" look like a fact when the host
> was setting it**."*

**去读客机内存 `0x833165A0` 期待它变非零，是读错了地方。**

#### 【更正二】"周期-3 循环"不是环

`fh1_waiter_search.log` 自己写着 *"handle taken from the frozen thread's r31,
not computed here"* —— 那个 handle **就是 r31 本身**。所以
`F8000374 → F8000370` 是**该线程等在自己的句柄上**，不是三个线程互相等。
**"3 循环"是照抄工具的措辞，数据不支持"环"。**

能确定的是：**三个线程卡在同一个等待原语 `0x82465EF8` 上，各等一个不同句柄，
600 秒无一推进。** 至于是环、是自等、还是一道永不打开的启动屏障，**这份数据定不了**。

#### 【排除】`Deferred dispatch worker disabled` 是红鲱鱼

`kernel_state.cpp:757` 的注释说得很清楚：该 worker 只服务 Xenia 的 JIT，
`dispatch_queue_` 的**唯一**生产者是 `QueueDeferredOverlapped`，
而**那个 JIT 在本移植里根本不存在**。

**它不是客机那个作业队列的排空器**，所以关掉它与这个死锁无关。

#### 【真正的事实】`KeSetEvent` 一次都没被调用

`xboxkrnl_threading.cpp:543-650` 那个 `ke_event_trace` 是**开着的**：
无 `#if` 守卫、20,000 行预算、纯原子计数不分配内存，
且 `thread_local Origin t_set_origin` **默认就是 `kHostInternal`**——
任何一次 `xeKeSetEvent` 都会打一行。

**实测零行。** ⇒ `xeKeSetEvent` 一次都没被调用（既没有 guest-import，
也没有 ERW 锁 / critical section 的 host-internal 路径）。

**所以该置位的那个事件，从头到尾没有任何代码去置它。**

#### 因果链在这里闭合

`fh1_call_census.log` 里 518 趟 PC 环 dump、**共 530,214 个客机函数入口样本**：

```
sub_82A74820（作业队列入队者）出现次数：0 / 530,214
```

**入队者一次都没被调用。** 这与 `ke_event_trace` 开着却零输出完全自洽：

```
客机从未走到入队点  ⇒  KeSetEvent 从未被调用  ⇒  事件永不为 1
                                                       ⇒
                        三个工作线程在 NtWaitForSingleObjectEx 上等满 600 秒
```

**而且 `KeSetEvent` 只在入队者的一条分支上**，读 `sub_82A74820` 的重编译源码
（`generated\default\pinyon_shift_recomp.72.cpp:18786`）可以看到全貌：

```c
r31 = 0x83316590;                       // 作业队列
if ([r31+32] != 0) return 0xC000026E;   // busy → give up
if ([r13+256] == [r31+0]) {             // ★ 判为"空"
    r11 = 表[ rotl32( byte[ [r30+80] ], 2 ) ];   // 按字节索引的函数指针表
    CALL_INDIRECT(r11);                 // ★ 直接间接调排空器，不走 KeSetEvent
} else {
    KfAcquireSpinLock(r31+4); 入队; KfReleaseSpinLock(r31+4);
    KeSetEvent(r31+16, 1, 0);           // ← 只有"非空"分支才调 KeSetEvent
}
return 259;
```

**所以零 KeSetEvent 轨迹不是矛盾，是一致的**：客机一直走的是"队列为空"
那一条 —— 它经**按字节索引的函数指针表直接间接调用排空器**，
那条路上根本不经过 `KeSetEvent`。这也解释了 t=29.7 s 那次 `Backtrace @ PC=0x4`：
间接调用的槽位取自一个字节索引。

#### 【已排除】入队者不是"没注册所以调不到"

| 地址 | 含义 | 在函数表里 |
|---|---|---|
| `0x82A74820` | 作业队列入队者 | **是**，size ≤ 0x80 |
| `0x82A7F140` | 稳态第一名 | 是，size ≤ 0xA0 |
| `0x82A7C8E0` / `0x82A7D44C` | 被阻塞线程的栈帧 | 是 |
| `0x82465EF8` | 等待原语 | 是，size ≤ 0x20 |
| `0x82A6FBC0`（阳性对照） | 映像入口 | 是 |

**它有函数体、在表里、可被间接派发到达。**

而**它没有任何直接调用者**（搜索形式已用阳性对照校验：
`__imp__KfAcquireSpinLock(ctx, base)` 43 命中、
`sub_82A7F140(ctx, base)` **1,429 命中**）：

```
sub_82A74820  →  直接调用点 0
sub_82A7F140  →  直接调用点 1,429
```

**⇒ 这个生产者在本次运行里根本没有任何东西调用它。**
下一个要回答的问题因此是：**哪条路径本该调到它，而没有调。**

稳态第一名是 **`sub_82A7F140`**（最后一次 dump 里 28/1024，1,429 个调用点），
与三个被阻塞线程的栈帧 `sub_82A7C8E0` / `sub_82A7D44C` 同一 `0x82A7xxxx` 区段，
大概率是同一子系统。**下一个目标函数。**

#### 【根因定位】110 环的调用链，断点精确到函数

上面那条链可以自动走完。以消费者 `sub_82C01290` 为起点，向上遍历
`sub_XXXXXXXX(ctx, base)` 形式的直接调用边，逐环取 PC 环的采样数：

```
sub_8255AE10   PC=5   ← 活
sub_824843E8   PC=6   ← 活
sub_82481228   PC=5   ← 活   ★ 断点就在这一环之后
sub_82C0ADB8   PC=0   ← 死
sub_82C09F00   PC=0   ← 死
sub_82C09C98   PC=0   ← 死
sub_82C01290   PC=0   ← 死（消费者）
```

**110 环里只有 3 环有采样。`sub_82481228` 确实在跑，但它没有走进
会调到 `sub_82C0ADB8` 的那条分支。**

**完整因果链（每一环都有实测）**

```
sub_82481228 跑着，但没走那条分支
        ↓
sub_82C0ADB8 → sub_82C09F00 → sub_82C09C98 → sub_82C01290（消费者）全为 0 采样
        ↓
消费者从不执行 ⇒ byte[0x83439949] 永远是 0
        ↓
生产者 sub_82C010A0 进了 13 次，每次都在 loc_82C01110 自旋等它变 0
        ↓
三个工作线程全部堵在这（栈帧 0x82C010E4 正在 sub_82C010A0 里）
        ↓
没有任何作业被提交和排空 ⇒ 客机不出帧
```

**下一个动作已经完成了**：读 `sub_82481228`（`pinyon_shift_recomp.128.cpp:1111`），
分支条件在同文件 1236-1293 行：

```c
  ... 对 [r30+8] 做 lock-free 原子自增（lwarx/stwcx. 重试循环）...
  sub_82472A80(...)
  RtlEnterCriticalSection(0x8332xxxx)
  r11 = [r1+100];  r3 = [r1+80]
  if (r11 >= 16) r3 = &local_buf;        // cmplwi cr6,r11,16 / bge
  r3  = sub_82A65E30(r3);                 // ← 取一个条目，返回指针
  [r30+4] = r3
  RtlLeaveCriticalSection
loc_8248131C:
  r11 = [r30+4]                            // 读回刚存进去的值
loc_82481330:
  if (r11 == 0) {                          // ★ bne cr6,0x82481330
      sub_82C0ADB8(ctx, base);             //   只有 == 0 才进那条 110 环的链
  }
```

#### 【撤回】那 110 环不是墙，是「加载失败后的错误路径」

**本节早前把这条链当成了主路径，追了五六步，结论是错的。**

`sub_82A65E30`（`recomp.181.cpp:18762`）是 `XexLoadImage` 的包装：

```c
// sub_82A65E30
  r6 = &out;  r5 = 0;  r4 = 9;
  __imp__XexLoadImage(r3, 9, 0, &out)
  if (r3 < 0) { sub_82A72E80();  r3 = 0;  return 0; }   // 失败
  return out[80];                                          // 成功
```

而 `sub_82481228:1286` 的判断是 `if ([r30+4] != 0) goto 跳过;`，
即**加载成功（非 0）就跳过 `sub_82C0ADB8`，只有失败（返回 0）才走它**。

**⇒ `sub_82C0ADB8` 及其下游那 110 环，是加载失败后的回退/错误处理路径。
它 0 采样是**正确行为**，不是缺陷。**

> **教训（今晚第十五次撤回）**：我看到「110 环只有 3 环存活」就假定
> 「活着的那条是主路径、死掉的那条是断点」。**方向没验证就往下推。**
> 正确做法是先问**这条链在语义上该走还是不该走**——问一句
> `sub_82A65E30` 返回什么，整个追查就停在原地了。

#### 【仍然成立的事实】

| 事实 | 证据 |
|---|---|
| 客机从 794 次调用（卡死）变成 645,220 次 | 预提交 98 MiB 前后对比 |
| 客机竞技区未映射访存 61,238 → 102 | 600 秒长跑 |
| 三个工作线程永久停在 `NtWaitForSingleObjectEx`，**超时被记为 0** | SDK warning + 600 秒无推进 |
| 生产者 `sub_82C010A0` 自旋等 `byte[0x83439949] == 0` | 源码 `recomp.84.cpp` |
| 那个标志的置位者 `sub_82C01290` 0 采样 | PC 环 530,214 样本 |
| 图形后端完整初始化，客机仍不出帧 | deko3d `allocs=2 fails=0`、fb 1280x720x2 |

**下一个动作回到最初那个观察**：三个线程在
`NtWaitForSingleObjectEx(handle, …, timeout=0)` 上无限重试，
而超时值是 0。**该查的是谁把超时传成了 0**，而不是继续追那条错误路径。

#### 【更正】那个「timeout=0」是 NULL，不是 0 —— 我又读错了一次

`NTWAIT PRE-WAIT … raw_timeout=0 -> ms=-1`，而那行代码是：

```c
timeout_ptr ? (timeout < 0 ? (-timeout/10000) : 0) : -1LL
```

`*timeout_ptr == 0` 会打印 `0`；它打印了 `-1` ⇒ **`timeout_ptr` 是 NULL**。
而 `xboxkrnl_threading.cpp:1207` 证明框架处理是正确的：

```c
uint64_t timeout = timeout_ptr ? (uint64_t)*timeout_ptr : 0u;
XObject::WaitMultiple(..., timeout_ptr ? &timeout : nullptr);   // nullptr = 无限等待
```

**⇒ 客机传 NULL（无限等待），宿主也当无限等待，这一层是对的。**
`stall: guest thread N still waiting after 3s` 是一条**正确**的报告。

#### 【仍然成立】三个内核对象从没有人通知

句柄类型（`xobject.h:127-142`，`kHandleBase = 0xF8000000`）：

```
F8000370  type=2  Event
F80003C4  type=8  Semaphore     ← 不是 DebugMonitor，那是我上一条的猜错
F80003F8  type=2  Event
```

槽号 0x370 / 0x3C4 / 0x3F8，创建时间相近——是一批。

**而 `ke_event_trace` 开着、无守卫、2 万行预算、默认 `origin=host-internal`，
实测零行 ⇒ `xeKeSetEvent` 一次都没被调用。**
那两个 Event 因此从来不会被置位；那个 Semaphore 也没有任何 `KeReleaseSemaphore`。

**⇒ 三个客机工作线程无限等待的内核对象，宿主侧没有任何代码去通知它们。**
客机在跑一帧逻辑（memset 占稳态 28/1024，九个处理函数各调一次），
但那三个线程卡在等待上，没有一帧被推进。

**剩下的判定**：这三个对象该由客机的哪个线程去通知，而那个线程为什么没跑。
句柄表那个缺口（`base=0x83442B48`，16 桶里 `dir[3/7/11/15]` 为 NULL，
高 nibble 选到那些的键会别名到表头）是现成的入手点。

#### 【决定性的一条】客机创建了信号量，但整个映像里没有任何释放它的地方

`LOSSY_FREE_TRACE` 是无条件的，所以创建者的调用点本来就在日志里：

```
NtCreateSemaphore: from lr=0x82a6dd08  ×5   (count=0, limit=16777215 / 2147483647)
NtCreateEvent:    from lr=0x82a6d90c  ×3
NtCreateEvent:    from lr=0x82a673f4  ×1
```

> ⚠️ `lr=` 是**返回地址、不是函数名**。查 `sub_82A6DD08` 得到 0 命中，
> 和早前 `loc_82A7C8E0` 是同一个错误。真正的宿主函数是调用点所在的那些：
> `sub_82A6DCB8`（recomp.174.cpp:19927，5 个 Semaphore）、
> `sub_82A6D8B8`（recomp.26.cpp:20145，3 个 Event）、
> `sub_82A673D0`（recomp.67.cpp:18963，1 个 Event）。
> **三个都活着**（PC 环里 9 / 10 / 6 次采样），所以对象确实被正常创建了。

**然后是这一晚最硬的一个数：**

```
__imp__KeSetEvent(ctx            客机里有 85 个调用点
__imp__KeReleaseSemaphore(ctx     客机里有  0 个调用点   ★
```

整场 600 秒，`fh1_trace.log` 里
`KeSetEvent` / `KeReleaseSemaphore` / `NtReleaseSemaphore` / `SetEvent` **全部 0 次**。

**⇒ 客机创建了 5 个信号量，整个重编译映像里却没有任何一处释放信号量；
三个被阻塞的线程里有一个（`F80003C4`，type=8 Semaphore）正等在信号量上。**

另外两个（`F8000370` / `F80003F8`，Event）同样没被置位——尽管客机**有 85 处
`KeSetEvent` 可用**。那 85 处一次都没执行，因为那三个线程在到达它们之前就永久等住了。

**所以这一堵墙的形状是：客机的同步对象生命周期不完整——
「创建」这一半在跑（25 次采样），「通知」这一半一次都不发生。**

#### 【判决】三个被等的句柄，全部是客机自己创建的

`xboxkrnl_threading.cpp` 原有的 `from lr=` 探针跑在**创建之前**，拿不到句柄，
所以补了创建之后的：

```c
LOSSY_FREE_TRACE("NtCreateEvent: MADE handle=%#x",     (unsigned)ev->handle());
LOSSY_FREE_TRACE("NtCreateSemaphore: MADE handle=%#x", (unsigned)sem->handle());
```

`madehandles-20261005-132823`（150 秒，日志已确认静止：4 秒内大小不变、无写进程）：

```
created (11 distinct): 0xF8000370, 0xF80003C4, 0xF80003C8, 0xF80003CC, 0xF80003D4,
                       0xF80003D8, 0xF80003DC, 0xF80003E0, 0xF80003EC, 0xF80003F0, 0xF80003F8
waited-on            : 0xF8000370, 0xF80003C4, 0xF80003F8
MATCH: 3 of 3
```

| 句柄 | 类型 | 归属 |
|---|---|---|
| `0xF8000370` | Event | 本次运行创建 |
| `0xF80003C4` | Semaphore | 本次运行创建 |
| `0xF80003F8` | Event | 本次运行创建 |

**⇒ 缺口纯在「通知」侧。客机建了对象、把三个线程挂上去、然后从不置位。**
句柄来源、创建路径、句柄表别名——全都不是这一堵墙。

> ⚠️ **这个结论第一次算出来是反的，而反的原因和本节前面记的错是同一个。**
> 验证脚本按 `[convert]::ToUInt32` 解析创建句柄，却用 `@(0xF8000370, ...)`
> 字面量做比较——**`0xF8000370` 作为 PowerShell 字面量是 Int32，4,168,232,304
> 超过 2^31-1，被溢出成 -134216848**，于是 `-contains` 永远不匹配，
> 脚本在**自己刚打印出来的那一列表正下方**写下「NONE of the three」。
>
> 正确写法只有一种：**从十六进制字符串构造**，
> `[uint32][convert]::ToUInt64('F8000370',16)`。

#### 【判决】`RING-COUNT = 5`，542 次心跳里一次没被排空

两个被阻塞线程的栈帧 `0x82C010E4` 在 `sub_82C010A0`（`recomp.84.cpp:23323`）里。
它的自旋条件是 `while (byte[0x83439949] != 0)`，所以先测这个字节：

```
                    pass=1        pass=542（末次）
SPIN-FLAG 83439949  = 0            = 0
RING-COUNT 83439954 = 0            = 5
RING-BASE  83439980 = 00000000     = 00000002
PAGESTATE: in_heap=1 state=3 protect=3 commit=1 read=1 region=83439954+000F0000
```

**⇒ 自旋标志全程是 0，线程并没有卡在那个自旋上**（我一度这样判断，是错的）。
**真正的事实是：环形缓冲的计数从 0 涨到 5，然后停在那里，542 次心跳一次没被排空。**

**⇒ 5 个作业躺在 512 槽的环形缓冲里，无人消费；生产者也只入队了 5 个就不再继续**
（离 512 满还很远，所以走的不是 `>= 512` 的 full 出口）。

这与"三个线程无限等在同步对象上"是同一堵墙的下游表现：
**作业提交了，但没有消费者，所以线程等的东西永远不会被置位。**

| 环 | 计数地址 | 置位者 | 消费者 | 实测计数 |
|---|---|---|---|---|
| RING1 | `0x83316590` | 512 | `sub_82A74820`（`KeSetEvent`，仅"非空"分支） | `sub_82C01290` | — |
| RING2 | `0x83439954` | 512 | `sub_82C01290`（`stb 1`） | — | **0 → 5 后停滞** |

> ⚠️ **上面这张表把 `0x83439954` 那块叫"RING2 / 环形缓冲"是错的，
> 而且错了两次**，第 2 轮就写进本文档、这里更正。

#### 【判决】那块数据不是作业队列，是「(序号, 内核句柄) 对照表」

按 `sub_82C010A0` 的函数头，槽里那两个字段只是**调用者传进来的两个入参**
（`mr r31,r4` / `mr r30,r5` 原样转手），不是「作业指针 + 长度」。
实测内容：

```
0x83439954（活跃条目数） = 4
槽0 = { 2, F8000378 }
槽1 = { 3, F80003E8 }
槽2 = { 3, F80003F4 }
槽3 = { 4, F8000400 }
```

**⇒ 它是一张 (小整数序号, F8xxxxxx 内核句柄) 的对照表。**

**而表里那四个句柄 `F8000378` / `F80003E8` / `F80003F4` / `F8000400`
与三个被卡住的 `F8000370` / `F80003C4` / `F80003F8` 落在同一小段里。**

**⇒ 真实形状不是「5 个作业无人消费」，而是「客机登记了一批内核句柄，
然后一个都没有释放」**——与"600 秒内所有 set / release 零执行"完全吻合：
建了 23 个同步对象，表里留着一部分，三个线程就等在其中的句柄上。

> 同一个 `lis r11,-31932`（发射为 `-2092695552`）字面量在
> `sub_82A6DCB8`（`recomp.174.cpp`，信号量创建者）和
> `sub_82C010A0`（`recomp.84.cpp`）里**都出现**，两者共享 `0x834399xx` 这块数据。
> 这解释了为什么同一段地址会在两个不相干的函数里被用到——
> **看到同一个地址出现在两个函数里，先怀疑共享数据块，别急着给它起功能名。**

> ⚠️ **这一晚我给同一个结构起了三个名字（作业环形缓冲 / 512 槽队列 / 句柄对照表），
> 前两个都被下一次测量推翻。** 反复出现的动作是：
> **先命名、再验证，而验证每次都推翻了名字。**
> 教训：拿到一个地址先只做一件事——**把它的真实字段内容原样打出来**，
> 让数据说话，不要先给它安一个功能。

#### 【判决】碰这张表的 11 个函数里只有 3 个在跑，排空者是死的

按生成代码里的常量偏移反查（`26240` = 槽位基址、`26284` = 计数），
碰这块数据的函数共 **11 个**：

```
sub_82561748  4 samples  ← 活
sub_82C010A0 13 samples  ← 活（两个被卡住线程的栈帧 0x82C010E4 就在这里）
sub_83160448  4 samples  ← 活
───── 以下 8 个 0 samples ─────
sub_82969E68  sub_8296F3C0  sub_82A445D0  sub_82C01170
sub_82C01290  sub_82D0F060  sub_82D108D8  sub_831922A8
```

**`sub_82C01290`（唯一会把那个标志位置 1、也是排空候选的那个）在 0 采样里。**

> ⚠️ 这次搜索本身也踩了坑：偏移在生成代码里有**带符号和不带符号两种写法**
> （`+ 26240;` 与 `+ -26240;`）。只搜其中一种会漏掉 6 个调用点，
> 而 `sub_82C010A0` 恰好是漏掉的那个——**搜生成代码里的数值偏移，
> 正负两种形式都要搜**。

**下一个动作收敛为一个**：读 `sub_82C010A0`（唯一活着、且两个线程卡在里面的那个）
的完整控制流，找出它把作业交给谁之后就没再动——**调用方是这三个里哪一个，
还是三者都不在。**

#### `sub_82C010A0` 全文与它的调用方（`recomp.84.cpp:23323-23458`）

```
 1. r30 = sub_82441690()
 2. if (arg0 == 0) return
 3. RtlEnterCriticalSection(0x8343991C)
 4. spin: while (byte[0x83439949] != 0)          ← 实测该字节 = 0，能通过
 5. if (count >= 16) → sub_82A6D958
    else             → sub_82A65E30             ← XexLoadImage 的包装
 6. [r30+4] = 结果 ; RtlLeaveCriticalSection
 7. if (结果 == 0) sub_82C0ADB8()                ← 仅加载失败时
 8. return
```

而它对那张表的写入是：

```
[r10]              = r11 + 1                 ← 计数 +1        (r10 = 0x83439954)
[r7 + r8]          = r30                     ← 槽 [i]          (r7 = 0x83439980, r8 = i*8)
[r11 + 4]          = r6                      ← 槽 [i] 的第二个字
```

**`r30` / `r6` 就是 `sub_82C010A0` 自己的入参**（函数头 `mr r31,r3` / `mr r30,r5` 原样转手），
所以实测槽值 `{2, F8000378}` 意味着**调用方传的就是 (小整数, F8xxxxxx 句柄) 这一对**。

**⇒ 下一步只剩一件事：找 `sub_82C010A0` 的调用方，看它从哪里得到那对 (序号, 句柄)，
以及为什么入队之后没有任何人再来取。**

#### 【修正】`sub_82C010A0` 没有直接调用方——问法要改

按阳性对照设计的搜索（`sub_82C010A0(ctx, base)` 应当以调用形式出现）：

```
' sub_82C010A0(ctx, base)' call sites : 0
```

**但它在 PC 环里有 13 次采样。**

**⇒ 它确实被进入，只是不经 `bl`——只能经间接派发（函数指针表）到达。**

这和 `sub_82A74820`（0 直接调用者、0 采样）是同一族形状，但结论相反：
**`sub_82A74820` 连间接都没到，而 `sub_82C010A0` 到了。**

**⇒ 「它的调用方是谁」这个问法要改成：函数指针表里哪个槽存着 `0x82C010A0`，
以及谁把那个槽填上的。** 静态搜 `bl` 对间接派发结构性失明——
和 PLT hook 看不见 vtable 尾调用是同一件事。

**这也说明为什么"零直接调用"本身不是死代码的证据**：要看它有没有 PC 采样。

**下一个动作**：读 `sub_82A6DCB8`（创建 5 个信号量的那个），看它把这 5 个句柄
交给了谁、期望谁释放。**85 处 `KeSetEvent` 里有没有一处就在这三个线程的返回路径上，
是判断「环」还是「缺一个发布者」的关键。**

#### 这一对的镜像关系（读源码得出）

```c
// 生产者 sub_82C010A0（recomp.84.cpp）
RtlEnterCriticalSection(0x83439924);
spin: goto spin;                    // 等 byte[0x83439949] == 0
r11 = [0x83439954];                // 512 槽环形缓冲计数
if (r11 >= 512) goto full;
stwx r30, r11*8, 0x83439980;       // 槽[i] = ...
stw  r6, 4(r11);                   // 槽[i+1] = 长度

// 消费者 sub_82C01290（recomp.224.cpp）
RtlEnterCriticalSection(0x83439924);
stb r11(=1), -11(0x83439954);      // ★ byte[0x83439949] = 1
r27 = sub_82441690();
r11 = [0x83439954];                // 同一个计数
r30 = 0x83439980 + 4;  比较槽内容...
```

两个地址 `0x83439954`（计数）与 `0x83439980`（基址）在整个 233 个 TU 里
**只分别被 2 个和 3 个函数计算**，所以这对手就是可靠指纹。

#### 【另一个结构性缺口】

```
HANDLE-TABLE base=83442B48 header=704 buckets=16 slots=4096
  dir[3] dir[7] dir[11] dir[15] = 00000000   NULL: bucket never allocated
  SUMMARY buckets=16 null=4 committed_readable=12
```

**16 个句柄桶里 4 个从未分配。** 高 nibble 选到 `3/7/B/F` 的键会读到表头
（`base+0..0x3F`）而不是槽位——静默别名。

#### 图形侧不是原因

```
DEKO3D rex_gpu_create -> SwitchGraphicsSystem::Initialize -> Init()
DEKO3D device=0x2108a036f0 allocs=2 fails=0
DEKO3D fb 1280x720 x2 size=3932160
DEKO3D step4: dkMemBlockCreate (code) -> ok
```

**图形后端完整初始化成功，帧缓冲和代码块都建好了。**
而 `eden-cli.exe` 与 `eden.exe` 的 VI 字符串**完全一致**（`STUBBED` 都是 272、
四个 VI 服务名数量相同、`nvdisp` 都 4、`Vsync` 都 2）——**换二进制拿不到更完整的 VI**，
stub 在共享 HLE 层里。**所以"不出帧"是死锁的结果，不是原因。**

#### 完整因果链（每一步都有验收过的证据）

1. 宿主分配器给的正是客机要的（97 个 grant，逐个 `size == asked_size`）
2. 客机越读自己没申请到的内存 → 每页 1,024 次线性 `+4` 扫描 → 每次读 3.9 ms
   → 客机实质卡死（调用数与运行时长无关，恒为 794）
3. facade 从未拿到模块范围 → 第一次派发进去就 `Execute(0x88050800)` → 27.7 秒 FATAL
4. 预提交 98 MiB（**只放内存、不写页表**）→ 扫描消失 → 客机活到 645,220 次调用
5. **现在：三线程 wait-for 死锁在 `0x82465EF8`，各自等不同句柄，
   作业队列的排空器事件 `0x833165A0` 从未被观测到置位。**

---

## 0Y. 【先读这条】活跃构建路径是 `ladder\link-trace.sh`，不是 `proj_link_extdata.sh`

**`projects\nro-slimming\scripts\proj_link_extdata.sh` 不是活跃构建路径。**
真正在用的是：

```
E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\ladder\link-trace.sh
```

证据：`OUT=/work/out/fh1-trace`（L37）——**2026-10-04 17:05 那份能跑的带仪器 NRO
就在这个目录里**，而 `proj_link_extdata.sh` 的 `OUT` 是 `out/fh1-slim-extdata`，
那是 2026-09-30 的旧交付件。

`link-trace.sh` 做了而 `proj_link_extdata.sh` **不做**的事：

| | `link-trace.sh` | `proj_link_extdata.sh` |
|---|---|---|
| 普查 flag | L237 `-DFH1_CALL_CENSUS=1 -DFH1_HANDLE_CENSUS=1 -DFH1_GUEST_GAP=1 -DFH1_WAITER_SEARCH=1 -DFH1_HOSTPTR_SCAN=1` | **一个都没有** |
| 五个探针 TU | L272–330 全部编译并链接 | **从不编译** |
| deko3d 后端 | L413 `libdeko3d_backend.a` + libnx 的 `libdeko3d.a`/`libnx.a` 同在 `--start-group` | **不含** |
| facade host table | L351 建 `kHostTable_xmedia.o` / `kHostTable_speech.o` 和两个归档 | **不含** |
| SDK TU 重编 | L1b **重编 84 个** SDK TU 顶替预编译对象 | 无 |

### 为什么这件事差点把整个项目带偏

我按 `proj_link_extdata.sh` 链接，拿到一串"未定义引用"，于是据此断定
**「xmedia/speech 的 host table 从来没被构建过」**并删掉了那两行 `LoadFacade`。

**那是错的。** 它们一直都在，只是我用的那条路径不编。
原始 NRO 的对照运行直接打脸：
```
facade xmedia: 19186 mappings loaded, image 88000000-882B0000, code 88050000-8824873C
facade speech: 31749 mappings loaded, image 89000000-89240000, code 890A0000-89206C40
```

### Apply when

- ⚠️ **「符号 X 不存在」这句话只描述你刚用的那条构建路径，不描述这个项目。**
  下任何「这个设施从来没被建过 / 从来没有过」这类判决之前，
  **先确认哪条构建脚本是活的**（看哪个 `OUT=` 指向实际交付件）。
- ⚠️ 链接报"未定义引用"时，**先查另一个构建路径**，再考虑删代码。
  删除是不可逆的，而这个工作区**没有 Git**。
- ⚠️ `link-trace.sh` 头部还记着一条同样重要的事：预编译的
  `sdk-obj/system_xthread.o` 要 3 GiB 栈 / 1 GiB 对齐，**塞不进 240 MiB 的
  `v40000000` 堆**，脚本自己称之为「相对源码的回归」。`sdk-obj/` 整体是
  2026-09-28 而源码是 2026-10-02，所以它重编这 84 个 TU。

---

## 0Z. 事故与状态（2026-10-05）——先读这一节

### 0Z.1 入口 TU 被我写空，现存文件是「重实现」不是「恢复」

`projects\nro-slimming\src\fh1_switch_main_extdata.cpp` 原 78,757 B / 1,821 行，
在一次 `edit` 撞上 **ENOSPC** 时被截断成 0 字节（写工具先 `open(O_TRUNC)` 再写，磁盘满发生在写入中途）。

**恢复上限：1,017 / 1,821 行（55.8%），且不连续。** 缺口 `130-224`、`560-619`、`740-754`、
`990-1435`、`1496-1699`。会话存储、DWARF（此 TU 未编行号调试信息）、Docker 镜像层、
NRO 压缩体四条途径全部穷尽。

现存文件：

```
86,103 B / 1,899 行
6 段逐字原文 + 5 段标注为 REIMPLEMENTED REGION 的新代码
每段带 NOT THE ORIGINAL TEXT / NOT A RECOVERY 横幅
推断行为逐处标 // UNVERIFIED:
```

⚠️ **不等同于原件，引用时不要当成原件。** 日志字段契约已核对保留
（`PC-SAMPLE entries=`、`CALL-CENSUS all_indirect=`、`watched_total=`、`WALK calls=`、
`BOOTGATE table slots=`、`i=%-4u fn=%s base=%08X`），既有日志仍可解析。

**在此之前 NRO 重建能力是丢失的**：9/30 预编译入口对象只含 `main`（2,316 B）+ spdlog 模板实例，
无 DWARF，与当前 SDK 有 ABI 漂移，实测 4.2 s 后在 `0x10C399750` 无效写处 `EXIT=0`。
`out\fh1-trace` 那份 99.57 MB NRO 仍可用，项目可运行。

### 0Z.2 工作目录里的跨项目垃圾（已清理）

Eden 的 `user\sdmc` 是**多项目共用的 SD 卡镜像**，多项目共用一个实例时部署完没清理就留下了。

**已移出 FH1 树（可逆，同盘 rename）**
`rr3-native-rehost` 9.02 GB → `E:\AI\RealRacing3-switch\reference\rr3-native-rehost-original-containers`

**已可恢复删除，共 35.88 GB**（容器逐字节相同，仅清单不同；6 份清单已全部留档到
`E:\AI\RealRacing3-switch\reference\rr3-manifests-by-location\`，附 README）
- `E:\AI\AC-SWITCH\tools\citron\...\rr3-native-rehost\data`
- `E:\AI\edem\Eden-v0.2.1-23.0\...\rr3-native-rehost\data`
- `E:\AI\RealRacing3-switch\dist\rr3-native-rehost-complete-0.21.0`
- `E:\AI\RealRacing3-switch\dist\rr3-native-rehost-complete-0.22.3`

**保留**：`reference\rr3-native-rehost-original-containers`（容器正本）、
`dist\rr3-native-rehost-complete-0.22.4`（当前发布）、
`.tools\emulators\ryubing-mcp-0.2.0\...\data`（42,549 个文件，**已解包形态，内容不同**）。

`gui-hd.romfs` 从 7 份降到 3 份。E: 盘 260.3 GB 可用。

### 0Z.3 顺带查出的一个真实 bug

`dist-0.22.3` 的 `rr3-data-manifest.json` 里 `source_archive` 字段是
`DXT_960x640+2048x1536鏁版嵁鍖?260530-7723.zip` —— **「数据包」的 UTF-8 被按 GBK 解码**。
已留档。另外 `AC-SWITCH` 那份 manifest 自称 `version: 0.21.0`，却装着和 `0.22.4`
逐字节相同的容器 —— **它的 version 字段不描述自己的内容**。

### 0Z.4 FH1 树里已无其他项目数据

扫出的 213 个「疑似」全是正则假阳性（`Accord`/`Acc`/`BodyAccel` 里的 "acc"，以及
`Forza_*`、`ForzaProfile.sch`、`Forza_Intro.wmv` —— Forza Horizon 1 正是 FH1 的移植对象）。

---

### 0A.0 【最重要的更正】那「61,443 次 +4 无界扫描」是 Eden 的放大产物，不是客机

2026-10-05 05:53 实测推翻。**按 4 KiB 页统计同一轮（`sweepfix-20261005-054804`，138,834 条 Unmapped）：**

```
 38,412  0x00000021DA5E9xxx   ← 宿主地址，在客机竞技场之外
 27,215  0x00000021DA5EAxxx   ← 同上
  5,463  0x0000000000000xxx   ← NULL 解引用
  1,024  0x000000013003Fxxx
  1,024  0x0000000130025xxx
  1,024  0x000000013004Fxxx   ← 每个客机页都恰好 1,024
  ...共 72 个不同的页，平均每页 1,928 行
```

**每个客机页恰好 1,024 行（= 256 × 4）。** 客机碰每个页**一次**，
Eden 的故障处理程序把这一次故障放大成 1,024 行诊断读。

⇒ **「每页 1,024 次 fault」「严格 +4」「228 dwords·秒⁻¹ 的无界扫描」
全是 Eden 故障报告的放大产物。客机并没有走 61,443 个 dword。**

**这条更正由客机侧探针独立证实**：`REX_LOAD_U32` 在 233 个客机 TU 里用了
**491,008** 次（`U64` 60,744 / `U8` 35,984 / `U16` 12,238），全部 32 位读只走这一条路
（生成代码里 `*(volatile u32*)` 等裸解引用**全部 0 命中**），而探针在
**72,761 次 Read32** 里触发 **0 次**——因为那些 Read32 根本不是客机执行的。

### 0A.0b 因此，正确且仍然成立的根因陈述（窄得多）

**客机在 270 秒里逐页触碰空洞区（0x30026000 起）约 61–72 个页，每页一次，
每次触碰都落在宿主未提交的内存上。** 这是一个「慢但真实」的故障循环，
不是内存遍历，也不是无界 runaway。

**这个陈述只依赖两件可复算的事实：**
1. Eden 日志里每个客机页恰好 1,024 行（放大倍数固定）
2. 客机侧探针 `hits=0`（客机代码的 `REX_LOAD_U32` 一次都没落在窗口里）

⇒ **不要再引用「61,443」「+4 严格递增」「无界」「228 dwords/秒」。**
⇒ **也不要再引用「0A.1g 记录客机 PC 的探针」那一节的前提**（它基于那些数字）。

### 0A.1 【已作废】下面 0A.1 到 0A.1g 的量化结论建立在上面那条已推翻的读数之上

---

### 0A.0c 下一条线索：`sub_82CBB520` 的周期-3 循环

`sweepfix-20261005-054804` 的 census 尾段（836 条入口序列的最后 60 条）是一个**严格的
周期-3 重复**：

```
sub_82CBB520 / __savegprlr_27 / __restgprlr_27      × 约 16
```

`sub_82CBB520` 只用 gpr 27（`__savegprlr_27`/`__restgprlr_27` 成对），是一个小函数。
**这是客机「等待」期间反复执行的那个循环，是目前离目标最近的线索。**

⚠️ 但**不要**直接断定它就是碰空洞页的代码：探针挂在所有 32 位读的唯一通路上
（`REX_LOAD_U32`，491,008 次使用，裸解引用 0 命中），在 `0x30026000–0x30FFFFFF`
窗口内**触发 0 次**。两者必须对得上才能定案。

### 0A.0d 下一步（唯一确定的路）

**把探针扩到全部四个 `REX_LOAD_*` 宏（U8/U16/U32/U64）并且不设窗口，无条件计数**
——拿到「谁在读客机竞技场」的全量按函数分布。这是唯一能把
「0A.0c 的周期-3 循环」和「0A.0b 的 72 个被触碰页」对上的办法。
成本：重编 233 个 TU 约 16 分钟 + 链接 2 分钟 + 实跑 5 分钟。

**不要**再用「Eden 报 Read32 ⇒ 客机执行 REX_LOAD_U32」当前提——已被探针 0 触发否证。

### 0A.1b 已核实的分配数字（**「36 页」是错的，是 38 页**）

`eden-test\runs\diskfix-20261004-192613\fh1_trace.log` 里 `addr=0x1300` 的 place 事件共 **29 条**，
全部 `rc=0`、全部 `got==want`、连续无空洞：

```
26 × want=0x1000 ( 4 KB) = 106,496
 3 × want=0x4000 (16 KB) =  49,152
                            ────────
合计 0x26000 = 155,648 B = 38 页      预算 0x7b7e000 / 0x3a000000 (6.7%)
```

⇒ 宿主托住的是客机 `0x30000000–0x30025FFF`，**38 页**。
项目里流传的「36 页 / placed∩faulted = 0」是**漏数了三个 16 KB 申请**造成的，
源数据在 `MMAN place` 行的 `want=` 字段里，不要按 `want=0x1000` 过滤。

### 0A.1c 因此：不是宿主分配失败，是客机越界 58 页

| | |
|---|---|
| 宿主托住 | `0x30000000–0x30025FFF`，38 页，连续，`got==want` 29/29，预算 6.7% |
| 客机遍历 | `0x30024000–0x30060000`，61 页 |
| 重叠 | **2 页**（`0x30024000`、`0x30025000`） |
| **越界** | **58 页** |

**客机申请 38 页、全部拿到，然后按 0x3C000 字节当作自己的内存走完，越界 58 页。**

⇒ 修复方向在**客机侧**：谁算出了这个长度。
⇒ 宿主侧「分配器有 bug」这条路可以排除，但**那 2 页重叠仍未解释**
（`fh1_trace.log` 没有时间戳，无法判断 place 是否发生在遍历开始之后）。

### 0A.1d 【更正】遍历是**无界 runaway**，不是定长 60 页

我曾用「61,443 次读 / 区间 61,442.25 个字 = 覆盖率 100.0%、零重复」推出
「这是一趟定长的 256 KB 遍历，270 秒走完，恰好被超时切在最后一刻」。**那是错的。**

**「读了 N 个字 ⇒ 覆盖 N 个字的区间」是恒等式**，无论走完了还是在半路。
覆盖率对「还在跑」和「已完成」同样成立，**不携带任何边界信息**。

真实数据（`eden_log.RUN.txt` 末 3 条）：

```
[  31.281337]  Unmapped Read32 @ 0x130024000    ← 起点
[ 300.267852]  Unmapped Read32 @ 0x130060000
[ 300.276474]  Unmapped Read32 @ 0x130060008    ← 被杀时仍在 +4 爬升
```

⇒ **无上界**。唯一的判据是**末条时间戳与地址**，一条命令十秒钟。

### 0A.1e 【更正】遍历者**不在**那 837 条函数入口里

我曾由「837 次入口 vs 61,443 次迭代」推出「进入一次、函数内部循环」。
**这一条也不成立。** 对全部 101 个被采样到的函数做 +4 无界循环签名交集，
**只有 3 个命中，且三个都由编译期常量定界**（`sub_82A7C738` 2 dwords、
`sub_82A7C818` 3 dwords、`sub_82CC6478` 计数器 34/4/33）。

⇒ **函数入口采样不是执行代码的完整记录**，遍历者根本没出现在里面。
⇒ 不要再用「按入口频次收窄」这条路。

**已排除：** `sub_8240A848`(0 次)、`sub_8240A7E8`(3 次)、
`loc_82CBB560`(`addic. r29,r29,-1` 倒计数，主线程在这儿但 `r31` 每采样都在变，
**它没停，只是不在遍历**)、`sub_82A7D730`(是 memcpy，会**写**，而观测是 `Read32`)、
`sub_82470CB0`(直线 VMX 初始化)、`sub_82A7F140`(3×`+4` 但 **0** `REX_LOAD_U32`)。

**形状最接近的候选**（置信度低，仅作线索）：
`sub_828D32B0` (`recomp.199.cpp:15260`, `loc_828D3468`)：
`addi r29,r29,4` → `lwz r11,132(r31)` → `cmplw cr6,r29,r11` → `bne cr6,0x828d3468`
——**唯一出口是「不等于」一个从内存读出的尾指针**。若那个尾指针是垃圾值，它就不终止。
但它每轮 5 次 load + 一次 `bctrl`，会往采样器灌一堆被调者，**与观测不符**。

### 0A.1f 下一步：让 Eden 打宿主回溯（**不需要重建 NRO**）

决定性测量是「谁在摸 `0x30024000`」。两个自带仪器都答不了
（入口采样只记进入，遍历是内部循环；线程转储只记卡住的线程，而遍历者在跑）。

**Eden 自带这个能力**：`cpuopt_ignore_memory_aborts=false` 会为每次未支撑页访问
打印**宿主调用栈**。`eden-test\run-eden-nro.ps1` 的 `-IgnoreMemoryAborts` 默认是
`'true'`，把它设成 `'false'` 即可。**这是运行时配置，不涉及重建。**
脚本见 `eden-test\_scratch\run-with-host-backtrace.ps1`（含 400 MB 日志上限保护）。

⚠️ 用它之前**必须先恢复入口 TU**，否则改完代码无法重跑验证（见 0A.2）。

### 0A.1g 【根因，最强证据】开回溯后暴露：客机在**解引用 NULL 基址的结构**

`run-eden-nro.ps1` 的 `-IgnoreMemoryAborts` 默认是 `'true'`。改成 `'false'`（**运行时开关，
不需要重建 NRO**）后，Eden 会为每次未支撑页访问记录回溯面包屑。脚本：
`eden-test\_scratch\run-with-host-backtrace.ps1`；日志：
`eden-test\runs\walkbt-20261004-221140\eden_log.BT.txt`。

⚠️ **先排掉噪声**：日志里 `0x21FD59Axxx` 的 16,863 条读写**是 Eden 自己的回溯面包屑**，
不是客机行为——**关回溯的运行里这个模式 0 次**（`eden_log.RUN.txt`），
且写入值自引用（`0x21FD59A018 = 0x21FD59A008`，即自身基址 +8）。**不要把它当成客机在写宿主指针。**

排掉后，两轮都存在、且只可能是客机的部分：

```
[ 35.071983] Unmapped Read32 @ 0x130024000     ← 客机逐字读（+4，无界）
[ 35.083868] Unmapped Read32 @ 0x13002400C
      ...
      Unmapped Read64 @ 0x0000000000000008    ← NULL + 8
      Unmapped Read64 @ 0x0000000000000010    ← NULL + 0x10
      Unmapped Read32 @ 0x0000000000000020    ← NULL + 0x20
```

NULL 解引用的偏移分布（60 秒窗口，3,534 次）：

| 次数 | 偏移 | 含义 |
|---|---|---|
| 1,056 | `NULL+0x08` | 三字段结构读，每次迭代一次 |
| 1,056 | `NULL+0x10` | 同一次迭代 |
| 1,082 | `NULL+0x20` | 同一次迭代 |
| 63 | `NULL+0x40/0x48/0x50/0x58` | 另一组 7 字段结构 |
| 28 | `NULL+0x28/0x30/0x38` | |

300 秒那轮同样的模式是 **50,399 次**（`eden_log.RUN.txt`）。

### 根因陈述

**客机在遍历一个「元素解析为 NULL」的结构，每次迭代在 NULL 基址上解引用
`+0x08 / +0x10 / +0x20` 三个字段；因为没有任何有效终止条件，这个循环永不结束。**

⇒ 修复方向：**在 233 个客机 TU 里搜「遍历 + 在一个基址上连续读 `+8 / +0x10 / +0x20`
三个字段」的循环。** 这组偏移三元组比「+4 步长」 discriminative 得多——
后者有 77 个候选，前者应当少得多。
⚠️ 注意本项目的反汇编注释里**偏移是十进制**（`+ 64` / `+ 72` / `+ 80`），不是 `0x40` 形式；
按十六进制搜会得到假的 0 命中。

### 0A.1 已排除的线索（不要再走一遍）

**`flink=0x52455800` 不是宿主指针泄漏。** 我一度认为那是魔数 `"REX\0"` 出现在客机链式结构的
前向指针位，于是客机顺着它走到了宿主地址。**这个推论是错的**，已证伪：

- `xobject.h:35` — `kXObjSignature = make_fourcc('R','E','X','\0')` = `0x52455800`
- `xobject.h:65` — `wait_list_flink` 在 `X_DISPATCH_HEADER` 的偏移 `0x8`（结构共 0x10 字节）
- `xobject.cpp:665` — 源码原话：*"We identify this by setting wait_list_flink to a magic value.
  When set, wait_list_blink will hold a handle to our object."*
- `xobject.h:223` — `StashHandle()` 故意写入该签名；`xobject.cpp:681` 用它判定 `branch=reuse`

⇒ 4,000 行里 3,768 行出现该值是**成功条件**，不是损坏。另外 231 行读 0 = 尚未打标的
`branch=enter`。`blink=0xf80003xx` 是句柄表**索引**（`kHandleBase = 0xF8000000`），也不是宿主地址。

**客机根本不读这个字段**：296 个重编译 TU 里 `kXObjSignature` / `0x52455800` /
`wait_list_flink` / `flink` / `StashHandle` 全部 **0 命中**（阳性对照 `DEFINE_REX_FUNC` = 86,234）。

**也没有宿主指针被写进客机结构**：`reinterpret_cast<uint32_t>` 在 1,420 个宿主源文件里 **0 命中**；
宿主→客机的写入只有客机地址（`xobject.cpp:553`）和句柄。

### 0A.2 仍然未知的部分

**0A 节的 63 页扫描，成因未确定。** 上面排除的线索都没有解释它。
下一个方向应当是**找出客机为什么认为 `0x30024000–0x30060000` 是自己的内存**：
谁计算了那个基址，谁决定了那个长度。宿主侧已排除（只放了 36 页、且从未声称放了 68 页），
所以嫌疑落在客机侧：某个长度/计数被算错，或某个基址来自一个本不该来自宿主的值。

### 0A.3 一个已记录但未证实的冲突风险

Xbox 360 上 `wait_list_flink` / `blink` 本来是**真正的**调度器等待链表字，客机的 `KeWait`
路径在对象真正阻塞时拥有它们。若任何客机对象进入真实等待状态，宿主的 `StashHandle`
（`xobject.cpp:754`）会**覆盖客机的链表状态**。
本轮运行**没有**发现这种情况的证据；`xobject.cpp:757-764` 的注释说「按地址创建」正是针对这个
情形的诊断手段。**未证实，不要当结论。**

---

## 0A. 【根因】客机在逐字扫描一段「已登记但未提交」的 63 页内存

**这是 2026-10-04 深夜第一个真正定位到根因的发现，优先级高于本文档其余全部内容。**

### 证据（`eden-test\runs\diskfix-20261004-192613`，磁盘有 74 GB 时的干净一轮 300 秒运行）

Eden 日志 127,657 行里 **111,934 行是未映射访问（88%）**。按地址分布：

| 区域 | 次数 | 折算客机地址（减 `membase=0x100000000`） |
|---|---|---|
| `0x0` 附近（+0x40…+0x58） | **50,399** | 空指针 + 小偏移 |
| `0x130020000`–`0x13005FFFF` | **61,443** | **`0x30020000`–`0x3005FFFF`** |
| `0x130060000` | 3 | `0x30060000`（刚好到头） |

**决定性的那一条**：扫描区 61,443 次读取 / 区间内 4 字节字总数 61,442.25 = **覆盖率 100.0%**，
63 个不同页、**零重复**。客机把 `0x30024000` → `0x30060000` 的每一个 4 字节字**恰好各读了一遍**。

同轮 `fh1_guest_gap.log` 的判词：

```
GAP-PAGETABLE lo=30026000 hi=3006A000 pages=68
GAP-PAGETABLE TOTALS in_heap=68 committed=0 readable=0 not_in_heap=0
SELFCHECK POSITIVE: gap_hits=14 vs control 2 (7.0x) with expected-by-chance ~3
```

### 结论链

1. 宿主把 `0x30026000–0x3006A000` 这 68 页**登记进了堆**（`in_heap=68`），
   **但从未提交/清零**（`committed=0 readable=0`）。
2. 客机结构里**确实有指针指向这段**（机会归一化后是对照窗口的 7 倍）。
3. 于是客机把它**线性走完** —— 这就是「慢」和「看似停住」的全部原因。
   每一次读都是一次 fault，300 秒打出 111,934 行日志。
4. **客机没有停。** t=300 s 时它仍在 `0x13005FF94` 处按 +4 往前走。

### 为什么这条是根因，以及它推翻了什么

`0x30024000` 落在宿主已授予的 `0x30000000–0x30025FFF` 之内，
`0x30026000` 正是第一个未支撑页 —— **扫描从空洞前 2 页开始，走到空洞末尾为止。**
边界严丝合缝，不是巧合。

⇒ 之前「客机停住」的全部结论都要重读：那不是停，是在爬一段没有实体的内存。

### 下一步（唯一明确动作）

**把 `0x30026000–0x3006A000` 这 68 页真正提交并清零**，然后重跑，看客机是否越过这段。

⚠️ **第 4 节的「实验 B：`MEM_RESERVE` 置 commit 位」曾经做过并按判据回滚了，但那个判据问的是
「客机是不是卡在 release walk 里」，而 walk 探针被证明从未进入**（每一份报告都是
`WALK calls=0 … LOOP NEVER ENTERED`）。**所以那次回滚是在错误的问题下做出的，
实验本身应该针对本节的目标重做。**

---

## 0. 深夜订正（写于本文档之后，**优先级高于第 1 节和第 1b/1c/1d 节**）

**这一节是硬撤回。下一位接手者请先读这里，再读第 1 节。**

### 0.1 最重要的发现：我们的仪器只覆盖了 300 秒里的约 16 秒

`eden-test\runs\bootgate-20261004-170633`（启动 17:06:34，进程活到 17:11:34 ≈ 300 s）：

| 证据 | 读数 |
|---|---|
| `fh1_trace.log` 里的心跳标记 | **只有 `alive 1 s` … `alive 16 s`**，之后再无 |
| `fh1_call_census.log` 最后写入 | 17:07:14（**只含 15 份 PC-SAMPLE 报告**） |
| `fh1_imports.log` 最后写入 | 17:07:15（比 census 晚 1 秒） |
| `fh1_guest_gap.log` 最后一行 | `POINTERS-TOTALS pass=14` |
| **同一个 `fh1_trace.log`** | 客机一直写到 **17:10:44**，即 t≈250 s |

**⇒ 心跳在第 16 次之后彻底停了，而客机又跑了约 260 秒。**
`alive` 打了 16 次而 census 只有 15 份报告，说明第 16 次是在**写完 import ring 之后、到达 `fh1_pc_report()` 之前**卡住的。

**后果：本项目此前所有「客机停住 / 300 秒只做了 N 件事」的判断，都建立在一个约 16 秒的窗口上，
覆盖了整轮运行的约 5%。** 那 260 秒里客机做了什么，现有日志一个字都没有。
`g_pc_entries` 在这 260 秒里必然还在增长（客机确实在执行），但 1024 槽的环会回绕，早期样本会被覆盖，
而**回绕这件事本身在日志里没有任何标记**。

### 0.2 第 1 节的「917 次入口 / 客机停住」已撤回

- `917` 属于**另一次运行** `final-20261004-153023`（其 `entries=917`）。本次运行的终值是 **`entries=906`**。
- 即便取 906，它也只覆盖 0.1 节所述的约 16 秒，**不能代表 300 秒**。
- 「Eden 跑满 300.36 s ⇒ 客机停住」是**无效推论**：进程活着不等于客机在推进，而我们的计数器在 16 秒后就哑了。
- 同一份日志里 `all_indirect` 从 7 涨到 11 —— 一个完全不推进的客机不会让间接派发计数继续增长。
- `WALK calls=0 … LOOP NEVER ENTERED` 在**每一份**报告里都是这样，包括第一份 ⇒ 「卡在 release walk 里」被直接否掉。

### 0.3 第 1b/1c/1d 节的执行链**从根部作废**：起点函数从未被执行

`sub_8240A848` **不是**这条链的起点——它**在整轮可观测的 906 次 forwarder 入口里出现 0 次**。

三条互相独立的证据：

1. **它确实被插桩了**（所以 0 次是可观测的零，不是"看不见"）：
   - `pinyon_shift_recomp.223.cpp:151` — `DEFINE_REX_FUNC(sub_8240A848) {`，这是 `fh1_pc_sample` 的挂钩点
   - `pinyon_shift_init.cpp:4189` — `{ 0x8240A848, sub_8240A848 }`，间接派发表指向 **weak forwarder**，不是 `__imp__`
   - `pinyon_shift_register.cpp:4167` — `registrar->SetFunction(0x8240A848, sub_8240A848)`
   - 插桩总体：`default` 目录下 **76,265** 个 `sub_*` forwarder；全树 296 个重编译 TU
2. **全树没有任何调用点**：`0x8240A848` 在 39,651 个源文件里只出现 3 次，全是上面那 3 处登记，
   唯一一处"引用"是它自己 body 里的 `case 0x8240A848: break;`。没有 `blr` 目标、没有函数指针表条目。
3. **运行期 0 次采样**。

⇒ 之前那条链是从**静态调用图**推出来的，而静态调用图在这里无效（76,502 个重编译函数里有 36,941 个
没有入边）。**「sub_8240A848 被调用了」从来就是没有证据的假设。**

### 0.4 第 1b 节里几个数字本身也是错的

| 文档原写 | 实测（906 条环，`@()` 计数） |
|---|---|
| `sub_82CC6478` ×35 | **×1**（i=211） |
| `sub_82CC6250` ×35 | ×35 ✓（i=213…706） |
| `sub_82CBB4D0` ×210 | ×210 ✓ |
| `sub_824683B0` ×213 | ×213 ✓ |
| 「0 次虚表间接派发」 | 本次 `all_indirect` = 7 → **11** |

`li 34` → 35、`li 5` → 6 这些**汇编事实仍然成立**，35/6/210/213 的**算术闭合也仍然成立**。
作废的是「这条链被执行过」和「它是客机的实际路径」。

### 0.5 环里的相邻 ≠ 调用关系（这条会让人得出错误因果）

`g_pc_written` 是**所有线程共用**的一个全局原子自增，采样记录里**没有线程号**
（`fn=`/`base=`，且 906 条的 `base` 全是 `00000000`）。**所以环的顺序是多线程交错序，
相邻关系不携带 caller/callee 信息。**

反例就在这份数据里：i=232–720 是一段 489 条的 **`sub_82CBB4D0` / `sub_824683B0` 完美交替**，
488/488 相邻对都不同，且**一段 `__savegprlr` 标记都没有**。互相递归必然要保存非易失寄存器，
所以**"`__savegprlr` 缺失 ⇒ 该函数是叶子函数"这个推论是错的**，不能用来判断调用深度或"栈是否展开"。

### 0.6 第 7 节「下一步」的第一条已经作废

原文是「读 `sub_8240A848` 整个函数」。**不用读了 —— 它根本没跑。**
真正的下一步是先修仪器，拿到真正覆盖 300 秒的数据，再重判客机是否停滞。

---

## 1. 一句话现状

> ⚠️ **本节已被第 0 节撤回，不要直接引用。** 保留原文仅为记录当时的判断。
> 正确表述见 0.1 / 0.2：**仪器在约 16 秒后失效，客机此后又运行了约 260 秒且仍在执行，
> 现有日志无法判断客机是否停滞。**

客机启动后**跑完一个有界的初始化嵌套，然后就停了**。300 秒里共 917 次函数入口、12 次间接派发、5–6 个心跳；Eden 跑满 300.36 s ⇒ **客机停住，不是宿主慢**。

6 个线程在等 `0x833165A0` 上的事件；该事件整轮 **0 次**被 set，
`guest-import` 调 `KeSetEvent` **0 次**（1.3 万次全是宿主内部临界区唤醒）。
**不是「事件没人 set」，是「客机根本还没走到会 set 事件的那个阶段」。**

## 1b. 已证实的执行链（**每个数字都有汇编依据，取代本文件第 3 节里那些被推翻的假说**）

> ⚠️ **本节的链已从根部作废，见第 0.3 节。** 起点 `sub_8240A848` 在可观测的 906 次入口里出现 0 次，
> 全树无调用点——**这条链从未被执行过**。保留原文仅为记录；第 0.4 节还纠正了其中几个计数。
> 仍然成立的是**汇编事实与算术闭合**（`li 34`→35、`li 5`→6、35×6=210、+3=213），
> 不成立的是「客机实际走了这条链」以及「它之后就没有继续」。

函数入口采样器（`PC-SAMPLE`，编译期字符串化的函数名，不做任何地址解析）给出：

```
917 次入口，101 个不同函数
  35  sub_82CC6250
  35  sub_824090B0
  35  sub_82CC6478
  33  sub_82CC6250 之外的次级项 …
  213 sub_824683B0
  210 sub_82CBB4D0
  12  次间接派发
```

对应的代码（全部逐行读过）：

```asm
sub_82CC6478:                     ; 外层
    li   r31,34
loc_82CC6490:  mr r3,r30 ; bl sub_82CC6250     ⇒ 恰好 35 次

sub_82CC6250(r3=base):            ; 中层
    bl   sub_824090B0(r3)         ; 分配一块
    stw  r3,0(r31)
    addi r30,r31,4
    li   r31,5
loc_82CC6278:  mr r3,r30 ; bl sub_82CBB4D0(r3)   ⇒ 恰好 6 次
loc_82CC6280:  addic. r31,r31,-1 ; addi r30,r30,40 ; bge loc_82CC6278
                                                              ; 步进 40 字节

sub_82CBB4D0(r3=obj):             ; 构造
    mr   r31,r3 ; li r4,256
    bl   sub_824683B0            ; = RtlInitializeCriticalSectionAndSpinCount(this, 256)
    li   r10,0 ; lis r11,0 ; ori r11,r11,65535
    stw  r10,36(r31) ; stw r11,28(r31) ; stw r11,32(r31)
                                 ; 0xFFFF = 「无限超时」哨兵

sub_824683B0:                     ; 纯 thunk，42 行
    mr r31,r3 ; bl 0x831ecf1c ; blr
```

**计数闭合：`li 34` → 35；35 × (`li 5` → 6) = 210；210 + 循环前首次 3 次 = 213。四个数字互相独立对���。**

**⇒ 这不是死循环**（`li 34` / `li 5` 给出确定上界），**是有界的初始化跑完了，然后客机没有继续**：
分配并构造 35 组 × 6 个「带临界区 + 0xFFFF 超时哨兵」的对象，**0 次虚表间接派发**。

**下一个动作（唯一）**：读 `sub_82CC6478` 的调用点，看它构造完之后**应该**做什么 —— 那一步没发生，就是全部答案。

### 1c. 链条已经走到头（**终点，不���推测**）

```asm
sub_8240A7E8:                      ; 最外层，整轮只跑一次
    ...
    if (!cr0.eq) goto loc_8240A82C ; 门控：条件不满足就整段跳过构造
    ori  r11,r11,1                 ; 置「已初始化」标志
    mr   r3,r31
    stw  r11,-4092(r10)            ; 写到 r10-0xFFC
    bl   sub_82CC6478              ; → 35 × 6 构造
loc_8240A820:                      ; 构造返回后
    lis  r11,-31969
    addi r3,r11,-21408
    bl   0x82a7e6b0               ; ★ 只剩这一次调用
loc_8240A82C:                      ; 跳过构造的分支也落到这
    mr   r3,r31
    addi r1,r1,96
    lwz  r12,-8(r1)
    blr                           ; ★ 返回 —— 客机到此停止
```

**`lis r11,-31969` 在 `sub_82C074E8`（句柄表一次性守卫）里也出现过，同一个常量、同一个全局。**
客机最后一个动作与句柄表初始化路径共用一个全局。

### 结论（代码级，无推测）

```
sub_8240A7E8
    门控判断 → 置标志
  └─ sub_82CC6478   × 35    (li 34 → 35)
       └─ sub_82CC6250 × 35
            ├─ sub_824090B0     分配
            └─ sub_82CBB4D0 ×210   (li 5 → 6)
                 └─ sub_824683B0 ×213   CS 初始化 + 0xFFFF 哨兵
    bl sub_82A7E6B0
    blr
```

**客机跑完一个有界的初始化嵌套 + 一次收尾调用，然后从一个函数 `blr` 返回出去 ——
300 秒里再没有执行任何代码。**

不是死循环（`li 34` / `li 5` 给出确定上界），不是空转，不是等待，不是越界。
**是客机自己走完了启动路径，而它的调用者没有让它继续。**

**⇒ 下一步只查一件事：`sub_8240A7E8` 的调用方**（不是它内部），
看谁调用了这个初始化函数、它返回后为什么没有继续。

### 1d. `sub_8240A848` 的真实结构（**更正 1c 里「8 位计数器循环」的错误说法**）

`sub_8240A848` **零直接调用方** —— 只能经**间接派发**进入。而整轮实测只有 **12 次间接派发**。
⇒ **客机 300 秒的全部生命里只做了 12 次虚调用。**（原机启动阶段应是成千上万次。）

它本身是**直线代码，三个出口，一条回边都没有**：

```asm
sub_8240A848(r3, r4):
    mr   r30,r4
    cmplwi cr6,r4,0
    beq   → return                                   ; 出口 1
    lis  r31,-31926              ; = 0x83310000
    lwz  r11,-604(r31)           ; = *(0x8330FDA4)
    cmplw r11,512 ; bge → return                      ; 出口 2（与 job 队列同一数据区）
    bl   sub_824090B0
    lis  r11,-31928 ; addi r11,r11,31096   ; 表基址 0x83327978
    addi r9,r11,8                              ; 索引字段 = 表项 + 8
    lhzx r31,r8,r9                             ; 16 位表项读，r8 是调用方传入的索引
    cmplwi r31,0 ; beq → li r11,0
    li   r11,1
    beq   → return                                 ; 出口 3：门控值 r11==0 ⇒ 整个初始化被跳过
    bl   sub_8240A7E8                             ; 35×6 构造
    cmpwi r31,16 ; blt … ; addi r11,r31,-1 ; addi r11,r11,3
    mr   r4,r30 ; bl sub_82449608
    blr
```

**⇒ 「为什么停」收敛成三选一，而且三个出口都可判定：**
1. `r4 == 0`
2. `*(0x8330FDA4) >= 512`（**看着像资源/槽位上限，且与 job 队列 `0x83316590` 同一数据区**）
3. `lhzx` 查到的 16 位值为 0 ⇒ **初始化整个被跳过**

**⇒ 下一步只查两件事**（都不需要重建）：
- `*(0x8330FDA4)` 现在的值 —— 决定出口 2 是否触发
- 表 `0x83327978` 的哪一项是 0 —— 决定出口 3 是否触发

**注意**：不要把 `r11` 当计数器，也不要把 `li r11,0` 当作循环起点 ——
它是一个**门控值**（1 或 0），由 `lhzx` 的结果决定。





---

## 2. 确证的事实

### 2.1 宿主分配器完全正确

十个 `NtAllocateVirtualMemory` 调用点（`li r6,4` = `MEM_RESERVE`），
例：`pinyon_shift_recomp.87.cpp:18487` / `.65.cpp:18739` / `.135.cpp:20424`。

| 项 | 实测 |
|---|---|
| 请求 | 38 页，一次一页，`asked_low=0x30000000` |
| 授予 | **40/40 全部 `rc=0`**，`base`、`size`、`asked_size` **逐条正确**（`size == pages*0x1000` 且 `asked_size == size`）|
| 授予最高 | 客机虚拟 `0x30025000`，覆盖到 `0x30025FFF` |
| 客机首次 fault | `0x30026000` —— **正好越过一页** |
| arena 预算 | 928 MiB 用了 129 MB（14%）|
| 页几何 | system page `0x1000` = allocation granularity `0x1000` = 客机页 |

**⇒ 出参往返（`AR grant` 那行日志）无垃圾；页表搜索逻辑无过错。**

### 2.2 空洞

宿主页表（`QueryRegionInfo`）：客机虚拟 `0x30026000`–`0x3006A000` 共 **68 页
`committed=0 readable=0`**。Eden 报 121,214 次 unmapped，主体是 **+4 步长、每 4 KiB 正好 1024 次**的顺序扫。

### 2.3 `SyncHostPageAccess` 在这个堆上从不执行

`xmemory.cpp:950`：

```cpp
if (page_size_ >= host_page_size_) { return true; }   // 4096 >= 4096 ⇒ 直接返回
```

**v00000000 堆恒满足，所以这个函数一个字节都不改。**
后面那段 `if (!(state & kMemoryAllocationCommit)) continue;` 也永远不会为未提交的页做事。

### 2.4 句柄表（**布局与我先前的说法不同，见下方更正**）

- 表基址 `0x83442B48`，一次性守卫是 `sub_82C074E8`（`recomp.134.cpp:24232`），
  标志字在 `0x83442E08` = 基址 + `0x2C0` = **704**
- 初始化器 `sub_82C06A58`（`recomp.184.cpp:23837`）**确实会分配**（经
  `sub_8261E660` → `sub_8261BE08` → `sub_824BFE10` → `sub_82DDD518`），
  并向**槽 0** 写入一个真实缓冲区指针
- 槽位是 **16 × 16 字节**（`rlwinm r10,r29,24,24,27` = `(key & 0xF) << 4`），
  不是我先前说的 16 个 u32
- 查表 `sub_824E6E48`：锁 = `base + 256 + ((key>>12)&0xF)*28`，
  目录 = `base + ((key&0xF)<<4)`，槽偏移 = `(key & 0xFFF) * 12`，返回 `*(u32*)(dir + 槽 + 8)`

### 2.5 **更正**：`sub_824E6EA0` 不是客机在转的那个循环

我曾断言"两个指针逐字节同步扫描、全零内存永不相等 ⇒ 无限循环"。**这是错的，而且错在两处**：

1. 循环里有 `// cmpwi r11,0` / `// beq 0x824e6f00` **在 `subf` 之前** ——
   零字节在第一次迭代就跳出，**它会立即终止**，不是永不终止。
2. 它用 `lbz`（Read8）、步进 `+1`。而运行日志里的 fault 是
   **`Read32`、严格单调 `+4`、64,397 个不同地址、零交错**。
   **fault 类别和步进都对不上，是另一段代码。**

⇒ **那个 `+4` 的 `Read32` 遍历者至今未被定位。** 这是当前最关键的未解问题。

### 2.5b 它的几何特征（纯算术，不需要新仪器）

从运行日志可**直接算出**这个遍历的形状：

```
64,397 次 fault × 4 字节 = 257,588 B ≈ 252 KiB
空洞 `0x30026000`–`0x3006A000` = 272 KiB（68 页）
授予范围 `0x30000000`–`0x30025FFF` = 152 KiB（38 页）
```

- **严格单调 `+4`、地址两两不同、零交错** ⇒ 一次**线性**扫描 32 位数组，
  不是循环回跳（回跳会重复地址），也不是 `memcmp` 之类的双指针（那会交错）
- 起点 `0x30026000` = **授予范围的第一页之后**（授予到 `0x30025FFF`）
- 终点 `0x3006A000` ≈ 空洞末尾
- 步长 1024 fault/页 = **整页逐 dword 读满**

**⇒ 这个遍历读的正是「从授予范围的第一页之后、一直到空洞末尾」这一整段。**

**⇒ 由此得到一个可判定的具体假说：客机手里那个数组的 base 比宿主授予的高了正好一页。**
一整页的 base 偏差，正是"原机系统页粒度与本移植不同 ⇒ 取整结果差一页"的形状
（`xmemory.cpp:201` 的注释已经警告过 4 KiB 客机页 / 宿主粒度的取整问题）。

**证伪它只需要一个数**：客机传给 `NtAllocateVirtualMemory` 的 `BaseAddress` 出参值，
与宿主返回的 `out_address` 逐条对账。`AR grant base=…` 那行日志已经在打印后者，
前者需要再打一行。**这是下一步最小、最便宜、且能一刀分开的测量。**

### 2.5c **最重要的一条：`place` 日志与页表、与 Eden 三方矛盾**

2026-10-04 晚，直接从 `runs/walk-20261004-134843/eden_log.RUN.txt` 统计
（Eden 地址 `0x0000000130XXXXXX` → 客机虚拟 `0x3XXXXXXX`，去掉 `0x130` 前缀）：

```
Read32 fault 总数                     : 64,397
客机虚拟地址范围                      : 0x30024000 .. 0x30062E30
其中落在宿主 place 过的范围内          : 2,048   （0x30024000..0x30025FFF）
高于该范围                            : 62,349
```

**⇒ 有 2,048 次 fault 落在宿主明确 `place` 过、`rc=0`、`want=got`、budget 已递增的页上，
而 Eden 说那些页没有 present。**

三方读数对照：

| 观测者 | 对 `0x30024000`–`0x30025FFF` 的读数 |
|---|---|
| `mman_switch` 的 `MMAN place` 日志 | **已授予**（`rc=0 want=got`）|
| 宿主页表 `QueryRegionInfo` | `committed=0 readable=0` |
| Eden（CPU 层） | **Unmapped** |

**⇒ `place` 日志是唯一与另外两方矛盾的那个，而我整晚都把它当成权威。**
它记账了，但页没有真正 present。

**⇒ 这条同时推翻我"客机越界正好一页"的说法：那 2,048 次 fault 根本就在授予范围之内。**

**下一个动作（不需要新探针，只需要一次读回）**：
在 `place_guest_range` 返回之后立刻做一次 `QueryRegionInfo` + 一次
`TranslateVirtual` 实读并打印。**当这三方一致的那一刻，缺陷就锁死在 `place_guest_range`
这���个函数里。** 这也是唯一一条不需要改任何客机代码就能验证的路径。



---

## 2.6 一个会影响整晚结论的工具陷阱

**`grep` / `glob` 工具对 `pinyon_shift_recomp.*.cpp` 静默返回 0 匹配。**
原因是这些文件同时被 gitignore 和隐藏目录规则排除；`include_ignored=true` 也不解决。

- verifier 用 grep 查一个**它刚读过**的函数，得到 "No matches found"，
  改用 `Select-String -LiteralPath` 立刻找到。
- **⇒ 任何基于「grep 没找到 ⇒ 不存在」的结论都是空的**，必须用
  `Select-String -LiteralPath` 或 `grep -r`（GNU 语义）复核。
- 我自己踩过同一个坑（`DEFINE_REX_FUNC(sub_82C074E8)` 最初 grep 返回空，
  换 `Select-String` 才有），但没有把它推广成一条纪律。**现在补上。**


---

## 3. 已撤回的结论（**不要当线索用**）

今晚 22 次，其中 17 次是我的仪器或脚本出错。

| # | 我说过 | 被什么推翻 |
|---|---|---|
| 1 | `sub_824E6E48` 是扫表函数 | 它是**锁**；O(1) 是对的，但主线程围着它调了 13,684 次 |
| 2 | 4,920 个 "PTR-HIT 指针" | 纯随机期望 10,340，实测**低于**基线 ⇒ 全是巧合 |
| 3 | `nm` 验证"宏关闭时零符号" | `nm` 不在裸 `docker run` 的 PATH 上，**那次验证从未执行** |
| 4 | `find-setter-of-event.py` 报 0 个函数 | `der` 从未播种，**结构上不可能返回命中**，那是个常量 |
| 5 | "`KeSetEvent` 调了 3 次" | `TraceOnce` 是每 (线程×地址) **首次触碰**的去重计数 |
| 6 | 整轮 0 次 `KeSetEvent` | 跨轮不稳定（0 → 13,771）；**稳定的是分类**：`guest-import` 恒 0 |
| 7 | gap 判定 `NULL`（n=6, 1.50×） | n=14 时变 `POSITIVE`（7.00×）⇒ 第一轮是噪声 |
| 8 | 宿主只备了 2.5 个桶 | **零个**桶；且表空间本来就完整 |
| 9 | `sub_8261E660` 填目录 | 它是通用 12 字节数组插入，区间 `[0,0)` 空 ⇒ no-op |
| 10 | 「客机零次间接派发」 | **探针故障**（客机对象树从未重建），真值 7 |
| 11 | 「重建脚本跑过了」 | 编了 0 个 TU（`GEN=/work/gen` 是空树）|
| 12 | 「重建跑过了」第二次 | `INC="..."` 里放了 `#` 注释 ⇒ `unbound variable` |
| 13 | 「重建跑过了」第三次 | `OBJ` 未 export ⇒ 234 个对象写到容器根目录 `/` |
| 14 | 「三函数死循环」 | host 指针查 guest 表，90% 地址塌到错名字 |
| 15 | 「NULL 结构体 +0x40」 | 那些 0x50–0x5C 访问全是 `r1` 相对（栈）|
| 16 | 「`rlwinm` codegen 有 bug」 | 测试套件 `tests/ppp/asm/instr_rlwinm.s` 证明 emitter 正确；**我的一次性 C 测试程序**与手算、测试套件三方矛盾 |
| 17 | 「跳过校验是缺陷」 | 那是客机自己忠实于原版的逻辑 |
| 18 | 「宿主停止授予」 | 38 请求 / **38 授予**；我把 place **行数**当成了页数 |
| 19 | 「`page_size_ >= system_page_size_` 是元凶」 | 页几何 4 KiB/4 KiB 相等，不触发 |
| 20 | 「预算耗尽」 | 只用了 14% |
| 21 | 「三函数循环」的名字 | 解析器用了错地址空间 |
| 22 | MEM_RESERVE 置 commit 位能修 | 实验没通过判据（见 §4）|
| 23 | `sub_82F12558` 的 16 字节元素遍历是客机在转的循环 | 探针实测 `WALK calls=0  LOOP NEVER ENTERED` |
| 24 | 「句柄表目录全 0 ⇒ 查表返回垃圾 ⇒ 逐字节扫描永不终止」 | **verifier 推翻 6/9 步**：① `sub_82C06A58` **确实分配**（经 `sub_8261E660`→`sub_8261BE08`→`sub_824BFE10`→`sub_82DDD518`）并写槽 0；② 槽位是 **16×16 字节**不是 16 个 u32；③ `sub_8261E660` 不是 no-op，它给槽 0 写了 limit=12；④ `sub_824E6EA0` 里有 `cmpwi r11,0 / beq` **在 `subf` 之前**，零字节**立即跳出**；⑤ 它用 `lbz`/+1，而日志是 `Read32`/+4，**fault 类别和步进都对不上** |

**未解释**：`pinyon_shift_recomp.169.cpp:42188` 的
`// rlwinm r11,r29,0,17,18` 生成 `& 0x6000`（按注释应为 `0x60000`）。
测试套件与另一处 `& 0x7FFFFFFF` 都证明 emitter 正确，**真因未确立**。

---

## 4. 两个代码实验，**都已回滚**

### 实验 A：JOB-QUEUE / 句柄表 / 空洞探针
**全部保留**（诊断仪器，无行为改动）。

### 实验 B：`MEM_RESERVE` 置 commit 位
`xmemory.cpp` 记录页状态时，对 Switch 构建的 reserve 追加 `kMemoryAllocationCommit`。
验收标准**动手前写死**：心跳 ↑、函数入口 ↑、队列 `0x83316590` 不再全零。

| 指标 | 改前 | 改后 |
|---|---:|---:|
| 心跳 | 5 | **5** |
| 函数入口 | 815 | **827**（噪声）|
| 队列 | 全零 | **全零** |

**三条都没达到 ⇒ 已回滚。** 副产物观测（Eden 首次出现 `Service.VI SetOverlayZIndex` /
`Service.SET GetVibrationMasterVolume`，最后 fault 从 t=300.36 s 提前到 158.79 s）
已写进代码注释，**标注为观测而非结论**。

**事后才看清**：这个实验**从设计上就无效** —— §2.3，`SyncHostPageAccess` 在这个堆上
被短路从不执行，**我改的那个 commit 位没有任何代码会读**。
这和今晚 17 次仪器故障是同一类错误的第三种形态：**改在了能被观测到的那一层，
而真正起作用的是另一层。**

---

## 5. 构建链修复（**这部分是永久收益**）

### 5.1 客机对象树四个连环坑

`link-trace.sh:123` 只把 `obj-aarch64/*.o` 用 `ar` 打包，**从不重编客机**。
所以 `pinyon_shift_pch.h` 里的任何插桩都不会进二进制。已修：

| 坑 | 修法 |
|---|---|
| 对象树 6 天没重建 | 显式跑 `build-all-aarch64.sh` |
| `GEN=/work/gen`（空树，0 个 .cpp）| 指向 `/work/.local/pinyon-shift/.local/generated` |
| `INC="..."` 里放 `#` 注释 | 注释移到字符串外（双引号里 `#` 不是注释）|
| `OBJ` 未 export 给 `xargs` 子 shell | `export INC OBJ GEN SDK` —— 否则对象写到容器根目录 `/` |

并给客机 `INC` 补上 `-DFH1_CALL_CENSUS=1`（`link-trace.sh` 的 `$INC` 只到 main + 探针）。

### 5.2 自动断言（防止复发）

`build-verify.sh` 新增**按内容**（不是 mtime）的插桩存在性检查：
`N/N` 个客机对象引用两个钩子才通过，**带正控制**（`sub_*` 符号数）防止 `nm` 静默失败
被读成干净的失败。当前每轮构建输出 `OK all 233 guest objects carry both hooks`。

`build-preflight.ps1`：并发构建守卫（三态自测：放行 / 拦截 / 清理后放行）——
`task_stop` **不会**杀掉 `docker run` 容器。

---

## 6. 新增诊断仪器

| 文件 | 作用 |
|---|---|
| `projects/nro-slimming/src/fh1_guest_gap_probe.cpp` | 空洞页表真相 + 等大**对照窗口** + `expected_by_chance` + 三态判定 |
| `fh1_switch_main_extdata.cpp` | 间接调用普查、**函数入口采样环**（`stride=1`, `ring=1024`）、分配出参读回 `AR grant` |
| `xmemory.cpp` | `AR grant` 出参读回（保留）|
| `build-verify.sh` | 链接线完整性 + 陈旧性 + 客机插桩存在性 |
| `build-preflight.ps1` | 并发构建守卫 |
| `selftest-link-line-check.sh` | 链接线检查的四路自检 |
| `analyze-view0-scan.py` / `crosscheck-place-vs-touch.py` / `where-are-the-60.sh` 等 | 离线分析，全部带正负控制 |

**参数必须由实测规模决定**：`PC-SAMPLE` 最初 `stride=512`，而客机总共只有 818 次入口
⇒ 只留下 1 个样本。改成 `stride=1, ring=1024` 才拿到完整列表。

---

## 7. 下一步（按优先级）

1. **定位「38 页 → 39 元素」的那个 +1。** 锚点是 16 字节元素遍历
   `sub_82F12558:loc_82F12728`，边界 `cmplw r27,r30; blt`，
   **`r30` 的来源字段就在那个空洞里，而空洞内容是客机从未写过的垃圾**。
   ⇒ 需要一次新仪器：在该遍历里打点 `r30` / `r27` / 它们的来源指针。**不是推理能替代的。**
2. 补跑 `edn-test/selftest-link-line-check.sh` 之外的检查：给 `nm`-based 检查统一加正控制。
3. `HostPathEntry::Open` 对目录返回空 `file*`（`cache:\` 打开返回 `0xc000000f`）。
4. 线程优先级三段式（guest 0x3B / audio 0x2B / present 0x2C），丢弃 guest `SetPriority`
   与 `creation_flags & 0x60`。
5. 大项：native renderer 路线（NVK 静态链 + `VK_NN_vi_surface` + 自写 PM4 解释器）。
6. speech 14 个桩；出可上机 release NRO。

---

## 8. 环境陷阱清单（每一条都造成过假读数）

- `/work/sdk` 是**空目录陷阱**；真 SDK = `/work/.local/pinyon-shift/.local/rexglue`
- `/work/gen` 是**空树**；真生成树 = `/work/.local/pinyon-shift/.local/generated`
- `aarch64-none-elf-nm` / `-strings` **不在裸 `docker run` 的 PATH**，需先
  `export DEVKITPRO=/opt/devkitpro; export PATH=$DEVKITPRO/devkitA64/bin:$PATH`
- PowerShell 会吃掉 `docker run -c "..."` 里的引号和 `$( )` ⇒ **一律写成 `.sh` 文件再 `bash`**
- 双引号里的 `#` 不是注释
- `export -f` 导出函数**不会**带走未被 `export` 的变量
- `task_stop` **不杀容器**
- **Windows 侧对正在被写的文件给出陈旧大小**（`Get-ChildItem` 报 0 B，容器 `ls -l` 报 37,782 B）
  ⇒ **读活动文件一律从容器侧读**
- `obj-aarch64/` 经 bind mount 整体重写后，宿主目录 mtime 是陈旧的
  ⇒ **判断"重建了没有"必须读内容（`nm` 数符号），不能读 mtime**
- 构建文件名是 `pinyon_shift_recomp.NN.cpp`（不是 `recomp.NN.cpp`），233 个
- 每文件 `pinyon_shift_funcs.NN.h` 只有 `DECLARE_REX_FUNC`，**是调用点不是定义**
- `pinyon_shift_init.cpp` 映射的是**客机**地址；`nm` 链接后的 ELF 映射的是 **host** 地址
  ⇒ **跨地址空间查表前必须先验解析器**，查不到要报 UNRESOLVED，不能回退到「最近的下方条目」
- harness 用 `taskkill` 杀模拟器；Windows `TerminateProcess` **不投递 atexit 也不投递信号**
  ⇒ 仪器只能挂在 1 Hz 心跳上
- 客机内核路径上**不能放宿主 `std::mutex`**
- 双引号字符串里放 `#` 注释会截断赋值
- **`out/fh1-ladder/` 是 `eden-test/run-ladder.ps1` 的输入**（逐个把 `ladNNN.nro`
  喂给 Eden 产出 `eden-test/ladder-summary.tsv`，并被 `eden-test/闪退定位报告.md` 引用）。
  **`run-ladder.ps1` 里写的是绝对路径 `E:\AI\FH1_SWITCH\out\fh1-ladder`，不是 `out/fh1-ladder`**，
  所以按相对形态字面搜索会得到「0 引用」的假结论。同类：`probe-build.sh` / `probe2-build.sh` /
  `crash-triage.sh` 都用 `$OUT` 变量拼路径。**⇒ 判断某个 `out/*` 能否删之前，
  必须按脚本的实际拼接方式复核，不能只搜 `out/<名字>`。**
- `out/fh1-crash-triage/`（已删）的 4 个文件与
  `.local/pinyon-shift/.local/generated/{probe,probe2}/` 中的同名文件**逐字节相同**，
  是已验证的重复副本；保留侧在受保护的 `.local` 树里。
