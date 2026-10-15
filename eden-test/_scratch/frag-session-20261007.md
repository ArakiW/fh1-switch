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