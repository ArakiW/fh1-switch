
### 15. 【第三次更正】「NULL 扫描是客机的死因」也不成立——它是宿主侧读的

第 11 节的判决是「客机拿到 NULL 后陷入无界扫描」。**探针装上后，这个判决被自己的数据推翻了。**

**探针这一轮抓到的（`sweeplow-20261006-20261006-163911`）：**
```
SWEEP-LOW total=0 ring=64      （前 16 拍）
SWEEP-LOW total=2 ring=64      （之后每拍）
SWEEP-LOW seq=1 fn=__savegprlr_25 addr=00000000
SWEEP-LOW seq=2 fn=__savegprlr_25 addr=00000004
```

**整个 120 秒只有 2 次低地址读**（0x0 与 0x4，4 字节步长，来自一个 CRT 存寄存器桩）。
而 Eden 记的是从 `0x1` 开始、每 1.6 ms +1、持续 257 秒的连续字节读。
**两者对不上。**

**再加上 PCH 里 2026-10-05 就写下的那条实测记录**：
> "with BOTH macros instrumented the probe still reported hits=0 while the guest was
> demonstrably reading inside the window. **The reads come from neither macro.**
> Keeping it cost 2.1 MB of NRO for nothing, so it was removed."

⇒ **那个扫读既不走 `REX_LOAD_U8`，也不走 `REX_MM_LOAD_U8`，连上一条 lane 已经试过的两个 U32 宏也不是。**
**它是宿主侧发起的读**——某段代码经 Eden 的 `Memory` 模型按客机地址读，从 0 往上走。

**日志里的 +1 是抽样，不是真实步长。** Eden 的 `log_filter` 默认是
`*:Info,HW.Memory:Critical`，只有关键级的内存事件落盘；
从 `0x1` 到 `0x10` 走了 257 秒，真实步进比日志密得多
（PCH 注释记的上一次同类扫读是 **228 次/秒**）。

**也排除了我自己的探针**：`fh1_guest_gap` 扫的是
`FH1_GUEST_GAP_LO..HI`、`a += 4096`（`fh1_guest_gap_probe.cpp:245`），
那是 `0x3002xxxx` 区段，步长 4096，不是 `0x1`、不是 +1。

**⇒ 作废第 11 节的「根因」判决。** 仍然成立的事实只有：
- 客机在 ~40 s 内完成 1,073,520 次函数进入、70,403 次间接调用、**建出 5 个线程**
- 从 t=43.47 s 起有一个**宿主侧**的读者在按客机地址从 0 往上逐字节读，持续到轮次结束
- `PC-SAMPLE entries` / `all_indirect` 在第 26/227 拍停止增长
- 图形 bring-up 四个函数（`829FD808`/`829FD1D8`/`829EE7B8`/`82DCEC28`）全程 0 命中

**「客机为什么停在那里」这个问题目前仍然没有答案**，
而且现在多了一条明确的负结论：**别再往 `REX_LOAD_*` / `REX_MM_LOAD_*` 上加探针了，
那条路已经被实测走死。**

**下一步该往哪查**：那个宿主侧读者是谁。
`Unmapped Read` 来自 Eden 的 `core/memory.cpp:624`，调用方是
rexglue 的 `Memory`（`xmemory.cpp:267` 的 `AccessViolationCallback` 与
`mmio_handler.cpp:382`），**不是**重编译客机的宏。
⇒ 需要在**宿主侧**沿 `Memory::Read*` 反查调用方，
而不是继续在重编译客机的访存宏上加窗口。
