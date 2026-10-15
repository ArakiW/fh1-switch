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