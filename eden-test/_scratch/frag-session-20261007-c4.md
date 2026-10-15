---

## 2026-10-07 追记 · 第四轮五续 · 判据缺陷定位，并补上唯一缺失的那个测量

### 1. `hits=0` 的两种失效方式，两种都被实测证实

本项目里回答「函数 X 跑过没有」的仪器有两套，**两套都会给出没有意义的 0**。

**（一）PC 采样环是滚动窗口。** `g_ring_fn[1024]`，`kPcSampleStride = 1`。
实测：86 次心跳，但**只有 16 块内容互不相同**（第 15–85 块是冻结后的重复），
独立观测 **14,908 次**函数进入，而客机总进入数是 **1,073,520** ⇒ **覆盖率 1.39%**，
共见到 791 个不同函数名。

一个在 107 万次里只被调几次的函数，落在 1.39% 的窗口之外是**算术结果，不是事实**。

**这个仪表还自相矛盾，而矛盾本身就是证据：**
线程 `3006D018` 停在 `lr=0x82A74744`——那是 `sub_82A746F8` 的**内部入口**，
说明它确实进过这个函数；而环里 `sub_82A746F8` 出现 **0** 次。
两者不是矛盾，是**同因**：那次进入事件不在任何保留下来的窗口里。

⚠️ 我自己在这个地方又差点犯一次：先报了「86,588 个样本」当证据量，
再去重发现只有 14,908 独立观测。**「样本数」不是「覆盖量」，重��的快照不增加信息。**

**（二）`fh1_watch::Count()` 只看间接派发，而且每个函数只列第一个入口。**
`fh1_switch_main_extdata.cpp:442` 的早退 `if ((target >> 16) != 0x82A7u) return;`
把匹配限制在 `0x82A7` 窗口；而 `kTargets[]` 每项只有一个地址。
`sub_82A74820` 注册了**五个**入口（`0x82A74820/A0/AC/D4/E4`），
`sub_82A746F8` 注册了**十个**。从第 2 到第 5 个入口到达都**不会被计数**。
另外它挂在 `REX_CALL_INDIRECT_FUNC` 上，**直接调用根本到不了这里**。

### 2. 为什么函数级采样器是正确位置

`pinyon_shift_pch.h:174-191`，`DEFINE_REX_FUNC` 生成的弱前向器：

```cpp
extern "C" void name(PPCContext& ctx, uint8_t* base) {
  FH1_PC_SAMPLE(#name, base);      // 编译期名字字符串
  return __imp__##name(ctx, base); // 真正函数体
}
```

`__imp__##name` 内部按 `ctx.dispatch_address`（`rex/ppc/context.h:281-286`：
「Guest address requested by table-based dispatch ... can resume inside its owning
AOT function」）选 `case`。**所以一个多入口函数的任何一个入口被派发时，
走的是同一个前向器指针，`FH1_PC_SAMPLE` 照样被调用。**

⇒ **一次函数级计数就同时覆盖了直接调用、间接调用、以及多入口函数的内部入口**——
这正是上面两套仪器各自缺的覆盖。

### 3. 已加：`FN-WATCH` 累计按名计数器

`fh1_switch_main_extdata.cpp`，在 `fh1_pc_sample` 里：

```cpp
for (int i = 0; i < kFnWatchCount; ++i) {
  if (std::strcmp(fn, kFnWatch[i].name) == 0) {
    g_fn_watch_hits[i].fetch_add(1u, std::memory_order_relaxed);
    break;
  }
}
```

盯 14 个函数：`sub_82A74820`（作业队列生产者，5 入口）、`sub_82A746F8`（drainer，10 入口）、
`sub_82A73840`、`sub_82A75328`、`sub_82A7A280`、`sub_82465EC0`（等待助手）、
`sub_82A6C940`/`82AED388`/`82C204B8`/`82A65D38`（四个调用方）、以及四个图形函数。

报告在 `fh1_watch_report()` 里输出为 `FN-WATCH` 块，随心跳打印。

**成本**：每次进入做 14 次短 strcmp。107 万次进入 ≈ 1500 万次字节比较，
在 40 秒的运行里是毫秒级；且**只有命中时才碰原子量**，热路径上无 cache line 争用
（与本文件既有的设计约定一致）。

**验证**：
```
fmtarg-audit.py : 88 个调用点，0 处不匹配，PASS
syntax-check    : rc=0   error: 0   format warnings: 0   object: 593712 B
```

**这次 0 的含义变了**：不是「窗口里没看见」，而是「这个增量从未执行过」。

### 4. 这一刀之后能回答什么

跑完一轮后，`FN-WATCH` 里 `sub_82A74820` 的 `entries=`：

- `> 0` ⇒ 生产者**确实跑了**，Lane E 的「孤儿子系统」和我的「生产者从未执行」**双双作废**，
  问题变成「它跑了但 `KeSetEvent(0x833165A0)` 没生效」——那是完全不同的修法。
- `= 0` ⇒ 生产者**真的**从未进入，这时「vtable 派发 + 静态不可见」这条推理才第一次
  有资格成立，而要解释的是**为什么客机从不通过 vtable 调它**。

⇒ **在此之前，本文档里所有「`hits=0` ⇒ 没跑」的句子都应视为无效证据。**