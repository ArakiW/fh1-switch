---

## 2026-10-07 追记 · 判决轮最终定案：**那 30,962 次故障是客机读 NULL 页，`0x21E0B3BFE0` 只是 `base` 本身**

`eden-test/_scratch/baseproof.py`。**这是整场调查的收口。**

### 关键的一行代码

`generated/default/pinyon_shift_pch.h:258,265,272`：

```c
#define REX_RAW_ADDR(x) (base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
#define REX_LOAD_U32(x)  (FH1_SWEEP(x), __builtin_bswap32(*(volatile u32*)(base + (u32)(x) + ...)))
#define REX_STORE_U32(x, y) (*(volatile u32*)(base + (u32)(x) + ...) = __builtin_bswap32(y))
```

**每个访存的最终地址都是 `base + (u32)(x)`。`base` 是 Eden 里被模拟内存映射的宿主基址。**

**⇒ Eden 日志里那行 `Unmapped @ 0x00000021E0B3BFE0`，字面含义是「客机读了客机地址 0x00」。**
**它长得像宿主指针，只因为它就是 `base` 本身。**

### 验证：把最密集的故障地址当作 base，其余全部命中

```
0x21E0B3BFE0  16985  ->  base + 0x00
0x21E0B3BFF0   1330  ->  base + 0x10
0x21E0B3BFF8      1  ->  base + 0x18
0x21E0B3C008   1330  ->  base + 0x28
0x21E0B3C010   3325  ->  base + 0x30
0x21E0B3C018   2660  ->  base + 0x38
0x21E0B3C020   1330  ->  base + 0x40
0x21E0B3C028   1995  ->  base + 0x48
全部落在客机空间最前面 0x50 字节内 : True
```

**⇒ 这是一条 9 槽结构体的 freelist push/pop，基址是 NULL（或近 NULL）。**
与 Lane I 独立得到的偏移集 `+0x00,+0x10,+0x28,+0x30,+0x38,+0x40,+0x48`（+0x18 空洞）
**逐项吻合**——两路独立方法（他看日志地址结构，我读访存宏）收敛到同一个结论。

### 三条叙事就此判定

| 叙事 | 判决 |
|---|---|
| 「宿主指针泄漏进客机内存」 | **作废**。那个「宿主地址」是 `base`，不是泄漏的指针。 |
| 「38 位装不进客机寄存器 ⇒ 是我们的探针」 | **作废**（Lane I）。`ctx.rX.s64` 是 64 位；但**结论也不需要它**。 |
| **「客机以 NULL 基址做 freelist 操作」** | **CONFIRMED**（结构事实 + 两路独立收敛） |

### 同时确认：`REX_LOAD_*` 全部收窄，之前那条担忧不成立

`REX_LOAD_U8/U16/U32/U64`、`REX_STORE_U8..U64`、`REX_LOAD_STRING`
**无一例外都有 `(u32)(x)`**。
真实发射形态也一致：
```cpp
// lwz r11,4(r3)   ctx.r11.u64 = REX_LOAD_U32(ctx.r3.u32 + 4);   <- 收窄
// addi r30,r3,4   ctx.r30.s64 = ctx.r3.s64 + 4;                  <- 不收窄
// lwz r31,0(r11)  ctx.r31.u64 = REX_LOAD_U32(ctx.r11.u32 + 0);  <- 又收窄
```
**⇒ `lis`/`addi` 的 64 位污染在每次访存时被重新截断，不会泄漏到地址。**
`lis`/`addi` 不收窄仍是**模型不一致**（`mullw`/`divw` 收窄），值得作为 codegen 质量问题上报，
**但它不是本次故障的原因**——这是今天第二次「找到一个真缺陷，但它不是这个故障」。

### 剩下的唯一未知

**是哪个客机函数在用 NULL 基址走 freelist。** 日志没有回溯，需要故障时刻的客机 PC/BBID。
已有工具 `eden-test/probe-sweep-pc.ps1` / `final-pc-ring.py`，
⚠️ 但捕获路径曾有同步写盘打死运行（t=32.7 s）的前科，**新捕获必须先证明不会饿死被测物**。

### 一条该记住的教训

> **`base + guest_addr` 这个模型意味着：Eden 报的「Unmapped @ H」不是「客机访问了地址 H」，
> 而是「客机访问了地址 H - base」。**

今天我在这上面错了三次（宿主泄漏 / 我们的探针 / 位宽论证），
**每一次都是因为没先读那一条访存宏。**
**读一个「地址类日志」之前，先确认它记录的是绝对地址还是偏移量。**