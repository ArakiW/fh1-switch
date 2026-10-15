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