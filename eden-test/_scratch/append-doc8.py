import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 42. 决定性判决：客机从不释放信号量（rel55 假阴性 → rel56 真判决）

### 42.1 ★先记一次假阴性：`REXKRNL_TRACE` 被日志等级过滤

`rel55` 在 `XSemaphore::ReleaseSemaphore` 与 `XEvent::Set` 里各加一条
`REXKRNL_TRACE`，跑出来 **0 次 / 0 次**，看起来正好回答了那个岔口。

阳性对照救下了它：

```
[ReleaseSemaphore] handle=   在 ELF 里: x1
[XEvent::Set] handle=        在 ELF 里: x1
[NtResumeThread]             在 ELF 里: x3     ← 同为 REXKRNL_TRACE
[NtResumeThread]  在日志里:   x0                ← 一次都没出现
```

**`REXKRNL_TRACE` 被这个构建的日志等级过滤掉。**日志里只有 `[debug]` /
`[warning]` / `[error]`。探针字符串确实在 ELF 里，`nm`/`strings` 都查得到 ——
**任何"探针装上了吗"的检查都会通过。**

改成 `REXKRNL_DEBUG`（有确凿证据能进日志：`XAM task (82A7A280) scheduled
asynchronously` 就是它打的），并把这条写进源码注释。

> 本项目已验证的输出通道清单：
> 自己 `Write()` 的 fd ✅ / `REXKRNL_DEBUG|WARNING|ERROR` ✅ /
> **`REXKRNL_TRACE` ❌ 被过滤** / 预编译对象里的埋点 ❌ **根本不重编译**
> （除非该 TU 在 `link-trace.sh` 的 REBUILD 清单里）。

### 42.2 ★真判决（rel56）

| 埋点 | 次数 |
|---|---:|
| **`XEvent::Set`** | **604** |
| **`ReleaseSemaphore`** | **0** |

`XSemaphore::ReleaseSemaphore` 是**三条释放路径唯一的汇合点**：

| 路径 | 位置 |
|---|---|
| `KeReleaseSemaphore` | `xboxkrnl_threading.cpp:851` |
| `NtReleaseSemaphore` | `xboxkrnl_threading.cpp:934` |
| 内部（对象销毁时） | `kernel_state.cpp:1118` |

**⇒ 客机大量置位事件，却一次都不释放任何信号量。这排除了"客机调了但我们吞了"。**
问题完全落在客机侧：有一条本该释放信号量的代码路径，永远没被执行到。

（为此把 `xsemaphore.cpp` / `xevent.cpp` 加进了 `link-trace.sh` 的 REBUILD 清单
并从预编译归档排除 —— 这两个 TU 原本用的是预编译 `.o`，改源码等于白改。）

### 42.3 ★句柄是每轮重新分配的，跨轮不可比

本轮日志里 `F80003C4` 出现 **0 次** —— 那是 watch54 那一轮的句柄。
句柄按进程内顺序分配，**换一轮数字就变**。
差点拿上一轮的 `F80003C4` 去查这一轮，从而得出"这个信号量根本没被创建"的假结论。

⇒ **凡是要跨轮比对句柄，先在同一轮里重新解析；引用句柄必须带轮次标签。**

### 42.4 顺带澄清：12 个 Thread 句柄 vs 7 次 Create —— 不是 bug

句柄表分配 12 个 Thread，而 `XT Create` 只有 7 次。差的 5 个是
**`XHostThread`**（ReXGlue 自己的宿主工作线程），它们继承 `XThread`、
构造时分配句柄，但走自己的 `host_fn`，**不经过 `XThread::Create()`**：

| 位置 | 用途 |
|---|---|
| `kernel_state.cpp:774` | dispatch 线程 |
| `audio_system.cpp:88` | 音频 worker |
| `xma_decoder.cpp:129` | XMA 解码 worker |
| `graphics_system.cpp:152` | vsync worker |
| `command_processor.cpp:141` | 命令处理器 worker |

7 + 5 = 12，**完全对上**。「5 个客机线程没被创建」的假设作废。

### 42.5 顺带发现的两个移植层桩

```c
// rexglue/src/kernel/xam/xam_task.cpp
u32 XamTaskSchedule_entry(...) {
  *handle_ptr = 12345;                 // ★ 硬编码假句柄
  ...  thread->Create(); ...
}
u32 XamTaskShouldExit_entry(u32 r3) { return 0; }        // ★ 恒 0 = 永不退出
u32 XamTaskCloseHandle_entry(u32 handle) { return X_STATUS_SUCCESS; }  // ★ 恒成功
```

已加注释记录其影响；**未修** —— 缺客机设置退出标志的 API，改返回值是猜。

### 42.6 原始 PPC 里那个自旋是真的

`sub_82C010A0` 里持锁后的一条自旋，**重编译生成的注释里带着原始指令**：

```c
23397	// lbz r11,-11(r10)      读标志字节
23401	// beq 0x82c01114       标志为 0 就跳过
23404	// b  0x82c01110        否则跳到
23405	goto loc_82C01110;    // b 0x82c01110（自己）
```

**⇒ 原始 PowerPC 里确实是无条件自分支，不是重编译器的错。**
（顺带结论：重编译产物每一行都带原始指令注释，怀疑翻译失真时**不必开 Ghidra**，
直接读注释即可；Ghidra 的独特价值在 xref，不在反编译。）

### 42.7 现状

| | |
|---|---|
| 主线程卡在全局构造表某项，`r4=-1` 无限等一个 Semaphore | ✅ 已闭合 |
| 该信号量全轮 0 次释放（**汇合点级别**确认） | ✅ |
| 客机会 Set 事件 604 次，却从不释放信号量 | ✅ 本节新增 |
| 临界区零竞争、7 个客机线程正常执行、drainer 已启动 | ✅ |
| `sub_82A74820`（生产者）entries=0、零调用点、非线程入口 | ✅ |
| **图形启动 `sub_829FD808` 从未到达** | ❌ 未解决 |

**下一刀**：找 `sub_82A74820` 的调用者 —— 现在已知"客机从不释放信号量"，
需要一个能解释"为什么没人走到那里"的机制。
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