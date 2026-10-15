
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