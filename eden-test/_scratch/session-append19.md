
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