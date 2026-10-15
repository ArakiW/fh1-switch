---

## 2026-10-07 追记 · Lane H 判决：**那 30,962 次「风暴」是我们自己的宿主代码，不是客机**

`eden-test/_scratch/laneH-gpuptr.md`。**这一节推翻上一节的核心判断，必须记在最显眼处。**

### 载荷事实（自己复核过，`eden-test/_scratch/bitwidth.py`）

```
0x0021E0B3BFE0  bits=38  fits_u32=False   (135.5 GB)
0x0021E0B3C010  bits=38  fits_u32=False
0x0021E0B3C018  bits=38  fits_u32=False
0x0021E0B3C028  bits=38  fits_u32=False
0x002122850D20  bits=38  fits_u32=False   (132.5 GB)
0x00212288ABB0  bits=38  fits_u32=False
```

**32 位 PowerPC 客机寄存器装不下 38 位地址。** 客机 RAM 上界是 `0x9FFFFFFF`。

⇒ **触发 `Unmapped` 的不是重编译的客机代码，是我们自己的 aarch64 NRO 宿主代码**，
Eden 的 MMU 把它的访问记成了「未映射」。

⇒ **那 30,962 次访问全是探针自己制造的。**
连 `NULL+0x8/0x10/0x20` 那 1,995 次**也是宿主侧的，不是客机**。
**客机从头到尾没做过这些访问。**

### 这同时解释了 170 倍减速

判决轮客机只有 ~1,300 次/秒（对比前两轮 ~26,800 次/秒），
**原因不是客机变慢了，是我们自己的探针在做 30,962 次会触发 Eden 访问违例路径的内存访问**。

**⇒ 这是本项目早就写下的纪律被自己违反：**
> 「探针不能改变被测行为；绝不在热路径写 SD（曾打死运行）」

以及 `xobject.cpp:694-695` 里上一位 session 留下的同款警告：
> 「a probe that can starve the thing it measures is worse than none」

**⇒ 在把这批探针关掉之前，判决轮的 guest 侧数字（entries 15,548、速率 ~1,300/s）
全部不可信——尺子自己把被测物压垮了。**

### 故障带的形状

```
跨度 0x21E0B3BFE0..0x21E0B3C028 = 73 字节 = 9 个 8 字节槽
在我们自己的 deko3d 宿主带上方 3.4 GB
每 ~150-160 ms 一轮（与我先前测到的 NULL/宿主指针交替节奏吻合）
```

**⇒ 这是一条 9 个指针大小成员的小结构体，被某条 ~150 ms 的宿主线程周期性地走一遍。**
它不是「泄漏进客机内存的字段」，**是宿主侧一次结构体遍历**。

### GPU/deko3d 路径：干净否定

Lane H 排除了我指定的最后一个方向，三条独立闭合：

1. `deko3d_graphics_system.cpp:80-89` `SetupGuestGpu`（唯一向客机注册 GPU 服务的钩子）
   是**完全的空实现**：`(void)function_dispatcher; (void)kernel_state;`。**没有任何 `dk*` 句柄被交出去。**
2. 我们只覆盖 4 个方法；`InitializeRingBuffer` / `SetInterruptCallback` /
   `EnableReadPointerWriteBack` 保持默认空实现（`interfaces/graphics.h:61-72`）——**环形缓冲根本没建立**，
   所以不存在「宿主环形缓冲地址被送给客机」这回事。
3. `deko3d_init.cpp:394-398`：`dkMemBlockGetCpuAddr()` 全树只出现一次，
   是 shader 代码 memcpy 的**目的**地址，**从不作为值被存下**。

附带排除：Xenos `src/graphics` 的命令处理器**根本不在二进制里**
（`link-trace.sh:52` 丢 `graphics_plugin_main.o`、`:119` 丢 `xboxkrnl_video.o`，
`out/fh1-trace/` 里没有任何 `graphics_*.o`）；NVDRV 包装器从不运行
（`fh1_deko3d.log:36` `dkQueueCreate SKIPPED (headless)`）。

### 方法论记要（本轮最值钱的一条）

> **「某条日志说客机在干 X」之前，先问：X 的地址放得进客机寄存器吗？**

我今天先后用两个坏仪器（`is_host_pointer` 分类器、`snprintf` 截断）得出结论，
最后又被**一次位宽检查**推翻整节。**地址位宽是最便宜的证伪工具，却排最后才做。**

⇒ **纪律：拿到一个「客机在访问地址 A」的读数，第一步算 `A.bit_length()`
和客机地址空间上界。超过 32 位就说明这是宿主侧活动，立刻停止「泄漏进客机内存」的叙事。**

### 下一步

已派 Lane I：定位到底是哪个探针/心跳线程在走那个 9 槽结构体，
以及各自的关闭开关（`FH1_*` 宏 / 环境变量 / cfg），
以便做一次「逐个关掉探针」的控制组跑轮，把被污染的测量恢复成可信的。