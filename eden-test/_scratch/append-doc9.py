import os, sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"

CONTENT = """
---

## 43. ★★★ 根因闭合：静态初始化器永远走不到（映像 dump 一击命中）

### 43.1 拿到明文映像

`xex_module.cpp` 里 `ReadImage()` 之后映像已解密解压在
`memory()->TranslateVirtual(base_address_)`，`ReadPEHeaders()` 还验证过 MZ。
加了编译期门控的 dump（`FH1_DUMP_IMAGE`，路径按基址命名，避免 facade 互相覆盖）：

```
FH1_DUMP_IMAGE wrote 23199744 of 23199744 bytes from 2181038080 to sdmc:/fh1_image_82000000.bin (MZ=4D5A)
FH1_DUMP_IMAGE wrote  2818048 of  2818048 bytes from 2281701376 to sdmc:/fh1_image_88000000.bin (MZ=4D5A)
```

23,199,744 B = `0x1620000` = `REX_IMAGE_SIZE`，**精确相等**。
**不需要解密 XEX2 —— 明文就在内存里。**

### 43.2 顺手解掉了卡很久的 PE 段表

**XEX2 的 PE 头是小端的**（`F201` LE = `0x01F2` = IMAGE_FILE_MACHINE_POWERPC，
`0B01` LE = `0x010B` = PE32）。我先前按大端读，得到 3584 个段之类的垃圾。

14 个段：`.rdata` 0x600 / `.pdata` 0x366E00 / **`.text` 0x3E0000**（正好
`REX_CODE_BASE` − `REX_IMAGE_BASE`）/ `.data` 0x11F0000 → **客机 0x831F0000** /
`.edata` 0x1520000 / `.reloc` 0x1540200 …

### 43.3 ★表在哪：`sub_82A74820` 被静态注册了 11 次

全映像按 **PPC 大端**搜 4 字节地址字面量：

```
832A0A80  00000000
832A0A84  83296884
832A0A8C  FFFFFFFF
832A0A98  00100000
832A0A9C  00020000
832A0AA0  00010000
832A0AB0  82A737B8   <== sub_82A737B8   ← 表头
832A0AB4  82A74820   <== sub_82A74820
832A0AB8  82A74820   <== ... 连续 11 次，0xAB4..0xADC
832A0AD8  831EDE4C                      ← 一条数据指针，非代码
832A0AE0  82A78788 / 82A75A28 / 82A77648 / 82A781F8 / ...  ← 后面接着第二张 0x82A7xxxx 表
```

表在 `.data`（偏移 0xB0AB4 < RawSize 0xEF000，**文件里有，不是零填充**）。

### 43.4 ★xref：表基址 0x832A0AB0 全映像只有 2 个引用，都在 .rdata

```
8234E4BC  832A0AB0   <<< 指向构造表
8234E4D0  8234E4D4   （自指针）
8234E4D4  8234E4E0
8234E4D8  822DF538
8234E4E0  832A0AB0   <<< 第二条
8234E4E4  00000001
8234E4EC  FFFFFFFF
8234E508  832A0AF8   ← 指向第二张表
```

每条 36 字节、带自指针与大小字段、指针指向构造表 —— **C++ 静态初始化注册表的形状**。

### 43.5 ★★完整的因果链

```
客机静态初始化表 0x831F0010（46,568 项）
        │
        └─ sub_82A7C738  逐条执行（循环体里的间接调用 = `b 0x82A7c7f0` 等）
              └─ sub_8255AE80  ← 第 N 项
                    ├─ 四次资源初始化调用
                    └─ NtWaitForSingleObjectEx(*(u32*)0x832E6404 = Semaphore, INFINITE)
                              │
                              └─ 永不返回 ⇒ 第 N+1 项及之后全部不执行
                                    │
                                    └─ 其中包括被注册了 11 次的 sub_82A74820
```

**`sub_82A74820` 是一个静态初始化器：注册存在，但执行永远到不了。**

### 43.6 ★★最重要的教训：我的运行时探针给的是假阴性

| | |
|---|---|
| CODE-EXACT（不淘汰、单调累加、仪器已验证活） | `sub_82A74820` **0 命中** |
| 磁盘上的权威映像 | `sub_82A74820` **11 处引用** |

**⇒ 同一个事实，一个探针说"不存在"，权威数据说"存在 11 次"。**
门限没问题（`kGuestCodeLo/Hi = 0x80000000..0x8C000000`，地址在内），
数据在扫描区间内（0x82000000–0x86000000）且文件里有。
**那就是探针没扫到 —— 而我当时正准备把"0 命中"写成结论。**

**静态扫描对"由初始化表驱动的间接调用"是结构性盲区**：
源码里没有 `bl`、数据表里是指针字面量、而运行时探针又可能扫漏。
**要回答这类问题，最短路径是拿到映像直接扫，而不是叠第五个运行时探针。**

### 43.7 下一步

**在知道"谁本该释放那个信号量"之前不动手。**
盲改等待条件会把一个确定的死等换成未定义行为。

1. 读 `sub_8255AE80` 前面四次初始化调用（`sub_82C01E88` / `sub_82D6AE08` /
   `sub_82C00F80` / `sub_82C01038`），判定那个 Semaphore 属于哪个子系统
2. 若它属于作业队列，则释放者就是被卡住的 `sub_82A74820` ⇒ 循环依赖成立，
   要解的是"为什么第 N 项必须等一个第 N+k 项才会释放的东西"
3. 交叉验证：第 N 项在 46,568 项表里的下标 + `0x832A0AB0` 那张表在注册数组里的
   记录下标，看两者是否有可解释的先后关系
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