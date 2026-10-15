
### 14. 低地址探针第一轮**抓错了目标**——这正是 PCH 注释预言的失败

**改动（PCH，两处）已按第 13 节落地并验证进包**：
- `FH1_SWEEP` 加低地址臂（`x < 0x10000`）
- `REX_LOAD_U8` 挂上 `FH1_SWEEP`

**代价与验收**：
- 236 个 guest TU 全量重建（`build-all-aarch64.sh`，`compile_one()` 每次无条件重编，
  不会像它自己注释里记的那个空转）。三连断言自查：
  `233/233 非空`、`0 个 .err 含 error:`、`0 个过期对象`。最新对象 15:35:59。
- 宿主链接 `backend build rc=0` / `link rc=0` / 31 TU 全新 / 233 对象全带钩子。
- **NRO 从 127,930,424 B 涨到 132,943,928 B，+5,013,504 B** ——
  这正是加到每个 `REX_LOAD_U8` 上的 `FH1_SWEEP` 调用 × 76,502 个函数，
  证明 U8 钩子**真的进了客机代码**，而不只是宿主侧。

**第一轮结果（`lowaddr-20261006-20261006-160335`）——抓错了：**
```
SWEEP seq=1  fn=sub_82441690 addr=30039100
SWEEP seq=2  fn=sub_82441690 addr=30032164
SWEEP seq=3  fn=sub_82453098 addr=30039150
...
SWEEP seq=16 fn=sub_8240A2F0 addr=3003910C
```

**64 条环形预算在 NULL 扫描开始（t=43.5 s）之前，就被 `0x30024xxx` 窗口的
常规堆读花光了。** 一个 `SWEEP-LOW` 都没有。

**这正是 PCH 注释里早就写下的失败模式**：
> "The old wide window also caught 5 ordinary reads in the COMMITTED region
> … against a 64-entry budget those are spent before the sweep begins."

**我加了第二条臂，却没给它独立预算**——于是第一个臂照旧吃预算，
第二臂形同虚设。**加窗口不等于加观测能力。**

**修法（宿主侧，1 个 TU，不需重编 236 个 guest）**：
- `kLowAddrCeiling = 0x10000`；低地址走**自己的计数器 + 自己的 64 槽环形**，
  与 `g_sweep_hits` / `g_sweep_ring` 完全分离
- 热路径形状不变：一次 relaxed load + 一次比较，无原子写、无 I/O
- 报告新增 `SWEEP-LOW total=` 与 `SWEEP-LOW seq= fn= addr=`，
  **与堆窗口分开打印**——因为「扫描从没触发」和「扫描触发了且我知道是哪个函数」
  这两个答案在混在一起时长得一样

**单 TU 验证（带负控）**：
负控在 `nc-sweeplow-tmp.cpp:577:86: error: no match for 'operator+'` 正确失败，
正控 `REAL FILE rc=0`。

**这一轮要回答的问题**：`SWEEP-LOW` 里 `fn=` 是哪一个函数。
有了函数名才能去查是谁把 NULL 交给它。
