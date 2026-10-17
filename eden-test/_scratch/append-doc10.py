import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 49. ★★★ 阻塞链完全闭合

### 49.1 主线程（停车处）

```c
void sub_8255AE80(void) {                     // 主线程
    sub_82C01E88(r3=0x832E6450, r4=0x8201D564);
    sub_82D6AE08(r3, 1);
    sub_82C00F80(r3, 0x40000);               // 只写 *(r3+8)
    sub_82C01038(r3=0x832E6450, r4=0x8255AE10, r5=0);
        //   ↑ r4 是【函数指针】，不是数据
        //     sub_82C01038:  mr r5, r11 ; bl sub_82A72890   ← 起线程
    NtWaitForSingleObjectEx(*(u32*)0x832E6404, INFINITE);   // ★ 永不返回
}
```

### 49.2 被起的那个线程

```c
void sub_8255AE10(void) {                     // 线程入口，唯一职责就是释放信号量
    r3 = 712;
    sub_8240AC00(r3);                         // 惰性初始化分配器
    if (r3) sub_824839E8();
    *(u32*)0x832E0F04 = r3;
    sub_824843E8();
    r3 = *(u32*)0x832E0F04;
    sub_823ED888(r3);
    ...
    sub_82C00E50(0x832E6404, 1);              // ← 从未到达
}

void sub_82C00E50(u32 slot, u32 one) {
    r3 = *(u32*)slot;                        // 取出句柄 F80003C4
    sub_82474F98(r3, one, &prev);
}

void sub_82474F98(handle, count, prev) {
    __imp__NtReleaseSemaphore(ctx, base);     // ★ 本该在这里释放 ★
    if (r3 < 0) { sub_82A72E80(); return 0; }
    return 1;
}
```

**⇒ 这是「起一个异步任务然后等它」的标准写法。我此前把第 ④ 步的参数
当成普通数据指针，完全错了 —— 它是线程入口地址。**

### 49.3 三条独立证据：「释放」从未发生

| 探针 | 计数 |
|---|---:|
| `sub_82A72890`（起线程） | 1 – 4 |
| `sub_8255AE10`（线程入口） | 0 – 2 |
| `sub_82C00E50`（取句柄） | **0** |
| `sub_82474F98`（NtReleaseSemaphore） | **0** |
| `sub_82A72E80`（释放失败路径） | **0** |
| ReXGlue 侧 `ReleaseSemaphore` 埋点 | **0（全部 23 轮）** |

**⇒ 线程起来了、入口进去了，但每次都在走到释放那一步之前停住。**

## 50. ★「竞态」假设被我自己的数据推翻

23 轮的 `fn_watch_total` 有 **14 个不同取值**（1 – 671,586），
`ThreadsExecuted` 也在 0–7 之间变化。我据此宣布「这是竞态」。

**下一次检查就推翻了它**：`ReleaseSemaphore` 埋点在**全部 23 轮**都是 **0** ——
包括那 11 轮跑到 671,580 的。

**⇒ 阻塞本身是确定性的：客机最终一定停在 `NtWait(Semaphore F80003C4, INFINITE)`，
而那个信号量在任何一轮里都没有被释放过。**
**那 14 个取值是噪声，不是机制** —— 变的只是到达阻塞点之前做了多少别的工作。

⇒ 又一次「把观测的散布当成机制」。第 14 次自我推翻。

## 51. 当前唯一未解：线程入口停在哪一步

`fnw56` 把两个候选停点也加了探针，但三个相关行全部是 0：

```
sub_8255AE10  entries=0~2
sub_824843E8  entries=0     ← 候选停点 1
sub_823ED888  entries=0     ← 候选停点 2
sub_82C00E50  entries=0
```

条目本身太少，分不出来。**需要更细的探针**：`sub_8255AE10` 只有约 40 行，
且它的 `dispatch_address` 已经暴露了每个基本块入口
（`0x8255AE28 / 34 / 3C / 48 / 50 / 58 / 68`）——
**下一次运行直接读该线程的 dispatch_address 就能定位它停在哪个 `loc_`。**
"""


def main():
    if not os.path.exists(DOC):
        print("MISSING:", DOC); return 2
    before = os.path.getsize(DOC)
    raw = open(DOC, "rb").read()
    if raw.startswith(b"\xef\xbb\xbf"):
        print("REFUSING: BOM"); return 1
    if b"\r" in raw:
        print("REFUSING: CRLF present"); return 1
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
    print("append-only: %s   bytes identical: %s   no BOM: %s   CR bytes: %d"
          % (ok_pre, ok_suf, not check.startswith(b"\xef\xbb\xbf"), check.count(b"\r")))
    return 0 if (ok_pre and ok_suf and after - before == len(data) and check.count(b"\r") == 0) else 1


if __name__ == "__main__":
    sys.exit(main())