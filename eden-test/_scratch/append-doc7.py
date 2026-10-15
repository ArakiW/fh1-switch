import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 40. ★★结论改写：不是死锁，是"慢" —— 且阻塞点已闭合

轮次 `hang52-20261007-233750`。

### 40.1 句柄拿到了，链条闭合

`dump_ctor_hang` 改为跟随句柄字变化后，输出变成一条时间线：

```
CTOR-HANG handle_field=832E6404 -> handle=00000000    (早期心跳)
CTOR-HANG handle still NULL ...
CTOR-HANG handle_field=832E6404 -> handle=00000000
CTOR-HANG handle still NULL ...
CTOR-HANG handle_field=832E6404 -> handle=F80003C4    ← ★
```

`*(u32*)0x832E6404 = 0xF80003C4`，而句柄表里：

```
F80003C4  slot=241  kind=Semaphore(8)  host=00000021280320A0  RELEASED=False
```

**正是主线程停车时等的那个 Semaphore。** 全链闭合：

```
xstart → sub_8255EB08 → sub_82A7C738(46,568 项构造表)
       → sub_8255AE80 → sub_823E91C0 → NtWaitForSingleObjectEx
       等待 *(u32*)0x832E6404 == F80003C4 == Semaphore(8)，超时 -1（无限）
```

### 40.2 ★把四个线程的栈全解出来 —— "停摆"这个说法要撤回

| 线程 | 心跳 | **栈签名数** | 停在哪 | 实际状态 |
|---|---:|---:|---|---|
| F8000014 主 | 61 | 5（x57） | `xstart → sub_8255EB08 → sub_82A7C738 → sub_8255AE80 → sub_823E91C0` | 等 Semaphore F80003C4 |
| F8000374 | 59 | **1（x59）** | `sub_82A7D410 → sub_82C07068 → sub_82A7C890 → sub_82C010A0` | **一次都没动过** |
| F80003FC | 54 | **1（x54）** | **与上行完全相同** | **一次都没动过** |
| **F80003E4** | 57 | **47（x10）** | `sub_82C06AD8 → sub_82CFCED0 → sub_8240AC00 → sub_824959D8 → sub_824966B0 → sub_82CFCC28 → sub_82CFCE88 …` | **在动！**最后 lr=824E6E94，**不是等待点** |

**⇒ 关键事实：F80003E4 的栈签名换了 47 次，最后的 PC 不在等待里。**

### 40.3 为什么我之前判成"全面停摆"

因为 **58 个被 FN-WATCH 监视的函数全部冻结**。
但栈证据说：**客机正在执行这 58 个函数覆盖不到的代码。**

⇒ **计数器冻结 ≠ 客机停摆；它只说明被监视的那部分停了。**
这与我在第 35 节的"全部 +0 = 停摆"是**同一个错误的另一个版本**：
拿一个子集的静止当全局的静止。

F80003E4 走的 `sub_82CFCE88 → sub_82CFCC28` 正是我最早那条根因链里的函数 ——
它从一开始就是客机的主线工作区，只是它不在 kFnWatch 表里。

### 40.4 修正后的判断

| | 旧说法（错） | 新说法 |
|---|---|---|
| 病理 | 四个线程全面停摆 | 主线程等一个 Semaphore；两个工作线程 parked；**一个线程一直在干活** |
| 计数器 | 全冻结 = 停摆 | 全冻结 = **监视面太小**，不是客机停了 |
| 根因 | 死锁 | **待验证**：Eden 里启动极慢，还是确实永不释放 |

验证方法：`long53` 跑 **600 秒**，看三件事
1. 主线程是否恢复（是否离开 `wait(F80003C4)`）
2. `sub_829FD808`（图形启动）是否出现
3. F80003E4 的栈签名数是否继续增长

**⇒ 这一条也补齐了阴性判定的另一个维度：**
**「被监视集合全冻结」只能说明"被监视的那部分"冻结了。
判全局停滞必须有一个覆盖面上的证据**（本例是线程栈签名在变）。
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