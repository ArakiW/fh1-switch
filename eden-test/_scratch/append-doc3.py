import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 36. 作业队列可达性调查：**"不可达"同样不能采信（第四件：环形缓冲会挤掉命中）

### 36.1 源码侧：零调用点，且自带阳性对照

扫全部 **296 个** 重编译文件（`default` 233 + `xmedia` 39 + `speech` 24，
此前只扫过 `default`，本轮补齐）。

搜索裸名字 token（`\\bNAME\\b`），**同时覆盖 `NAME(ctx, base);` 调用点和
`DEFINE_REX_FUNC(NAME)` 定义**：

| 函数 | 定义位置 | 调用点 | 非定义提及 |
|---|---|---:|---|
| `sub_82A74820` | `r72:18786` | **0** | 只有自身 `case 0x82A74820: break;` |
| `sub_82A746F8` | `r196:19510` | **0** | 只有自身 dispatch |
| `sub_82A7A280` | `r191:19662` | **0** | 只有自身 dispatch |
| `sub_82A73840` | `r34:19764` | **0** | 只有自身 dispatch |
| `sub_82A75328` | `r150:20254` | **5** | 5 个调用点（**阳性对照**） |

同地址区、同写法，`sub_82A75328` 打得响 ⇒ 提取器是活的。
同时按字面地址搜 `0x82A74820` 等 8 位十六进制常量，**296 个文件里零命中**：
没有任何代码把这个地址物化成常量。

### 36.2 句柄表：等的是四种不同的对象，且一个都没释放

`fh1_handle_census.log`（fnw48 轮）：282 次 ALLOC，**0 次 RELEASE**。
类型分布：Event 251 / Thread 12 / Semaphore 14 / File 19 / Module 5。

| 线程 | 等的句柄 | slot | 类型 | 是否释放 |
|---|---|---:|---|---|
| F8000014（主） | F80003C4 | 241 | **Semaphore(8)** | 否 |
| F8000374 | F8000370 | 220 | **Event(2)** | 否 |
| F80003E4 | F8000404 | 257 | **Semaphore(8)** | 否 |
| F80003FC | F8000400 | 256 | Thread(12) | 否 |

**不是所有线程等同一个对象** —— 主线程等的是**信号量**，不是那个事件。
之前"都在等 0x833165A0"的印象是错的。

### 36.3 ★撤回：CODE-PTR 环形缓冲的"absent"不构成证据

`scan_pages` 里的 CODE-PTR 判定把命中写进一个 **kCodePtrRing = 128** 的环形缓冲。
fnw48 轮的实际数字：

| 指标 | 值 |
|---|---:|
| CODE-PTR 报告头 | 60 |
| 全轮累计命中 `total` | **10,897** |
| ring 容量 | **128** |
| 打印出的条目（含重复） | 7,627 |
| 去重后 (target, found_at) | **1,088** |
| 新增量超过 ring 容量的报告区间 | **9 / 59** |

**每 59 个报告区间里有 9 个，新命中数超过 128，那些区间里的条目在下次报告前就被覆盖掉了。**
所以"7,627 条里没有 0x82A74820"**只是打印不完整**，不是不存在。

按区域查 `found_at` 覆盖：数据区确实扫到了
（0x820:202 / 0x821:106 / 0x822:177 / 0x823:128 / 0x831:62 / 0x832:256 / 0x833:128 / 0x834:27），
**代码区内的指针字面量为 0**（函数指针表本来就在数据区，符合预期），
阳性对照 `sub_82A7E930` 在 0x82366C68 被重复命中（与前次"FOUND ×22"吻合）。

**⇒ 扫描面是对的、提取器是活的，但环形缓冲的容量不足以支撑阴性结论。**

### 36.4 处置：换成不会挤掉的精确计数器

在 `fh1_hostptr_scan.cpp` 的 `note_code_ptr()` 里加了一个**精确目标匹配**：
`kExactTargets[]`（4 个待查 + 2 个对照），命中就 `fetch_add`，
**单调累加、永不淘汰**，并且**每次报告都打印**（不在 `full` 门控内）：

```
CODE-EXACT (monotonic, never evicted) ring_was=128 total=<n>
  CODE-EXACT 82A74820 hits=<n> at=<addr>  job-queue producer ...
  CODE-EXACT 82A746F8 hits=<n> at=<addr>  drainer thread entry ...
  CODE-EXACT 82A7A280 hits=<n> at=<addr>  other frozen thread ...
  CODE-EXACT 82A73840 hits=<n> at=<addr>  second KeSetEvent caller ...
  CODE-EXACT 82A75328 hits=<n> at=<addr>  CONTROL-A: 5 textual call sites
  CODE-EXACT 82A7E930 hits=<n> at=<addr>  CONTROL-B: previously 22 .data hits
```

**判读规则**：两个 CONTROL 都 >0 而某个目标 =0，那才是真阴性；
若 CONTROL 也 =0，说明扫描没覆盖到该页，四个 0 一律不作数。

### 36.5 阴性判定的第四件（补齐清单）

已有三件：**仪器活 + 覆盖完整 + 已知对象在场**。
本轮补的第四件：**输出通道不得有损**。

- 第三件问的是「扫描有没有走到那一页」；
- 第四件问的是「走到了，看到了，写下来的时候有没有被挤掉」。

一个会覆盖的环形缓冲，会把**阳性**变成假阴性 —— 比假阳性更危险，
因为它看起来正好像"那个东西真的不存在"。
"""


def main():
    if not os.path.exists(DOC):
        print("MISSING:", DOC); return 2
    before = os.path.getsize(DOC)
    raw = open(DOC, "rb").read()
    if raw.startswith(b"\xef\xbb\xbf"):
        print("REFUSING: BOM"); return 1
    if b"\r" in raw:
        print("REFUSING: CRLF"); return 1
    print("before: %d B  %d lines" % (before, raw.count(b"\n")))
    data = CONTENT.encode("utf-8")
    assert b"\r" not in data and not data.startswith(b"\xef\xbb\xbf")
    with open(DOC, "ab") as fh:
        fh.write(data)
    after = os.path.getsize(DOC)
    check = open(DOC, "rb").read()
    ok_pre, ok_suf = check[:before] == raw, check[before:] == data
    print("after : %d B  %d lines" % (after, check.count(b"\n")))
    print("delta : %d B (expected %d)  match=%s" % (after - before, len(data), after - before == len(data)))
    print("append-only: %s   bytes identical: %s   no BOM: %s   pure LF: %s"
          % (ok_pre, ok_suf, not check.startswith(b"\xef\xbb\xbf"), b"\\r" not in check))
    return 0 if (ok_pre and ok_suf and after - before == len(data)) else 1


if __name__ == "__main__":
    sys.exit(main())