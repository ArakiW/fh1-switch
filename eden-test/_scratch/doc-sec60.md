
---

## 60. Agent team 交叉审查：两处推翻我的前提，一处推翻我的结论

四个 bot 并行审（架构师 / 上游核实员 / 图形链路分析师 / 探针审计员）。
交叉审查的价值不在于「多几双眼睛」，而在于**它们读了我没读的上游源码，
因而否掉了我基于本地数据下的两条结论**。

### 60.1 ★ 我的结论错了：ReXGlue **完全不做基址重定位**

第 59 节我写过「`.bss` 里的虚表是 **XEX 装载器**在加载期重定位填入的」。
**这是错的。**

上游核实员（`rexglue/rexglue-sdk` @ `v0.10.0` = `f5337cdc`，全仓逐行核实）：

- `xex_module.cpp:505-523 / 567-578 / 709-722`（未压缩 / 基本压缩 / LZX）
  对映像内存的动作只有**分配 + `memset(0)` + `memcpy` / `aes_decrypt` / `lzx_decompress`**
- `ReadPEHeaders()`（`:740`）**只记录**段信息，不搬数据（`:814-824`）
- `LoadContinue()`（`:921`）四件事——扫 CODE 页算 low/high、`SetupLibraryImports`、
  设页保护、`PopulateBinaryData`——**没有一件是重定位**
- 全仓搜 `reloc`（不区分大小写）**恰好 5 条**：1 条注释
  （`xex_module.cpp:790` 的 `// BASERELOC`，代码从不消费）、1 条导出符号、
  1 条对应 stub、**2 条是假阳性**（`XLFPoolAcquireLock` 里 `...Acqui`+`reLoc`+`k`）
- `thirdparty/pe/pe_image.h:612-618` 确实定义了 `IMAGE_BASE_RELOCATION`，
  但**没有任何代码引用它**

装载期唯一往映像写的两类数据（`SetupLibraryImports`，`xex_module.cpp:1059-1140`）：
**变量导入**（`:1105` 把宿主符号地址写进去）和**函数导入 thunk 地址**
（`:1116-1119` **只记录，一个字节都不写**）。

⇒ **二分落在「guest 运行期自己填」。** 装载器没有任何机会也没有任何代码路径去填虚表。

**顺带解决了另一件我以为要靠运行期才能查的事** —— 间接调用的真实机制是
`resources/templates/codegen/_indirect_call.inja:19-20`：

```c
#define REX_LOOKUP_FUNC(x, y) \
  (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))
```

**虚表槽里存的是 32 位客机地址**（如 `0x8315E8A8`），**不是宿主函数指针**；
宿主指针是**调用那一刻**才用这个客机地址做下标，从
`image_base + image_size`（`xmemory.cpp:790`，**在映像之外**）处的派发表里取出来的。

⇒ 我 fnw62 跑出的 `HIT image.data addr=831F780C` **是对的**（我搜的正是这个字面值）；
但我此前那次 `NO HIT` 之所以全空，是因为我搜的三个区域里**不包含映像外那块派发表**
（它在 `0x82000000 + image_size ≈ 0x8362xxxx`，而我扫的是
`0x82A60000–0x83400000` / `0x30000000` / `0x02E00000`）。
**这次 NO HIT 确实是「不在我扫的范围里」，而不是瞄错目标** —— 但结论一样：需要扫那块。

### 60.2 ★ 我给团队的前提错了：「Xenos 包处理器未开始，约 1500 LOC」

图形链路分析师核实：**ReXGlue 0.10.0 已经自带整套 Xenia 移植的 PM4 处理器** ——
`src/graphics/command_processor.cpp` 61 KB、`primitive_processor.cpp` 79 KB、
`pipeline/` 全套。`CommandProcessor` 的关键节点全部有行号
（`:200 WorkerThreadMain`、`:330 UpdateWritePointer`、`:615 ExecutePrimaryBuffer`、
`:665 ExecutePacket`、`:929 XE_SWAP`、`:1285/1406/1423 Draw/DRAW_INDX/DRAW_INDX_2`）。

**真正缺的是 Switch 后端** —— 上游自己在 `src/graphics/switch/CMakeLists.txt`
里列了 7 个待补文件和「4-6 周」估算。

⚠️ 我此前把「M4 Xenos 包处理器 ~1500 LOC 未开始」当成待办项列了很多轮，
**这条待办本身描述错了工作量**。正确表述是「接上已有的 CP，实现 Switch 侧后端」。

### 60.3 ★★ 最重要的一条：即使解除死锁，图形启动也会**静默失败**

`graphics_system()` 在 Switch 上**大概率恒为 nullptr**，理由有三条独立证据：

1. **`plugin_main.cpp` 只有 `d3d12` / `vulkan` 两个分支，没有 switch 分支**
   （`src/graphics/plugin_main.cpp`，工厂末尾 `REXLOG_ERROR` 后 `return nullptr`）。
   `SwitchGraphicsSystem` 在全 SDK 树里**没有任何调用点**。
2. **`LoadGpuPlugin` 从「可执行文件所在目录」加载动态库**
   （`src/system/gpu_plugin_loader.cpp:58`，文件名形如 `librexgpu-xenos.so`，`:43`）。
   **NRO 不是 `.exe`，这条路在 Switch 上不成立。**
3. **`SwitchGraphicsSystem` 本体印证**：`CreateCommandProcessor` **`return nullptr;`**；
   `SetupPresentation` 只 `return X_STATUS_SUCCESS` 并注释 "no presenter"；
   它**覆写了 `SetupGuestGpu` 且什么都不做** ⇒
   **不注册 `0x7FC80000` 那 64 KiB MMIO 区**（那段注册在基类
   `graphics_system.cpp:142-147`）⇒ 客机写 `CP_RB_WPTR` 会直接落进未映射区。

而失败模式是**静默降级**：`VdSetGraphicsInterruptCallback_entry`（`:315`）与
`VdInitializeRingBuffer_entry`（`:328`）在 `graphics_system()` 为空时
**只打一行 WARN 就 return**；`VdInitializeEngines_entry`（`:288`）
**整个函数体就是 `return 1;`**，连查都不查。

⇒ **解除死锁之后，`sub_829FD808` 很可能被调用成功、什么也不做、且只有一行 WARN。**
这是「解除死锁」与「出帧」之间**性质完全不同**的两道门，必须分开验收。

### 60.4 A 段的真正断点（与我自己的发现吻合）

图形分析师独立读出：`sub_82C07068` 是**排空/派发循环**，入口与出口都调
`sub_82465EB8(obj+0xAC, -1)`，`-1` = 无限等待。它从 `obj+0x94` 的环形结构取
4-dword 条目交给 `sub_82C06730` 派发，然后**回到同一个信号量等待**。

⇒ 要跑第二圈，必须有**别处 post `obj+0xAC`**。目前无人 post。
**post 侧是谁，分析师明确标 UNKNOWN**（它读不到 `sub_8255AE10` 的转储）。

这与我独立查到的完全一致：线程转储里 `F8000374` 与 `F80003FC`
的 `start=82C07068`（正是 `sub_82C07068`），两者都停在 `lr=82465EF8`。
**两条无限等待链**：主线程等 `0x832E6404`，两条 worker 类线程等各自对象的 `obj+0xAC`。

### 60.5 架构师的反驳，我用数据证伪了

架构师提出：「主线程永远不会醒」只在 `F80003C4` 与 `F8000404` 是
**两个不同内核对象**时成立；若宿主句柄工厂给同一对象发了两个句柄，
「释放打偏」就是**假根因**。

**已证伪**（`falsify-same-object.py`，fnw61-01）：

```
F80003C4  seq=241  slot=241  Semaphore  host=0000002128A33520
F8000404  seq=271  slot=257  Semaphore  host=0000002129FD8660
==> 不同内核对象。反驳不成立，根因成立。
```

顺带：我一度以为普查显示的 5 组「同 host 多句柄」是句柄工厂的别名缺陷。
**也被证伪** —— 比对客机对象地址即可看出那是正常的：

```
F80003E8 LIVE guest=30032018 ┐ 同一个客机线程对象
F80003F4 LIVE guest=30032018 ┘ => 一个线程对象本来就会有多个句柄
F80003FC LIVE guest=30041018 ┐
F8000400 LIVE guest=30041018 ┘ 同理
```

**三次证伪（架构师的反驳 → 我的根因成立；我的别名警报 → 正常；根因 → 三轮独立复现），
全部靠查证，没有一次靠推理。**

### 60.6 一次「判决建立在失败查询上」的自我修正

我写 `alias-vs-stale.py` 时用正则去取每个句柄的普查状态，结果每个句柄都返回
`not in NEIGHBOR`，于是判决行打出「**none live: stale rows only**」。

**那不是判决，那是一次没匹配上的查询。** 和今晚前八次仪器缺陷同一个形状。
改用「取该句柄最后一行普查输出、在整行里找状态词」重写后才拿到真判决
（`alias-vs-stale2.py`），并且第一版还少了自证步骤（它无法证明自己读到了状态）。

⚠️ **凡是靠查询得出的判决，查询本身必须先自证找到了东西。**
