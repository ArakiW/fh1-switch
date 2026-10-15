import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 44. ★★第 43 节作废：静态初始化器不是原因

第 43 节断言「`sub_82A74820` 是静态初始化器，挂在 46,568 项构造表的第 N 项上，
执行永远到不了」。**这个断言错了。**

用**已验证**的 `DELTA = 0x82000000` 去查那张表：

```
walk table 0x831F0010..0x8321D7B0 : 46,568 words, 10,074 non-zero
   8255AE80  at NONE
 82A7C738  at NONE
   82A74820  at NONE
```

三个目标**一个都不在那张表里**。而 `sub_82A74820` 的注册表在 guest
`0x832968B4`，位于那张表上界（`0x8321D7B0`）**之上**，是完全独立的另一张表。

⇒ 第 43 节的整条因果链作废。

## 45. 基址终于校准对了（此前所有地址结论都建立在这个错误上）

我先后用了两个基址：

| 基址 | 来源 | 结果 |
|---|---|---|
| `0x81BE0000` | **假设**「那段反汇编看起来像 PPC」 | 偏了 128 KB |
| **`0x82000000`** | **硬地标** | 正确 |

地标取 `sub_823E0000` 的首指令 `lwz r11,4(r3)`（编码 `0x81630004`）——
该词在映像中出现 50 次，**第一次出现在文件 `0x03E0000`**，
`0x823E0000 − 0x03E0000 = 0x8200000`，位置精确吻合。

**⇒ 映射就是 `guest = 文件偏移 + ImageBase`，线性，一点都不绕。
我早就在 PE 头里读到过 `ImageBase = 0x82000000`，却从没试过这个最自然的映射。**

## 46. 真正阻塞点的完整链条

```
sub_82A7C738  遍历构造表 → bctrl
    └─ 某一项 → sub_8255AE80
         ├─ ① sub_82C01E88(r3=0x832E6450, r4=0x8201D564)
         ├─ ② sub_82D6AE08(r3, 1)
         ├─ ③ sub_82C00F80(r3, 0x40000)      ← 只写 *(r3+8)
         ├─ ④ sub_82C01038(r3, 0x8255AE10, 0)  ← ★ 第四个参数是函数指针
         │      └─ mr r5, r11                 ← r11 = 0x8255AE10
         │      └─ bl sub_82A72890            ← 线程创建
         └─ ⑤ NtWait(*(u32*)0x832E6404, INFINITE)   ← 永远不返回
```

而 `sub_8255AE10`（线程入口，`r133.cpp:3659`）：

```c
lis  r11, -31954;         // 0x832E0000
li   r4, 1;
addi r3, r11, 25604;      // 0x832E6404  ← 被等的槽位
bl   sub_82C00E50;        // ★ 建信号量
```

**⇒ 这是「起一个异步任务，然后等它」的模式。
我此前把第 ④ 步当成普通的数据参数，完全错了 —— 它传的是函数指针。**

## 47. 还有三个平级函数碰同一个槽位

`0x832E6404` 在 **4 个不同 TU** 里被物化：

| TU | 行 | 角色 |
|---|---:|---|
| `r186.cpp` | 4019 → 4065 | `sub_8255AE80` —— 等待者 |
| `r133.cpp` | 3661 → 3665 | `sub_8255AE10` —— 创建者 |
| `r160.cpp` | 40656 → 40691 | `sub_8315E3A0` ← 未知 |
| `r176.cpp` | 43130 → 43147 | `sub_831DAD80` ← 未知 |

**⇒ 写入者不在等待者的调用链上，在这三个平级函数里。**
栈回溯对回答「谁在等」很好，对「谁在写」完全无能为力。

## 48. 本次调查的权威现状已单独成文

**`docs/INVESTIGATION-STATUS.md`** —— 12 条已确立事实、12 条已证伪结论、
工具链清单、下一步。**读那份，不要读本文第 32–43 节的中间结论。**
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