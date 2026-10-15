
### 13. 探针已就位：`FH1_SWEEP` 加低地址窗口 + `REX_LOAD_U8` 挂钩

**为什么只需要两行。** PCH 里 `pinyon_shift_pch.h:85-93` 的注释表明
**上一条 lane 已经找到并插桩了同一类现象**：

> "a 300 s run performs ~110,000 unmapped reads, a strict +4 forward sweep
> starting at guest **0x30024000** and climbing with no observed end (61,443 reads
> at 228/s and 19,526 at 225/s in two independent runs, same rate)."

且基础设施全在：`fh1_sweep_probe()` 已经在记 `(addr, fn)`，
`g_cur_guest_fn` 是 **`thread_local`**（`fh1_switch_main_extdata.cpp:505`），
由 `DEFINE_REX_FUNC`（`pinyon_shift_pch.h:188` 的 `FH1_PC_SAMPLE(#name, base)`）
在函数入口设置。**「哪个函数在扫」这件事本来就能回答，只是门没开。**

**我一度加了一个多余的 `fh1_note_entry` 挂钩**（以为序言里没有函数名），
核对 `pinyon_shift_pch.h:188` 后确认重复，已撤回。序言热路径上多一次
`thread_local` 写入是纯浪费。

**真正的两处改动（`pinyon_shift_pch.h`）：**

1. `FH1_SWEEP` 的门加一条**低地址分支**（独立的 `||` 臂，
   不是把第一个窗口放宽——注释里记着放宽会让「已提交区的常规读」
   在扫描开始前就把 64 条环形预算花光）：
```c
#define FH1_SWEEP(x)                                                          \
  (((static_cast<std::uint32_t>(x) - 0x30024000u) < 0x0005C000u) ||           \
   (static_cast<std::uint32_t>(x) < 0x00010000u)                              \
       ? fh1_sweep_probe(static_cast<std::uint32_t>(x))                       \
       : static_cast<void>(0))
```
2. `REX_LOAD_U8` 挂上同一个钩子：
```c
#define REX_LOAD_U8(x) (FH1_SWEEP(x), *(volatile u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
```
   **只挂 U32 不够**——NULL 走的是**字节**扫描（Eden 记的是 `Unmapped Read8`），
   原来的钩子在 `REX_LOAD_U32` 上，结构上看不见它。

**低地址不是移动靶。** 注释里「固定窗口抓不住移动目标」的正确，
但这次的目标固定在 `0x00000000-0x0000FFFF`
（t=43.466873s 从 `0x1` 开始，每 ~3 ms +1，直到 t=300.29），
用一个窄门就能稳定抓住。

**代价与已验证的部分**：改 PCH ⇒ 236 个 guest TU 必须全部重建
（`build-all-aarch64.sh` 的 `compile_one()` 每次都无条件重跑编译器，
并用「`.o` 必须比 `.cpp` 新」三连断言校验，所以跑一次就是真全量重建，
不是那个曾经「报了 234 ok 却把 .o 写到容器根目录」的空转）。
已核对：PCH 预处理配平（`#if=11 == #endif=11`）、
`fh1_note_entry` 残留 0 处、两处改动在位。

**这一跑要回答的问题**：低地址环形里 `SWEEP seq=N fn=... addr=...` 的
`fn=` 是哪一个函数。有了函数名，才能去查是谁把 NULL 交给它。
