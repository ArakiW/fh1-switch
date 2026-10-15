
### 11. 【重大更正 + 真正的死因】不是「缺函数」，是客机拿到 NULL 后陷入无界内存扫描

**本节作废第 9、10 两节的核心结论。** 更正链条如下，这也是本项目里
「测量判据自身出错」的第三例（前两例：`s.addr = *p`、单 TU 漏传宏）。

**（1）第 10 节的「数据表」推断是错的，且依据本身是恒真的。**
我说「100% 的间距是 4 的倍数 ⇒ 是数据表」。**PPC 指令本来就 4 字节对齐，
任何一组客机代码地址都满足这一条**——它不携带任何信息。
真正有信息量的只有「0x831E 簇 276/299 个间隔恰为 16 字节」这一条。

**（2）第 9 节的「383 个函数没有编译体」是纯误报。**
`missing-funcs.py:60-65` 把每个 `bl` 目标一律映射成 `sub_<地址>` 再查
`DEFINE_REX_FUNC` 集合。凡是**绑定符号名不是 `sub_<addr>`** 的目标都会误判。
权威派发表 `pinyon_shift_register.cpp`（20.9 MB）里这 383 个**全部有实现**：

```
registrar->SetFunction(0x82A7DE04, __savegprlr_27);
registrar->SetFunction(0x82A7DE08, __savegprlr_28);
registrar->SetFunction(0x82A7DE0C, __savegprlr_29);      ← 客机的死点
```
- 299 个（全部 0x831Exxxx）→ `__imp__RtlEnterCriticalSection` 等 XDK/kernel thunk
- 84 个（全部 0x82A7xxxx）→ `__savegprlr_29` / `__savefpr_15` / `__savevmx_124` 等 CRT 桩
- **`sub_*` 一个都没有**
且这些符号都有 `DEFINE_REX_FUNC`（如 `__savegprlr_29` 在 `recomp.72.cpp:18928`，
只有 5 条指令就 `blr`）。**`0x82A7DE0C` 就是 `__savegprlr_29` 本身。**

**（3）`missing-funcs.tsv` 这份工作表作废**，不要照它施工。

**（4）工具陷阱（务必记住）**：
**ripgrep 在目录级搜索会静默跳过那 236 个 ~1.1 MB 的 `pinyon_shift_recomp.*.cpp`。**
我据此得出「`DEFINE_REX_FUNC(sub_82A7DE0C)` = 0」的错误结论，并把它当成重大发现。
必须用 `.NET [System.IO.File]::ReadLines()` 逐文件全量扫才能拿到真值
（`DEFINE_REX_FUNC` 实际 76,502 个，与 census 吻合）。

---

**【真正的死因】** 客机拿到一个 NULL 基址，掉进无界正向扫描：

```
[t= 43.466873] Unmapped Read8 @ 0x0000000000000001
[t= 43.468448] Unmapped Read8 @ 0x0000000000000002
[t= 43.470225] Unmapped Read8 @ 0x0000000000000003
   … 每秒约 3 次，一直持续到
[t=300.290296] Unmapped Read8 @ 0x0000000000000010   ← 整轮结束
```

**从地址 1 开始、每次 +1、逐字节、无限进行，扫了 257 秒。**
这是 `for (p = base; *p; p++)` 而 `base == 0` 的形状——
**对一个 NULL 指针做 NUL 终止字符串/数组遍历。**

**时间线完全自洽：**

| 时刻 | 事件 |
|---|---|
| 0 – ~40 s | 客机正常初始化，执行 1,073,520 次函数进入、70,403 次间接调用 |
| 第 26/227 个采样段 | `PC-SAMPLE entries` **停止增长**（1,073,520 冻结） |
| t=43.47 s | 开始从地址 1 逐字节上扫，**此后永不停止** |
| t=43 – 300 s | 宿主 217 个 `alive` 心跳照常，客机零进展 |

**为什么函数入口级 PC 环看不见它**：扫描循环体不调用任何新函数，
所以既不增加 `entries` 也不增加 `all_indirect`。
**「计数器冻结」在这里不是仪表故障，而是「客机不再进入新函数」的真实读数。**

**`sub_82CBCC58`（客机最后进入的有名函数）不是元凶**：
它是顶点/图元处理（`lhz` 读 r6 结构的 u16 字段、`mulli 40` 40 字节步长、
`sth` 写回 r6、`divwu`），且在 `__savegprlr_29` 返回后继续正常往下执行。
扫描是 Read8（字节），而它做的是 Read16。

**⇒ 修的目标变得很具体**：**找出在 t≈40 s 时把一个 NULL 指针交给客机的那一处。**
现在需要的探针是**访存级**的（`REX_LOAD_*` / `REX_STORE_*` 的地址与发起函数），
而不是函数入口环——入口环结构上就看不见循环体内的死。

**清理**：`eden-test/_scratch/missing-funcs.tsv` 与
`missing-funcs.py` 应删除或标注作废，避免下一次有人照它施工。
