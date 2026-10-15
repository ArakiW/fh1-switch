import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 39. name51：探针加宽把观察者自己弄哑了

轮次 `name51-20261007-231127`，构建 rc=0，**但跑轮只活了 16 秒并自己干净退出**
（hang50 / exact49 都是跑满超时被杀）。

### 39.1 现象：一半的日志是空的

| 文件 | name51 | hang50 / exact49 |
|---|---:|---:|
| `fh1_call_census.log` | 6,162,538 B | 正常 |
| `fh1_crash.log` | **28 B**（只有 "fh1 crash capture installed"） | 191,639 B |
| `fh1_imports.log` | **0 B** | 684,282 B |
| `fh1_hostptr_scan.log` | **220 B** | 466,275 B |
| `fh1_handle_census.log` | 492 B | 51,477 B |

**`dump_thread_states` 一次心跳都没产生，`dump_ctor_hang` 从未执行。**

### 39.2 原因：Eden 日志里的直接证据

```
[  3.213477] Service.FS <Warning> ...GetFileTimeStampRaw: called. file=/fh1_crash.log
[  3.261351] HW.Memory <Error> core/memory.cpp:624: Unmapped Read64  @ 0x0000000111064770
[  3.264450] HW.Memory <Error> core/memory.cpp:645: Unmapped Write64 @ 0x0000000111064770 = 0x1
```

打开的正是**探针自己的日志文件**，紧接着就是未映射访问。

我这一轮把 `dump_ctor_hang` 从"读一个词"加宽成三件事：
① 读 `0x8201D564` 处 64 字节字符串；② 扫完 **46,568 个字**的构造表；
③ 句柄字转储。这两个新地址在**启动早期尚未提交**，
早期心跳读它就越过已映射内存，**把唯一能报告故障的路径打死了**。

> **"上一次读过"不等于"这一次、这个时刻仍可读"。**
> 上一轮读到的值来自首次心跳，当时它可能只是"还没被写"，而不是"已映射"。

### 39.3 客机侧数据仍然可信

客机计数与前两轮**逐位相同**：

```
sub_82A81080 = 210160   sub_82CFC648 = 9708    sub_8240A7E8 = 20446
sub_82465EC0 = 4        sub_82CC6478 = 1        sub_829FD808 = 0
fn_watch_total = 627760
```

⇒ **探针故障没有影响客机行为。**
区分「仪器坏了」和「被测对象变了」靠的就是这个对照。

### 39.4 处置

探针收窄回只读那**一个**已被证明可读的词（`*(u32*)0x832E6404`），
外加"首次稳定读数后停止"（`table_scanned`），避免探针反过来淹掉它所在的日志。

### 39.5 方法论：判"探针没输出"之前，先看别的日志

一轮"什么**都**没有"有两种完全不同的可能：
**仪器没触发**，或 **仪器自己死了**。
区分办法是看同一轮里**其它探针有没有输出**——
census 有 6.1 MB 而 crash / imports / hostptr 全空，
这个组合本身就是"诊断子系统哑了"的指纹。

⇒ **判据不是「这个探针没输出」，而是「是不是只有它没输出」。**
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