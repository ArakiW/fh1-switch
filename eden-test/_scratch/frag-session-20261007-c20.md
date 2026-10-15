---

## 2026-10-07 追记 · FN-WATCH 终于给出**有效判决**（因为阳性对照在同一块里响着）

跑轮 `tlsfix-20261007-174204`，读修复后的 `FN-WATCH` 块：

```
FN-WATCH cumulative entries (never forgets, all entry paths):
  sub_82A74820   entries=0    job-queue producer: enqueue + KeSetEvent 0x833165A0 (5 entries)
  sub_82A746F8   entries=0    drainer thread entry, waits 0x833165A0 Timeout=0 (10 entries)
  sub_82A73840   entries=0
  sub_82A75328   entries=0
  sub_82A7A280   entries=0
  sub_82465EC0   entries=3    ← 等待助手，确实跑了 3 次（这就是阳性对照）
  sub_82A6C940   entries=0
  sub_82AED388   entries=0
  sub_82C204B8   entries=0
  sub_82A65D38   entries=0
  sub_829FD808 / 829FD1D8 / 829EE7B8 / 82DCEC28  entries=0
  fn_watch_total=3  rows=14     ← 总计行也没被截断了
```

### 为什么这次读数**有效**，而前几轮无效

**同一个块里 `sub_82465EC0 entries=3` 是响着的。**
按项目纪律：**一个块里只要有一个已知会响的对照，其余的 0 才是真零。**

- 判决轮（fnwatch）：`sub_82465EC0` 那一行正好在 `sub_82465EC0 entri` 处被 `snprintf` 截断
  ⇒ **阳性对照被吞掉** ⇒ 整块不可采信。
- 本轮（tlsfix）：对照完整、总计行完整 ⇒ **可采信**。

### 判决

**⇒ 客机进入了等待助手 `sub_82465EC0` 共 3 次，但从未进入：**
- **作业队列生产者 `sub_82A74820`**（全图唯一能给 `0x833165A0` 发信号的函数）
- **drainer 线程入口 `sub_82A746F8`**
- 四个等待助手调用方中的任何一个
- 四个图形初始化函数中的任何一个

**⇒ 「客机没走到作业队列」第一次成为一个**有阳性对照支撑**的结论**，而不是一个坏仪器读出来的 0。

**⇒ 同时把 Lane E 的「静态不可达 / 孤儿子系统」重新放回桌案**——但注意它当时的普查**没有**这个对照，
所以那条结论当时不成立；现在有了运行时对照，**它第一次值得认真对待**。

### 顺带修掉一个会浪费别人一整轮时间的注释

`eden-test/run-eden-nro.ps1:26-35` 里 `IgnoreMemoryAborts` 的旧注释写着：

> 「This is the only channel that names the responsible code.」

**实测 `bt-20261007-174832` 用 false 跑了 9,378 行，回溯 0 条。**
已把那段改成实测行为，并写明「不要围绕这个参数设计方案」。
**一个承诺了、实测没有的功能，比没有这个参数更危险——下一个人会照着它白跑一轮。**

### 另一条客机侧指标

```
[判据3] PC-SAMPLE blocks=86  last entries=573,119
```

本轮 PC 环里出现最多的函数：`__restgprlr_26`(97) / `__savegprlr_26`(96) /
`sub_82CFCB28`(40) / `__savegprlr_29`(39) / `sub_8240A2F0`(36) / `sub_8240A9D8`(36) /
`sub_82410630`(35) / `sub_8240A7E8`(35)。

注意 `sub_8240A2F0` / `sub_8240A9D8` / `sub_82410630` —— **`sub_8240A7E8` 正是
`sub_8240A7E8` 的调用者之一**，而 `sub_8240A7E8` 本身是 `sub_82CC6478` 那个
「35 条 × 244 字节临界区初始化表」的调用链上一环（`sub_8240A7E8` → `sub_82CC6478`）。
**⇒ 客机这一轮仍停在全局初始化阶段，还没进到作业队列。** 这与 FN-WATCH 的判决一致。