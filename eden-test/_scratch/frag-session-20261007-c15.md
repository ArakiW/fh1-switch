---

## 2026-10-07 追记 · 找到了 `SWEEP-LOW total=0` 的原因，并修好探针的盲区

这是上一节留下的那个矛盾的答案。

### 矛盾

- 8 个故障地址全部 = `base + {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}`（客机空间最前 0x50 字节）
- `FH1_SWEEP` 的条件正是 `x < 0x10000`，且挂在 `REX_LOAD_U8`/`REX_LOAD_U32` 上
- `fh1_sweep_probe` 会记下 `g_cur_guest_fn` + 地址
- **但 `SWEEP-LOW total=0`，71 次心跳全是零**

### 答案：探针对原子指令完全失明

普查生成码里各访存宏的用量（233 TU，文件内对照 6,666）：

```
REX_LOAD_U32    491,008   ← 有 FH1_SWEEP
REX_STORE_U32  332,285   ← 无
REX_LOAD_U64     60,744   ← 无
REX_STORE_U64    60,479   ← 无
REX_RAW_ADDR     44,240   ← 无   ★
REX_LOAD_U8      35,984   ← 有
REX_STORE_U8     31,282   ← 无
REX_LOAD_U16     12,238   ← 无
REX_STORE_U16     7,334   ← 无
REX_MM_*             43   ← 无
REX_LOAD_STRING      0
FH1_SWEEP(直接)      0
```

**★ `REX_RAW_ADDR` 是 `lwarx`（load-word-and-reserve-exclusive）的地址形式：**

```cpp
// lwarx r10,0(r11)
ea = ctx.r11.u32;
ctx.reserved.u32 = *(uint32_t*)REX_RAW_ADDR(ea);
```

`lwarx` / `stwcx.` 正是**无锁 freelist 或 compare-and-swap 循环**所依赖的那一对原子指令。
**⇒ 探针恰好对「原子/CAS 循环」这一类指令失明。**

**⇒ 而 Lane I 描述的形状——「每周期 `+0x10 = 1`（一把锁）、走 freelist、NULL 基址」——
就是原子 CAS 循环的形状。** 两边接上了。

### 已修：给 `REX_RAW_ADDR` 挂上 `FH1_SWEEP`

`generated/default/pinyon_shift_pch.h:258`：
```c
#define REX_RAW_ADDR(x) (FH1_SWEEP(x), base + (u32)(x) + REX_PHYS_HOST_OFFSET(x))
```

- 门限与 `REX_LOAD_U8/U32` 完全相同，两个窗口外只多一次比较；
- 热路径仍然无 I/O（`fh1_sweep_probe` 只写内存里的环，heartbeat 才落盘）；
- 注释里记录了「为什么之前是盲的」和「实测证据」，避免下次又被当成冗余删掉。

**验证**：`pinyon_shift_recomp.0.cpp` 单 TU `rc=0`、`error: 0`
（302,219 B 诊断是该 1.1 MB 文件的既有告警，非本次引入）。

### 这一轮的因果链（完整）

```
客机拿一个 NULL / 近 NULL 的结构指针，对其中第 0x00..0x48 字节做
lwarx / stwcx. 原子 CAS（freelist push/pop）
  ↓
codegen 把 lwarx 发射成  REX_RAW_ADDR(ctx.r11.u32)
  ↓
REX_RAW_ADDR = base + (u32)(x)     ← 注意：是「客机地址 0..0x48」，不是宿主指针
  ↓
base 这段在 Eden 的模拟映射里没有对应页 ⇒ 每次访问都 Unmapped
  ↓
Eden 记下 base + 偏移，看起来像宿主指针，实际是「客机读了地址 0」
```

⇒ **不是宿主指针泄漏，不是我们的探针，也不是 64 位污染泄漏到地址。**
**是客机对一个空指针做原子操作，而我们恰好对这类指令没有探针，所以一直看不见。**

### 下一步

全量重编（改的是 PCH，233 个 TU 全部要重编）→ 跑一轮 → 读 `SWEEP-LOW seq=%u fn=%s addr=%08X`。
**那一行会直接点名是哪个客机函数。** 这是今天为止最接近「指名凶手」的一步。

⚠️ 仍需遵守：捕获路径曾有同步写盘打死运行的前科（t=32.7 s，`xobject.cpp:530-535`）。
本次改动**没有引入任何 I/O**，只在热路径加了一次已存在门限的比较，风险已最小化。