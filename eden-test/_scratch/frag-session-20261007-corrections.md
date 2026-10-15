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