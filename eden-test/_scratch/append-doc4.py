import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 37. exact49：可采信的阴性 + 两条必须纠正的归因

轮次 `exact49-20261007-214707`，**150 秒**（前两轮都是 90 秒），
NRO 132,952,120 B，构建 rc=0，跑轮 rc=0。

### 37.1 ★客机行为完全确定 —— 我上一条的"73 倍随机性"是错的

| 计数 | fnw48（90 s） | exact49（**150 s**） |
|---|---:|---:|
| `sub_82A81080` | 210,160 | **210,160** |
| `sub_82CFC648` | 9,708 | **9,708** |
| `sub_8240A7E8` | 20,446 | **20,446** |
| `sub_82465EC0` | 4 | **4** |
| `sub_82CC6478` | 1 | **1** |
| `sub_82A746F8` / `sub_82A7A280` | 1 / 1 | **1 / 1** |
| `sub_829FD808` | 0 | **0** |

**逐位相同。超时从 90 秒改成 150 秒，一个数都没变。**

⇒ 第 35 节里那个 73 倍（spin47 的 8,556 vs fnw48 的 627,760）**不是运行间随机**，
是 **spin47 与之后构建用了两份不同的 NRO**（spin47 的 `sub_82A81080`=2,693 vs 之后 210,160）。
**⇒ 今后比较两轮绝对值之前，必须先确认是同一个 NRO。**
另外：**延长超时不是变量**，真正该做的是扩大扫描范围。

### 37.2 CODE-EXACT 判决（不淘汰，可采信）

```
CODE-EXACT (monotonic, never evicted) ring_was=128 total=10897
  CODE-EXACT 82A74820 hits=0    job-queue producer
  CODE-EXACT 82A746F8 hits=0    drainer thread entry
  CODE-EXACT 82A7A280 hits=0    other frozen thread
  CODE-EXACT 82A73840 hits=0    2nd KeSetEvent caller
  CODE-EXACT 82A75328 hits=0    CONTROL-A: 5 textual call sites in recomp
  CODE-EXACT 82A7E930 hits=1    CONTROL-B: previously 22 .data hits
```

**CONTROL-A 选错了。** `sub_82A75328` 是**源码调用点**对照，
被直接 `bl` 调用的函数本来就不该出现在数据表里，它的 0 是**预期**而非仪器故障。
**数据表指针通道的正确对照是 CONTROL-B（`sub_82A7E930`），它 = 1，仪器是活的。**

⇒ **在扫描覆盖到的四个区间内，没有任何 32 位字等于那四个地址。**

覆盖账（这是"阴性只在这些区间内成立"）：
```
LIST v80000000.image  82000000-86000000 len=04000000 pass_window=00080000
LIST v40000000.heap  40000000-48000000 len=08000000
LIST v00000000.heap  82400000-86000000 len=03C00000
LIST v90000000.heap  90000000-94000000 len=04000000
```
**0x48000000–0x82000000 约 960 MB 从未扫描。**

### 37.3 ★ELF 字面量扫描也不成立（第四条废掉的通道）

扫 138.7 MiB 的 `fh1-switch.elf` 找 32 位小端字面量：

| 地址 | ELF 内出现 | 说明 |
|---|---:|---|
| `82A81080` | **0** | **对照-C：实测被调 210,160 次** |
| `82A74820` / `82A746F8` / `82A73840` | 2 / 2 / 2 | 来自**自身** `case 0xADDR:` dispatch |
| `82A7A280` | 1 | 同上（函数更短，case 标签更少） |
| `82A75328` | 2 | — |

**直接调用编译成 `bl` 重定位，地址不以字面量形式存在**（对照-C 为 0）。
而待查函数出现的那 1–2 次，来源是它们**自己函数体开头那条
`switch (rex_dispatch_address) { case 0xADDR: ... }`**。
⇒ **存在 ≠ 被引用。**

### 37.4 ★机制澄清：线程入口根本不走这些通道

`rexglue/src/system/xthread.cpp:834-858`：

```cpp
address = creation_params_.start_address;      // 原始线程分支
// The start_address points to a 32bit guest address, for which the function
// dispatcher maintains a lookup table to retrieve the host function pointer.
auto* runtime = Runtime::instance();
```

**线程入口地址是 `KeCreateThread` 的寄存器参数，由函数分发器解析成宿主函数指针。**
它不需要任何调用点，也不需要任何数据表条目 —— 那就是它正常的方式。

⇒ **`sub_82A746F8` / `sub_82A7A280` 的 entries=1 是真的，
「不可达」这个框架对它们是错的。**（它们的源码里也确认 `lbz r10,0(r3)`、
`cmplwi cr6,r11,42` 之类的线程体特征。）

只有 **`sub_82A74820`（生产者）** 是真的从未被调用：
零调用点、四个区间内零指针字面量、也不是任何线程入口。

### 37.5 阴性判定：第五件「扫描通道与被测对象是否同类」

已有四件：仪器活 / 覆盖完整 / 已知对象在场 / **输出通道不得有损**（36.5 节补的）。
本节补第五件：

> **判「不可达」之前，先问这个角色是不是线程入口 / 回调 / vtable 项。**
> 这类角色的可达性**只由运行时传参决定**，静态扫描对它们**结构性无效**——
> 不是"扫得不够"。

以及：**对照必须与被测通道同类。**
用「5 个调用点」的函数去做数据表指针扫描的对照，它必然报 0，那是预期。

### 37.6 下一步

1. **`sub_82A74820` 为什么该被调用却没被调用。** 它不是线程入口、
   无调用点、四区间内无指针 —— 需要在**原始 XEX 的调用图**里找它的 caller，
   而那需要解密后的映像（XEX2 段表与代码都取不到明文）。
   可行替代：查 `fh1_imports.log` 里有没有对应的导出/内核入口，
   或查客机是否通过 `blr` 经由某个 XENOS thunk 表间接调它。
2. **扩展指针扫描到 0x48000000–0x82000000**，把那 960 MB 的空白补上。
3. 主线程等的是 **Semaphore F80003C4**，与作业队列无关 —— 这条线要单独追。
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
    print("append-only: %s   bytes identical: %s" % (ok_pre, ok_suf))
    print("no BOM: %s   CR bytes: %d" % (not check.startswith(b"\xef\xbb\xbf"), check.count(b"\r")))
    return 0 if (ok_pre and ok_suf and after - before == len(data) and check.count(b"\r") == 0) else 1


if __name__ == "__main__":
    sys.exit(main())