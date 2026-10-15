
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
