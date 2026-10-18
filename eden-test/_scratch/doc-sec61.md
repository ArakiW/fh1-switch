
---

## 61. ★★ B 段真正的瓶颈不在上游，在我自己写的后端里

第 60 节记录了图形分析师的结论「`graphics_system()` 在 Switch 上恒为 nullptr」。
**原因错了，后果对了**，而原因在 `projects/m3-deko3d-backend-skeleton/` 里 —— 我自己的代码。

### 61.1 先纠正它的前提（这条我给错了）

`graphics_system()` **不是 nullptr**。

`fh1_switch_main_extdata.cpp:75-83` 声明了
`extern "C" rex_gpu_create / rex_gpu_abi_version / rex_gpu_backend_name`，
第 75-79 行的注释写明：

```
// The deko3d backend is linked IN, not loaded from disk.
// src/core/dynlib_switch.cpp:5-9: a Switch homebrew cannot dlopen an
// NSO; the Newbrew model is one NRO statically linked against libnx
// and deko3d.
```

`main()` 第 3396 行 `mark("creating deko3d backend")` 之后直接调 `rex_gpu_create()`。
**`LoadGpuPlugin` 那条路根本没走** ⇒ 第 60.3 节第 1、2 条证据在本项目**不适用**。

阳性对照在日志里：`gpu backend='deko3d ...' abi=1` 与 `deko3d backend created`，t=0.010 s。

### 61.2 真正的原因：我的 `SetupGuestGpu` 是个丢弃参数的空壳

`projects/m3-deko3d-backend-skeleton/source/deko3d_graphics_system.cpp:80..88`：

```cpp
rex::X_STATUS SwitchGraphicsSystem::SetupGuestGpu(
    rex::runtime::FunctionDispatcher* function_dispatcher,
    rex::system::KernelState* kernel_state) {
  if (!initialised_) {
    if (!Initialize(/*headless=*/true)) return kStatusUnsuccessful;
  }
  (void)function_dispatcher;
  (void)kernel_state;
  return kStatusSuccess;              // ★ 什么都不做
}
```

`:67..78` 的 `SetupPresentation` 同样是 `(void)app_context` 的空操作。

**头文件自己写明了后果**（`deko3d_graphics_system.h:59-61`）：

> Optional capabilities -- the host-side IGraphicsSystem provides sane defaults
> (provider()/presenter() return nullptr; the **SetInterrupt/InitializeRingBuffer/etc.
> no-ops**). Override the ones we actually wire.

这个类**只覆写了 4 个虚方法**：`SetupPresentation`、`SetupGuestGpu`、`has_presentation`、`Shutdown`。
**没有覆写**：`CreateCommandProcessor`、`InitializeRingBuffer`、`SetInterruptCallback`、
`MarkVblank` / `DispatchInterruptCallback`、`InitializeShaderStorage`、`provider()`、`presenter()`。

⇒ 三处硬后果：

1. **`SetupGuestGpu` 从不注册 `0x7FC80000` 那 64 KiB Xenos MMIO 区**
   （上游在基类 `graphics_system.cpp:142-147` 做这件事）⇒ 客机写 `CP_RB_WPTR`（`0x7FC801C4`）
   直接落进未映射区。
2. **`InitializeRingBuffer` 是空操作** ⇒ 客机的命令环**永远没有人接手**，
   `CommandProcessor` 线程不会为这份命令流启动。
3. **`has_presentation()` = `initialised_ && !headless_`，而 `SetupGuestGpu` 强制 `headless=true`**
   ⇒ **永远 false，没有任何呈现路径**。

### 61.3 ⇒ 解除死锁之后的实际结局

客机 `sub_829FD808` → `sub_829FD1D8`(`VdInitializeEngines` + `VdSetGraphicsInterruptCallback`)
→ `sub_829EE7B8`(`VdInitializeRingBuffer`) 全部会「成功」返回
（`VdInitializeEngines` 在 `xboxkrnl_video.cpp:288` 本来就整个函数体 `return 1;`，
而失败路径也只是 `WarnNoGpuEmulation` 打一行 WARN），
**然后客机把自己的 PM4 命令流写进一个没有任何消费者的环缓冲**。

**⇒ 「解除死锁」与「出帧」之间隔着的不是另一个 bug，而是一个早就写在代码里的空实现。**

### 61.4 工作量估计随之改变

第 60.2 节记录：上游 `CommandProcessor` **已经存在**（`command_processor.cpp` 61 KB 等）。
所以这里的工作**不是**重写一个 ~1500 LOC 的包处理器，
而是**把上游那套接进我的类**（拿到 MMIO 注册、CP 线程、`MarkVblank`、ring buffer 全套）。
规模从「写一个新子系统」降到「做一次集成」。

已把这条精确事实回给图形分析师，要求它给出：
① 继承上游 `GraphicsSystem` vs 继续派生 `IGraphicsSystem` 逐个转发，两条路的代价对比；
② `rex/graphics/switch/` 那 7 个文件里哪些能直接用、哪些必须重写；
③ `headless` 这个决定要不要改，以及 **Eden 里「CP 真的在解析客机命令流」的可观测判据**
（出帧在模拟器里未必可见，需要一个替代判据）。

### 61.5 本节的教训

> **子 Agent 的结论要按「它依据的前提」逐条核对，而不是按结论的口气接受。**
> 「`graphics_system()` 恒为 nullptr」这句话**口气很硬、机制分析很完整、后果完全正确**，
> 而**前提错了** —— 我给它的背景里没说我这棵树绕开了插件加载器。
> 若我只采纳结论，就会去改 `plugin_main.cpp`（上游的工厂），
> 而**真正要改的是我自己那个 `SetupGuestGpu`**。
>
> 交叉审查的价值一半在「否掉我的结论」，另一半在「否掉的前提比结论更隐蔽」。
