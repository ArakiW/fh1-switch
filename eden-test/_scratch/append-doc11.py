import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 52. ★★★ 根因确定：`sub_8240AC00(712)` 返回 NULL

### 52.1 线程入口全文（此前只读到第 26 行就下了结论 —— 又一次）

```c
void sub_8255AE10(void) {                  // 线程入口
    r3 = 712;
    sub_8240AC00(r3);                      // ①  惰性初始化
    if (r3) sub_824839E8();                // ②  仅成功时才走
    *(u32*)0x832E0F04 = r3;
    sub_824843E8();                        // ③
    r3 = *(u32*)0x832E0F04;
    sub_823ED888(r3);                      // ④
    sub_824866F0();                        // ⑤  ← 此前完全漏掉这一步
    sub_82C00E50(0x832E6404, 1);           // ⑥  释放信号量
    return 0;
}
```

**全程无条件直落，没有任何分支能跳过 ⑥。**

### 52.2 由此得出的结论

`fnw56` 实测：`sub_824843E8`=0、`sub_823ED888`=0、`sub_82C00E50`=0。
既然没有分支能跳过它们，**三者全为 0 只说明线程停在前两步之内**：

```
sub_8240AC00(712)     ← 停在这里
    ↓
sub_824839E8()        ← 条件调用，从未出现 ⇒ r3 == 0
    ↓
（拿一个 NULL 对象继续走，永不释放信号量）
```

**★ 根因：`sub_8240AC00(712)` 返回 NULL —— 那次惰性初始化失败了。**

### 52.3 完整因果链（到「为什么不出帧」为止）

```
sub_8240AC00(712) 返回 NULL
    ↓  线程 sub_8255AE10 拿到 null 对象
    ↓  sub_82C00E50(0x832E6404,1) 仍会执行但读到的句柄无效/永不释放
    ↓  主线程 NtWait(Semaphore F80003C4, INFINITE) 永久阻塞
    ↓  初始化链断在该线程上
    ↓  sub_829FD808 图形启动 = 0  →  不出帧
```

### 52.4 顺带排除：守卫不是元凶

第 50 节我一度把 `sub_8240A7E8`（先置标志、后干活）当成根因。**错。**
`sub_82CC6478` 读完是：

```c
void sub_82CC6478(void* base) {
    r29 = r3; r30 = r3;
    for (r31 = 34; r31 >= 0; r31--) {      // 35 次
        sub_82CC6250(r30);                  // 纯内存写
        r30 += 244;                         // 35 × 244 = 8,540
    }
    for (r31 = 4; ...) { sub_82CBB520(r30, r31); ... }
}
```

**纯内存循环，不阻塞，且它确实跑完了（entries=1）。**
「先置标志后干活」的双重检查在此处是**正确**的 —— 因为工作不阻塞。

⇒ 第 15 次自我推翻。

### 52.5 剩余的最后一层

**查 `sub_8240AC00(712)` 为什么返回 0。**
它是 `cycle[0] lazy-init wrapper`，整轮被调用 **11,507 次**却没一次成功交出对象。

注意：它与主线程走的可能是**不同参数**（主线程调用的是别的 size），
所以「11,507 次里主线程的那些成功了、只有 size=712 失败」是可能的 ——
这需要把 712 这个特例单独查，而不是笼统地说"惰性初始化坏了"。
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