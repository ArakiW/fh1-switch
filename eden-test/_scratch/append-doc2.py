import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 35. fnw48 判别结果：**不是自旋，是全面停摆**

轮次 `fnw48-20261007-210956`，NRO 132,952,120 B，构建 rc=0，跑轮 rc=0，90 秒。

### 35.1 判别式命中：sub_82CFC648 平均每次调用 21.6 次映射

```
sub_82A81080   entries=210160
sub_82CFC648   entries=  9708      =>  210160 / 9708 = 21.6 次映射/调用
sub_82D78578   entries=     0      <- 81080 的另一个调用方整轮没跑
```

**21.6 次/调用是正常字符串长度，不是失控循环。**
「sub_82CFC648 内部自旋」这条假设**排除**。
（81080 的 210,160 次全部来自 82CFC648 的循环，因为另一个调用方是 0。）

### 35.2 真正的指纹：所有计数器一起冻结

60 个报告块里，**第 6 块起所有计数逐项 +0，直到第 59 块仍然 +0**：

```
total +0 | sub_8240A7E8 +0 | sub_82CFC648 +0 | sub_82A81080 +0
sub_82C02CB8 +0 | sub_82E4DFE0 +0 | sub_824CEE68 +0 | sub_82465EC0 +0
```

客机在**头约 10 秒**做完 627,760 次客机函数进入，之后 **80 秒一次都没有**。

> **计数器全部冻结 = 停摆；持续增长 = 忙。**
> 自旋会让计数器持续增长。这一轮恰好相反，所以"自旋"整条线到此为止。

### 35.3 停在哪里：四个线程全部卡在同一个等待

`fh1_crash.log` 线程快照（392 个采样）：

| 线程 | 采样数 | 停在 `lr=82465EF8` | r31（等待的句柄） |
|---|---:|---:|---|
| F8000014（主线程） | 60 | **56** | F80003C4 |
| F8000374 | 58 | **58** | F8000370 |
| F80003E4 | 56 | **55** | F8000404 |
| F80003FC | 55 | **55** | — |

`82465EF8` 落在 `sub_82465EC0`（`NtWaitForSingleObjectEx` 重试循环）内，
该函数整轮 **`entries=4`** —— 4 个线程各进入等待一次，**一次都没有返回**。

`r30=00000000`，`r31=F80003xx` 是 `F8xxxxxx` 句柄空间里的客机内核对象句柄
（**不是** `0x82xxxxxx` 地址空间的指针）。

### 35.4 作业队列：有消费者、没有生产者

```
sub_82A74820   entries=0    job-queue producer: enqueue + KeSetEvent 0x833165A0
sub_82A746F8   entries=1    drainer thread entry, waits 0x833165A0
sub_82A7A280   entries=1    other thread, waits on static 0x83296930
```

drainer 和另一个线程都起来了并进入等待，**生产者 `sub_82A74820` 整轮 0 次**。
没有任何东西入队，于是没有任何东西会 `KeSetEvent`，于是 drainer 永远等下去。
主线程也在同一个等待循环里。

**图形启动 `sub_829FD808` 整轮 0 次** —— 这就是"不出帧"的直接原因。

### 35.5 ★两条阴性结论必须撤回：单轮的 0 不能下结构性判断

| | spin47 | fnw48 | 倍差 |
|---|---:|---:|---:|
| `fn_watch_total` | 8,556 | **627,760** | **73×** |
| `sub_82A81080` | 2,693 | 210,160 | 78× |
| `sub_8240A7E8`（守卫） | 127 | 20,446 | 161× |
| `sub_824CEE68`（cycle[8]） | **0** | **86** | ∞ |
| `sub_824CA238`（cycle[9]） | **0** | **76** | ∞ |
| `sub_824C1608`（cycle[10]） | **0** | **86** | ∞ |

**第 32 节判的「13 函数周期不存在（cycle[8][9][10] 全为 0）」作废。**
那三个数在 fnw48 里是 86/76/86。同一个错误我犯了两次：
用**单轮的 0** 下**「不存在」的结构性结论**。

根因：客机启动极快，第 ~6 块就做完所有工作，之后 80 秒全冻结。
**某一轮停得早，晚启动的阶段就整段是 0。**

⇒ **结构性阴性必须跨轮复现，且两轮要先证明"走到的阶段相同"。
判据不是"这一轮是 0"，而是"另一轮跑到那里了吗"。**

### 35.6 下一刀

1. 查 `sub_82A74820`（生产者）为什么 0 次：它是被**函数指针表**调用，
   而前节已确认它在 64 MB 映像 `.data` 里**无任何函数指针表引用、无直接调用点**
   （对照 `sub_82A7E930` FOUND ×22）。⇒ 真正的问题是**谁本该把它装进去**。
2. `sub_82CC6478`（35×244 初始化表）两轮都恰好 `entries=1` —— 它是一次性初始化，
   跑一次是**正常**的，守卫 20,446 次 + 工作 1 次是健康的一次性惰性初始化形态，
   **不是**病理。（上一轮我差点把它当异常。）
3. 查句柄 F80003C4 / F8000370 / F8000404 分别指向哪个内核对象，以及
   这三个对象各自应该由谁 `KeSetEvent`。
"""


def main():
    if not os.path.exists(DOC):
        print("MISSING:", DOC)
        return 2
    before = os.path.getsize(DOC)
    raw = open(DOC, "rb").read()
    if raw.startswith(b"\xef\xbb\xbf"):
        print("REFUSING: BOM present")
        return 1
    if b"\r" in raw:
        print("REFUSING: CRLF present")
        return 1
    print("before: %d B  %d lines" % (before, raw.count(b"\n")))

    data = CONTENT.encode("utf-8")
    assert b"\r" not in data and not data.startswith(b"\xef\xbb\xbf")
    with open(DOC, "ab") as fh:
        fh.write(data)

    after = os.path.getsize(DOC)
    check = open(DOC, "rb").read()
    ok_pre = check[:before] == raw
    ok_suf = check[before:] == data
    print("after : %d B  %d lines" % (after, check.count(b"\n")))
    print("delta : %d B (expected %d)  match=%s" % (after - before, len(data), after - before == len(data)))
    print("append-only (prefix identical): %s" % ok_pre)
    print("appended bytes identical      : %s" % ok_suf)
    print("no BOM: %s   pure LF: %s" % (not check.startswith(b"\xef\xbb\xbf"), b"\r" not in check))
    return 0 if (ok_pre and ok_suf and after - before == len(data)) else 1


if __name__ == "__main__":
    sys.exit(main())