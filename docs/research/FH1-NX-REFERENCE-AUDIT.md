# FH1-NX 参考移植逆向审计与架构借鉴清单

> 日期：2026-12-07
> 审计对象：
> - `D:\new-api\acmod\Forza Horizon 1 [05ADEB6B55C67000][v0]\Forza Horizon 1 [05ADEB6B55C67000][v0].nsp`（248,024 B）
> - `D:\new-api\acmod\Forza Horizon 1 [05ADEB6B55C67000][v0] -nx.zip\fh1-nx\`（`fh1nx.nro`、`fh1_shaders.nfsspv`、`deko3d_glsl.bin`、`shadercache_dksh.bin`、`game_root\`）
> 证据规范：遵循 `AGENTS_SWITCH.md` §4，所有结论均基于二进制头解析、`.rodata` 字符串定位与 Capstone 5.0.7 AArch64 反汇编核实（`CONFIRMED_SOURCE`），不凭空推断未见代码。

---

## 0. 目标产物指纹（`CONFIRMED_SOURCE`）

| 文件 | 大小 | 格式 / 元数据 | 关键结论 |
|---|---:|---|---|
| `Forza Horizon 1 [05ADEB6B55C67000][v0].nsp` | 248,024 B | PFS0（3 个 NCA），NRO Forwarder | 指向 `sdmc:/switch/fh1-nx/fh1nx.nro`，Title ID `05ADEB6B55C67000`，确保以 **Title Takeover / Application 模式** 启动（获取完整内存与 39-bit ASLR 空间） |
| `fh1nx.nro` | 132,364,485 B | NRO0 + ASET（icon + NACP），title=`Forza Horizon 1`，author=`KazekiKitten`，ver=`0.2.0` | `.text=0x7281000` (114.5 MiB)、`.rodata=0x940000` (9.25 MiB)、`.data=0x275000` (2.46 MiB)、`.bss=0x557000` (5.34 MiB)；内核标识 `[ShiftGlue v0.10.0.594-dev.g954f1093-Release]`，同属 **Pinyon Shift + ReXGlue SDK（定制版 `sdk-fh1nx`）** 路线 |
| `fh1_shaders.nfsspv` | 6,732,928 B | `NFSSPV\0\0` v2，3,867 条 | 每条 `(u64 ucode_hash, u32 payload_size, u32 flags)` + `u64 shader_id` + 原版 Xbox 360 Xenos shader 容器（`0x102A1101` VS / `0x102A1100` PS），用于运行期微码哈希识别 |
| `deko3d_glsl.bin` | 3,875,352 B | `BDKG` v1，3,867 条 | 32 B 头 + **128 KiB Zstd 训练字典**（`0xEC30A437` @ `0x20..0x20020`）+ `3867 × 56 B` 索引表（`0x20020..0x54e08`）+ Zstd 帧（`0x28B52FFD` @ `0x54e08..`）；解压后为带特化宏与绑定注释的 GLSL 460 |
| `shadercache_dksh.bin` | 44,362,424 B | `NFDK` v2，10,225 条 | 32 B 头（含编译器版本指纹）+ `10225 × 24 B` 有序索引表（`0x20..0x3beb8`，按 `u64 key` 排序）+ 10,225 个顺序拼接的 `DKSH` 预编译着色器（`0x3beb8..`） |

---

## 1. 最核心的 8 大可借鉴技术（按对本项目的解阻优先级排序）

### 1.1 【最高优先级 — 直接推翻我们 M2/R02/R05 的死结】Switch 4 GiB 多视图别名内存 + 用户态异常处理（含 NEON 现场保护）

**我们此前的卡点**：
- `eden-test/需求分页可行性探针.md` 与 `STATUS.md`（R02/R05）此前用 `svcMapMemory`（`SVC 0x04`）和 POSIX `signal(SIGSEGV)` 测试，得出两个负面结论：
  1. 同一块宿主内存只能映射一次（`svcMapMemory` 第二次映射返回 `0xD401 = 54273`），无法满足 Xbox 360 物理内存多镜像视图（`0x0 / 0xA0000000 / 0xC0000000 / 0xE0000000 / 0x100000000`）；
  2. POSIX `signal(SIGSEGV)` 收不到缺页异常，导致无法实现需求分页、MMIO 捕获与写监视（write-watch）。

**`fh1nx.nro` 的真实做法（反汇编 `CONFIRMED_SOURCE`）**：
1. **多视图别名映射用的是 `svcMapProcessMemory`（`SVC 0x74`），不是 `svcMapMemory`（`SVC 0x04`）**：
   - `guest_memory_switch.cpp` 的块映射函数（`0x6979b0`）在 `0x697a9c..0x697ac4` 调用 `envGetOwnProcessHandle()`（`0x71c4f40`，回退 `0xFFFF8001 = CUR_PROCESS_HANDLE`），随后直接调用 **`svcMapProcessMemory`（`0x71c9270`, `svc #0x74`）**；卸载函数（`0x697580`）在 `0x69763c` 调用 **`svcUnmapProcessMemory`（`0x71c9278`, `svc #0x75`）**；页权限修改（`0x699d28+`）调用 **`svcSetProcessMemoryPermission`（`0x71c9268`, `svc #0x73`）**。
   - 相比 `svcMapMemory` 会将源页标为独占别名而拒绝二次映射，`svcMapProcessMemory` 以自身进程句柄将 backing heap 映射到保留虚拟窗口内的多个 guest view，原生支持 Xbox 360 多镜像视图且保持 `base + guest_addr` 扁平指针 ABI（无需重生成任何客机 `.cpp`）。
   - 同时保留了权限探针模式开关（`[0x7ec05b4]` 区分 mode 1 / mode 2），若目标环境不支持对映射页做 `svcSetProcessMemoryPermission`，可自动退化为按页 unmap/remap。
2. **必须要求 Title Takeover（Application 模式）来保留 4+ GiB 虚拟窗口**：
   - 字符串 `@ 0xeb20`：`Could not reserve the guest window of 0x{:X} bytes. Title takeover is required: in applet mode there is no room.`
   - 这也是为何其配套分发一个 248 KB 的 Forwarder `.nsp`。
3. **缺页补页（`RexGmFaultIn` @ `0x698e30`）与 MMIO 解码（`mmio_handler.cpp`）走 Horizon OS 用户态异常处理器，而非 POSIX `signal()`**：
   - 通过自定义异常入口跳转至 **`svcReturnFromException(0)`（`SVC 0x28` @ `0x69568c`）** 恢复执行。
   - 异常发生时：先查是否落在 guest window 内已提交但未映射的镜像视图（`RexGmFaultIn` 按需补映射）；再交 `MMIOHandler::ExceptionCallback` 解码当前 AArch64 `ldr`/`str` 指令模拟读写并推进 `PC`；再处理 write-watch；最后才打印带 guest 寄存器与帧链的 `rex_crash.log`。
4. **极其致命的隐藏陷阱：`__libnx_exception_entry` 恢复执行时必须手动恢复 NEON `q0–q31`**：
   - 反汇编 `0x695580..0x695690` 清晰显示：自定义异常跳板在返回前（`0x69563c..0x69567c`）显式执行 `ldp q0, q1 .. ldp q30, q31` 后再跳 `svcReturnFromException(0)`。
   - `.rodata` `@ 0xe2b0` 还保留了专门的自检工具（`neon_probe.flag` → `fix=%u: %lu emulated reads in %lu ms, %lu with NEON corrupted` / `q%-2d corrupted %lu times`）。
   - **原因**：libnx 默认的异常入口只把 `q0–q31` 存进 `ThreadExceptionDump` 供崩溃打印，恢复执行时 Horizon 内核不会自动恢复全部浮点/SIMD 寄存器；若 C++ 异常处理函数污染了 `q0–q31`，客机重编译的 VMX/浮点代码就会发生极难排查的随机数值损坏。

---

### 1.2 【M3 核心架构】原生 deko3d Xenos 后端 + 离线/在线三层着色器管线

**我们此前的卡点**：
- `projects/m3-deko3d-backend-skeleton/` 目前仅有空的 `SetupPresentation` / `SetupGuestGpu` 骨架，且曾计划重写 Xenos→GLSL 转译器或移植整套 Vulkan/SDL3 栈（见 `REXGLUE_SWITCH_STATUS.md`）。

**`fh1nx.nro` 的真实做法（`CONFIRMED_SOURCE`）**：
1. **彻底绕开 Switch 上不存在的 Vulkan / SDL3，直接实现面向 `CommandProcessor` 的原生 `deko3d` 渲染器**：
   - 核心模块划分极为清晰（仅 7 个核心 `.cpp`）：
     - `fh1_dk_graphics.cpp`（接管 `IGraphicsSystem` / `CommandProcessor` 的 `IssueDraw`、`IssueCopy`、`LoadShader`、`Swap`、watchdog 与统计）
     - `fh1_dk_destinos.cpp`（EDRAM 颜色/深度 Render Target 生命周期、resolved 纹理交换、延迟清屏）
     - `fh1_dk_dibujos.cpp`（deko3d 状态绑定、UBO/VBO/IBO 上传环、3D 引擎拷贝、RectangleList & PointSprite 几何着色器、输出 Gamma/FXAA 通道）
     - `fh1_dk_texturas.cpp`（纹理内存池 slab、采样哈希校验、mipmap、各向异性、立方体贴图组合）
     - `fh1_dk_presentador.cpp`（Swapchain 呈现、双/三缓冲调度）
     - `fh1_nativo_shaders.cpp`（微码识别、BDKG/NFSSPV 加载、alpha-only PS 剥离、阴影最小采样变体识别）
     - `fh1_ajustes_graficos.cpp`（动态分辨率、帧率上限、APM GPU 频率档位、画质后处理选项）
   - 同步保留 `null` 后端（`fh1_renderer=null`，对应只跑通 CPU/内核/启动不画面的 Step 2），与 `deko3d` 后端（Step 3）可配置切换，极大方便二分排障。
2. **三层着色器管线（彻底解决 M3-C 与运行期卡顿）**：
   - **L1 微码识别库（`fh1_shaders.nfsspv`）**：离线打包游戏全部 3,867 个 Xenos shader 容器，运行期 PM4 `IM_LOAD` 时按微码哈希（及 `fh1_cargas_por_bytes` 按地址字节快速复核）映射到 `shader_id`。
   - **L2 离线预转译 GLSL 460 包（`deko3d_glsl.bin` / `BDKG`）**：离线用 ReXGlue SPIR-V 翻译器 + `SPIRV-Cross (vulkan-sdk-1.4.363.0)` 转译为 deko3d GLSL 460，头部注入元信息注释（`// banjo-dk ubo=... ssbo=... tex=... texb=...`、`// fh1-bound=...`、`// banjo-vszero=...`）以及 `#define SPIRV_CROSS_CONSTANT_ID_*` 特化开关（`DK_EARLY_Z`、`g_banjoBlendSkip`、`g_banjoOutputTrim` 等），再用 **128 KiB Zstd 训练字典** 压至仅 **3.87 MB**。
   - **L3 预编译 DKSH 缓存（`shadercache_dksh.bin` / `NFDK`）+ 进程内 `uam` 后台编译线程**：
     - 离线/首次运行生成的 10,225 个变体直接以 `NFDK` 打包加载（启动无编译卡顿）；
     - 同时把 **`uam 1.1.0 + SwitchWakerHD patches 1-7`** 静态链接进 NRO，启动时做自检（`[dk] uam ready: self-test compiled in %.1f ms`），遇到缓存未命中的变体则派发给独立 **8 MiB 栈后台编译线程** 异步编译并回写缓存（编译期间跳过该 draw 避免掉帧卡死）。
3. **针对 Tegra X1 / deko3d 的关键实测优化清单（每一项都有明确实测收益日志）**：
   - **设备与队列配置**：`DkDeviceFlags_OriginUpperLeft | DkDeviceFlags_DepthZeroToOne`（匹配 Xbox 360 D3D9 坐标系）、启用 ZCULL、颜色/深度均支持 `DkImageFlags_HwCompression`。
   - **纹理 Slab 内存池（`fh1_nativo_texturas_pool`）**：`.rodata @ 0xf2da8` 明确指出 **Horizon 上每次独立 `dkMemBlockCreate`（`nvMapCreate` + 两次地址保留 + 两次映射）耗时约 1.9 ms CPU**！必须用大块 slab 池切分小纹理，严禁按纹理逐个向内核申请 MemBlock。
   - **Resolve 零拷贝图像交换（`fh1_nativo_resolver_sin_copia` / `fh1_nativo_intercambiar_sin_borrado`）**：整张 RT Resolve 到同尺寸格式纹理时直接交换底层 `DkImage` 句柄而非像素拷贝（主机实测省 2.36 ms + 第二阴影图 1600×1600 省 2.4 ms）。
   - **无 Tile Predicated Tiling 跳过（`fh1_saltar_buffers_mosaico`）**：Xbox 360 为适应 10 MiB EDRAM 将画面分成多个 Tile 反复提交同一批 indirect command buffer；在无 EDRAM 限制的 Switch 上只需画第一个 Tile，后续 Tile 的 IB 捕获其寄存器/着色器终态后直接套用终态、跳过整段 PM4 解码与重复绘制。
   - **延迟清屏（`fh1_dk_borrado_z_aplazado` / `fh1_dk_borrado_color_aplazado`）+ 有用区清屏（`fh1_dk_borrar_area_util`）**：deko3d 切换深度目标会令 ZCULL 失效，将清深度推迟到重新绑定后立即执行可保证 ZCULL 整 pass 有效；只清实际使用的 `1280×720` 而非整个 `1280×1280` 目标。
   - **3D 引擎 Resolve 拷贝（`fh1_dk_copias_3d`）**：deko3d 的 Copy Engine 不支持跨格式转换（如 `RGBA16F → RGBA8`）也不支持硬件压缩表面，因此需要用极简全屏三角形 + `texelFetch` 的 3D 拷贝着色器（颜色/深度各一）代替。
   - **几何着色器模拟 Xbox 360 独有图元**：内置 `RectangleList`（3 顶点推算第 4 对角顶点输出 4 顶点 triangle strip）与 `PointSprite`（按 shared UBO 里的点大小状态展开屏幕空间四边形）两个极小 GLSL 460 几何着色器。
   - **采样 XXH3 哈希 + 帧预算限流**：对稳定纹理和跨帧重复几何（VBO/IBO）用首尾 4 KiB + 1/8 步长采样哈希，每帧设 KB 预算，并带前 N 千次全量双算校验（一旦出现一次漏检即自动关闭采样回退全量）。
   - **小尺寸 Resolved 纹理回读客机内存（`fh1_nativo_leer_resueltas_texels`）**：仅回读 ≤ 4096 texel（如 `64×64` 自动曝光亮度纹理）到客机内存，避免黑屏/过曝同时避免大纹理 GPU stall。
   - **无颜色通道的 Alpha-only PS / 去 PS 优化**：仅写深度时，无 `discard` 的像素着色器直接卸载 PS 阶段，有 `discard` 的生成无颜色输出变体。
   - **输出通道 Gamma Ramp LUT + 可选 FXAA**：将 Xbox 360 256 项硬件 Gamma 表做为 1D/256×1 纹理在最终 Present Pass 采样（无此步阴影与中间调偏暗），顺带支持 FXAA。

---

### 1.3 【文件系统与 I/O】持久化 VFS 目录索引 + RAM 读缓存（直接击穿 SD 卡枚举慢与重复读）

**我们此前的痛点**：
- `STATUS.md` 与 `INVESTIGATION-STATUS.md` §10.5/§11.2 记录：FH1 启动扫描 524+ 个 zip / 2,400+ 个文件，导致目录查找慢、Eden 日志出现 4,010+ 次 `GetFileTimeStampRaw`、`NtQueryInformationFile` 频繁 `update()` 刷盘。

**`fh1nx.nro` 的做法（`CONFIRMED_SOURCE`）**：
1. **`vfs_index`（`host_path_file.cpp` / `host_path_device.cpp` @ `0x102d0..0x105f0`）**：
   - 将游戏目录树序列化为 `<parent>/cache/vfs_index_<folder>.bin`；下次启动直接加载树，仅在开启 `vfs_validate_index` 时逐目录 list 对比名字/类型/大小（不逐文件 `stat`）。
2. **双层只读 RAM 缓存（`host_path_file.cpp` @ `0xfd40..0x10240`）**：
   - 块级读缓存（`sa2_io_cache_mb`）+ 精确范围读缓存（`sa2_io_ranges_mb=64`，阈值 `sa2_io_ranges_min_kb=256`，实测整局工作集 56.6 MiB 零驱逐）+ 每文件预读窗口（`sa2_io_window_kb`）；且带 **OOM 自动降级关闭**（绝不因缓存导致游戏崩溃）。
3. **单文件资产包支持（`pack_device.cpp` + `pack_storage_switch.cpp`）**：针对 Switch SD 卡小文件开销大，支持合并打包（自动检查 FAT32 4 GiB 限制）。

---

### 1.4 【客机 CPU 与运行时钩子】消除 Switch 3 核 CPU 瓶颈

**`fh1nx.nro` 的关键钩子（`pinyon_shift_runtime_hooks.cpp`、`fh1_guest_fixes.cpp`、`xthread.cpp` @ `0x261c8`, `0xe6800`, `0xfd600`）**：
1. **`pinyon_shift_skip_unchanged_device_gamma`**：跳过参数未变的 D3D `SetPWLGamma`（原版每帧做 256 次软件 `pow` + 转换比较 1,536 B，白白吃掉 **约 30% 渲染线程 CPU**）。
2. **`pinyon_shift_block_on_gpu_fence` + `pinyon_shift_gpu_fence_spin_us`**：把客机 GPU fence 忙等改为短自旋后阻塞睡眠，由 CommandProcessor 写回客机内存时唤醒（上限 1 ms）。
3. **`ppc_fixed_fp_mode`**：客机全程保持 IEEE 浮点模式，跳过每次 VMX 指令前后的宿主 `FPCR` 刷新写（ARM64 改写 `FPCR` 是昂贵的流水线序列化操作）。
4. **`ppc_db16cyc_hint`**：把 PowerPC 自旋提示 `db16cyc` 映射为 yield / pause，避免在 Switch 仅有的 3 个应用 CPU 核上饿死持锁线程。
5. **FMOD 最热音频核原生 ARM64 替换（带 `mode=2` 逐调用 A/B 比特比对模式）**：
   - `fh1_reverb_nativo.cpp`：`sub_8300D580`（SFX Reverb）
   - `fh1_mezcla_nativo.cpp`：`sub_82F496F8`（IIR）、`sub_83000278` / `sub_83000350`（单/双声道混音）、`sub_82FCD580`（Biquad）
6. **特定客机安全修补（`fh1_guest_fixes.cpp`）**：`sub_831335F0` 空句柄保护跳过、`sub_83133430` 失败详细诊断、监控客机进程堆句柄 `0x832DF034`。

---

### 1.5 【音频子系统】Switch `audout` 187.5 Hz 节拍泵 + 高优先级

**`fh1nx.nro` 的做法（`switch_audio_system.cpp` @ `0x1d168..0x1d600`）**：
- 使用 libnx `audout`（48 kHz 立体声 PCM），但**不**在每个 audout 缓冲区消费完时一次性连要 4 帧（那会导致游戏音频服务端无包可播、产生机械音/爆音）；
- 改为 **187.5 Hz 定时泵（每 5.333 ms 向游戏请求 1 帧）**，配合 `audio_switch_frames_in_queue=10`（约 53 ms 缓冲垫）；
- Audio Worker 与 XMA Decoder 设为 Switch time-critical 优先级；新增 `xma_relaxed_padding_admission` 放宽 XMA 输出 padding 硬门槛减少欠载。

---

### 1.6 【线程、UI 与 Switch 平台层】零 SDL3 依赖 + 线程栈复用 + 独立呈现线程

1. **彻底去掉 SDL3**：使用极薄的 `window_switch.cpp`（直接用 `nwindowGetDefault()`）、`windowed_app_context_switch.cpp`、`windowed_app_main_switch.cpp`、`switch_input_driver.cpp`（直接走 libnx `hid`），完全规避我们在 `REXGLUE_SWITCH_STATUS.md` 中遇到的 SDL3/X11/Wayland/libunwind 依赖泥潭。
2. **宿主线程栈池 + 提前 Join 回收（`threading_posix.cpp` @ `0xdf18..0xe200`）**：Switch 内核线程槽位与连续栈内存有限；创建线程失败时立即提前 join 已结束线程并重试（最多 4 次），复用堆上分配的线程栈，避免长时间运行后线程创建失败。
3. **独立呈现线程 + `IMMEDIATE` 交换链**：呈现线程以 Horizon 优先级 `0x2C` 独立运行，使 GPU 渲染线程不因等待垂直同步/队列槽而阻塞。
4. **合法官方性能档位**：掌机模式通过 Horizon `apm` 请求官方 460.8 MHz GPU 档位（`fh1_switch_gpu_mhz`，非超频），支持底座/掌机热切换 1080p/720p 与游戏原生 1024×576 模式。

---

## 2. 对照本项目当前现状与缺口审计（2026-12-07）

### 2.1 当前工作区盘点（`CONFIRMED_SOURCE`）

| 项 | 状态 | 说明 |
|---|---|---|
| `projects/m3-deko3d-backend-skeleton/` | ✅ 在盘 | 已有 `deko3d_init.cpp`、`deko3d_graphics_system.{h,cpp}`、已编好的 `.a`/`.nro` |
| `projects/nro-slimming/` | ✅ 在盘 | `fh1_switch_main_extdata.cpp` + `stage/kHostTable*.cpp` + `stage/ppc_func_mappings*.bin` |
| `eden-test/guestva-probe/` | ✅ 在盘 | 此前仅测 `svcMapMemory` + `signal(SIGSEGV)` |
| `deploy/fh1-merged/fh1-switch.nro` | ✅ 在盘 | 81 MB 历史 NRO |
| `tools/fh1_eu_iso/` + `tools/xdvdfs/` + `tools/citron/` | ✅ 在盘 | 8.74 GB canonical 欧版 ISO、xdvdfs、Citron 模拟器均完好 |
| `.local/`（`pinyon-shift`、`rexglue-sdk`、`generated`、`game`）与 `out/` | ⚠️ **当前缺失** | 磁盘清理后未在当前目录树中（`build-verify.sh` 与 `m3-deko3d-backend-skeleton/Makefile` 引用 `/work/.local/pinyon-shift/.local/...`） |
| Docker Desktop / `ac-switch-builder` 容器 | ⚠️ **未启动** | `E:\DockerDesktop\wsl\disk\docker_data.vhdx`（160 GB）在盘，但 `docker-desktop` WSL 当前处于 `Stopped` 状态，需启动后方可在容器内交叉编译 |

### 2.2 逐项差距与重构路线（建议执行顺序）

1. **阶段 A（M2 内存底座重构 — 最高价值）**：
   - 先用新版 `eden-test/guestva-probe/probe_process_mem.c` + `exception_entry_neon.s` 在模拟器与实机（Title Takeover）上实测 `svcMapProcessMemory (SVC 0x74)` 5 视图同源别名、`svcSetProcessMemoryPermission (SVC 0x73)`、`__libnx_exception_handler` + `svcReturnFromException` 及 NEON `q0–q31` 零损坏。
   - 通过后，将我们的 `mman_switch.cpp` / `xmemory` 替换为 `guest_memory_switch`（4 GiB 保留窗口 + `SVC 0x74` 多视图共享 backing + NEON 安全异常跳板 + `MMIOHandler`），**同时解决 R02、R05 与大量未映射访问故障**。
2. **阶段 B（解锁上次会话的内核死锁 — §181.4）**：
   - 恢复 `.local/rexglue-sdk` 后立即落地 §181.4 已定案的两阶段修复：
     1. `xboxkrnl_rtl.cpp` 将 `xeKeSetEvent` 移至 `state.mutex` 解锁后（并确保 `kernel_xboxkrnl_xboxkrnl_rtl.o` 在 `$REBUILD` 列表中）；
     2. `object_table.cpp` `RemoveHandle` 在锁内 `Retain`+摘除、锁外 `Release`；
     3. `xboxkrnl_io_info.cpp` 删除冗余 `file->entry()->update()`，并引入 `vfs_index` 持久化缓存。
   - **配套**：参考 `fh1nx.nro` 制作自己的 Forwarder `.nsp`，测试一律在 Application（Title Takeover）模式下跑，淘汰 Applet 模式 1 GiB 限制。
3. **阶段 C（M3 真渲染管线落地 — 从空壳到首帧画面）**：
   - 在 `projects/m3-deko3d-backend-skeleton/` 中将 `SetupGuestGpu` 真正接入 `CommandProcessor` 回调（`IssueDraw` / `IssueCopy` / `LoadShader` / `Swap`）；
   - 升级我们已跑通 2,277 个 `.dksh`（99.6%）的 `projects/fh1-fxobj-extract/` 离线管线，输出紧凑的 `BDKG`（Zstd 字典压缩 GLSL 460 + 绑定元数据注释）与 `NFDK`（顺序预编译 DKSH 缓存），并在 Switch 端链接 `uam` 处理动态变体；
   - 按顺序实现：基础 RT + 纹理 Slab 内存池 → 3D 拷贝 + RectangleList/PointSprite GS → Resolve 零拷贝交换 + 延迟清屏 + 硬件压缩 → 无 Tile 跳过 + 采样哈希 + Gamma LUT 输出。
4. **阶段 D（M5–M7 音频与帧率优化）**：
   - `switch_audio_system` 采用 187.5 Hz 节拍泵；
   - 引入 `SetPWLGamma` 去重、GPU fence 阻塞等待、`ppc_fixed_fp_mode`、FMOD 热核原生 ARM64 替换（带 A/B 校验模式）、掌机 460.8 MHz 官方 `apm` 档位。
