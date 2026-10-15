import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 32. 【★作废·纠正】"sub_82A81080/82A810A0/82A83318 精确自旋，永不返回"

上一节把这个写成了根因。**三项断言全错**，本节逐条纠正，证据来自
spin47-20261007-201948 这一轮。

### 32.1 纠正一：三个函数结构上不可能循环

直接读重编译源码（`DEFINE_REX_FUNC` 定义行，非二手转述）：

| 函数 | 定义位置 | 行数 | 结构 |
|---|---|---:|---|
| `sub_82A81080` | `pinyon_shift_recomp.84.cpp:19399` | 19 | 直线，单 `blr`，**零回边** |
| `sub_82A810A0` | `pinyon_shift_recomp.76.cpp:20232` | 18 | 直线，单 `blr`，**零回边** |
| `sub_82A83318` | `pinyon_shift_recomp.166.cpp:20663` | 16 | 直线，单 `blr`，**零回边** |

三者都是十来条指令的叶函数，没有 `goto`、没有回边。**没有回边 = 结构上不可能自旋。**

### 32.2 纠正二："一字不差 2446" 是错的

FN-WATCH 末块（`fh1_call_census.log` 第 77354 行起）实测：

```
sub_82A81080   entries=2693
sub_82A810A0   entries=2446
sub_82A83318   entries=2446
```

**2693 − 2446 = 247，这个差值本身就是守卫结构的指纹。** 调用方
`sub_82CFC648`（`pinyon_shift_recomp.123.cpp:27108`）的 `loc_82CFC68C`：

```c
r30 = 下一个字节
if (r26 != 0) goto skip;                              // r26 = r5 & 0xFF
r3 = sub_82A81080(byte); if (!r3) goto skip;          // 每轮都调
r3 = sub_82A810A0(byte); if (!r3) goto skip;          // 前者非 0 才调
r3 = sub_82A83318(byte);                              // 再上一层
```

**"前一个非 0 才调下一个"的链式守卫，本来就会产生递增的调用次数。**
相等只说明每个过了第一道门的都过了第二道门。

### 32.3 纠正三：速率完全不支持"自旋"

报告块 16 → 44（22 → 1644，约 39 秒）⇒ **约 41 次/秒**。这是低频叶函数。

崩溃日志（`fh1_crash.log`）里主线程整轮在 **20+ 个不同代码地址**之间移动，
`r30` 携带 ASCII 字母（0x45=E、0x4D=M、0x53=S、0x48=H、0x52=R、0x4E=N），
`r31` 单调下移 `0x820062xx → 0x82005Fxx`。而 `sub_82A83318` 是 ASCII 折叠
（A-Z 65..90 加 32），`sub_82A81080`/`82A810A0` 是查一张 u16 字符类表。
**客机在逐字符解析文本。**

### 32.4 顺带作废："13 函数周期"

FN-WATCH 直接打脸：`sub_824CEE68`=0、`sub_824CA238`=0、`sub_824C1608`=0。
**cycle[8][9][10] 整轮从未进入，不存在 13 函数周期。**

### 32.5 方法论教训

**同步的统计量不能当结构用。** 要判"是不是循环"，去函数体里找回边
（`goto` / back-edge），十秒钟的事，比任何统计推断都硬。

---

## 33. 仍然成立的四条（都有阳性对照）

1. **图形启动从未到达**：`sub_829FD808`=0、`sub_829EE7B8`=0、`sub_82DCEC28`=0，
   90 秒内零次。
2. **线程 F8000374 静止**：50/50 次采样全在 `82465EF8`，而 `sub_82465EC0`
   整轮 `entries=1` ⇒ **单次进入、永不返回的等待**。
3. **守卫在重试，工作只跑了一次**：`sub_8240A7E8`（守卫）=127，
   `sub_82CC6478`（35×244 初始化表）=**1**。
4. **作业队列无驱动方**（前节结论，未受影响）：`sub_82A74820`=0、
   `sub_82A746F8`=0、`sub_82A7A280`=0。

---

## 34. fnw48：用一个数分开两种机制

`sub_82CFC648` 每次调用都能给 `sub_82A81080` 贡献**任意多个**条目
（它的循环可以走很久），所以它和 2693 的比值是决定性的：

| 观测 | 含义 |
|---|---|
| `sub_82CFC648` **远小于** 2693 | 它在自己内部自旋，`loc_82CFC68C` 不终止 |
| `sub_82CFC648` **≈** 2693 | 每次调用约一次映射操作，问题在**调用方** |
| `sub_82CFC648` **大于** 2693 | 多数调用在映射前就退出（r26≠0 / r3==0 / 首字节即 NUL） |

循环只在 `*(r31+1) == 0`（NUL）时终止，所以"内部自旋"的假设会指向
**"这段字符串没有终止符"**。

### 34.1 加表时踩到的两件事（都值得记）

**(a) 校验器自己漂移了。** `fnwatch-name-check.py` 里存的是 kFnWatch 的
**手抄副本**（注释写"Exactly the table added to..."），只含最早的 14 个名字，
而真实表已经 47 行 —— 校验器一直在对着副本打转，从没看过新增的行。
**已改成直读 `fh1_switch_main_extdata.cpp` 的表体**，现在报 55 行。

**(b) 我又手打了两个名字。** 从崩溃日志 `lr` 列抄了 `sub_82C06CB4`、
`sub_82C01E0C` —— **那是地址，不是函数名**，两行都会永远输出 0。
修好校验器后它当场抓出这两行 MISS。用注册表反查真名：

| 观测到的 lr | 真正的主人 |
|---|---|
| `0x82C06CB4` | `sub_82C06AD8` |
| `0x82C01E0C` | `sub_82C01D80` ← 早前链路里 `sub_82CFC648` 的**直接调用方** |

另外补了 `sub_82CFCED0`（拥有 0x82CFCF10/F24/ED8）、`sub_82CFC5E0`
（拥有 0x82CFC620）、`sub_82D78578`（81080 的另一个调用方，tokenizer，
扫 `*`(42) 与 `=`(61)）、`sub_82A81100`、`sub_82A83330`。
**55 个名字全部通过 "是真实注册符号" 校验。**

### 34.2 待查（未定性）

`0x82005Fxx` 比符号表里最低的函数地址 `0x823E0000` 还低 **1.99 MB**。
但注册表只收有符号名的函数，**这不能证明那里没有代码**。
XEX2 的段表在明文区取不到（该文件是 `XEX2` 头，`XENO` 路径和 0x4000 的
明文 PE 路径都不通），定性需要另找途径。
"""


def main():
    if not os.path.exists(DOC):
        print("MISSING:", DOC)
        return 2
    before = os.path.getsize(DOC)
    with open(DOC, "rb") as fh:
        raw = fh.read()
    if raw.startswith(b"\xef\xbb\xbf"):
        print("REFUSING: file already has a BOM")
        return 1
    if b"\r\n" in raw:
        print("REFUSING: file already contains CRLF")
        return 1
    nb = raw.count(b"\n")
    print("before: %d B  %d lines  ends-with-LF=%s" % (before, nb, raw.endswith(b"\n")))

    data = CONTENT.encode("utf-8")
    assert b"\r" not in data, "content must be pure LF"
    assert not data.startswith(b"\xef\xbb\xbf")

    with open(DOC, "ab") as fh:
        fh.write(data)

    after = os.path.getsize(DOC)
    with open(DOC, "rb") as fh:
        check = fh.read()
    ok_prefix = check[:before] == raw
    ok_suffix = check[before:] == data
    print("after : %d B  %d lines" % (after, check.count(b"\n")))
    print("delta : %d B (expected %d)" % (after - before, len(data)))
    print("append-only verified (prefix identical): %s" % ok_prefix)
    print("appended bytes identical             : %s" % ok_suffix)
    print("no BOM: %s   pure LF: %s" % (not check.startswith(b"\xef\xbb\xbf"), b"\r" not in check))
    return 0 if (ok_prefix and ok_suffix and after - before == len(data)) else 1


if __name__ == "__main__":
    sys.exit(main())