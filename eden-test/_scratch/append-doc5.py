import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 38. ★★阻塞点精确定位：客机卡在 46,568 项全局构造表里的第 N 项

### 38.1 主线程的栈（107 次停车采样中签名完全不变）

`fh1_crash.log`，handle `F8000014`（主线程），
`parked at 82465EF8: 107 / 111`，**distinct stack signatures = 1**：

```
[7001FCE8] = 823E91D4    [7001FD48] = 8255AEE4    [7001FD98] = 82A7C7F0
[7001FDA8] = 8255EB74    [7001FE08] = 82A6FD50
```

栈地址升序 = 由深到浅。用 `pinyon_shift_register.cpp`（419,524 条，
**全部 EXACT 命中**，对照 `82A81080`/`82A75328` 自身可解析）解析：

| 返回地址 | 函数 |
|---|---|
| 0x823E91D4 | `sub_823E91C0` |
| 0x8255AEE4 | `sub_8255AE80` |
| 0x82A7C7F0 | `sub_82A7C738` |
| 0x8255EB74 | `sub_8255EB08` |
| 0x82A6FD50 | **`xstart`**（客机入口） |

**完整阻塞链：**
```
xstart
 └─ sub_8255EB08
     └─ sub_82A7C738   ← 全局构造表执行器；PC 停在 0x82A7C7F0，
         │                即它第二次间接调用（table 2）之后的返回地址
         └─ sub_8255AE80  ← 表里的那一项，就是它挂的
             └─ sub_823E91C0
                 └─ sub_82465EB8 → sub_82465EC0 (NtWaitForSingleObjectEx)  ← 永不返回
```

### 38.2 `sub_82A7C738` 是构造表执行器

`pinyon_shift_recomp.159.cpp:18708`（140 行）。结构：

```c
if (*(u32*)0x820D7EF4) REX_CALL_INDIRECT_FUNC(...);        // 一次性守卫
for (r31 = 0x820CD7B4; r31 < 0x820CD7C4; r31 += 4) {        // table 1: 4 项
    if ((r11 = *(u32*)r31) != 0) { ctr = r11; CALL_INDIRECT; }
    if (r3 != 0) return;                                    // 出错提前退出
}
for (r31 = 0x831F0010; r31 < 0x8321D7B0; r31 += 4) {        // table 2: 46,568 项
    r11 = *(u32*)r31;
    if (r11 == 0 || r11 == -1) continue;                   // 跳过空槽
    ctr = r11; CALL_INDIRECT;
    if (r3 != 0) return;
}
```

| 表 | 范围 | 字节 | **条目数** |
|---|---|---:|---:|
| table 1 | 0x820CD7B4 – 0x820CD7C4 | 16 | **4** |
| **table 2** | 0x831F0010 – 0x8321D7B0 | 186,272 | **46,568** |

**客机在逐条执行一张 46,568 项的全局构造函数指针表，卡在其中一项上。**
table 2 落在扫描区间 0x82000000–0x86000000 内，CODE-EXACT 扫过它，
所以 §37 的阴性对这张表同样成立。

### 38.3 `sub_8255AE80`：挂住的那个构造器

`pinyon_shift_recomp.186.cpp:3992`（89 行）。四次调用之后是最后一次：

```c
r31 = 0x832E6450;                       // 某个 .data 全局对象
sub_82C01E88(r31, 0x8201D564);           // ① 0x8201D564 在代码区之前 → 疑似字符串
sub_82D6AE08(r31, 1);                    // ②
sub_82C00F80(r31, 0x40000);             // ③ 262144
sub_82C01038(r31, 0x8255AE10, 0);        // ④
// ⑤
r3 = 0x832E6404;                         // ★ 句柄字段，就在对象前 76 字节
r4 = -1;                                 // ★★ 超时 = -1，无限等待
sub_823E91C0(r3, -1);
```

`sub_823E91C0`（`recomp.175.cpp:3`，39 行）是个薄包装：

```c
r3 = *(u32*)r3;                          // 从 0x832E6404 取句柄
sub_82465EB8(ctx, base);                 // → NtWaitForSingleObjectEx
return (r3 != 0);                        // cntlzw + rlwinm r3,r11,27,31,31
```

**⇒ 客机初始化某个子系统后，用 `-1`（无限）等待 `*(u32*)0x832E6404` 那个句柄，
而它永远不会被置位。**

### 38.4 两条线合并了

我此前以为"主线程等 Semaphore F80003C4"与"作业队列无生产者"是两条独立的线。
**它们是同一条**：主线程正是走进 `sub_82A7C738` 的构造表、
在其中一项 `sub_8255AE80` 上卡住的。

### 38.5 下一步（一个极小的定向探针）

需要读的是 **`*(u32*)0x832E6404` 的值**，以及 0x832E6400–0x832E6490 这 76+ 字节。
句柄表的 `guest=` 字段记的是宿主影子结构地址（如 F8000404 → 0x30049018），
**不是 XEX 里的 0x832E6404**，所以现有日志回答不了这个值。

做法：在现有 `fh1_waiter_search` 探针里加一条固定地址读取，启动时打印一次
`*(u32*)0x832E6404` 及其邻近字。拿到句柄后：

1. 对表 `ALLOC` 查它是哪个对象（期望是 Semaphore(8)），
2. 找谁 `ReleaseSemaphore` 它 —— ReXGlue 侧是
   `rexglue/src/system/xsemaphore.cpp:41`，
3. 判断是**没人释放**（单点缺陷）还是**循环等待**
   （释放者正是另外三个已停摆的线程之一）。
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