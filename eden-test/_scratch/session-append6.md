
### 8. 客机在忙，但忙在完全不同的地方：作业队列整段是冷的

**客机 import 的真实调用只有 5 条**（`noisy` 轮，全部来自主线程 `thread_seq=1`）：

```
KeSetEvent   guest=0x83296940 lr=0x82a7a368
KeResetEvent guest=0x83296940 lr=0x82a7a8c4
KeSetEvent   guest=0x83296930 lr=0x82a7a128
KeSetEvent   guest=0x83296940 lr=0x82a7a3d4
KeResetEvent guest=0x83296940 lr=0x82a7a150
```

`KeSetEvent` 共 243 次中 **240 次 `origin=host-internal`、3 次 `origin=guest-import`**。
⇒ 客机自己只调了 3 次。

**决定性的不对称——客机等的和客机发的是两个不同的地址：**

| 地址 | 位置 | 客机等它 | 客机 signal 它 |
|---|---|---|---|
| `0x83296930` / `0x83296940` | XEX 映像内（静态内核对象） | ✅ | ✅ |
| **`0x833165A0`** | 作业队列 `base+16` | ✅ | ❌ **0 次** |

**作业队列整段是冷的（两个独立量，都带阳性对照）：**

```
CALL-CENSUS all_indirect=70403        ← 阳性对照：计数器活着，记了 7 万次间接调用
  82A74820  hits=0   dispatch primitive (enqueue + KeSetEvent 0x833165A0)
  82A73840  hits=0   second KeSetEvent 0x833165A0 caller
  82A746F8  hits=0   drainer thread entry (waits on 0x833165A0)
  82A75328  hits=0   near-busy writer (materialises 0x833165B4)
  watched_total=0
GFX-BAND inband=0
  829FD808 / 829FD1D8 / 829EE7B8 / 82DCEC28  hits=0   ← 图形初始化四个全 0

PC-SAMPLE  entries=1073520 samples=1073520 stride=1 ring=1024
  滤掉 __savegprlr_*/__restgprlr_* 桩后，非桩采样 680/1024
  作业队列区段 sub_82A73*/82A74*/82A75* 命中 0
  实际热点：
    sub_82C002F0  53      sub_82A88F78  49
    sub_8240A9D8  42      sub_82411478  36      sub_824090B0  28
    sub_8240A2F0  27      sub_8240A7E8  27      ← 0x8240Axxx/0x8241xxxx 一簇共 160（24%）
    sub_82A6F590  16      sub_82A7C560  16
```

**⇒ 判决（比上一轮更硬）**：
- `GFX-BAND inband=0`，图形 bring-up 四个函数（`829FD808` / `829FD1D8` /
  `829EE7B8` / `82DCEC28`）**全部零命中** ⇒ **客机从来没走到图形初始化**。
  这与 deko3d 队列能否创建**完全无关**——队列那侧已经证明能建。
- 客机不是「卡在等 drainer」，而是**根本没走到作业队列这一层**。
  `0x833165A0` 上那个无限等待发生在更早的位置，作业队列代码从未被触及。
- 客机 24% 的时间在 `0x8240Axxx`–`0x8241xxxx` 一簇里，
  这才是当前真正的热点，需要单独判定它在干什么。

**下一次下刀的方向变了**：不再是「drainer 为什么不消费」，
而是 **「客机为什么在走到作业队列之前就停下了 / 卡在 0x833165A0 上」**。
`0x833165A0` 是 `base+16`，而 `base=0x83316590` 由
`sub_82A74820`（`r31 = 0x83310000 + 0x26000`）算出——
**但 `sub_82A74820` 本身零命中，所以那个 `base` 是宿主侧探针推导出来的，
不是客机算出来的。** 这是下一处必须核实的假设。
