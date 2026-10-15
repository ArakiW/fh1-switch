# FH1 Switch 移植 — 交接（2026-10-02 晚更新）

> 本次更新推翻了此前两条错误根因，定位并修掉一个真实死锁，
> 并把「客机为什么不推进」这个问题从猜测变成了可回答的形状。

---

## 0. 复现基线（当前唯一可信状态）

**产物** `out/fh1-trace/fh1-switch.nro` = **97,370,168 B**
- 25 个 TU 的 `.err` 全 0 B
- NRO 新于 ELF，`elf2nro.err` 为空
- 三道新鲜度判据全过

**运行**（run dir `eden-test/runs/critsec-20261002-205533`）
- `ROTATION-OK.txt` 存在，`eden_log.RUN.txt` **1 个 session banner**（日志纯净）
- 5,188 行 Eden 日志，ts 0.016 → 728.9

| 指标 | 值 |
|---|---|
| facade 注册 | 19,186 函数 / **0 拒绝** |
| 客机线程 | **7 个，全程 running**（对比修复前 2 个） |
| 客机读到的真实内容 | `media/tracks/colorado/Ribbon_00/Colorado_00.pvs` |
| Eden 侧最后活动 | **~42 s**（之后只有心跳） |
| 触及的桩 | 0 / 67 |

---

## 1. 已修（本轮）

### ① `PosixThread::set_name` 的 `WaitStarted()` 死锁 ★ 真正的 bug

`XThread::Create()` 用 `create_suspended = true` 建宿主线程，紧接着
`set_name(...)`；而 `PosixThread::set_name()` 第一件事就是
`handle_.WaitStarted()`，等 `state_ != kUninitialized`。

Eden 下 `pthread_create` **可以成功但线程永不被调度** ⇒
`ThreadStartRoutine` 从没跑 ⇒ 主线程永久阻塞在 `ExCreateThread` 内部。

实测症状：主线程 `lr=82A7CF38`（= `sub_82A7CEF0` 里 `ExCreateThread`
的返回地址），新线程 `state=---`、`lr=0`，734 个心跳块**完全不变**。

**修法**：Switch 下 `set_name` 改走已有的非阻塞版 `SetLocalName()`。
名字纯诊断性，丢掉远好过锁死标题。

**验证**：线程数 2 → **7**，冻结点从 `82A7CF38` 前移。

- ❌ 已被否掉的邻近假设：「`WaitStarted` 对挂起线程会阻塞」——
  **不成立**。`ThreadStartRoutine` 在同一临界区里就发布
  `state_ = kSuspended` + `suspend_count_ = 1` 再 `notify_all`。
- ❌ `set_affinity_mask` / `set_priority` 也会卡：前者要 ≥6 核
  （Switch 4 核走不到），后者要 `flags & 0x60`。`set_name` 是唯一无条件的。

### ② 临界区互斥改为宿主侧

旧实现在客机自己的 `lock_count` 上做算术：`atomic_cas(-1,0)` 自旋，
失败就 `atomic_inc` 然后在覆盖的 KeEvent 上无限等；`Leave` 则
`atomic_dec` 后 signal。**这在客机没调 `RtlInitializeCriticalSection`
的区段上根本不成立**——实测到 `lock_count=128, owning_thread=0,
recursion_count=0`，任何正常 acquire/release 都产生不出这个值。
Enter 于是走「有等待者」分支，Leave 又因为 `recursion_count <= 0`
在 signal 之前就 `return` ⇒ **该区段永久不可获取**。

新实现：互斥本体在宿主侧按客机地址建表（`std::mutex` +
`condition_variable`），客机字段降级为镜像。两个 Initialize 路径
同时重置宿主状态。dispatch header 仍保留为真正可等待的内核对象。

**验证**：本轮 import 环尾部是密集的
`RtlEnterCriticalSection`/`RtlLeaveCriticalSection`，无死锁。

### ③ XOBJ 探针（新增测量）

`GetNativeObject` 决策点**在同一次调用里**打印 header 前/后，
不依赖任何跨日志相关性。每行两行制：首次按地址，之后每次 `create` 都打
（能抓「客机覆写我们的签名 ⇒ 二次创建」），并有行数上限。

---

## 2. 已被硬证据否掉的结论（**别再走一遍**）

| 曾经的结论 | 为什么错 |
|---|---|
| 「客机在等一个**从未初始化**的内核对象（该地址全 0）」 | `GetNativeObject` 注释明写 XDK 会**内联** `KeInitialize`，它就是按 `type` **惰性建对象**的；`type=0` 是合法的手动复位事件。全零 header 是设计内输入，不是 bug。 |
| 「解析失败就返回失败，让客机走自己错误路径」 | 建立在上一条之上，会把一条正常路径改成失败路径。 |
| 「我们的 `StashHandle` 写不落地（所以转储读到 0）」 | 探针实测 **405/405 全部 `flink=0x52455800`（签名）**，写 100% 落地并读得到。 |
| 「`type=8` 是 TimerNotificationObject」 | **两套 type 编号**：`XObject::Type`（埋点打印）里 2=Event、8=**Semaphore**；`GetNativeObject` 的 switch 用的是 KOBJECTS 客机编号，那里 2=Mutant、8=Timer。 |
| 「`sub_82D0A258` 也操作那个 job 描述符」 | 它的 `lis r10,-32221` 基址是 `0x82230000`，+26032 得 `0x822365B0`，**不是** `0x833165B0`——只是偏移撞了。 |
| 「`host - membase` 能反推客机地址」 | 9 个 view 偏移不同，反推无效。转储用的是 `mem->TranslateVirtual()`，是对的。 |

---

## 3. 客机侧 job 子系统（静态已完整刻画）

静态全局 job 描述符基址 **`0x83316590`**。用
`eden-test/find-addr-materialization.ps1 -Addr 0x83316590` 确认
**全客机只有 3 个函数**构造这个基址（搜完整地址原理上找不到，
PPC 要 `lis`+`lo` 两段）：

| 函数 | 作用 | 关键指令 |
|---|---|---|
| `sub_82A74900` | 初始化 + 起线程 | `stb 1,16(r3)` 写 `type=1`；`stw 0,32(r3)`；`ExCreateThread(..., 0x82A746E8, r3)` |
| `sub_82A75B58` | 薄壳 | `return sub_82A74900(0x83316590, 1)` |
| `sub_82A746F8` | 作业体 | `if ([r3+32]==0) KeWaitForSingleObject(r3+16, 无限)` ← **卡在这** |
| `sub_82A74820` | 提交 | 末尾 `addi r3,r31,16` → `KeSetEvent` |
| `sub_82A73840` | 收尾/中止 | `stw 1,32(r11)` + `KeSetEvent(r11+16)` |

**五个都经 vtable / 函数指针派发，没有直接调用点。**

---

## 4. 剩余死锁的完整画像（仪器修复后，可信）

**可复现基线**：累计 import 冻结在 **74,345**，日志 1 个 session banner，
7 线程终态逐字节相同。连续多轮构建给出完全一致的结果。

7 个等待**全部是无限等**（`timeout_ms = 9223372036854775807`）、
**全部真的阻塞**（有 `WAIT in` 无 `WAIT out`）、
**全部有有效 PPC 上下文**（`ctx=no` 已从 5 降到 **0**）。

| 线程 | 客机 LR | 宿主函数 | 在等什么 |
|---|---|---|---|
| **F8000014（主线程）** | `0x82465EF8` | `sub_82465EC0` | 句柄 `0xF80003C4`（Semaphore）|
| F8000374 | `0x82465EF8` | `sub_82465EC0` | 句柄 `0xF8000370` |
| F80003FC | `0x82465EF8` | `sub_82465EC0` | 句柄 `0xF80003F8` |
| F80003E4 | `0x82465EF8` | `sub_82465EC0` | 句柄 `0xF8000404`（Semaphore）|
| F8000440 | `0x82A74744` | `sub_82A746F8` | KeEvent `0x833165A0`（job 事件，从未被 set）|
| F800043C | `0x82A7A388` | `sub_82A7A280` | KeEvent `0x83296930` |
| （第 7 个）| `0x82A7A8BC` | **`sub_82A7A4B8`** | 句柄 `0xF8000444` |

**主线程卡在加锁上**（LR 正是 `sub_82465EC0` 的返回地址）。

### 环状结构

- **加锁** `sub_82465EC0(handle, …)` — 4 个直接调用方：
  `sub_82A65D38` / `sub_82A6C940` / `sub_82AED388` / `sub_82C204B8`
- **解锁（信号量）** `sub_82474F98` → `__imp__NtReleaseSemaphore` — **8+ 个调用方**，
  句柄来自 `[r11+25120]`、`[r31+44]`、`[r31+36]`、`[r31+256]`、`[r31+300]` 等
- 客机还有 `NtSetEvent` 5 处、`KeReleaseMutant` 37 处、`NtReleaseMutant` 3 处

### ★ 调用栈回溯给出的决定性证据

心跳里新增了客机栈回溯（从 `PPCContext.r1` 逐字扫，只保留落在
code base `0x823E0000` 以上的字）。冻结态的链：

**主线程 F8000014 / F80003E4**（两条完全相同）
```
xstart → sub_82A7C738 → sub_8255AE80 → sub_8255EB08 → sub_823E91C0
       → sub_82465EC0（锁获取，LR=0x82465EF8）
```
**F8000374 / F80003FC**（两条完全相同）
```
sub_82A7D410 → sub_82C07068 → sub_82A7C890 → sub_82C07068 → sub_82C010A0
             → sub_82465EC0（锁获取）
```
**F8000420**
```
sub_8240A938 → sub_82411478 → sub_82449608 → sub_82409268 → sub_82CBCC58
```

**⇒ 4 个卡在锁里的线程，栈上全是 job 子系统（`0x82A7xxxx`）的函数。**
这 4 个锁的**直接调用方是函数指针派发**，静态 grep 一个都找不到 ——
栈回溯是唯一能在运行期拿到它们的办法。

### ★★ 决定性结论：4 个句柄从未被任何人获取过

全程 `WAIT out` 只有 2 条，都是 job 子系统那两个 KeEvent：
```
WAIT out handle=F8000444 result=0
WAIT out handle=F800045C result=0
```

**⇒ `F8000370` / `F80003C4` / `F80003F8` / `F8000404`
（1 Event + 3 Semaphore）从未被任何线程成功获取。**

创建侧探针（`ctx=no` 已归零，证明上下文修复生效）给出创建点：
```
NtCreateEvent:     from lr=0x82a6d90c  type=1  initial=0
NtCreateSemaphore: from lr=0x82a6dd08  count=0 limit=16777215
NtCreateSemaphore: from lr=0x82a6dd08  count=0 limit=2147483647
NtCreateSemaphore: from lr=0x82a6dd08  count=0 limit=2147483647
```

**⇒ 一个函数建 1 个 Event + 3 个 Semaphore（工作池/任务队列的典型形状），
而 `0x82A6xxxx` 正是主线程栈上 `0x82A6FD50` 所在的那一片代码。**

**⇒ 结论：这不是死锁。客机建好了线程池和任务队列，然后停在「等第一份活」，
而第一份活从未被提交。** 没有任何线程退出过（`exiting code=` 0 行），
也没有任何释放导入被调用过 —— 因为从来没有人拿到过那把锁，也就没什么可释放的。

import 环的末尾也一致：内容签名校验 → `IoDismountVolumeByFileHandle` →
`NtCreateFile` → `XamTaskSchedule` + `ExCreateThread`（建池）→
`NtReadFile` + `RtlCompareMemoryUlong`（读文件比对）→ **停**。

**下一个问题因此收窄成一个：客机在「建池」和「提交第一份活」之间
本该做什么，而它没做。** 优先查最后那次 `NtReadFile` 读的是哪个文件、
那次比对是否通过（失败会走错误分支而不会继续派活）。

### 「set 了却还在等」已解释

`0x83296940` 是 **auto-reset 事件**（`type=1`），被等了两次、只 set 了一次。
第一次等待消费掉信号，第二次等下一个 Set。**我们的实现是对的**，
是客机等的次数多于发的次数。

### 已排除的假设

| 假设 | 排除依据 |
|---|---|
| 客机在等一个未初始化的对象 | `GetNativeObject` 本就按 `type` 惰性建对象（XDK 内联 `KeInitialize`）；`type=0` 是合法手动复位事件 |
| 「解析失败就返回失败」 | 建立在上一条之上，会把正常路径改成失败路径 |
| 我们的 `StashHandle` 没落地 | 探针实测 405/405 全部 `flink=0x52455800`（签名）|
| 空桩挡路 | 客机调过的 59 个导入里 **0 个**是 `REX_EXPORT_STUB`（2,403 个桩）|
| 客机在等未初始化的信号量 | `NtCreateSemaphore` 确实在调用（`count=0`，limit `0xFFFFFF`/`0x7FFFFFFF`），`Initialize` 正常 |
| 5 个线程在自旋（`timeout=0` 应立即超时）| 入口埋点打的 `timeout=0` 是假信号；`WAIT in` 显示实际 `timeout_ms=9223372036854775807`（无限）|
| `type=8` 是 TimerNotificationObject | **两套 type 编号**：`XObject::Type` 里 8=**Semaphore**；KOBJECTS 客机编号里 8=Timer |
| 线程拿不到 PPC 上下文 | **已修**：`ThreadState::Get()` 的回退顺序反了（`if (!tls)` 在客机线程上恒为假，thread_local 读回 `0x1`），改成回退优先。`ctx=no` 从 **5 → 0** |
| 两个信号量的等待没进 `XObject::Wait` | **仪器缺陷**：我加的宿主 `std::mutex` 把它们卡住了。去掉后 `WAIT in` 从 **2/4 → 7/7**，还暴露出 3 个之前完全不可见的句柄 |

### 已被推翻的三条「我自己的结论」

| 曾经的结论 | 为什么错 |
|---|---|
| 「结构体全 0 ⇒ 客机在等未初始化对象」 | 旧转储用的是 `mem->TranslateVirtual()`，读法是对的；错的是**把全 0 当成未初始化**。`GetNativeObject` 本就为内联的 `KeInitialize` 设计了惰性创建 |
| 「import 日志 188,898 行 vs 37,782 行说明有进展」 | `fh1_imports.log` 是**环形缓冲**（717 份同样的 257 条 tail）。唯一有效口径是 `IMPORTS total=N` |
| 「`NtCreateSemaphore` 从没被调用（探针 0 行）」 | 探针写成 `if (auto* ctx = current_ppc_context()) { trace }`，context 缺失时**整条 trace 消失**，0 行被读成「没调用」。客机一直在正常创建信号量 |


---

## 5. ★★ 冻结的直接征兆：客机在解引用空指针和野指针

Eden 日志里 1,285 次未映射访问，**时间分布是关键**：

| 时间窗 | 次数 |
|---|---|
| 0–5 s | 24 |
| **5–20 s** | **0（完全干净）** |
| 20–25 s | 271 |
| 25–30 s | 296 |
| 30–35 s | 476 |
| 35–36.6 s | 218 |
| 36.6 s 之后 | 0，**客机也停了** |

按地址分类：

| 地址 | 次数 | 含义 |
|---|---|---|
| `0x0`–`0x58`（步进 8）| ~950 | **在 NULL 指针上遍历结构体字段** |
| `0x10BEB9950` | 84 | arena 内但无后备 |
| `0x155495C54` / `0x164696160` | 各 1 | **最后两条**，arena 内但无后备 |

**⇒ 客机 20 秒起大量解引用空指针，36.6 秒最后一次坏访问后立刻停止 ——
时间上高度相关。**

**关键事实：那些地址从来没有对应的 `MMAN place`。**
客机全程只提交了约 **138 MB**（约 1,400 次 `NtAllocateVirtualMemory`），
全部落在 `0x12Dxxxxxx`–`0x13xxxxxxx`、`0x170xxxxxx` 和 view5–8，
而它读取的是这些之外的地址。

**⇒ 这不是「分配失败」，是客机手里有一个悬空/野指针** ——
一个已被释放、或从未被分配的缓冲区的指针。
和那 950 次 NULL 结构体遍历合起来：**客机的对象图已经损坏。**

### 同期 Eden 日志显示的客机位置

```
/switch/fh1/media/tracks/colorado/Ribbon_00/Colorado_00.pvs   ← 反复出现直到 36.5s
```

`.pvs` = Phoenix Visual Scene，**赛道预渲染场景数据**。
客机在冻结前一直在读赛道几何 —— **不是空等，是在加载关卡**。

### 这一条如何改变优先级

原计划是「从谁该 signal 而没 signal 入手」。现在有更强的证据：
客机在 20–36.6 秒里**一边解引用坏指针一边加载赛道数据**，
最后一次坏访问和冻结同时发生。**野指针比缺 signal 更可能是根因** ——
一个坏指针足以让「提交第一份活」那条路径走不到终点。

**⇒ 下一件事：找出是哪个 SDK 调用把悬空指针交给了客机。** 候选按可疑度：

1. **图形 / 顶点缓冲路径** —— 客机在读赛道顶点数据时指向未后备的页，
   而 M3-D 渲染路径尚未实现（2,302 个 `.dksh`）。首选怀疑对象。
2. **某个已释放对象的句柄** —— 与 950 次 NULL 遍历的形状一致。
3. 判据：给 `NtAllocateVirtualMemory` 和图形缓冲分配加探针，
   记录**返回的地址 + 是否有对应的 `MMAN place`**；
   返回了却没有 place 的，就是第一个背信者。

## 6. 下一步（按优先级）

1. **找出把野指针交给客机的 SDK 调用**（见第 5 节）。
   这是当前唯一有直接证据支撑的线索。
2. **修完后重跑**，看未映射访问是否归零、import 是否越过 74,345。
3. speech 14 个桩（timer/字符串/XamVoice/XAudio/Nui/User）。
4. M3-C/D 渲染路径（2,302 个 `.dksh`）/ 音频 / 输入。
5. FSR 1.0（EASU+RCAS）加入 Switch 一代渲染路径。
6. 去埋点后出可上机的 release NRO。

---

## 6. 工具清单（都验证可用）

| 工具 | 用途 |
|---|---|
| `eden-test/thread-timeline.py` | 735 个心跳块 → 线程时间线；判「冻结」还是「死光」 |
| `eden-test/analyze-xobj-probe.py` | 读 XOBJ 探针，判定 reuse / create-from-zero / 写不落地 |
| `eden-test/find-addr-materialization.ps1 -Addr 0x…` | 找 PPC 两段式常量构造点（反查 vtable 派发）|
| `eden-test/find-job-table-sites.ps1` | 按偏移找引用点；**只有打印了 `base set at line` 的命中才是真的** |
| `eden-test/resolve-guest-addr.py <addr>` | 客机地址 → 重编译函数名 |
| `eden-test/run-facade-acceptance.ps1` | 跑 Eden 并判定（含日志污染检测）|
| `eden-test/ladder-facade/derisk-batch.sh` | 5 个 TU 的解危编译 |

**验收铁律（不变）**：链接成功 ≠ 产物是新的。必须同时满足
「逐 TU `.err` 为 0 字节」+「NRO 比 ELF 新」+「`elf2nro.err` 为空」。

---

## 7. 埋点与判据的纪律（本轮教训）

- **`KS_TRACEF` / `XT_TRACEF` 是 printf 风格，不是 fmt 风格。**
  按 fmt 写 `{}` ⇒ printf 一个 `%` 都没有 ⇒ 每行打出同一串字面量，
  **看起来像在工作、实际什么都没测到**。
- **`XT_TRACEF` 被 `#ifdef FH1_SETUP_MARKS` 门控。** 解危脚本不带这个宏
  ⇒ 整个宏是 `((void)0)` ⇒ 验证的是一个「所有埋点都不存在」的构建。
  **解危脚本第一条字符串检查必须是「一个已知能打出来的既有埋点」**，
  当作 flag 生效的对照项。
- **`nm -C` 反解出的是带命名空间和完整签名的名字**
  （`rex::kernel::xboxkrnl::RtlEnterCriticalSection_entry(...)`），
  `" Name("` 这种前导空格锚点永远匹配不上。
- **日志行数上限必须有意识设置**：探针被上限截断时，它看起来像
  「那个对象没出现过」，而真相是「仪器不够长」。
