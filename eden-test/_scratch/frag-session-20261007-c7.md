---

## 2026-10-07 追记 · 判决轮续 · 修 FN-WATCH/CALL-CENSUS 截断（自己的探针，又一次）

### 病根：snprintf 返回「应写入长度」而非「实写入长度」

判决轮 `FN-WATCH` 块在 `sub_82465EC0 entri` 处齐腰断掉，后面接 OOR-IMAGE 段。
不是「注释写太长」，是**累积到单缓冲的写法 + snprintf 语义**共同作用：

- `snprintf` 返回**假如空间够就会写入的长度**。往 `char fw[1024]` 累积时，
  即使实写被截到 1000，`off` 仍按「应写长度」累加，很快冲过 `sizeof(fw)`。
- 一旦 `off >= cap`，`if (off < sizeof(fw))` 的守卫**把 TOTAL 行整条跳过**。
- 于是这个块同时丢掉尾部和总计，而下一段紧接着开始——**看起来像一个完整的报告**。

独立复现（`eden-test/_scratch/verify-truncation.py`，不依赖真实构建，纯 C 语义建模）：
```
14 行 + total = 1535 B 内容
OLD (char fw[1024]): 第 9..13 行中途截断；TOTAL 行 printed=False；off 冲到 1070
   实发尾部: '...note for function 9 with a'      <- 与观察到的半行同形
NEW (每行独立 emit): 14/14 完整；TOTAL 存活
阳性对照: 一条 402 B 的超宽行被明确拒绝(报 needs N bytes)，而不是静默截断
```

### 修法（两个块都改了）

`fh1_switch_main_extdata.cpp` 的 `fh1_watch_report()`：
- `FN-WATCH` 与 `CALL-CENSUS` 都改成**每行一次 `WatchEmit`**，任何一行都截断不了另一行。
- 每行 `snprintf` 后检查返回值：`rn < 0 || rn >= sizeof(row)` 时**不发出半行**，
  改发一条 `*** ... NEEDS %d B, BUF IS %d B ***` 的显式告警——宁可报「行放不下」，
  也不发一个看起来正常的半行。
- 总计行独立 emit，不再受任何行宽影响。

### 又一次「诊断写进注释、代码没改」

这个失败模式本轮第二次现身：上一节我刚把「FN-WATCH 被截断」写进文档，**同一个块
的同款截断还留在 CALL-CENSUS 里没修**。现在两个一起修，且都加了「放不下就报警」的断言。

### 验证

```
verify-truncation.py : 旧写法复现缺陷=True，新写法无截断=True，超宽行被拒=True  -> OVERALL PASS
fmtarg-audit.py      : 93 个调用点，0 处不匹配，PASS（比上轮 88 多了新 emit 行）
syntax-check         : rc=0   error=0   format warnings=0
```

### 状态

- ✅ 截断已修，下一轮 `FN-WATCH` 读数**不会再被自身截断**吞掉 `sub_82465EC0` 这个阳性对照。
- ⏳ 但本轮判决仍**不算数**：客机这一轮压根没走到作业队列（宿主指针泄漏让它更早崩了），
  `sub_82A74820 entries=0` 是「还没执行到」。**泄漏修好 + 截断修好，两者齐备后重跑，FN-WATCH 才有效。**
- 🎯 当前唯一最高优先：**追 `0x21E0B3BFE0` 宿主指针泄漏**（已派 verifier lane 深挖）。