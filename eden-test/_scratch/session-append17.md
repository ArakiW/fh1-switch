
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