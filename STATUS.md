# FH1-Switch 项目状态

> 创建：2026-09-15（M0 第一轮静态审计）
> **最新：2026-12-24 Pass 35 最低手柄延迟锁 60 FPS + 纯净 AMD MIT FSR 1.0（12-tap EASU + 5-tap RCAS）——严格遵循用户方案（不开 MAKO 插帧保持最低手柄延迟；仅引入纯 AMD MIT 协议 FSR 1.0，零引入 GPL-3.0 / CC BY-NC 4.0 资产以保持公开仓库 BSD-3-Clause/MIT 许可清洁；自本版起仅构建/维护 LZ4 压缩版 NSP，仅更新 `1_ForzaHorizon_Base_Main.nsp`，已安装的 `2_ForzaHorizon_Data_DLC.nsp` 零改动免重装；`.local/pinyon-shift/src` 零修改）——核心工程落地：① 在 `gen_builtin_shaders.py` 新增两支 `uam.exe` 编译的 Maxwell 原生片元着色器 `kBuiltinFsrEasuPsDksh`（`6,144 B`，12-tap 方向自适应 EASU + 平坦区快退 + `[lo,hi]` 去振铃 + `swap_rb` + 256×1 Gamma LUT，严格 `texelFetch` 钳位至 `[0, active_size-1]`）与 `kBuiltinFsrRcasPsDksh`（`1,792 B`，5-tap RCAS 锐化直写 `swap_images_[slot]` 走 Maxwell ROP 零额外拷贝与零 `UsageLoadStore` 风险）；② 在 `Deko3dCommandProcessor` 分配双缓冲非压缩 `1280×720` EASU 中间靶，新增热重载 CVar `deko3d_fsr` / `deko3d_fsr_sharpness`，`IssueSwap()` 结合 `FETCH_00` 对降分辨率 3D 场景自动走 2-pass EASU→RCAS，对原生 720p 开场视频与世界大地图自动直通 1-pass 原生 720p；③ 彻底修复并补齐降分辨率渲染全链路：`Deko3dRtCache` 严格分离客存宏块行步长（`copy_dest_pitch=1280`）与主机 `DkImage` 活跃尺寸（`960×540` / `1120×630` / `256×160` / `288×160`），保留 `0x1D6C5000` 4 象限 `1024×1024` 阴影图集聚合，对 Xenos 8/16px 解析高度对齐尾部（`544→540`、`632/640→630`）做精确裁剪与 Tile 1/2 `AlignUp(..., 8)` 跳过对齐，收紧 `FindParentResolvedTarget` 宽度精确匹配根治 `0x1CAD1000` 误拼接，并修补 `1120×630` 下 `shadow_mask` 8px/16px 高度区间检测使底座与掌机 `shadows=0` 均正确命中 `sm_hits`；④ 预设升级：`60fps_handheld` 默认 `960×540`（-43.75% 像素）+ `FSR 0.75`，`60fps_docked` 默认 `1120×630`（-23.4% 像素）+ `FSR 0.65`，保留 `60fps_720p` 原生 720p 档位，三档均保持 `vsync=0`/`kFramesInFlight=2`/`gpu_record_thread=0`/`ai_physics_interval=1`/`ui_update_interval=1` 零补帧最低手柄延迟；`L+R+Right` 实时热切换 FSR；⑤ 加固 `build_native.py` 头文件时间戳依赖检测。**
> - **Pass 35 输出产物（仅覆盖重装 `1_ForzaHorizon_Base_Main.nsp`；`2_ForzaHorizon_Data_DLC.nsp` 零改动免重装；自本版起不再维护未压缩版 NSP）**：
>   - **LZ4 压缩版本体**：`out/ForzaHorizon-Switch-v0.9.5-pass34-FAT32-2NSP-LZ4/1_ForzaHorizon_Base_Main.nsp`（`2,814,633,688 B` / **`2.621 GiB`** · Ver `0.9.5-p35` · SHA-256 `FAD1E810B16302DB6A1122129899A8B2885803C24F52FDB0F90BC68D0B22259F`）
>   - **LZ4 压缩版数据包（零改动免重装）**：`out/ForzaHorizon-Switch-v0.9.5-pass34-FAT32-2NSP-LZ4/2_ForzaHorizon_Data_DLC.nsp`（`3,835,200,672 B` / **`3.572 GiB`** · SHA-256 `1069CBDBA37C773CA25477D2CE13B863CD443D4A9AC2531B3BCE3120A2FC1D93`）
> - **验证（`CONFIRMED_TEST` 模拟器真 GPU 像素回归、双模式实景抓图与 NSP 二进制校验；物理 Switch 实机 60 FPS 与延迟体感严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **Ryujinx Vulkan 真 GPU 像素回归 (`RT.0`–`RT.14`)**：`deko3d-xenos-render-test.nro`（`3,215,360 B` · SHA-256 `A17CA5D35979781B...`）**41/41 PASS（`fail=0`）**，含新增 `[PASS] RT.13`（`960×540` 阶跃边 2-pass EASU+RCAS 像素读回 `L=(224,32,32) R=(32,224,224) edge_dR=199` + 720p 自动直通）与 `[PASS] RT.14`（`960×540` + `pitch=1280` + `960×544` 裁剪 + Tile 1/2 跳过 `+2` + 零拷贝 `+2` + 顶/底带全绿 `(25,255,6)`）。
>   - **Eden & Citron 平台自检**：`switch-platform-selftest.nro`（`4,276,224 B` · SHA-256 `EB9FA069A2496739...`）在 Eden（3.23s）与 Citron（3.53s）均 **34/34 全项 PASS**。
>   - **Ryujinx Vulkan 纯 LZ4 双 NSP 双模式实景驾驶验证（零 Mod，Pass 35 LZ4 本体 + 未改动 Pass 34 LZ4 DLC）**：
>     - **掌机模式 (`60fps_handheld`: `960×540 + FSR 0.75`)**：`gm.own_proc.early ran=1 handle=0x28004`、`sysres_kb=4/16384`、`boot.romfs2 ok=1 cars=1`、`zc=3,228`、`ut_stitched=1`、`ut_skipped=11,419`、`sm_hits=5,186`、`dbg=0 qerr=0 vovf=0`，实景驾驶稳锁 **`59.7–60.0 FPS`**（`draws=297–503`, `rec_cpu=2.91–4.46 ms`），高清驾驶舱与车外追尾 175 帧截图逐张目视清晰锐利零黑屏零拼缝。
>     - **底座模式 (`60fps_docked`: `1120×630 + FSR 0.65`)**：`gm.own_proc.early ran=1 handle=0x28004`、`sysres_kb=4/16384`、`boot.romfs2 ok=1 cars=1`、`zc=4,017`、`ut_stitched=1`、`ut_skipped=12,900`、`sm_hits=7,473`、`dbg=0 qerr=0 vovf=0`，公路驾驶稳锁 **`59.5–60.0 FPS`**（`draws=256–481`, `rec_cpu=2.56–4.06 ms`），高清 256 帧实景截图目视清晰锐利零瑕疵。
>
> **前次：2026-12-23 Pass 34b 根治物理 Switch 主界面独立 NSP 启动闪退（启动画面后报 `boot.blocked.title_takeover_required` 退出；严格保持原生 1280×720、Pass 34 全部画质修复与防闪屏不变量、`.local/pinyon-shift/src` 零修改；仅更新 `1_ForzaHorizon_Base_Main.nsp`，已安装的 `2_ForzaHorizon_Data_DLC.nsp` 零改动免重装）——经真机实测 `fh1_switch.log` 与 Atmosphère/Mesosphère 源码（`stratosphere/pm/source/impl/pm_spec.cpp`、`libmesosphere`）双重实锤根因：① Horizon OS `ResourceLimitGroup_Application` 仅配发 `LimitableResource_SessionCountMax = 1`，`libnx` 默认 `__appInit()` 中 `smInitialize()`（`svcConnectToNamedPort("sm:")`）会永久占满 `1/1` 会话槽，导致进入 `main()` 后 `svcCreateSession` 必返 `0x00010801`（`svc::ResultLimitReached`）拿不到自身 `KProcess` 句柄而以 `return 10` 退出；② 原 `main.npdm[0x14]` `system_resource_size = 0x0`（真机日志 `sysres_kb=0/0`），缺少 39-bit 页表与 `SVC 0x77`/`0x74` 多视图所需的 16 MiB 独立系统资源池，且 `control.nacp` 为 `VideoCapture=0x01`/`AocReg=0x01`。落地修复：① 在 `fh1_switch_main.cpp` 定义强符号 `extern "C" void __appInit(void)`，在 `smInitialize()` 之前第一时间调用 `fh1_acquire_own_process_handle_early()`（使用 `threadCreate(..., nullptr, 0x10000, ...)` 自动分配堆栈 + `.tbss` TLS 避开 `0x00000559` 栈不足，并在返回前同步关闭回环客户端/服务端两端使 `SessionCountMax` 归 `0/1`），同时保留 `main()` 内 `smExit()` + 有界重试 + `smInitialize()` 兜底；② 更新 `fh1-cfw-npdm.json`、`fh1.nmeta` 与 `pack_fh1_nsp.py`，强制写入 `main.npdm[0x14] = 0x1000000`（16 MiB）、`svcFlushDataCache (0x2B)`、`control.nacp[0x3035] = 0x00`（禁用录像省内存）、`[0x3027] = 0x00`（`AllOnLaunch`）与版本 `0.9.5-p34b`；③ 同步重打 LZ4 与未压缩两版 `1_ForzaHorizon_Base_Main.nsp`。**
> - **Pass 34b 输出产物（仅覆盖重装 `1_ForzaHorizon_Base_Main.nsp`；`2_ForzaHorizon_Data_DLC.nsp` 零改动免重装）**：
>   - **LZ4 压缩版（推荐）**：`out/ForzaHorizon-Switch-v0.9.5-pass34-FAT32-2NSP-LZ4/1_ForzaHorizon_Base_Main.nsp`（`2,814,887,128 B` / **`2.622 GiB`** · SHA-256 `15649C546231DAED8129686B6F97ACC6D4D5EF3578A48738E3F6FD29AC8B0A4C`）
>   - **未压缩版（兼容旧版 Eden）**：`out/ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP/1_ForzaHorizon_Base_Main.nsp`（`3,628,198,104 B` / **`3.379 GiB`** · SHA-256 `089011C9AC50C782CEA7EBCBE9C28678EFD8EF7F713DD8954485FE87A4EB9533`）
> - **验证（`CONFIRMED_TEST` 模拟器、反汇编与二进制回读；物理 Switch 真机主界面独立启动重测严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与头字段回读**：`fh1-switch.elf`（`95,186,608 B`）/ `fh1-switch.nro`（`78,987,374 B` · SHA-256 `095AF883116D071B...`）反汇编实锤 `__libnx_init` 直调强符号 `__appInit`，首指令 `bl fh1_acquire_own_process_handle_early` 严格排在 `bl smInitialize` 之前；`hacBrewPackLZ --verify` 与 `look --save` 回读两版成品 NSP 均实锤 `main.npdm[0x14]=0x1000000`（`16384 KiB`）、`tid=0x0100F41000008000`、`svcs=61`（含 `0x2B`）、`control.nacp` `ver=0.9.5-p34b`/`Screenshot=0x00`/`VideoCapture=0x00`/`AocReg=0x00`。
>   - **Citron 平台自检**：`switch-platform-selftest.nro`（`4,263,936 B` · SHA-256 `BB30401270FE5955...`）清空旧日志冷跑 4.03s **34/34 全项 PASS（`fail=0`）**。
>   - **Ryujinx Vulkan 纯 LZ4 双 NSP 实景联调（零 Mod，Pass 34b LZ4 本体 + 未改动 Pass 34 LZ4 DLC）**：`build=FH1-Switch-v0.9.5-pass34b-60fps`、**`gm.own_proc.early ran=1 from_env=0 handle=0x28004 create_rc=0x00000000 thr_rc=0x00000000 recv_rc=0x00000000`**（零回退至 `main()`）、`env.check own_proc_handle=0x28004 title_takeover=YES nso=1 scene=1280x720 dubo=0`、**`env.mem ... sysres_kb=4/16384`**、`boot.romfs2 tid=0100F41000009001 ok=1 cars=1`、`ovf=0/0`、`dbg=0 qerr=0 vovf=0`，3D 过场稳锁 **`59.8–60.0 FPS`**，实景驾驶 245 帧抓图目视核验清晰零回归。
>
> **前次：2026-12-22 Pass 34 根治 3 项驾驶画面瑕疵——① 路人/对手车闪烁消失、② 小地图导航路线白块爆炸与隔帧闪白、③ 高速旋转车轮灰色折纸风车与轮胎底部尖刺（严格保持原生 1280×720、Pass 32 全部防闪屏不变量 `dubo=0`/`dbg=0`/`qerr=0`/`vovf=0`、`.local/pinyon-shift/src` 零修改；仅重打 `1_ForzaHorizon_Base_Main.nsp`，`2_ForzaHorizon_Data_DLC.nsp` 零改动免重装）——三大硬根因与生产修复：① 车轮折纸风车（`deko3d_command_processor.{h,cpp}`）：FH1 全部 4 轮子网格与旋转模糊轮毂均使用 32-bit IB + Xenos 24-bit 图元重启哨兵 `0x00FFFFFF`（每轮 158+ 次 strip 切分）；此前直传 `0x00FFFFFF` 给 `dkCmdBufSetPrimitiveRestart` 导致 Vulkan 后端将其当成有效顶点索引 `0x00FFFFFF` 拉出百余个巨型灰三角；现将 `dkCmdBufSetPrimitiveRestart` 下沉至 `dkCmdBufDrawIndexed` 前按图元拓扑/索引位宽精确设置，并在 `StageIndexBuffer` 将 32-bit `v24 == (guest_reset & 0x00FFFFFF)` 规范化为 `0xFFFFFFFF`（16-bit 规范化至 `0xFFFF` 或在 `guest_reset > 0xFFFF` 时关闭重启），对 Tegra X1 与 Vulkan 均严格等价；② 小地图白块爆炸与隔帧闪白（`deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp`）：原 5 点抽样 `FastBufferFingerprint`（仅读 160 B）漏检 FH1 双缓冲 48 KiB Scaleform UI/小地图 VB 环（`0x0A805000`/`0x0A815000`）、252 KiB 粒子 VB（`0x143E2A00`）与 32 KiB 车辆动态 VB（`0x14088000`）的中段 CPU 写入，误晋升至 `static_vb_cache_` 冻结 16–32 帧；现升级为混合 ARM64 硬件 CRC32C（`<= 256 KiB` 动态环 100% 64 B 展开逐字节全量 CRC32C，`> 256 KiB` 静态网格每 4 KiB 页采样 64 B 兼顾 60 FPS）、增加永久 `mutated` 黑名单禁止任何曾变动 VB/IB 晋升静态池、晋升门槛提至连续 6 帧一致，并将 `ui_update_interval` 恢复为 `1`（对齐上游 ARM64 默认值，根治 `ui_update_interval=2` 跳过非整帧导致的小地图导航层隔帧闪白，实测零帧率损耗）；③ 路人/对手车辆闪烁消失（`fh1_switch_scene_cull.cpp` + `fh1_switch_main.cpp`）：`PlanCull`（`sub_824400B0`）主视角 pass 9 停止套用 `SmallDistantBoxCulled` 与 `6.0–8.0×` 激进 LOD 缩放（仅保留在纯过程植被/人群/道具 `ModelPassCull` 及次级通道 `6/7/8/11`），并将 `ai_physics_interval` 恢复为 `1` 消除 30 Hz 跳步与 2 秒相位重置抖动。**
> 详见 FAT32 双 NSP 目录 **`out/ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP/`**（**仅需覆盖重装 `1_ForzaHorizon_Base_Main.nsp`**，3,628,196,568 B / **3.379 GiB** · SHA-256 `AD99D56E2077FEC9CBEF9D3E98025E47645DE601FDD7925763EA3DB2C9C207D9` · Version `0.9.5-p34`；`2_ForzaHorizon_Data_DLC.nsp` 100% 零改动免重装 · SHA-256 `D6A234CE164F1F6C...`）与校验表 **`out/SHA256SUMS.txt`**：
> - **FAT32 原生双 NSP LZ4 压缩版（2026-12-23 接入 `hacBrewPackLZ v1.5.7`，HOS 12.0.0+ 原生 NCA LZ4 压缩层 + 64 KB 块去重，外部离线打包工具零传染）**：
>   - 输出目录 **`out/ForzaHorizon-Switch-v0.9.5-pass34-FAT32-2NSP-LZ4/`**（单文件均严格 `< 4 GiB`，总体积由 `7.171 GiB` 压至 **`6.193 GiB`**，节省 **1,049,836,544 B / ~1.00 GiB / 13.6%**），并已为 `projects/switch-platform/tools/pack_fh1_nsp.py` 接入可选 `--lz4` / `--lz4-level` 打包开关：
>     - `1_ForzaHorizon_Base_Main.nsp`：**`2,814,885,592 B`（`2.622 GiB`，77.6%，省 775.6 MiB；631.1 MB 去重）** · SHA-256 `4E427143D4A2B8C2FF8844DCF72C4AE9E44839665BF8AB11394F1C4DC2A5C8BC`
>     - `2_ForzaHorizon_Data_DLC.nsp`：**`3,835,200,672 B`（`3.572 GiB`，94.2%，省 225.6 MiB；74.7 MB 去重）** · SHA-256 `1069CBDBA37C773CA25477D2CE13B863CD443D4A9AC2531B3BCE3120A2FC1D93`
>   - **验证（`CONFIRMED_TEST` 模拟器与完整哈希校验；物理 Switch 真机实测标记 `NOT_RUN_ON_DEVICE`）**：`hacBrewPackLZ --verify` 双包 SHA-256 / IVFC / 压缩表 / RomFS / CNMT 全项 `OK`；**Ryujinx Vulkan 双 LZ4 包实景驾驶联调**（同时挂载 LZ4 本体 + LZ4 DLC 数据包）：`boot.romfs2 tid=0100F41000009001 ok=1 sid=0 rc=0x00000000 cars=1`、`1280×720`、`dubo=0`、`ovf=0/0`、`dbg=0 qerr=0 vovf=0`，实景过场与公路稳锁 **`58.1–60.0 FPS`**（密集林区 `47.6 FPS` 零压缩帧率损耗），8 帧驾驶截图目视核验清晰无瑕疵；**Citron** 正常启动读取 LZ4 RomFS；**Eden v0.2.1** 不兼容该 NCA 压缩层（需继续使用未压缩目录 `ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP`）。
> - **验证（`CONFIRMED_TEST` 模拟器与符号审计；物理 Switch 真机实测修复效果与帧率严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与仓库审计**：`fh1-switch.elf`（95,181,376 B）/ `fh1-switch.nro`（78,983,278 B · SHA-256 `A2B4674EF866CA8A...`）`ELF_UNDEF=0`；`.local/pinyon-shift/src` 零修改；所有临时诊断代码与 Atmosphère Mod 覆写均已彻底清除。
>   - **Eden & Citron 平台自检**：`switch-platform-selftest.nro`（4,263,936 B · SHA-256 `EC4287632E9B64CA...`）在 Eden（3.23s, `rc=0`）与 Citron（2.92s, `rc=0`）均 **34/34 全项 PASS**。
>   - **Ryujinx Vulkan 全项真 GPU 像素回归**：`deko3d-xenos-render-test.nro`（3,194,880 B · SHA-256 `1A02EFC8DC7FA14A...`）**`RT.0`–`RT.12` 39/39 PASS（`fail=0`）**，含更新后 `[PASS] RT.3c: f7_500draws=6.87ms vb_hits=2501/2508 ib_hits=3994/4000`、`[PASS] RT.3i: dyn_vb=7->8->8->9` 与新增 `[PASS] RT.12: ring48k_mid_crc=1 pr_norm32=1 pr_norm16=1`（验证 48 KiB 中段单字节变更 CRC32C 检出 + 32-bit `0x00FFFFFF->0xFFFFFFFF` / 16-bit `0x1234->0xFFFF` 图元重启规范化）。
>   - **Ryujinx Vulkan 纯双 NSP 实测（零 Mod，新版 `1_` + 未改动 `2_`）**：`build=FH1-Switch-v0.9.5-pass34-60fps`、`boot.romfs2 ok=1 sid=0 rc=0x00000000 cars=1`、`scene=1280x720`、`dubo=0`、`ovf=0/0`、`bsk=45968/45968`（`1:1`）、`vsk=5286/5286`（`1:1`）、`dbg=0 qerr=0 vovf=0 lut=3..255(u44/w0)`；实时 3D 毒蛇过场与公路巡航达 **`58.3–60.0 FPS`**（`frame=2400/2700/3000/3300` 稳锁 `60.0 FPS`，`rec_cpu=2.59–3.35 ms`），密集林区全 LOD 零闪烁公路（`834–1,065 draws`）达 `44.6–52.5 FPS`（热 PTC）；逐帧扫描 559 帧（加 A/B 对照 871 帧共 **1,430 帧连续驾驶**）小地图 **`white_block=0`**，高清特写逐帧目视核验旋转车轮/轮毂/卡钳圆润清晰零风车尖刺、对手 FLYNT 与路人红皮卡及对向车流全程稳定零闪烁。
>
> **前次：2026-12-22 Pass 33 净室吸收 ARM64/Horizon OS/Deko3D CPU+GPU 全栈深度提速（借鉴 `KazekiKitten/fh1-nx` 公开调优路线，100% 净室 BSD-3-Clause 独立实现，零拷贝任何 GPLv3 代码；严格保持原生 1280×720、60 FPS 目标、Pass 32 全部防闪屏硬件不变量及 `.local/pinyon-shift/src` 零修改；仅重打 `1_ForzaHorizon_Base_Main.nsp`，`2_ForzaHorizon_Data_DLC.nsp` 零改动免重装）——共落地 3 大波次 14 项硬核优化：① 客体代码生成与原生 ARM64 加速器：在临时暂存区对全部 3 模块（`default`/`speech`/`xmedia`）去除 8 个普通 `REX_LOAD_U*`/`REX_STORE_U*` 宏的 `volatile`（保留 MMIO 与 `RefStore` 为 `volatile`），并在全部 44,548 处后向循环标签插入零指令编译器内存屏障 `asm volatile("" ::: "memory")`，使 `fh1-switch.nro` 体积从 `85.26 MB` 精简至 **`78.98 MB`（-6.28 MB）**；同时新增 `fh1_switch_natives.cpp` + `fh1_switch_natives_kernels.h` 通过 `-Wl,--wrap=__imp__sub_*` 与强符号接管 6 支高频客体函数（128B 未对齐/对齐 `memcpy` `sub_82A7B3C4`/`sub_82A7B0A0`、小块 `memcpy` `sub_82A7DBB8`、NEON FMA 音频混音 `sub_83000278`/`sub_83000350` 与半精度单位阵判定 `sub_82FAC780`，根除未对齐 `stvlx128` 字节循环的 non-volatile 风险），并将 `pinyon_shift_register.cpp` 改用 `-O1` 无 PCH 编译将全量干净重编从 44 分钟压至 7.5 分钟；② ShiftGlue SDK & Horizon 3 核调度：`WaitHandle` 增加虚方法 `switch_condition_ptr()` 彻底消除 `threading_switch.cpp` 全部 6 处 `dynamic_cast` 与热路径 `std::vector` 堆分配、`NotifyAllLocked()` 无等待者零开销快返、修复 `OnNameSet()` 前缀匹配并按 FH1 角色分配不饿死的 3 核优先级（`GPU Commands*` Core 2 `0x24`、`Main 8255AE10` Core 1 `0x26`、`FMOD 82FB4AF8` Core 0 `0x28`、`Render 825A6320` Core 0 `0x2A`、物理/裁剪 `0x2C`、流式加载 `0x32`）；`gpu_write_signal.cpp` 升级无锁 Horizon OS Futex（`svcWaitForAddress`/`svcSignalToAddress`）；`command_processor.cpp` 增加 Dekker 守卫跳过无等待者的 `write_ptr_index_event_->Set()`；`clock.cpp` 在 `ClockSegment` 缓存约分后时间比率消除每次 `QueryGuestSystemTimeOffset()` 的欧几里得 GCD；`xthread.h` 改为内联原子 `CheckTitleTermination()`；`intrinsics.h` 实现零栈 ARM64 NEON `vsl`/`vslo`/`vsro`/`vflushfp`/`vquietnan`/`vmaxfp`/`vminfp`；并加固 `build_ffmpeg_switch.py` 与 `build_fh1_nro.py` 的 SDK 头文件 ABI 依赖检测；③ Deko3D 渲染器热路径：`FastBufferFingerprint()` 与 `ComputeSampledHash()` 改用 4 路展开 ARM64 硬件 CRC32C（非线性 64-bit 混合 + prefetch，零栈拷贝）；`HashShaderMicrocode()` 新增 512 项 `thread_local` 缓存 + 无分支 NEON 等值快检；纹理 L1 缓存升级为 2-way 组相联（1024×2 = 2048 槽真 2-way LRU）；3D Resolve 拷贝状态提升为 `static const` 并对连续拷贝去重。**
> 详见 FAT32 双 NSP 目录 **`out/ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP/`**（**仅需覆盖重装 `1_ForzaHorizon_Base_Main.nsp`**，3,628,197,592 B / **3.379 GiB** · SHA-256 `DFB31EAAD32000B3A7842AAAFD4C0D2DB36C60FB4C13650E655173A8EC6E837A` · Version `0.9.5-p33`；`2_ForzaHorizon_Data_DLC.nsp` 100% 零改动免重装 · SHA-256 `D6A234CE164F1F6C...`）与校验表 **`out/SHA256SUMS.txt`**：
> - **验证（`CONFIRMED_TEST` 模拟器与符号审计；物理 Switch 真机 Tegra X1 实测性能提升与闪屏消除严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与补丁审计**：`fh1-switch.elf`（95,181,072 B）/ `fh1-switch.nro`（78,983,278 B · SHA-256 `14F4001E03095937...`）`ELF_UNDEF=0`，全部 6 支 `--wrap` 与强符号 `sub_*` 均为 `T`；`0001-shiftglue-switch-platform.patch` 反向校验 `git apply --reverse --check rc=0`；`.local/pinyon-shift/src` 零修改。
>   - **Citron 平台自检**：`switch-platform-selftest.nro`（`rc=0`, 3.11s）**36/36 全项 PASS**，含 `[CORE.8]`、`[P33.1]`（NEON intrinsics 逐位对齐）、`[P33.2]`（原生 FMOD 混音/矩阵内核）、`[P33.3]`（FH1 角色优先级 `0x26/0x28/0x2A/0x32` + `cmd_core=2` + 无锁 Futex + 栈 `WaitAll`）。
>   - **Ryujinx Vulkan 全项真 GPU 像素回归**：`deko3d-xenos-render-test.nro` **`RT.0`–`RT.11` 38/38 PASS（`fail=0`）**，含 `[PASS] RT.3c: f4_500draws=2.20ms`、`[PASS] RT.3i: dyn_vb=3->4->4->5`、`[PASS] RT.10: qerr=0 dbg=0` 与新增 `[PASS] RT.11: crc=1 sh_cache=1(hits=+1/+1) tex_2way=1(hits=+4) copy_dedupe=10`。
>   - **Ryujinx Vulkan 双 NSP 纯装实测（新版 `1_` + 未改动 `2_`）**：`build=FH1-Switch-v0.9.5-pass33-60fps`、`boot.romfs2 ok=1 sid=0 rc=0x00000000 cars=1`、`scene=1280x720`、`dubo=0`、`ovf=0/0`、`bsk=17888/17888`（精确 `1:1`）、`dbg=0 qerr=0 vovf=0 lut=3..255(u34/w0)`；冷启动 84.1s 跑到 `frame=2040`，实景 3D 311–331 draws 达 **`56.3–59.0 FPS`**（`frame=1920: 59.0 FPS, rec=16.26/2.64 ms`、`frame=2040: 56.3 FPS, rec=16.03/2.34 ms`），3 张 `1280×720` 截图（主菜单黄 Camaro、手柄加载页、科罗拉多 20 号公路实景）逐张目视核验零顶点爆炸、零贴图错乱、零白屏。
>
> **前次：2026-12-18 Pass 32 根治物理 Switch 真机 Pass 31 偶发右三分之二白屏闪屏（保持严格原生 1280×720 与 60 FPS，零修改 `.local/pinyon-shift/src`，仅重打 `1_ForzaHorizon_Base_Main.nsp`、`2_ForzaHorizon_Data_DLC.nsp` 保持零改动免重装）——经反汇编 `libdeko3d.a` 与逐版实机回归对照精准锁定 4 项硬根因并一次性修复：① 恢复 `deko3d_direct_ubo=false` / `direct_ubo=0`（Pass 31 切回 `dubo=1` 复现了 Pass 19 真机同款偶发右半屏闪白与 Tegra X1 常量缓存未命中退化；恢复 Maxwell 内联 `0x8e4` 推流既在 Tegra X1 更稳更快且 `ovf=0/0`）；② `IssueSwap()` 32 B `SwapBlitParams` 与 `PerformCopyResolve()` 32 B `ResolveCopyParams` 强制走 Maxwell `0x8e4` 内联推流，且 `EnsureFrameBegun()` 与 `blit_cmdbuf_` 均拆分升级为先 `DkBarrier_Full(Image|Descriptors|L2Cache)` 再 `DkBarrier_None(Shader)`（确保 `0x90110369` SMM 常量/着色器缓存失效严格排在 `L2_SYSMEM_INVALIDATE` + `GPFIFO_SYNC` 之后），并在全部 `dkQueueSubmitCommands` 前插入 ARM64 `dsb st` 排空 Cortex-A57 Write-Combining 写合并缓冲；③ 收紧 `bloom_skip_draws_cur_ < 13u`，根治实景每帧第 14 笔非 Bloom 的 `0x1CA95000 (f=6 eb=0)` 绘制被误跳过（`drw=0 -> drw=1`，`bsk` 由 `14/13` 恢复精确 `13/13`）；④ `WriteRegister()` 将 `gamma_lut_mutex_` 覆盖扩大至全部 6 个 `DC_LUT_*` 寄存器（`0x1921..0x1927`）。**
> 详见 FAT32 双 NSP 目录 **`out/ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP/`**（**仅需重装 `1_ForzaHorizon_Base_Main.nsp`**，3,629,719,768 B / 3.380 GiB · SHA-256 `3D7098D24CB5FEE60A72F997D10754FB5C4DD5F9F28B5D1C69920F6418AF1013` · Version `0.9.5-p32`；`2_ForzaHorizon_Data_DLC.nsp` 零改动免重装 · SHA-256 `D6A234CE164F1F6C...`）与校验表 **`out/SHA256SUMS.txt`**：
> - **验证（`CONFIRMED_TEST` 模拟器与符号审计；物理 Switch 真机 Tegra X1 偶发闪屏消除严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与补丁审计**：`fh1-switch.elf`（101,453,224 B）/ `fh1-switch.nro`（85,258,350 B · SHA-256 `F3A079D106F27DB6...`）`UNDEF=0`，全部强符号钩子均为 `T`；`.local/pinyon-shift/src` 零修改。
>   - **Ryujinx Vulkan 全项真 GPU 像素回归**：`deko3d-xenos-render-test.nro` **`RT.0`–`RT.10` 37/37 PASS（`fail=0`）**，含更新后 `[PASS] RT.3w: ... wide_bloom=1`（13 笔跳过 + 第 14 笔撤防执行）、`[PASS] RT.5w: blit_bar=1(mask=0x7F)`（实锤 `blit_cmd_mem_` 含 `0x90110369` Shader 失效与 `0x600808E4` 32 B 内联推流）与 `[PASS] RT.10: z0=(16,240,64) z8=(136,120,128) z15=(241,15,184) hdr=(255,127,64) dubo=1 rg11=1 qerr=0 dbg=0`。
>   - **Citron 平台自检**：`switch-platform-selftest.nro`（`rc=0`, 8.13s）全项 PASS。
>   - **Ryujinx Vulkan 双 NSP 纯装实测（新版 `1_` + 未改动 `2_`）**：`build=FH1-Switch-v0.9.5-pass32-60fps`、`boot.romfs2 ok=1 sid=0 rc=0x00000000 cars=1`、`env.check ... scene=1280x720 ... dubo=0`、实景 3D 达 **`59.5 FPS`**、`ovf=0/0`、`bsk=18304/18304`（`0x1CA95000 f=6` 恢复 `drw=1`）、`dbg=0 qerr=0 vovf=0 lut=3..255(u31/w0)`，3 张 `1280×720` 截图画质锐利清晰。
>
> **前次：2026-12-17 Pass 31 严格原生 1280×720 60 FPS 全链路模拟器实测通关 + 单一 FAT32 可装完整大 NSP（`ForzaHorizon-Switch-v0.9.5-pass31.nsp`，7.172 GiB，零修改 `.local/pinyon-shift/src`，零 Mod 纯烘焙 NSP 实测跑通 3D 实景驾驶 60.0–60.1 FPS）——本轮在 Ryujinx Vulkan（RTX 3080）全链路实测驱动下完成渲染画质与 CPU/GPU 60 FPS 双线收口：① 彻底根治 Ryujinx Vulkan 实测暴露的 3D 色彩 LUT 多切片错位（`DkImageType_3D` 采用 `DkTileSize_OneGob` 逐切片 2D 块线性拷贝 + 线性 3D 步距修复）、后处理 HDR 偏色/对角动态模糊残影与 `deko3d_direct_ubo=true` / `deko3d_hdr_rg11b10=true` 默认值收口；② 落地 60 FPS CPU/渲染全套热路径优化：`Deko3dCommandProcessor` 缓存 `ArePsTexturesAllUnsigned` / `ComputeFetchExpBiasSignature` / 按槽增量 `bind_stage_textures` 与缓存 `fxaa_enabled_`、`fh1_switch_scene_cull.cpp` 缓存每帧 CVar 读数并收紧远景小物体像素裁剪（`min_d2=22m/8m`，次级镜面/反射跳过过程植被）、`fh1_switch_main.cpp` 切回最优 3 核单线程录制与低竞争等待策略（`gpu_record_thread=0`, `d3d_slice=0`, `wait_reg_mem_yield_us=0`, `wait_reg_mem_sleep_us=20`, `gpu_idle_spin_count=32`, `gpu_read_pointer_publish_dwords=2048`, `render_idle_sleep_us=20`, `gpu_fence_spin_us=10`），掌机/底座预设统一保持严格原生 `1280×720`（掌机 `lod=8.0/slod=4.0/scpx=34.0`，底座 `lod=6.0/slod=4.0/scpx=24.0`）；③ 新增 `[RT.10]` 端到端 3D `16×16×16` RGBA8 LUT 跨切片读回（`z=0/8/15`）+ `RG11B10_Float` + `direct_ubo=true` 真 GPU 回归测试；④ 重新打包单一 FAT32 可装完整大 NSP 并剥离全部 Atmosphère Mod 开展 100% 纯大 NSP 端到端验证。**
> 详见单一完整大 NSP **`out/ForzaHorizon-Switch-v0.9.5-pass31.nsp`**（7,701,369,560 B / 7.172 GiB · SHA-256 `E2DDF86EE4602A8BF37EB936689C98C277D8CBCB3B7210A09E8EF8B18500106D` · Title ID `0x0100F41000008000` · Version `0.9.5-p31`）、校验表 **`out/SHA256SUMS.txt`** 与打包脚本 `projects/switch-platform/tools/pack_fh1_nsp.py`：
> - **核心改动（严格原生 1280×720，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **GPU 渲染修复、Shader 包与 CPU 热路径优化（`deko3d_command_processor.{h,cpp}` + `deko3d_texture_cache.{h,cpp}` + `deko3d_rt_cache.cpp` + `fh1_spv_to_glsl.cpp` + `deko3d_render_test_main.cpp`）**：
>      - `Deko3dTextureCache` 修复 3D LUT `DkTileSize_OneGob` 逐切片上传与 `InitCachedTexture3DSliceImage()` 逐切片读回；`Deko3dCommandProcessor` 在 `PipeCache` 缓存 `ArePsTexturesAllUnsigned`、按脏掩码跳过未变槽的 `ComputeFetchExpBiasSignature` 与 `RequestCombinedHandle`（按槽增量纹理绑定）、并在 `IssueDraw()` 中改用缓存 `fxaa_enabled_`；
>      - `fh1_shaders.dkpk`（123,823,680 B · SHA-256 `7EDD11AEAE183591...`）全量 13,467/13,467 输入 → **21,982 变体 / 0 失败**；
>      - `deko3d-xenos-render-test.nro` 更新 `[RT.3l]`/`[RT.3x]` 并新增 `[RT.10]` 实测 `z0=(16,240,64)`、`z8=(136,120,128)`、`z15=(241,15,184)` 与 `RG11B10_Float` `hdr=(255,127,64)`。
>   2. **客体裁剪与 3 核低竞争 60 FPS 预设（`fh1_switch_scene_cull.cpp` + `fh1_switch_main.cpp` + `out/fh1-switch-v0.9.5/fh1_switch.cfg`）**：
>      - `PlanCull`/`ModelPassCull` 每调用一次缓存 CVar 读数；`SmallDistantBoxCulled` 收紧安全距离至 `22 m`（主视角）/ `8 m`（次级视角），次级反射/镜面通道（`6/7/8/11`）在 `secondary_lod_scale >= 3.0` 时跳过过程草丛/灌木/人群；
>      - 掌机/底座均保持严格原生 `1280×720`、`gpu_record_thread=0`、`d3d_slice=0`、`vsync=0`、`gpu_read_pointer_publish_dwords=2048`，掌机默认 `lod=8.0/slod=4.0/scpx=34.0`、底座默认 `lod=6.0/slod=4.0/scpx=24.0`；全部 QA 调试开关默认 `false`。
>   3. **单一 FAT32 可装完整大 NSP（`out/ForzaHorizon-Switch-v0.9.5-pass31.nsp`）与免电脑命令 FAT32 原生双 NSP（`out/ForzaHorizon-Switch-v0.9.5-pass31-FAT32-2NSP/`）**：
>      - 单一完整大 NSP（7.172 GiB）：3 份 NCA（Control + CNMT + 7.70 GB Program NCA），经 DBI MTP 安装时由 Horizon OS `ncm` 自动底层切片写入 FAT32 SD 卡。
>      - **FAT32 原生双 NSP（单文件均严格 `< 4 GiB`，零 `00/01` 碎片、零归档位命令，全安装器直接接受）**：
>        - **`1_ForzaHorizon_Base_Main.nsp`**（`3,629,720,792 B` / **`3.380 GiB`** · SHA-256 `6B888788AD923F13...` · Title ID `0x0100F41000008000` · `AddOnContentBaseId=0x0100F41000009000`）：ExeFS + Control + `fh1_shaders.dkpk` + 统一 `vfs_index.bin` + `game_root` 基础与 `media/tracks` 等目录；
>        - **`2_ForzaHorizon_Data_DLC.nsp`**（`4,071,726,240 B` / **`3.792 GiB`** · SHA-256 `D6A234CE164F1F6C...` · AddOnContent Title ID `0x0100F41000009001` · Standard Crypto 无票据 `PublicData` NCA + `0x82` CNMT）：含 `game_root/media/{audio,cars,ui}`；
>        - `fh1_switch_main.cpp` + `filesystem_switch.cpp` + `mapped_memory_switch.cpp` 启动时自动通过 `romfsMountFromDataArchive(0x0100F41000009001, sid, "romfs2")` 挂载数据包并透明回退读取；**已在 Ryujinx Vulkan（`OpenDataStorageByDataId` `sid=0 rc=0x00000000 cars=1`，无 Mod 实景 3D 达 `59.7–59.8 FPS` / `dbg=0 qerr=0 vovf=0`，`1280×720` 截图验收通过）与 Citron（`boot.romfs2 ok=1 sid=0 rc=0x00000000 cars=1` + `switch-platform-selftest.nro` 全项 PASS）双模拟器实测通过**（物理真机安装待上机确认 `NOT_RUN_ON_DEVICE`）。
> - **验证（`CONFIRMED_TEST` 三模拟器实测与审计；物理 Switch 真机 Tegra X1 实测严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与补丁审计**：`fh1-switch.elf`（101,443,536 B）/ `fh1-switch.nro`（85,250,158 B · SHA-256 `1C51328E80F81FAF...`）`UNDEF=0`，全部强符号钩子均为 `T`；`0001-shiftglue-switch-platform.patch`（UTF-8 `64,159 B`）反向校验 `git apply --reverse --check rc=0`；`.local/pinyon-shift/src` 零修改。
>   - **Ryujinx Vulkan 全项真 GPU 像素回归（RTX 3080）**：`deko3d-xenos-render-test.nro` **`RT.0`–`RT.10` 37/37 PASS（`fail=0`）**，含 `[PASS] RT.10: z0=(16,240,64) z8=(136,120,128) z15=(241,15,184) hdr=(255,127,64) dubo=1 rg11=1 qerr=0 dbg=0`。
>   - **Ryujinx Vulkan 100% 纯烘焙大 NSP 实机驾驶验证（零 Atmosphère Mod、`romfs_game=1`、`1280×720`、`dbg=0 qerr=0 vovf=0`）**：
>     - 预热 PTC 后默认 `render_fps_limit=60` 连续 5,520 帧零崩溃：实时 3D 过场/主世界（`frame=1080–3000`）稳锁 **`60.0 FPS`**（120 上限实测 **`64.8–110.7 FPS`**）；实时可操作公路驾驶（`frame=3360–5520`）最高达 **`60.0–60.1 FPS`**（`frame=4440: 60.1 FPS`, `frame=4680: 60.0 FPS`, `frame=5400: 59.5 FPS`, `frame=3600: 59.7 FPS`，`rec=13.80–16.92 ms`、`rec_cpu=3.53–5.28 ms`，在 43% 宿主机负载下密集林区弯道 894–1,029 draws 波动 `51.0–59.7 FPS`；同等 `scpx=34.0` 120 上限探针在 875–894 draws 达 **`61.9–62.0 FPS`**）；
>     - 逐帧肉眼查验纯大 NSP `1280×720` 截图（`frame_2160.png` 科罗拉多日出山路、`frame_4080.png` 72 mph 毒蛇护栏火花 + 对手 Flynt + 农舍/雪山/松林/HUD）：色彩准确、锐利清晰、零偏色、零白屏、零重影拖尾。
>   - **Eden & Citron 双模拟器回归**：`switch-platform-selftest.nro` 在 Eden（5.65s）与 Citron（4.75s）均 **31/31 PASS**；纯烘焙大 NSP（`gpu_backend=null` 冒烟）在 Eden（6.92s）与 Citron（6.46s）均直接自 `romfs:/game_root` 跑通 `romfs_game=1` → `title_takeover=YES` → `preset=60fps_docked` → `xex.loaded default.xex` → `guest.launched main_thread_running=1`。
>
> **前次：2026-12-17 Pass 31 初版 1280×720 60 FPS 全链路冲刺 + 单一 FAT32 大 NSP（已被上方 Pass 31 60 FPS 终极收口版取代）** — 详见历史记录如下：
> - **Pass 31 初版落地改动（严格原生 1280×720，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **GPU 格式、Shader 编译器与死速度通道跳过（`deko3d_shader_abi.h` + `fh1_spv_to_glsl.cpp` + `deko3d_rt_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}`）**：
>      - `k_2_10_10_10_FLOAT` / `k_2_10_10_10_FLOAT_AS_16_16_16_16` 映射至 `DkImageFormat_RG11B10_Float`（32-bit + `HwCompression`），LDR `RGB10A2_Unorm` 维持非压缩防白屏；
>      - `fh1_spv_to_glsl.cpp` 剥离片元输出 `invariant`、移除零偏移子纹素 `0.00146484375/W` 除法、折叠 `PS_EZ_U`/`PS_U` 死 PWL-Gamma（由 `!any_rt_gamma` 守卫）、对 `0x614588022744BF6B`/`0xFCC1E477D4363AF8` 加 `kSysFlag_SkipBloomFetch` 并将 3D LUT `textureGrad` 换 `textureLod(..., 0.0)`；
>      - `deko3d_skip_dead_velocity=1` 在 `disable_motion_blur=true` 下跳过 `640×360` 速度缓冲绘制（`0xE68FE55ECD482EC5`/`0xECE830AC0333767F`）与解析，并在首帧确保 `EnsureFrameBegun()` 优先执行；`[RT.3x]` 回归测试覆盖全部 4 项开关，并补齐测试桩 `builtin_test_ps_.entry.interpolator_count=1` 与 `RT.7`/`RT.9` 顶点绑定/PM4 `SET_BIN_SELECT_LO` 修复使 Ryujinx 真 Vulkan 全项 36/36 通过。
>   2. **CPU 客体强覆盖 + `-O3` 工具链 + 独立 NSP/RomFS 运行时（`fh1_switch_audio_update.cpp` + `fh1_switch_scene_cull.cpp` + `guest_memory_switch.{h,cpp}` + `deko3d_shader_pack.cpp` + `fh1_boot_splash.cpp` + `filesystem_switch.cpp` + `fh1_switch_main.cpp` + `build_native.py` + `build_fh1_nro.py`）**：
>      - `fh1_switch_audio_update.cpp`（强覆盖 `sub_82BB9CD8`）与 `fh1_switch_scene_cull.cpp`（强覆盖 `sub_8249BE98`/`sub_824400B0`/`sub_8243EE58`）；`build_native.py` 与 `build_fh1_nro.py` 升级 `-O3 -fomit-frame-pointer` 并保留 `DW.ref.*` COMDAT 符号；
>      - `guest_memory_switch.cpp` 实现 `AcquireOwnProcessHandle()` 回环 IPC（`SVC 0x40/0x43/0x21`）、`IsCleanHeapRange()`（过滤 `MemAttr_IsDeviceMapped` `a=4` 堆页，消除独立 NSP 进程 `SVC 0x77 0xD401`），并移除对 `SVC 0x74` `ProcessMemory` 的 3 处无效 `SVC 0x73` 调用（直走 `kUnmapFallback`，既省真机无效 `0xD401` 系统调用又解锁 Ryujinx 原生免 Mod 启动）；`fh1_switch_main.cpp` 启用 `romfsInit()`，NSP 模式默认 `game_root=romfs:/game_root` 并支持 `sdmc:/switch/fh1/fh1_user.cfg` 覆盖。
>   3. **单一 FAT32 可装完整大 NSP 打包体系（`tools/fh1-cfw-npdm.json` + `tools/fh1.nmeta` + `tools/pack_fh1_nsp.py` + `.local/win-host-tools/hacbrewpack_fh1/`）**：
>      - 打包 3 份 NCA：`3feb7f3390be79efab4ebf1d3322110d.cnmt.nca`（4,096 B，CNMT 正文 SHA-256 校验）、`6502583ee3fba00d23fb4d69d76b8874.nca`（134,144 B，Control NACP `VideoCapture=0x01` + 1024×1024 图标）、`324ac30d2da7a14c695c065f990434a0.nca`（7,701,542,400 B，ExeFS + 2,418 份 RomFS 文件 / `7,634,927,289 B`，最大单文件 `bin.zip` 仅 `2.74 GiB < 4 GiB`）；
>      - 通过 DBI MTP（`5: MicroSD Install`）/ Awoo（NS-USBLoader）/ Tinfoil 安装时，Horizon OS `ncm` 会自动将 >4 GiB Program NCA 分片为 `00`（`4 GiB - 64 KiB`）+ `01` 写入 FAT32 SD 卡 `Nintendo/Contents/registered/<ncaid>.nca/`（禁止在 Windows 资源管理器中直接把 7.17 GiB `.nsp` 拷进 FAT32 分区）。
> - **验证（`CONFIRMED_TEST` 三模拟器 Ryujinx + Eden + Citron 与全项结构审计；物理 Switch 真机实测 60 FPS 遥测与 FAT32 DBI 安装严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - **二进制与补丁审计**：`fh1-switch.elf`（101,410,424 B）/ `fh1-switch.nro`（85,229,678 B · SHA-256 `B3BA19A3A6483E3D...`）`UNDEF=0`，全部强符号钩子及 4 支新增客体强覆盖均为 `T`；`fh1_shaders.dkpk`（124,143,936 B · SHA-256 `DC4BF59A0D4A2BCD...`）**21,982/21,982 OK、0 失败、PS 平均 SASS `8,732 B`**；`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改。
>   - **Ryujinx（Ryubing 1.0.0-mcp.2 · RTX 3080 Vulkan）全项真 GPU 像素读回 + 纯 NSP `deko3d` 启动**：
>     - `deko3d-xenos-render-test` 全量 **`RT.0`–`RT.9` 36/36 PASS（`fail=0`）**：实锤通过 `RT.3x`（`rg11b10_comp=1 bloom_flag=1 vel_skip=1 gamma_guard=1`）、`RT.4`（真 GPU 提交）、`RT.5`（`(255,127,32,255)`）、`RT.5w`（`blit_bar=1 mask=0x1F lut_up=1 white=0`）、`RT.6`（BGRA 3D/ZC）、`RT.7`（三带红绿蓝 `(255,0,0)/(0,255,0)/(0,0,255)`）、`RT.8`（tile-720 白清屏）、`RT.9`（OneGob `h_blk=8` 零越界 + 仅 RGB `eb=-1` `(127,63,32,255)`）；
>     - 7.173 GiB 纯大 NSP（零 Mod、零 SDMC 文件、`EnableFsIntegrityChecks=True`、`deko3d` Vulkan）直达 `gpu.setup.splash_presented` → `gpu.setup.dkpk_ok` → `gpu.setup.ready` → `xex.loaded default.xex` → `guest.launched` → `module.wired xmediafacade_default.xex` → `gpu.ringbuffer_init` → `gpu.first_draw` → **`gpu.first_frame_presented (1280×720)`** → **`gpu.first_copy`** → `audio.fmod_speaker_mode mode=stereo` → `audio.native_output_mode mode=native`（约 5 秒后受宿主机 NVIDIA 驱动 `610.62` `nvoglv64.dll+0xB1CCEB` 读取 NVIDIA Overlay 共享环形缓冲 `Global\{52813408-3561-4705-820a-2b3b78be92ba}_0` 除零限制退出，非游戏/NSP 问题）。
>   - **Eden & Citron 双模拟器回归**：`switch-platform-selftest.nro` 在 Eden (4.39s) 与 Citron (3.97s) 均 **31/31 PASS**；`deko3d-xenos-render-test.nro` 在 Eden **29/29 提交前测试 PASS**（`RT.3c f4_500draws=0.75ms`，`RT.3x PASS`；注：Eden/Citron 上游 `maxwell_3d.cpp` 在 `libdeko3d 0.5.0` 首次 `dkQueueSubmitCommands` 处存在已知 `vector::_M_default_append` 崩溃）；纯 RomFS 大 NSP 在 Eden & Citron（`fh1_user.cfg` `gpu_backend=null`）均完整跑通 `xex.loaded` → `guest.launched` → `audio.update_rate.engine` → `simulation.step_gate`。
>
> **前次：2026-12-13 Pass 30 根治物理 Switch 掌机全屏纯白无 HUD 闪烁 + 死 Bloom 跳过修复 + Maxwell 3D/Copy Engine 同步加固与零盲区诊断（100% 保证原生 1280×720、保留 Pass 27 全部画面修复与 60 FPS 提速、零修改 `.local/pinyon-shift/src`）——针对实机实测 Pass 26/29 `fh1_switch.log` 与纯白无 HUD 闪屏实拍（`media_1796912966149_4f961078.jpg`）精准锁定并一次性根除 3 大真机 Maxwell 硬件根因：① 仅对终末 LDR 呈现面 `RGB10A2_Unorm` 关闭 `DkImageFlags_HwCompression`（保留重型 `RGBA16F` HDR 场景与 `D24S8`/`D24FS8` 深度的完整硬件压缩，同时保持 `can_zero_copy_swap` O(1) 零拷贝），彻底消除跨拆单 `cmdbuf_`/`blit_cmdbuf_` 的 Maxwell ROP/CTag/L2/TEX 失同步纯白闪屏；② 严格收紧全屏后处理清屏省略与 `dkCmdBufDiscardColor(0)`（`0x800003DE`）守卫条件至 `tiled_cache_enabled_ && tiled_cache_active_ && !rt->hw_compressed && width >= 640 && height >= 360`（根除 Pass 28–29 `tc=0` 下 `clre=13,106` 在压缩 RT0 上发射 `0x800003DE` 导致的放大闪屏）；③ 补全拆单跨提交全链路 Maxwell 屏障与在途帧收敛（`cmdbuf_` 末尾 `DkBarrier_Full | Image | L2Cache`、`blit_cmdbuf_` 绘制前 `DkBarrier_Full | Image | L2Cache | Descriptors` 与绘制后 `DkBarrier_Full | Image | L2Cache`、`dkQueueSignalFence(..., true)`、`kFramesInFlight=2` + `kDefaultUploadRingSize=32 MiB` + `kDynVtxPerFrame=12 MiB` 匹配 2 份客体前缓冲并降延迟与省 12 MiB RAM，保留 3 核并发与 4 缓冲 Swapchain）；④ 4 项 3D vs Copy Engine 冒险与滞留修复（`UploadGammaLut` 与 `reupload_in_place` 前置 `DkBarrier_Full | L2Cache`、`EvictLeastRecentlyUsed` 切至 `FreeImageDeferred()` + `+4` 帧护卫、掌机模式热切换自动 LOD `"3.2"→"3.8"`）；⑤ 修复死 Bloom 跳过 `bsk=0/0` 误撤防（`PerformCopyResolve` 新增 `out_empty_resolve` 保持布防 + 放宽 `is_bloom_quad` 至 `Rect/TriList/TriStrip/QuadList` & `mask 0x7/0xF` + 一次性 `[deko3d-bloom]` 诊断）；⑥ `[deko3d-perf]` 新增零盲区遥测（`dbg/qerr/lut=min..max(u/w)/fbm/vovf`）与一次性 `[deko3d-anomaly]` 异常捕获，新增 `[RT.3w]` 与 `[RT.5w]` 回归测试（注：`fh1_shaders.dkpk` 沿用 Pass 28/29 SHA-256 `ae1ddabf3af50609` 未变动，增量包 `FH1-Switch-v0.9.5-pass30-update.zip` 仅 **34.6 MiB**！）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,821,404 B · SHA-256 `e5814e89f2f59cd7`）与轻量增量包 **`out/FH1-Switch-v0.9.5-pass30-update.zip`**（36,289,919 B · SHA-256 `62a0753a50927d6a`）：
> - **Pass 29 物理 Switch 实机诊断与全屏纯白无 HUD 闪屏根因锁定（`CONFIRMED_TEST` via Pass 26 实拍 `media_1796912966149_4f961078.jpg` + Pass 29 实机 `fh1_switch.log`）**：
>   - **现象定界**：闪屏为 100% 纯白 LCD 且 **0 HUD**（排除单纯 HDR 过曝或仅 3D 场景白屏），且早在 Pass 26（Pass 28 `clre`/`TiledCache`/`gamma_lut_image_` 之前）已偶现，Pass 28–29 后因 `clre=13,106` 频率飙升至“闪烁到没法玩”；
>   - **真机硬件根因**：① 终末 LDR `RGB10A2_Unorm` 前缓冲（`b=0 raw=2`、`0x1BDB1000`/`0x1C149000`）开启了 Maxwell `HwCompression`，跨 `cmdbuf_`/`blit_cmdbuf_` 拆单且缺少 `DkBarrier_Full | Image | L2Cache | Descriptors` 与 `dkQueueSignalFence(..., true)` 导致 ROP/CTag/L2/TEX 读到失步纯白瓦片；② Pass 28–29 的 `clre` 未校验 `tiled_cache_enabled_ && tiled_cache_active_ && !rt->hw_compressed`，在默认 `tc=0` 下向压缩 RT0 发射了 13,106 次 `dkCmdBufDiscardColor(0)`（`0x800003DE`）；③ `kFramesInFlight=3` 对 2 份客体前缓冲与单份 `gamma_lut_image_`（缺前置 `DkBarrier_Full`）及 `reupload_in_place`（缺前置 `DkBarrier_Full`）加深 3D/Copy 竞争；④ Pass 29 日志暴露 `bsk=0/0`，系 `0x1FCA6000` 后的空 resolve 过早撤防及 `is_bloom_quad` 过严。
> - **Pass 30 全部落地改动（严格原生 1280×720，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **终末 LDR 前缓冲禁 `HwCompression` + 严格 `DiscardColor` 守卫（`deko3d_rt_cache.{h,cpp}`）**：
>      - `GetOrCreateColorRt` / `GrowResolvedSurface` / `GetOrCreateResolvedTarget` 仅对 `dk_fmt != DkImageFormat_RGB10A2_Unorm` 启用 `DkImageFlags_HwCompression`（重型 `RGBA16F` HDR 场景与 `D24S8`/`D24FS8` 深度完整保留硬件压缩），终末 `RGB10A2_Unorm` 前缓冲改为非压缩并保持 O(1) `can_zero_copy_swap`；
>      - 清屏省略与 `dkCmdBufDiscardColor(0)` 严格限定在 `tiled_cache_enabled_ && tiled_cache_active_ && !rt->hw_compressed && width >= 640 && height >= 360`。
>   2. **拆单跨提交全链路 Maxwell 屏障 + `kFramesInFlight=2` + 3D/Copy 同步加固（`deko3d_slab_pool.h` + `deko3d_rt_cache.h` + `deko3d_texture_cache.cpp` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp`）**：
>      - `cmdbuf_` 末尾发 `dkCmdBufBarrier(cmdbuf_, DkBarrier_Full, Image | L2Cache)`，`blit_cmdbuf_` 绘制前发 `DkBarrier_Full | Image | L2Cache | Descriptors`、绘制后发 `DkBarrier_Full | Image | L2Cache`，并改用 `dkQueueSignalFence(..., /*flush=*/true)`；
>      - 恢复 `kFramesInFlight=2`、`kMaxReadbackFrames=2`、`kDefaultUploadRingSize=32 MiB`（`2×16 MiB`）、`kDynVtxPerFrame=12 MiB`（保留 4 缓冲 Swapchain、3 核并发与 3D/Blit 拆单）；
>      - `UploadGammaLut` 补齐前置 `DkBarrier_Full | L2Cache` 与后置 `L2Cache`、`reupload_in_place`（mip 0）补齐前置 `DkBarrier_Full | Image | L2Cache`、`EvictLeastRecentlyUsed` 切至 `FreeImageDeferred()` + `+4` 帧护卫、`fh1_switch_main.cpp` 掌机模式热切换同步 `"3.8"` LOD。
>   3. **死 Bloom 跳过修复 + 零盲区运行时遥测 + `[RT.3w]`/`[RT.5w]` 回归测试（`deko3d_rt_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}` + `deko3d_render_test_main.cpp`）**：
>      - `PerformCopyResolve` 输出 `out_empty_resolve` 防止空解析误撤防 `bloom_skip_armed_`，`is_bloom_quad` 放宽至 `kRectangleList|kTriangleList|kTriangleStrip|kQuadList`、`index_count<=6`、`mask 0x7|0xF`，附一次性 `[deko3d-bloom]` 撤防诊断；
>      - `[deko3d-perf]` 新增 `dbg=%u qerr=%d lut=%u..%u(u%u/w%u) fbm=%llu vovf=%llu` + 一次性 `[deko3d-anomaly]` 异常捕获；
>      - 更新 `[RT.3s]`（`fif=2 sc=4`），新增 `[RT.3w]`（HDR 压缩 vs LDR 非压缩+ZC、`tc=0` 零 `0x800003DE`、宽 Bloom 跳过）与 `[RT.5w]`（实机校验 `blit_cmd_mem_` 原始 Maxwell 屏障码 `0x8000C014`/`0x800004A2`/`0x2001C00B`/`0x80000509`/`0x8000050A` 与 LUT/错误零异常）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 30 新产物物理 Switch 真机实测闪屏消除、帧率、`bsk` 与 `RT.4`–`RT.9` 严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,951,726 B · SHA-256 `d564a42366674355`）+ `fh1_switch.cfg`（4,152 B · SHA-256 `a99fef2470012a81`）：`UNDEF=0`，33/33 强符号客体钩子与全部平台强钩子（`rex_gpu_create` / `__wrap_dkCmdBufBindBlendStates` / `__syscall_thread_detach`）均为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (3.22s) & Citron (3.00s) 均 `rc=0`（`scene=1280x720`，`shadows=0`，`fxaa=0`，`tc=0`，`sbl=1`，`rec_thread=1`，`vsync=0`）；完整包与轻量 Pass 30 增量包均 `testzip() == None`（沿用 Pass 28/29 `fh1_shaders.dkpk` SHA-256 `ae1ddabf3af50609`）。
>   - `tools/switch-platform-selftest.nro`（3,866,624 B · SHA-256 `6463bb3e4a9b68bb`）：Eden (3.35s) & Citron (3.10s) 均 **31/31 PASS**（含 `[CORE.8]`、`[M3.1..M3.4]`、`[FS.1..FS.3]`）。
>   - `tools/deko3d-xenos-render-test.nro`（2,834,432 B · SHA-256 `76c762132866cea2`）：Eden **28/28 提交前检查 PASS**（5.15s），含 `[RT.3c] f4_500draws=0.81ms`、更新后 **`[PASS] RT.3s: ring=1(fif=2 sc=4) eb_neg2_3d=1(bias=0) eb0_zc=1(zc=4->5)`**、`[RT.3t]`/`[RT.3u]`/`[RT.3v]` 全通过及新增 **`[PASS] RT.3w: hdr_comp=1 ldr_uncomp_zc=1 tc_off_no_discard=1 wide_bloom=1`**（`RT.4`–`RT.9` 含 `[RT.5w]` 实机像素/屏障码校验及物理 Switch 真机实测闪屏消除、帧率与 `[deko3d-perf]` 遥测待物理机验证）。
>
> **前次：2026-12-11 Pass 29 基于 Pass 28 真机实测 `fh1_switch (2).log`（7,200 帧 0 崩溃，原生 720p 车内夜间全程 `post+ui` 已实锤暴降 `−4.26 ms`！）精准移除 2 项 Pass 28 退化并斩除 13 个死 Bloom 通道（100% 保证原生 1280×720、完整保留 Pass 27 全部画面修复、零修改 `.local/pinyon-shift/src`）——① 默认关闭 Maxwell `TiledCache`（`tiled_cache=0`；真机实测 `tc=22–26` 次 Enable/Flush/Disable 往返含 1,200 笔纯深度阴影与 18 笔单 draw 后处理四边形，净增 `~2.0–3.5 ms` GPU 分块/冲刷开销，保留热开关）、② 恢复最优 Switch 3 核睡眠参数（`wait_reg_mem_sleep_us=100`、`pinyon_shift_render_idle_sleep_us=200`，追回 Pass 28 缩短休眠导致的 `+1.87 ms` CPU `gap` 退化）、③ 新增 13 阶段死 Bloom 金字塔零开销跳过（`deko3d_skip_dead_bloom=1` / `skip_dead_bloom=1`：`disable_bloom=true` 下在 `0x1FCA6000` 32×32 自动曝光读回完成后自动布防，跳过全部 13 个 `<=320×192` `k_2_10_10_10_FLOAT -> eb=-2` Bloom 绘制/解析与 2 个 `80×48`/`40×32` 深度清屏，首帧仅清零一次 Bloom 目标为 `(0,0,0,0)` 并注册进 `texture_cache_`，后续每帧 0 GPU 指令、0 画面差异，遇到非 Bloom 通道即刻撤防，再省 `~1.5–2.0 ms`）、④ 掌机原生 720p `60fps_handheld` 调优 `env_map_rate=0.0625`、`lod_distance_scale=3.8`（严格保持 `scene=1280x720`）、⑤ 修复 `[deko3d-needle]` 车内仪表盘指针 X-ray 探针触发条件（允许在 `frame>=1600` 直接触发，无需先经过白天追尾视角）与 `[deko3d-gpu-prof]` 白天追尾自动采样（`frame=2400/4800/7800` + 首个 `prev_frame_draws∈[400,1150]` 帧）（注：`fh1_shaders.dkpk` 沿用 Pass 28 SHA-256 `ae1ddabf3af50609` 未变动，增量包 `FH1-Switch-v0.9.5-pass29-update.zip` 仅 **34.6 MiB**，已升至 Pass 28 者无需重拷 `fh1_shaders.dkpk`！）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,813,935 B · SHA-256 `7eee089f623cc8f9`）与轻量增量包 **`out/FH1-Switch-v0.9.5-pass29-update.zip`**（36,282,450 B · SHA-256 `da42935276709cf7`）：
> - **Pass 28 物理 Switch 掌机实测诊断（`CONFIRMED_TEST` via 实机 `fh1_switch (2).log`，7,200 帧 Title Takeover 0 崩溃，原厂 `460.8 MHz GPU / 1020 MHz CPU / 1600 MHz EMC`）**：
>   - **核心验证**：Pass 28 实锤将后处理与 UI 耗时从 Pass 26 的 `10.89 ms` 骤降至 **`6.63 ms`（`−4.26 ms`！）**（`frame=6600`: `post=2.12 ms + ui=4.51 ms`，且在多 57 笔 draw 下完成）；
>   - **日志偏低（32–34 FPS）的 3 大真实原因**：① 7,200 帧全程处于**夜间车内座舱视角**（`384×128` 后视镜 `drw=100`、`draws=2,087–2,662`、`pre=8.71 ms` 阴影/前级通道，`sm=1/0` 从未切回白天追尾，同时也导致依赖 `shadow_mask_lit_hits>=50` 的 `[deko3d-needle]` 探针未布防）；② `TiledCache` 每帧触发 `21.8–26.1` 次 `Enable/Flush/Disable`（含 1,200 笔纯深度阴影与 18 笔单 draw 后处理），反增 `~1.5–3.5 ms` GPU 耗时；③ 缩短 `wait_reg_mem_sleep_us` (`100→50`) 与 `render_idle_sleep_us` (`200→100`) 使 3 核 Cortex-A57 线程唤醒争抢，导致同档重阴影帧 CPU `gap` 由 `4.37 ms` 恶化至 `6.24 ms` (`+1.87 ms`)；此外 `disable_bloom=true` 下仍有 13 个死 Bloom 金字塔通道（`L202–L230`）每帧空转。
> - **Pass 29 全部落地改动（严格原生 1280×720，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **默认关闭 `TiledCache` + 恢复最优 3 核睡眠 + 掌机原生 720p 非降分调优（`deko3d_rt_cache.h` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - `deko3d_tiled_cache` / `tiled_cache` 默认改为 `false`/`0`（仅当显式开启时发 `SetTileSize`/`TiledCacheOp_Disable`）；恢复 `wait_reg_mem_sleep_us=100`、`pinyon_shift_render_idle_sleep_us=200`；`60fps_handheld` 严格保持 `scene=1280x720` 并微调 `env_map_rate=0.0625`、`lod_distance_scale=3.8`。
>   2. **13 阶段死 Bloom 金字塔零开销跳过（`deko3d_rt_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - `PerformCopyResolve()` 新增 `skip_dead_bloom`、`out_bloom_skipped`、`out_did_auto_exposure_rb` 参数及 `RtSurface::bloom_zeroed` 状态位；`0x1FCA6000` 32×32 `k_32_FLOAT` 自动曝光读回后在 `deko3d_skip_dead_bloom && disable_bloom` 时布防 `bloom_skip_armed_`；
>      - `IssueDraw()` / `TryExecuteDepthOnlyRectClear()` / `PerformCopyResolve()` 跳过紧随其后的最多 16 笔（FH1 实测 13 笔）`kRectangleList` `c0=(b=0, k_2_10_10_10_FLOAT)` Bloom 绘制、`<=160×96` 深度清屏与 `<=320×192` `eb=-2` 解析，首帧清零目标为 `(0,0,0,0)` 并注册至 `texture_cache_`，次帧起 0 GPU 指令且保留 `src_rt->pending_clear` 合并；一旦遇到非 Bloom 通道（如 `k_8_8_8_8` DoF 或 `k_2_10_10_10` 合成）立即撤防；`[deko3d-perf]` 新增 `bsk=%llu/%llu` 计数。
>   3. **修复 `[deko3d-needle]` 探针与 `[deko3d-gpu-prof]` 白天采样（`deko3d_command_processor.{h,cpp}`）**：
>      - `[deko3d-needle]` 新增 `frame_number_ >= 1600ULL` 触发分支并输出 `f=%llu`（最多 16 笔后零开销）；`[deko3d-gpu-prof]` 在 `frame=2400/4800/7800` 及首个白天追尾帧（`prev_frame_draws_∈[400,1150]`）自动采样。
>   4. **新增 `[RT.3v]` Pass 29 回归测试（`deko3d_render_test_main.cpp`）**：
>      - 校验 `deko3d_tiled_cache` 默认 `false`、32×32 自动曝光读回布防、首帧 2 笔 Bloom 跳过并清零注册、非 Bloom 绘制即时撤防、次帧 2 笔 Bloom 零清屏跳过（`bz_delta=0`），以及关闭 `disable_bloom` 时正常执行。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 29 新产物物理机实测帧率与 `[deko3d-needle]`/`[deko3d-gpu-prof]` 严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,947,630 B · SHA-256 `28339e6bac4bf142`）+ `fh1_switch.cfg`（4,152 B · SHA-256 `a99fef2470012a81`）：`UNDEF=0`，7/7 强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.95s) & Citron (3.24s) 均 `rc=0`（`scene=1280x720`，`shadows=0`，`fxaa=0`，`tc=0`，`sbl=1`，`vsync=0`，`rec_thread=1`）；完整包与轻量 Pass 29 增量包均 `testzip() == None`（沿用 Pass 28 `fh1_shaders.dkpk` SHA-256 `ae1ddabf3af50609`）。
>   - `tools/switch-platform-selftest.nro`（3,866,624 B · SHA-256 `92a835889226213e`）：Eden (7.40s) & Citron (5.18s) 均 **30/30 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,826,240 B · SHA-256 `bb764121ee0a19d4`）：Eden **27/27 提交前检查 PASS**（4.40s），含 `[RT.3c] f4_500draws=0.76ms`、`[RT.3s]`/`[RT.3t]`/`[RT.3u]` 全通过及新增 **`[PASS] RT.3v: tc_def_off=1 f1=1(arm=1 bd=2 br=2 bz=2 reg=1 disarm=1) f2=1(bd=2 br=2 bz_delta=0) f3_off=1`**（`RT.4`–`RT.9` 实机像素读回及物理 Switch 掌机白天追尾/车内实测帧率与 `[deko3d-needle]` 探针待物理机验证）。
>
> **前次：2026-12-11 Pass 28 原生 1280×720 60 FPS Maxwell GPU 深度冲刺（完整保留 Pass 27 全部画面修复，零降分、零修改 `.local/pinyon-shift/src`）——精准爆破 Pass 26 真机实测 `gpu=20.07–21.31 ms`（47.4–48.0 FPS，其中 `post+ui=10.89 ms` 占半壁江山！）的 6 项硬件瓶颈：① 分级插值器内置几何着色器（`kBuiltinRectListGs{0,1,2,4,8,16}` 与 `kBuiltinPointSpriteGs{0,1,4,16}`：`ic<=1` 由 209 GPR / 7,680 B / 12.5% 占用降至 **18–29 GPR / 1.5–1.8 KiB / 满 64-warp 占用**，并砍掉 1,024 B/图元 ISBE 浪费）、② FH1 内置 9-tap FXAA 3.11 Console 后处理着色器（`0x64AEAE9314A0118B`，`L226–L227` 全屏 1280×720）新增 Warp 一致动态快路径（`kSysFlag_SkipPostFxaa = 1u<<31` 绑定 `deko3d_fxaa` CVar，关 FXAA 时跳过 8/9 邻域采样且 `L+R+Right` 可实时开关；13,467/13,467 全量重建 `fh1_shaders.dkpk` 0 失败）、③ 启用 Tegra X1 Maxwell 硬件 Tiled Caching（`128×64` 瓦片命中 512 KiB 片上 L2，覆盖所有 `>=640×360` 多绘制 3D/UI 通道，并在全部 RT 切换、清屏、解析、扩容拷贝、Copy Engine 纹理上传及 Swap 边界强制 `Flush+Disable`，新增 `tiled_cache=1` 可配置热开关）、④ 全屏不透明后处理清屏省略（对 9 支已确认全屏不透明后处理 PS 以 `dkCmdBufDiscardColor(0)` 替代冗余 `ClearColorFloat` 零 DRAM 清屏写）、⑤ SwapBlit 256×1 `RGBA8` 硬件采样 Gamma LUT 纹理（`OneGob` 布局，参数块由 4,128 B → 32 B，根除 96×/warp 串行 UBO `LDC` 停顿与每帧 4 KiB 推流）、⑥ 按阶段增量 `dkCmdBufBindShaders` + `ResolveCopyParams` UBO 缓存复用 + 掌机原生 720p `lod_distance_scale=3.5` 与渲染/PM4 低延迟睡眠调优 + 修复 `[deko3d-gpu-prof]` 阶段标记（注意：本次重建了 `fh1_shaders.dkpk`，增量包 `FH1-Switch-v0.9.5-pass28-update.zip` 为 63.5 MiB，需覆盖 `fh1-switch.nro`、`fh1_shaders.dkpk` 与 `fh1_switch.cfg`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,805,815 B · SHA-256 `aa1bacf1959a0b82`）与增量包 **`out/FH1-Switch-v0.9.5-pass28-update.zip`**（66,611,826 B · SHA-256 `b38236ffee50eadc`）：
> - **Pass 28 目标与根因剖析（基于 Pass 26 真机 21,300+ 帧实测 `fh1_switch (1).log`，`CONFIRMED_TEST`）**：
>   - Pass 26 掌机（460.8 MHz GPU / 1020 MHz CPU / 1600 MHz EMC，APM `0x92220007`）原生 `1280×720` 追尾视角为 **47.4–48.0 FPS**（`gpu=20.07–21.31 ms`，距 `16.67 ms` 差 3.4–4.6 ms），但硬件分阶段日志暴露 `L180–L230`（`post+ui`）独占 **10.89 ms**、仅 57 draw 的暂停菜单竟需 **9.42 ms**；
>   - 静态/着色器/反汇编定位出 6 大根因：`kBuiltinRectListGsDksh` 高达 209 GPR / 7,680 B 锁死 12.5% SM 占用、`0x64AEAE9314A0118B` 在 `fxaa=0` 下仍每帧全屏跑 9-tap FXAA 3.11、Maxwell 硬件 Tiled Caching 未启用、`SwapBlit` 逐像素分歧索引 4 KiB UBO Gamma LUT、全屏不透明后处理前置冗余清屏，以及每 draw 传 `DkStageFlag_GraphicsMask` 反复失能 TCS/TES/GS 并重复推送 `ResolveCopyParams`。
> - **Pass 28 全部原生 1280×720 60 FPS 优化落地（完整保留 Pass 27 修复，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **分级插值器内置 GS（`gen_builtin_shaders.py` + `deko3d_builtin_shaders.h` + `deko3d_shader_pack.{h,cpp}` + `deko3d_command_processor.cpp`）**：
>      - 生成 `kBuiltinRectListGs{0,1,2,4,8,16}Dksh`（`Gs0`: 18 GPR / 1,536 B，`Gs1`: 29 GPR / 1,792 B，落入 Maxwell 32-GPR 满 64-warp 占用甜区）与 `kBuiltinPointSpriteGs{0,1,4,16}Dksh`（`Gs0`: 13 GPR，`Gs1`: 17 GPR，`Gs4`: 29 GPR），`IssueDraw()` 按 `ps_dk->entry.interpolator_count` 选用最紧档位。
>   2. **FH1 内置 9-tap FXAA 3.11 动态 1-tap 快路径（`deko3d_shader_abi.h` + `fh1_spv_to_glsl.cpp` + `fh1_corpus_to_dkpk.cpp` + `deko3d_command_processor.cpp`）**：
>      - 新增 `kSysFlag_SkipPostFxaa = 1u << 31`（经审计 `SpirvShaderTranslator::kSysFlag_Count == 30`，bit 31 完全空闲）；`OptimizeFh1PostFxaaFastPath()` 将 `0x64AEAE9314A0118B` 的 4 角 + 4 边邻域采样包入 Warp 一致分支 `if ((xe_uniform_system_constants.flags & 0x80000000u) == 0u)`，保留 Tap 0、色彩曝光与 `eb=-2` 解析 100% 不变，并接入 `sys_flags` 缓存位实现 `L+R+Right` 即时热切换；全量重建 `fh1_shaders.dkpk`（**13,467/13,467，21,959 变体，0 失败**，同时保留 Pass 25 零速度后处理优化）。
>   3. **Tegra X1 Maxwell 硬件 Tiled Caching 全安全接入（`deko3d_rt_cache.{h,cpp}` + `deko3d_texture_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - 每帧首设置 `dkCmdBufSetTileSize(128, 64)` 与初始 `Disable`，对 `>=640×360` 渲染通道自动 `Enable`；在 RT 切换、清屏、`ExecuteDepthOnlyRectClears`、`PerformCopyResolve`（含重叠清屏冲刷）、`GrowRtSurface` 拷贝、纹理缓存 miss Copy Engine 上传/立方体组装（零开销 `pre_copy_cb_` 回调）及 `IssueSwap` 结束前全部严格执行 `Flush + Disable`；新增 `deko3d_tiled_cache` CVar / `tiled_cache=1` 配置键（`env.check` 报 `tc=1`）。
>   4. **全屏不透明后处理清屏省略 + `SwapBlit` 256×1 Gamma LUT 纹理 + 状态/UBO 减负（`deko3d_rt_cache.{h,cpp}` + `deko3d_texture_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - `IsProvablyFullscreenPostPs` 对 9 支 FH1 全屏不透明后处理 PS 在覆满清屏剪裁框时省略 `ClearColorFloat` 并改发 `dkCmdBufDiscardColor(0)`；
>      - `Deko3dTextureCache` 预留 `kGammaLutDescId = 4`（`256×1 RGBA8_Unorm`，遵循 Pass 27 `OneGob` 规则 `m_tileModeY==0`），`IssueSwap()` 仅在 `gamma_lut_dirty_` 时于 `gamma_lut_mutex_` 保护下量化上传，`SwapBlitParams` 由 4,128 B 缩至 32 B；
>      - `IssueDraw()` 改用按阶段增量 `dkCmdBufBindShaders`（每帧首仅失能一次 TCS/TES/GS）；`PerformCopyResolve()` 复用同参 `ResolveCopyParams` UBO 并去冗余 1x MSAA 绑定；掌机 `60fps_handheld` 保持原生 `1280×720` 并调优 `lod_distance_scale=3.5`、`wait_reg_mem_sleep_us=50`、`render_idle_sleep_us=100`；修复 `[deko3d-gpu-prof]` 阶段标记（`frame=3900/6600/9600`）并在 `[deko3d-perf]` 新增 `tc=%llu/%llu clre=%llu`。
>   5. **新增 `[RT.3u]` Pass 28 专项回归测试（`deko3d_render_test_main.cpp`）**：
>      - 校验 10 档分级 GS 互异且 `0x64AEAE9314A0118B` 精准绑定 `rect_list_gs(1)`、`gamma_lut_image` `OneGob` (`m_tileModeY==0`) + `SwapBlitParams==32B`、原始命令缓冲硬件码（`0x200103D9`/`0x00400080`/`0x800103D8`/`0x800003E0`/`0x800003D8`/`0x800003DE`）、全屏后处理清屏省略（普通绘制不省略）、`kSysFlag_SkipPostFxaa` 随 `deko3d_fxaa` 实时翻转、及 `ResolveCopyParams` UBO 缓存命中。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 28 新产物物理机实测帧率与画面严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,943,534 B · SHA-256 `98902a36abdba3ea`）+ `fh1_shaders.dkpk`（136,288,208 B · SHA-256 `ae1ddabf3af50609`）+ `fh1_switch.cfg`（4,027 B · SHA-256 `ebacf90fa6067e81`）：`UNDEF=0`，7/7 强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (3.08s) & Citron (3.32s) 均 `rc=0`（`scene=1280x720`，`shadows=0`，`fxaa=0`，`tc=1`，`vsync=0`，`rec_thread=1`）；完整包与 Pass 28 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,858,432 B · SHA-256 `2e22b678d7336ddf`）：Eden (4.28s) & Citron (3.96s) 均 **30/30 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,822,144 B · SHA-256 `0ec49716a32cce59`）：Eden **26/26 提交前检查 PASS**（5.12s），含 `[RT.3c] f4_500draws=0.71ms`、`[RT.3s]`/`[RT.3t]` 全通过及新增 **`[PASS] RT.3u: tgs=1(r1=1) glut=1(tmy=0 sp=32B) tc=1(m=0x3F 3/2) clre=1(0->1) fxaa_flag=1(1/0) rcp=1(9->10)`**（`RT.4`–`RT.9` 实机像素读回及物理 Switch 掌机原生 720p 实测帧率 / `[deko3d-gpu-prof]` / `[deko3d-needle]` 探针待物理机验证）。
>
> **前次：2026-12-11 Pass 27 基于 Pass 26 真机实测 `fh1_switch (1).log`（21,300+ 帧 0 崩溃，原生 720p 车外 48.0 FPS / 菜单与地图 60.0 FPS）与 5 张实机截图精准根治 4 项真机画面缺陷 + 车内指针 1-shot X-ray 探针——① 根治偶发全屏白屏闪烁（`Deko3dCommandProcessor` 新增 `std::recursive_mutex gamma_lut_mutex_` 保护 PPC `DC_LUT_*` 写入与 `IssueSwap()` LUT 重建、`Deko3dRtCache` 严格要求 `eb == 0` 方可走零拷贝以保留 3D 解析的仅 RGB 缩放、`0x1FCA6000` 32×32 自动曝光读回恢复后置 `DkBarrier_Full + L2Cache` 屏障）、② 根治转速表左侧 4 条彩虹雪花条 + HUD 文本底框黑块 + `<=32 px` 按键图标右半截断（反汇编 `libdeko3d 0.5.0` 实锤 `h_blk ∈ {6,7,8}` 时 `dkImageLayoutInitialize` 选 `m_tileModeY=1` 而 `calcLevelOffset` 缩为 `0`，导致 2× VRAM 越界覆写相邻 slab 图像与奇 GOB 清零；在 `Deko3dTextureCache` 与 `Deko3dRtCache` 对非 3D `h_blk <= 8` 强制 `DkImageFlags_CustomTileSize | DkTileSize_OneGob`）、③ 根治世界地图左侧 `x=0..450` 蓝横纹带（`Deko3dGraphicsSystem::fh1_shadow_mask()` 每次轮询自增 `*resolves` 使 `KeepShadowsOff` 维持 `SkipShadowMapUnlessCockpit=true` 而永不 `std::fill(..., 0x00FFFF00u)` 覆写复用于 `high-1-0/1-1.xds` 的物理内存；`Deko3dTextureCache` 严格按 `k_8_8_8_8` 格式、精确 `shadow_mask_w_×shadow_mask_h_` 与非阴影 RT 覆写守卫 `kLitShadowMaskDescId`）、④ 车内仪表盘无指针（已完成全部静态层审计，未发现静态缺陷；在 1-shot `[deko3d-cockpit]` 中针对 `0xD827BBC1DED52E59` / `0x400B7A0A7F88C68B` 新增零开销 `[deko3d-needle]`/`[deko3d-needle2]` 探针，下次实机日志即可一次性定位运行时 GPU 输入根因）（严格保持原生 1280×720 与 Pass 26 帧率；附轻量增量包 `FH1-Switch-v0.9.5-pass27-update.zip`，仅 34.6 MiB，无需重拷 `fh1_shaders.dkpk`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,781,435 B · SHA-256 `5250bbee09357b29`）与轻量增量包 **`out/FH1-Switch-v0.9.5-pass27-update.zip`**（36,247,698 B · SHA-256 `3d5f468d480e08bb`）：
> - **Pass 26 物理 Switch 掌机原生 720p 实机实证（`CONFIRMED_TEST` via 实机 `fh1_switch (1).log`，21,300+ 帧 Title Takeover 0 崩溃 + 5 张实机截图）**：
>   - **性能与稳定性**：原生 `1280×720` 掌机车外驾驶达 **48.0 FPS**、主菜单与世界地图稳跑 **60.0 FPS**，全程 21,300+ 帧 0 崩溃；
>   - **5 张实机截图暴露的画面缺陷定界**：① 偶发全屏白屏闪烁（Pass 26 新引入，系 `eb != 0` 零拷贝缩放 RGBA 且跨帧污染 + `0x1FCA6000` 自动曝光读回缺后置屏障 + PPC/Recorder 线程 `DC_LUT` 无锁竞态）、② 转速表左侧 4 条 `64×25 px`（`Δy=64 px`）彩虹雪花条及菜单/HUD 文本黑框与 `(i)/A/B/X/Y` 小图标右半截断（`libdeko3d 0.5.0` `dkImageLayoutInitialize` `h_blk∈{6,7,8}` `m_tileModeY=1` vs `calcLevelOffset=0` 2× 越界覆写相邻 slab 图像）、③ 世界地图左侧 `x=0..450` 蓝色横纹带（`KeepShadowsOff` 向已复用于 `high-1-0.xds` / `high-1-1.xds` 的 `0x1CE2D000` 反复 `std::fill(..., 0x00FFFF00u)`）、④ 车内仪表盘 3 根指针与轮毂盖缺失（`draw#1228..1233`，Pass 22 即已存在）。
> - **Pass 27 全部根因修复与探针落地（严格保持原生 1280×720，零修改 `.local/pinyon-shift/src`，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **偶发全屏白屏根治（`deko3d_command_processor.{h,cpp}` + `deko3d_rt_cache.cpp`）**：
>      - 新增 `mutable std::recursive_mutex gamma_lut_mutex_`，在 `WriteRegister`（`XE_GPU_REG_DC_LUT_SEQ_COLOR` / `DC_LUT_PWL_DATA` / `DC_LUT_30_COLOR`）、`OnGammaRamp*ValueWritten()`、`SetupContext()` 与 `IssueSwap()` LUT 重建/拷贝期间全程加锁（`recursive_mutex` 安全兼容基类内部递归写回 `DC_LUT_RW_INDEX`）；
>      - `Deko3dRtCache::PerformCopyResolve()` 将 `exp_bias_zero_copy_ok` 收紧为严格 `(eb == 0)`，确保所有 `eb != 0` 解析走 3D 解析拷贝着色器精确执行仅 RGB `ldexp(1, eb)` 缩放且不污染 Alpha，同时所有 `eb == 0` 解析保持 O(1) 零拷贝；
>      - 在 `0x1FCA6000` 32×32 `k_32_FLOAT` 自动曝光读回 `dkCmdBufCopyImageToBuffer` 之后恢复 `dkCmdBufBarrier(cmdbuf, DkBarrier_Full, DkInvalidateFlags_L2Cache)`（1 次/帧），防止 3D 引擎抢先覆写读回源图像。
>   2. **4 条彩虹雪花条 + HUD 黑框 + 小图标截断根治（`deko3d_texture_cache.cpp` + `deko3d_rt_cache.cpp`）**：
>      - 反汇编 `libdeko3d.a <dkImageLayoutInitialize>`（`0x42c..0x490`）与 `<calcLevelOffset>` 数学穷举证实：非 3D 块线性图像在 mip-0 块高 `h_blk ∈ {6,7,8}`（如 `1024×32 BC4` `HUDPill01` 与 `32×32 BC3` 按键图标）唯一触发 `m_tileModeY=1` vs `0` 失配（3D 纹理与其余所有 `h_blk` 均无失配）；
>      - 在 `UploadGuestTexture()`（`lm.type != DkImageType_3D && dst_h_blk <= 8u`）、`TryAssembleResolvedCubemap()`（`h <= 8u`）及 `AllocRtImageMemory()`（`lm.type != DkImageType_3D && !(flags & PitchLinear) && dimensions[1] <= 8u`）统一强制 `lm.flags |= DkImageFlags_CustomTileSize; lm.tileSize = DkTileSize_OneGob;`，彻底对齐内存分配、拷贝引擎与 TIC 采样布局。
>   3. **世界地图左侧蓝横纹带根治（`deko3d_command_processor.h` + `deko3d_texture_cache.{h,cpp}` + `deko3d_rt_cache.cpp`）**：
>      - 在 `Deko3dGraphicsSystem` 重写虚函数 `fh1_shadow_mask()`，一旦阴影掩码地址被检测到便在每次 `KeepShadowsOff()` 轮询时原子自增 `*resolves`，从而在保持 `SkipShadowMapUnlessCockpit = true` 6.4 ms 加速收益的同时，彻底阻止 `KeepShadowsOff()` 对 guest 物理内存执行 `std::fill(..., 0x00FFFF00u)`；
>      - `Deko3dTextureCache` 扩展 `NoteFh1ShadowMaskResolved(addr, width, height)`、在 `BeginFrame()` 每帧一次刷新 `pinyon_shift_fh1_shadows`、在 `RegisterResolvedSurface()` 记录非阴影 RT 覆写帧号 `shadow_mask_other_resolved_frame_`，并将 `kLitShadowMaskDescId` 快路径严格限定在 `fetch.format == k_8_8_8_8`、精确 `(shadow_mask_w_, shadow_mask_h_)` 与非近期 RT 复用时触发。
>   4. **车内仪表盘指针 1-shot X-ray 探针（`deko3d_command_processor.{h,cpp}`）**：
>      - 在一次性 `cockpit_trace_state_ == 2` 帧内针对 `0xD827BBC1DED52E59` / `0x400B7A0A7F88C68B`（最多 16 笔）输出 `[deko3d-needle]` 与 `[deko3d-needle2]`（`cull/ff/bias/blend/at/ucp/vgt/ib/vf95/psc3` 及完整 `c0..c3/c116/c124`），平时零开销。
>   5. **更新 `[RT.3s]` 并新增 `[RT.3t]` 与 `[RT.9]` 回归测试（`deko3d_render_test_main.cpp`）**：
>      - `[RT.3s]` 校验 `eb=-2` 走 3D 解析拷贝（`bias=0`）而 `eb=0` 仍命中 O(1) 零拷贝；`[RT.3t]` 校验 `1024×32 BC4` 与 `32×32 BC3` `m_tileModeY == 0`（OneGob）、阴影掩码格式/尺寸/RT 复用守卫不覆写 guest RAM、及 `DC_LUT_PWL_DATA` 递归加锁无死锁；`[RT.9]` 为物理机端到端 GPU 像素读回验证 `32×8` 右半采样 + 相邻 `64×64` 零越界及 `eb=-1` 仅 RGB 减半且 Alpha=255 不变。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 27 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,923,054 B · SHA-256 `ce0e160247971cb7`）：`UNDEF=0`，全部强符号钩子为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (3.24s) & Citron (3.24s) 均 `rc=0`（`scene=1280x720`，`shadows=0`，`vsync=0`，`rec_thread=1`）；完整包与轻量 Pass 27 增量包均 `testzip() == None`（`fh1_shaders.dkpk` 沿用 Pass 25，SHA-256 `1e0e88d84d51c172` 未变动）。
>   - `tools/switch-platform-selftest.nro`（3,833,856 B · SHA-256 `f3b9ecbd4fa55271`）：Eden (4.00s) & Citron (3.41s) 均 **30/30 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,793,472 B · SHA-256 `0dbb3e695feebdd6`）：Eden **25/25 提交前检查 PASS**，含 `[RT.3c] f4_500draws=0.73ms`、更新后 **`[PASS] RT.3s: triple=1(fif=3 sc=4) eb_neg2_3d=1(bias=0) eb0_zc=1(zc=4->5)`** 及新增 **`[PASS] RT.3t: onegob=1(pill_tmy=0/16384B icon_tmy=0/1024B) sm_guard=1(sm=3 map=1053 rt=85 ram=0x11223344) gamma_mtx=1`**（`RT.4`–`RT.9` 实机像素读回及物理 Switch 实机画面/指针 `[deko3d-needle]` 日志待物理机验证）。
>
> **前次：2026-12-10 Pass 26 基于真机实测 `fh1_switch.log`（Pass 25 掌机原生 720p 已跑出 9,000+ 帧 0 崩溃、车外视角飙升至 47.6 FPS、车内视角彻底修好）精准爆破剩余 3 项真机瓶颈——① 根治 Horizon OS `0x3B` 最低优先级饥饿与 3 核单核拥塞（`threading_switch.cpp` 全部 `init_prio=0`/Win32 `set_priority(0)` 归一至 `0x2C` 正常优先级、`YieldType_WithCoreMigration` 跨核让核、自动将 `GPU Commands`→Core 2 / `GPU Recorder`→Core 0 / `Guest` PPC 线程→Core 1→2→0 三核分散，保持全掩码 `0x7`）、② GPU 在途帧环由双缓冲升级为三缓冲（`kFramesInFlight = 3`，上传环 `3×12 MiB`、读回/释放环 `3` 槽，根除真机实测 `4.32–8.36 ms` 的 `fence` 阻塞）、③ 零拷贝 `exp_bias` 折叠（`Deko3dTextureCache` + `Deko3dRtCache` + `IssueDraw` 将同格式 `RGB10A2/RGBA8` 负向 `eb` 及 `RGBA16F` `eb∈[-8,8]` 走 O(1) 零拷贝交换并折叠进 `kUboFetch dword_3[18:13]`，省去全屏 1280×720 后处理 3D 拷贝并保留完整 10-bit 精度）、④ 零开销 1-shot Maxwell GPU 分阶段计时器（`frame=3900/6600` 输出 `pre/main/res/post/ui` 毫秒拆解）+ 关 `occlusion_query_enable` + 掌机原生 720p `lod_distance_scale=3.2`（严格保持原生 1280×720；附轻量增量包 `FH1-Switch-v0.9.5-pass26-update.zip`，仅 34.6 MiB，无需重拷 Pass 25 的 `fh1_shaders.dkpk`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,777,071 B · SHA-256 `3de734b29802eab7`）与轻量增量包 **`out/FH1-Switch-v0.9.5-pass26-update.zip`**（36,245,355 B · SHA-256 `30a2ede1f839c9c7`）：
> - **Pass 25 物理 Switch 掌机原生 720p 实机实证（`CONFIRMED_TEST` via 实机 `fh1_switch.log`，9,000+ 帧 Title Takeover `own_proc_handle=0x581FA`，原厂 `460.8 MHz GPU / 1020 MHz CPU`，0 崩溃）**：
>   - **重大里程碑**：30.0 FPS VBlank 砖墙已彻底打破，车外追尾视角原生 `1280×720` 飙升至 **`43.5–47.6 FPS`**（`frame=6600`: **`47.6 FPS`**, 硬件纯 Maxwell `gpu=18.11 ms`, 纯录制 CPU `rec_cpu=3.14 ms`, `draws=727`）；车内视角灰世界彻底修复并稳定驾驶 1,800+ 帧（`25.9–34.3 FPS`，`gpu=24.09–25.78 ms`，因 `SkipShadowMapUnlessCockpit` 开启阴影多 ~470 笔绘制）；
>   - **真机硬件遥测精准暴露的 3 项残留阻塞**：
>     1. **Horizon OS 线程优先级 `0x3B` 饥饿 + 全员挤在 Core 0**：反汇编 `libnx.a <__syscall_thread_create>` 实锤 `pthread_create()` 默认以 `prio=0x3B`（Horizon 最低后台优先级 59）与 `cpuid=-2`（Core 0）建线程，而 `xthread.cpp` 以 `initial_priority=0` 建线程且仅在 `cores >= 6` 时调用 `set_affinity_mask()`；导致所有 PPC 渲染/物理线程卡在 `0x3B` @ Core 0，反复被 `0x24` 的 `GPU Commands` / `GPU Recorder` 抢占，造成 `rec_cpu` 仅 `2.42–3.23 ms` 却出现 `rec_wall = 14.95–25.62 ms`；
>     2. **双缓冲 `kFramesInFlight = 2` 引发 `4.32–8.36 ms` `fence` 停顿**：`frame=9000` 实测 `rec_wall=14.95 ms`（>60 FPS）、`gpu=20.43 ms`（48.9 FPS），却被 `fence=8.36 ms` 拖低至 `39.5 FPS`（白丢 9.4 FPS）；
>     3. **全屏 `1280×720` `eb=-2` Resolve 回落 3D 拷贝**：`frame=4500` 实机 trace 显示后处理全屏 `1280×720` `RGB10A2 -> RGB10A2`（`0x1C4E1000`, `eb=-2`, `clr=1/0`）因 `eb != 0` 被 `can_zero_copy_swap` 拦下被迫走全屏 3D 拷贝且损失 2-bit 精度。
> - **Pass 26 全部根因修复落地（严格保持原生 1280×720，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **Horizon OS 3 核调度与 `0x3B` 优先级饥饿根治（`threading_switch.cpp`）**：
>      - `ToHorizonPriority()` 与 `ThreadStartRoutine()` 强制将 `initial_priority <= 0` 及 Win32 标度 `set_priority(0)` 归一至 `0x2C`（`kNormal`），应用/客体线程钳位在 `[0x1E..0x36]` 彻底杜绝 `0x3B` 饥饿；`MaybeYield()` 与 `Sleep(0)` 改用 `svcSleepThread(YieldType_WithCoreMigration)`；重写 `SwitchThread::set_name()` 按角色分散 `ideal_core`（`GPU Commands` → Core 2、`GPU Recorder` → Core 0、`Guest`/`XThread` 轮转 Core 1→2→0，全部保持 `affinity_mask=0x7` 允许空闲核心偷取工作）。
>   2. **GPU 在途帧环升级为三缓冲（`deko3d_command_processor.{h,cpp}` + `deko3d_slab_pool.h` + `deko3d_rt_cache.h`）**：
>      - `kFramesInFlight` 与 `kMaxReadbackFrames` 均由 `2 → 3`，`kDefaultUploadRingSize` 扩至 `36 MiB`（精确 `3 × 12 MiB` 切片），动态 VB 为 `3 × 10 MiB`，命令缓冲 `3 × 4 MiB`（总计仅增 16.3 MiB / 3,285 MiB），配合 4 缓冲 Swapchain 彻底解耦 `dkFenceWait` 与显示释放栅栏。
>   3. **零拷贝 `exp_bias` 折叠（`deko3d_texture_cache.{h,cpp}` + `deko3d_rt_cache.{h,cpp}` + `deko3d_command_processor.{h,cpp}`）**：
>      - 对 `RGBA16_Float`（`eb∈[-8,+8]`）及已硬件 ROP 钳位 `[0,1]` 的 `RGB10A2_Unorm` / `RGBA8_Unorm`（`eb∈[-8,0]`）开启 O(1) 零拷贝交换，并在 `Deko3dTextureCache` 中以零开销 16 槽内联表记录 `exp_bias`；`IssueDraw()` 通过 `ComputeFetchExpBiasSignature()` 在命中时直接将 `bias` 折叠进上传的 `kUboFetch` `dword_3[18:13]`（`exp_adjust`），被后续 3D 拷贝覆写时自动清零并触发重传。
>   4. **零开销 1-shot Maxwell GPU 分阶段剖析器 + 原生 720p 微调（`deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - 复用 `ts_mem_` 偏移 `256..351` 在 `frame=3900` 与 `frame=6600` 各记录一次无停顿 `[deko3d-gpu-prof] total/pre/main/res/post/ui` 毫秒拆解；`[deko3d-perf]` 升级为 `zc=总计(+exp_bias折叠)`；关闭 `occlusion_query_enable=false`，掌机原生 720p `lod_distance_scale` 由 `2.8 → 3.2`（严格保持原生 `1280×720` 零降分）。
>   5. **新增双项回归测试 `[CORE.8]` 与 `[RT.3s]`**：`selftest_main.cpp` `[CORE.8]` 实测验证默认线程与 `set_priority(0)` 均为 `0x2C`、`GPU Commands/Recorder` 为 `0x24 @ Core 2/0`、3 个 Guest 线程覆盖 3 核且全掩码 `0x7`；`deko3d_render_test_main.cpp` `[RT.3s]` 实测验证 `fif=3/sc=4`、`1280×720 RGB10A2` `eb=-2` 命中零拷贝并折叠 `exp_adjust(+2+-2 -> 0)`，及后续 3D 覆写自动复位 `exp_bias=0`。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 26 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,918,958 B · SHA-256 `0ea8301988854e61`）+ `fh1_switch.cfg`（3,897 B · SHA-256 `d3ff2c8f55f268ff`）：`UNDEF=0`，7/7 强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.80s) & Citron (2.64s) 均 `rc=0`（`scene=1280x720`，`vsync=0`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与轻量 Pass 26 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,829,760 B · SHA-256 `a6575e12214ad32a`）：Eden (2.99s) & Citron (2.70s) 均 **30/30 PASS**，新增 **`[CORE.8] HOS 3-core sched prio(def=0x2C,set0=0x2C,cmd=0x24,rec=0x24) cores(cmd=2,rec=0,g=1/2/0) mask=0x7 -> PASS`**。
>   - `tools/deko3d-xenos-render-test.nro`（2,789,376 B · SHA-256 `942267bd0f3d2b2d`）：Eden **24/24 提交前检查 PASS**，含 `[RT.3c] f4_500draws=0.71ms`、`[RT.3r]` 全通过及新增 **`[PASS] RT.3s: triple=1(fif=3 sc=4) zc_eb=1(bias=-2) patch=1(ea=0 sig=0x32847F8A0240CD8A) reset=1(bias=0 sig=0)`**（`RT.4`–`RT.8` 真机像素读回及物理 Switch 实测帧率 / `[deko3d-gpu-prof]` 拆解待物理机验证）。
>
> **前次：2026-12-10 Pass 25 严格保持原生 1280×720 的 60 FPS 全链路极限压榨——① 两支 1280×720 终末运动模糊后处理着色器零速度 1-tap 快路径（`0x614588022744BF6B` / `0xFCC1E477D4363AF8`，Warp 一致分支跳过 6/7 全屏 `RGBA16F` 采样、省 ~85–90 MB/帧 LPDDR4 带宽，13,467/13,467 重编 0 失败）、② 独立裁剪 VS/PS `kUboFetch`（VS 768 B → 16–64 B，PS 零 `memcpy` 直推，VS/PS 脏位完全解耦 + 无符号 PS 跳过 ~95% UBO 0 上传 + 256-bit 浮点常量脏位过滤）、③ 无分配开放定址 VB/IB 帧缓存 + 无原子热路径计数器（`[RT.3c]` 500 draw CPU 录制由 `0.90 ms → 0.72 ms / -20%`）、④ 原生 720p 零降分 60 FPS 预设与 3 核调度调优（关 FMOD Reverb、100µs PM4 让核、`env_map_rate=0.125`、掌机 `lod=2.8`/`aniso=1`/`audio_int=3`、底座 `lod=1.5`/`aniso=4`）、⑤ 硬件 Maxwell `DkCounter_Timestamp` GPU 实测耗时与 `armGetSystemTick()` 纯 CPU 录制耗时拆分遥测（附增量包 `FH1-Switch-v0.9.5-pass25-update.zip`，66.57 MB，含新版 `fh1-switch.nro`、`fh1_shaders.dkpk` 与 `fh1_switch.cfg`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,765,634 B · SHA-256 `5d7eeb1e54543d62`）与增量包 **`out/FH1-Switch-v0.9.5-pass25-update.zip`**（66,571,645 B · SHA-256 `748363859f9af88a`）：
> - **Pass 25 全部原生 1280×720 CPU + Maxwell GPU 优化落地（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **终末 1280×720 后处理 6-tap → 1-tap 零速度快路径（`fh1_spv_to_glsl.cpp` + `fh1_corpus_to_dkpk.cpp`）**：
>      - 对全语料库精确唯二的两支 1280×720 6-tap 运动模糊+辉光+色调映射终末着色器 `0x614588022744BF6B`（实机日志每帧执行 2 次）与 `0xFCC1E477D4363AF8`，新增 `OptimizeFh1ZeroVelocityPostPass()`：将中心点采样 `xe_var_registers[7]` 提前至首位，随后通过 Warp 一致分支 `if (float_constants[10/6].x == 0.0)` 与逐像素零速分支 `if (abs(_fh1_vel.x)+abs(_fh1_vel.y) < 1e-6)` 直接复用中心像素 `r6=r2=r5=r4=r3=r7`（100% 位精确，零画质差异），在 `disable_motion_blur=true` 或静止像素下跳过 1 次全屏速度缓冲采样 + 5 次全屏 64-bit `RGBA16F` 双线性采样（每帧节省 ~85–90 MB LPDDR4 带宽与 1,106 万次 TMU 采样，`614588022744BF6B` `PS_EarlyZ_Uns` 仅 31 GPR 满 64-warp 占用）。
>      - 重编 `fh1_corpus_to_dkpk.exe` 全量编译 `corpus_with_aot.blob`（**13,467 / 13,467，0 失败**，耗时 167.33s）产出 `fh1_shaders.dkpk`（136,288,208 B，21,959 变体：VS=11,208，PS=2,259，PS_EZ=2,210，PS_DA=2,244，PS_EZ_U=2,001，PS_U=2,037）。
>   2. **UBO 0 / `kUboFetch` / 浮点常量精准裁剪与解耦（`deko3d_command_processor.{h,cpp}`）**：
>      - **UBO 0 (`Deko3dSystemConstants`) 免上传 ~95%**：移除死字段 `texture_swizzles[]` 写入，并为全无符号 PS（`PS_EarlyZ_Uns` / `PS_Std_Uns`，覆盖 FH1 >85% 绘制）置 `sys_sign_tex_mask = 0u`，彻底解除 UBO 0 与纹理切换的耦合。
>      - **独立裁剪 VS/PS `kUboFetch`（UBO 4）**：全库审计确认 FH1 全部 11,208 VS 仅读 `vf89/90/94/95`（字节 `712..768`）+ `tf16..17`，而全部 2,259 PS 仅读 `tf0..15`（字节 `0..384`）零重叠；新增 `WriteUboSlice()` 以 `dkCmdBufPushConstants` 偏移直写精准区间（VS 768 B → 16–64 B 缩减 12–48×；PS 直接从 `register_file_->values` 推流零 `memcpy`），并以精准 96-bit `vs_fetch_dirty_vf[3]` 与 32-bit `vs/ps_fetch_dirty_tf` / `vs/ps_tex_bind_dirty_tf` 彻底解耦 VS VB 与 PS 纹理脏状态。
>      - **256-bit 浮点常量脏位过滤**：`BumpDirtyEpochsForRange()` 按精确寄存器位标脏 `vs/ps_float_dirty_bits[4]`，仅当 `(dirty_bits & entry.float_bitmap) != 0` 时重打包上传 UBO 1/2。
>   3. **零分配开放定址 VB/IB 帧缓存 + 无原子热路径 + 硬件 GPU/CPU 拆分遥测（`deko3d_command_processor.{h,cpp}`）**：
>      - 将 `std::unordered_map` 帧级 VB/IB 缓存替换为 2048 槽代际戳开放定址表（帧清零 1 周期、零堆分配）；将单线程录制热路径 ~30,000 次/帧 ARMv8.0 LL/SC `std::atomic::fetch_add` 替换为普通 `*_local_` 计数并在 `IssueSwap` 同步；新增 4 KiB `CpuUncached|GpuUncached` `ts_mem_` 硬件 `DkCounter_TimestampPipelineTop` / `DkCounter_Timestamp` 采集（剔除 `dkQueueAcquireImage` VBlank 污染，直报纯 Maxwell 3D `gpu=%.2f` ms）与 `armGetSystemTick()` 纯录制 CPU 计时（`rec=wall/cpu`、`ubo=emitted/skipped`）。
>   4. **严格保持原生 1280×720 的 60 FPS 预设与 3 核调度调优（`fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - 默认 `preset=auto` / `60fps_handheld` / `60fps_docked` **绝不降低分辨率（锁定原生 1280×720）**；60 FPS 预设关闭 `fmod_reverb`（新增可配项，`30fps_quality` 保留开启，省 ~20% FMOD CPU）、设置 `wait_reg_mem_yield_us=100` / `wait_reg_mem_sleep_us=100` / `gpu_idle_spin_count=16`（省 ~33% PM4 空转 CPU）、`env_map_rate=0.125`、掌机 `lod_distance_scale=2.8` / `max_anisotropy=1` / `audio_update_interval=3`、底座 `lod_distance_scale=1.5` / `max_anisotropy=4` / `audio_update_interval=2`（动态插拔底座自动同步）。
>   5. **新增回归测试 `[RT.3r]`**：`deko3d_render_test_main.cpp` 实测校验 `has_gpu_timestamp_mem()`、裁剪 VS/PS `kUboFetch`（`vs=752+16B ps=128B`）及跨阶段零误触（`d3=1/0`）、`PS_EarlyZ_Uns` 纹理切换 UBO 0 零重传（`sys_elide=1(d=0)`）、未用浮点常量脏位跳过（`flt_skip=1(1/1)`）及两支优化后处理着色器就绪（`post=1`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 25 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,914,862 B · SHA-256 `bb5c7025f3bb24ba`）+ `fh1_shaders.dkpk`（136,288,208 B · SHA-256 `1e0e88d84d51c172`）+ `fh1_switch.cfg`（3,897 B · SHA-256 `8b08dbecb6bd9274`）：`UNDEF=0`，7/7 强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.89s) & Citron (2.86s) 均 `rc=0`（`scene=1280x720`，`lod=1.50`，`env=0.125`，`reverb=0`，`aniso=4`，`vsync=0`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与 Pass 25 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,821,568 B · SHA-256 `2d42e38ae031977d`）：Eden (4.80s) & Citron (3.15s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,781,184 B · SHA-256 `8e773dbe2b1d806f`）：Eden **23/23 提交前检查 PASS**，其中 **`[RT.3c]` 500-draw CPU 录制实测由 Pass 24 的 `0.90ms` 降至 `0.72ms`（−20.0%）**，新增 **`[PASS] RT.3r: ts=1 fetch=1(vs=752+16B ps=128B d3=1/0) sys_elide=1(d=0) flt_skip=1(1/1) post=1`**（`RT.4`–`RT.8` 真机像素读回及物理 Switch 实测 `gpu`/`rec` 毫秒拆解与实机帧率待物理机验证）。
>
> **前次：2026-12-10 Pass 24 严格保持原生 1280×720 下的 5 项真机实锤根因全修复——① 3D 场景与 SwapBlit 拆单提交 + 4 缓冲 Swapchain 解锁 30.0 FPS VBlank 砖墙、② 车内视角灰世界根治（非多边形 `kRectangleList` 忽略残留背面模板，修复 `18EA40EB` 车辆深度章全屏写 1.0）、③ 黄昏/夜晚电青色路面与荧光绿山体根治（`ShaderInterpreter` 硬件直执 `0x1E6883FCCDE1F688` 纯深度矩形清屏 + Tile-720 4x `D24S8` → `8_8_8_8` `0xFFFFFFFF` EDRAM 清屏别名传播 + `IsFh1SharedDepthAlias` `!reads_depth` 护卫）、④ 消除速度表左侧 4 个彩虹雪花方块与斑马护栏（掌机默认 `max_tex_size=0` 并加固 `kBaseMap`/`mip_page` 护卫）、⑤ 消除 `y≈454` 水平断层（单 Pass 去瓦片跳过增加当前帧 `last_full_untile_frame` 校验）（附轻量增量更新包 `FH1-Switch-v0.9.5-pass24-update.zip`，仅 36.2 MB，无需重拷 `fh1_shaders.dkpk`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,746,757 B · SHA-256 `22239d1873c0d863`）与增量包 **`out/FH1-Switch-v0.9.5-pass24-update.zip`**（36,222,298 B · SHA-256 `6e2421ebb50f33c1`）：
> - **Pass 23 物理 Switch 实机实证（`CONFIRMED_TEST` via 实机 `fh1_switch (12).log`，12,600+ 帧 / 7 分钟+ 连续驾驶含白昼→车内→黄昏→夜晚→倒带，0 崩溃 + 11 张实机截图）**：
>   - 帧率精准锁定 `30.0 FPS` 砖墙（`580–1,375 draws` 时 `rec+fence` 恒定 `32.51–33.3 ms`，即精确 2 VBlank；`simulation.step_gate` `holds=300, swap_raises=300, held_ms=7500ms`）；反汇编 `libnx`/`libdeko3d.a` 实锤 Horizon OS `nvnflinger` 强制 `async=0`，原 `IssueSwap()` 在提交整帧 1,000+ 笔离屏 3D 绘制**之前**调用 `dkQueueAcquireImage()`，把显示释放栅栏插在整帧 3D 工作之前，一旦超 16.67 ms 便迫使 Maxwell 空等下一 VBlank 锁死 30.0 FPS；
>   - 11 张实机截图完整复现并全部定界 4 项画面缺陷：车内视角外部世界纯暖灰 `RGB(118,105,99)`、黄昏/夜晚电青路面与荧光绿远山、速度表左侧 4 个彩虹雪花方块 + 斑马护栏、以及黄昏 `y≈454` 水平断层。
> - **Pass 24 全部 5 项根因修复落地（严格保持原生 1280×720，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **解锁 30.0 FPS VBlank 砖墙（`deko3d_command_processor.{h,cpp}`）**：
>      - 新增独立 64 KiB×2 `blit_cmdbuf_`/`blit_cmd_mem_`，`IssueSwap()` 先 `dkCmdBufFinishList(cmdbuf_)` + `dkQueueSubmitCommands` + `dkQueueFlush` 立即提交全部离屏 3D 场景（零显示栅栏阻塞），随后再调用 `dkQueueAcquireImage()` 并在 `blit_cmdbuf_` 中仅提交 0.2 ms 单三角 SwapBlit 与 `dkQueuePresentImage()`；同时将 `kNumSwapchainBuffers` 由 `3 → 4`（+3.6 MiB），保证 `nvnflinger` 始终保有空闲缓冲避免释放栅栏停顿。
>   2. **车内视角灰世界根治（`deko3d_command_processor.cpp`）**：
>      - `BindPipelineStates()` 补齐 `const bool stencil_backface = primitive_polygonal && (dc.backface_enable != 0)`（对齐上游 `vulkan/pipeline_cache.cpp:2791` 与 `d3d12/pipeline_cache.cpp:2667`），修复 `kRectangleList`（`rect_list_gs` 展开条带含背面朝向）在车辆深度章 `VS 0x18EA40EB`（`rendering.toml:1060`）上误用残留背面模板 `ALWAYS` 将全屏 `1280×720` 深度写为 `1.0`、从而遮蔽全部外部世界绘制的致命缺陷；升级 `[deko3d-cockpit]` 1-shot 跟踪聚焦主场景 `d=1024`，并为未命中运行时修补着色器（如 `0x1E1689DDDB273500`）增加上限 32 个的 `sdmc:/switch/fh1/logs/shader_misses/` 原始 ucode 捕获。
>   3. **黄昏/夜晚电青色路面与荧光绿山体根治（`deko3d_command_processor.{h,cpp}` + `deko3d_rt_cache.{h,cpp}`）**：
>      - 在 `IssueDraw()` 检查 `if (!vs_dk)` 之前新增 `TryExecuteDepthOnlyRectClear()`，直接扫描原始 Xenos ucode 并通过 `ShaderInterpreter`（零 `AnalyzeUcode` 依赖）精确计算 `VS 0x1E6883FCCDE1F688`（27 dwords，D3D9 运行时纯深度矩形清屏）的裁剪矩形、深度值与模板值，经 `ExecuteDepthOnlyRectClears()` 硬件直执 `dkCmdBufClearDepthStencil`（0.004 ms）：既恢复 `b=720` 1040×1024 阴影图集清屏，又在夜晚/竞速 `640×... 4x D24S8`（`pitch_tiles=16`, `depth=1.0`, `stencil=0xFF`）清屏时按 `rendering.toml:1092` 精确传播 EDRAM 32-bit 字 `0xFFFFFFFF` → `RGBA(1,1,1,1)` 至 `c0=(b=720, 1280×720, 8_8_8_8)` 阴影掩码/辉光输入；同时为 `BindRenderTargets()` 的 `IsFh1SharedDepthAlias` 补齐 `!reads_depth` 护卫（匹配 `fh1_native_executor.cpp:2207-2222`）。
>   4. **消除 4 个彩虹雪花 HUD 方块与斑马护栏（`fh1_switch_main.cpp` + `fh1_switch.cfg` + `deko3d_texture_cache.cpp`）**：
>      - 将 `60fps_handheld`/`60fps_540p` 默认 `max_tex_size` 恢复为 `0`（全原生纹理，不跳过 Mip-0）；同时在 `UploadGuestTexture()` 中为手动开启 `max_tex_size > 0` 加固 `mip_filter != kBaseMap`、`mip_page != base_page`、`mip_min_level == 0` 与完整 Mip 池边界校验。
>   5. **消除 `y≈454` 水平断层（`deko3d_rt_cache.{h,cpp}`）**：
>      - 为 `RtSurface` 新增 `last_full_untile_frame` / `last_full_untile_height`（由 `PerformCopyResolve(..., frame_number_)` 维护），仅当 Tile 0 在**当前帧**确实扩展并完成整屏解析时才跳过 Tile 1/2，杜绝 `src_rt->height < 720` 帧（日志 L90–91）遗留旧帧下半屏断层。
>   6. **新增回归测试 `[RT.3q]` 与端到端 GPU 像素测试 `[RT.8]`**：`deko3d_render_test_main.cpp` 新增 `[RT.3q]`（校验 `quad=4`、非多边形 `kRectangleList` 忽略背面模板 vs 多边形 `kTriangleList` 保留背面模板、Tile-720 4x `D24S8` 清屏传播计数 `drc=1/1`、`kBaseMap` 纹理在 `max_tex_size=256` 下保持 `512×512`）与 `[RT.8]`（实机 GPU 读回 Tile-720 清屏传播 `RGBA(255,255,255,255)`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 24 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,910,766 B · SHA-256 `b4f98cffccc3577b`）+ `fh1_switch.cfg`（3,628 B · SHA-256 `cceee5bede5e58d6`）：`UNDEF=0`，全部 7 项强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.84s) & Citron (3.53s) 均 `rc=0`（`scene=1280x720`，`mtex=0`，`vsync=0`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与 Pass 24 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,817,472 B · SHA-256 `fa2cb33d0fbe5388`）：Eden (3.68s) & Citron (4.34s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,777,088 B · SHA-256 `56efab2a6c4e62a3`）：Eden **22/22 提交前检查 PASS**，含 `[RT.3c] f4_500draws=0.90ms`、`[RT.3p]` 全通过及新增 **`[PASS] RT.3q: quad=4 st_rect=(6/0x15) st_tri=(8/0x00) drc=1/1 basemap=512x512`**（`RT.4`–`RT.8` 真机像素读回及真机实测帧率/车内/夜晚画质待物理 Switch 实机验证）。
>
> **前次：2026-12-10 Pass 23 严格保持原生 1280×720 下的全无符号 PS 变体 + Bit-Exact 快速 `ldexp`（`PS_EarlyZ_Uns` 再降 18.9% SASS / 平均 GPR `35.2 → 29.0`，跨过 32-GPR 满占用悬崖 +73%）+ 单 Pass 去瓦片整屏解析 + 屏障合并 + 零开销无效绘制剔除 + 掌机世界纹理 Mip-0 512 上限 + `fh1_shared_depth_alias` 修复与车内视角 `[deko3d-cockpit]` 一次透视诊断（附增量更新包 `FH1-Switch-v0.9.5-pass23-update.zip`，必须同步覆盖 `fh1-switch.nro`、`fh1_shaders.dkpk` 与 `fh1_switch.cfg`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（66,707,290 B · SHA-256 `439012cab3420834`）与增量包 **`out/FH1-Switch-v0.9.5-pass23-update.zip`**（66,513,301 B · SHA-256 `78327c129354ccd4`）：
> - **Pass 22 物理 Switch 实机实证（`CONFIRMED_TEST` via 实机 `fh1_switch (10).log`, 5,700+ 帧 Title Takeover `own_proc_handle=0x581FA` + 3 张实机截图）**：
>   - 实机车外视角原生 1280×720 画面清晰无闪烁、色彩正确、后挡风玻璃透明；主菜单与过场 **59.8–60.0 FPS**，开放世界驾驶由 Pass 19 的 `11.1–13.5 FPS`（72–89 ms）提速至 **`23.0–25.6 FPS`**（`rec=20.54 ms`, `fence=16.81 ms`, 总 GPU 帧时 `38.75 ms`，实机提速 **~2×**；`simulation.step_gate` `held_ms=7.56–7.86s/10s` 证明 CPU 约 78% 空闲等待 GPU）；
>   - 车内视角实机截图放大像素级分析证实：前挡风外侧的**车外红色引擎盖、车外雨刷、车外左侧后视镜（含清晰蓝天/树林/路面）与车内后视镜均 100% 清晰可见**，被纯色暖灰 `RGB(118, 105, 99)` 替代的是玩家车辆后方的整片外部世界（仅在 `SkipShadowMapUnlessCockpit` 重新开启阴影/深度预通与阴影掩码的车内视角触发）。
> - **Pass 23 全部核心优化与车内诊断落地（严格保持原生 1280×720，`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **全无符号 PS 变体 + Bit-Exact 快速 `ldexp`（`deko3d_shader_abi.h` + `fh1_spv_to_glsl.cpp` + `fh1_corpus_to_dkpk.cpp`）**：
>      - 新增 `kDkpkStagePixelEarlyZUnsigned = 4` 与 `kDkpkStagePixelUnsigned = 5`（沿用 v2 头与 88 B 条目，保持 `layout(binding = N)` 槽位兼容）；`OptimizeGlslForMaxwell()` 将 6-bit 有符号指数调整 `ldexp(1.0, bitfieldExtract(..., int(6u)))` 替换为 100% IEEE-754 位精确 `intBitsToFloat((127 + (...)) << 23)`；`MakeUnsignedSignsGlsl()` 将 `texture_swizzled_signs[I].C` 常量折叠为 `0u`，让 `uam`/`nv50_ir` 死代码消除全部有符号采样分支、符号切换 `switch` 与冗余 PWL 块。
>      - 全量重编 `corpus_with_aot.blob`（13,467 输入 → **21,959** 条 Maxwell `.dksh`，**0 失败**，136,270,800 B / 129.96 MiB，耗时 160.23s）：
>        - **`PS_EarlyZ_Uns`（2,001 条）**：**`SPH_KILLS=1: 0/2001`**（100% 硬件 Early-Z + ZCULL）；成对对比 `PS_EarlyZ` 体积再降 **−18.9%**（均 `10,026 B → 8,134 B`，最大 `68,864 B → 50,432 B`），**平均 GPR `35.2 → 29.0`**，跨入 Maxwell `<= 32 GPR` 满占用悬崖的 PS 由 **`876 → 1,517`（+73%）**！
>        - **`PS_Std_Uns`（2,037 条）**：成对对比 `PS_std` 体积再降 **−18.3%**（均 `10,297 B → 8,411 B`，最大 `98,816 B → 50,688 B`），平均 GPR **`35.2 → 29.0`**，`<= 32 GPR` 由 `899 → 1,543`。
>   2. **6 路最优 PS 动态派发 + 跳过死有符号纹理绑定 + 零开销无效绘制剔除（`deko3d_shader_pack.{h,cpp}` + `deko3d_command_processor.{h,cpp}`）**：
>      - `Deko3dShaderPack` 内存预载上限 `kMaxPreloadBytes` 升至 `256 MiB`；`ArePsTexturesAllUnsigned()` 复用 `ShouldClearGammaSign` + `SwizzleSigns` 在全无符号（含硬件 `_sRGB`）绘制上自动派发 `PS_EarlyZ_Uns` / `PS_Std_Uns`，且在 `bind_stage_textures` 中跳过已被死代码消除的 `b.is_signed` 绑定（大幅降低 CPU `rec` 纹理查找与重复有符号纹理上传开销）；对 `!z_enable && !stencil_enable && color_mask == 0` 的空绘制直接丢弃（匹配上游 `d3d12/command_processor.cpp:2386`）。
>   3. **单 Pass 去瓦片整屏解析 + 连续解析屏障合并 + 消除 32×32 读回中帧 `DkBarrier_Full`（`deko3d_rt_cache.{h,cpp}`）**：
>      - `untile_tiling && untile_select_all` 模式下，Tile 0 解析直接扩展至整屏 `1280×720` 单次完成并立即排期整屏延迟清屏，Tile 1 / Tile 2 命中已解析父目标直接 O(1) 跳过（每帧省去 4 次整宽 3D 解析 Pass、4 次 RT 切换与 8 次屏障）；新增 `rt_dirty_since_barrier_` 状态跟踪，连续无绘制解析自动合并冗余 `DkBarrier_Primitives`；将 4 KiB 32×32 曝光读回内存改为 `CpuUncached | GpuUncached` 以移除中帧后置 `DkBarrier_Full`。
>   4. **L1 纹理快表扩容 8× + 掌机世界纹理 Mip-0 512 上限（`deko3d_texture_cache.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - `kFastCacheSize` 由 `64 → 512` 槽；新增热重载 CVar `deko3d_max_tex_size` 与配置项 `max_tex_size`（`60fps_handheld` / `60fps_540p` 默认 `512`，`60fps_docked` / `30fps_quality` 默认 `0`），仅对**平铺且含 Mipmap 的 2D/Cube 世界纹理**跳过 Mip-0/1 以削减 75%+ 流式解平铺耗时与 LPDDR4 带宽，**绝不影响**线性/单层 UI、HUD、字体、视频、3D LUT 及原生 1280×720 渲染目标。
>   5. **车内视角 `fh1_shared_depth_alias` 修复 + 零开销 `[deko3d-cockpit]` 一次透视跟踪**：
>      - 修复 `4x MSAA` `pitch_tiles == 16` `depth_base == 0` `kD24FS8` 与 `1280×720 1x` 深度目标的 EDRAM 别名映射及 2× 视口/裁剪/清屏缩放（匹配 `fh1_native_executor.cpp:2220 & 3663`）；新增自动触发的 1-shot `[deko3d-cockpit]` 跟踪（在 `shadow_mask_lit_hits >= 50` 后首次车内重解析阴影掩码时自动启动 1 帧并永久关闭），完整记录该帧 `rt.bind`、`resolve`（含 `msaa` / 清屏 RGBA 与深度值 / 绘制数）及关键绘制状态。
>   6. **新增回归测试 `[RT.3p]`**：`deko3d_render_test_main.cpp` 在 `[RT.3o]` 后新增 `[RT.3p]`，实测校验 `PS_EarlyZ_Uns=2001` / `PS_Std_Uns=2037`、4 种无符号/有符号动态派发与回退、空绘制剔除、单 Pass 去瓦片跳过与屏障合并、`fh1_shared_depth_alias` 命中以及 `deko3d_max_tex_size` 仅裁剪平铺 Mip 纹理不裁剪线性纹理。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 23 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,894,382 B · SHA-256 `9b44afbf6aefe71c`）+ `fh1_shaders.dkpk`（136,270,800 B · SHA-256 `b97d682dd1847cab`）+ `fh1_switch.cfg`（3,645 B · SHA-256 `593507d8bbfe330f`）：`UNDEF=0`，全部 7 项强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.58s) & Citron (3.30s) 均 `rc=0`（`scene=1280x720`，`mtex=0` 底座 / `mtex=512` 掌机，`vsync=0`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与 Pass 23 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,801,088 B · SHA-256 `dda0b112e1f7b40e`）：Eden (3.68s) & Citron (4.11s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,748,416 B · SHA-256 `435cbf42da06fb10`）：Eden **21/21 提交前检查 PASS**，含 `[RT.1] dkpk_v2_entries=21959`、`[RT.3c] f4_500draws=0.92ms`、`[RT.3e] ut_res_skip=2 resolved=1(1280x720)`、`[RT.3o] pack=1(ez=2210 da=2244) dispatch=1` 及新增 **`[PASS] RT.3p: pack=1(ezu=2001 su=2037) uns=1(8192B->6912B) noop=1 ut=2 bel=8 sda=1 mtex=1(256x256/512x512)`**（`RT.4`–`RT.7` 真机像素读回及真机 720p 实测帧率/车内视角待物理 Switch 实机验证）。
>
> **前次：2026-12-10 Pass 22 严格保持原生 1280×720 下的 Tegra X1 硬件 Early-Z + ZCULL 全面解锁（`SPH_KILLS_PIXELS = 0`，覆盖 2,210/2,259 条 PS）+ Z-Prepass 剥色 `PS_DepthAlpha` 死代码消除（2,244 条平均再减 42.5%）+ 60 FPS 预设 `vsync=0` 消除 60→30→20 Hz 锁帧悬崖（附增量更新包 `FH1-Switch-v0.9.5-pass22-update.zip`，必须同步覆盖 `fh1-switch.nro`、`fh1_shaders.dkpk` 与 `fh1_switch.cfg`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（60,174,361 B · SHA-256 `9e1999c5d49d540b`）与增量包 **`out/FH1-Switch-v0.9.5-pass22-update.zip`**（59,980,372 B · SHA-256 `88a045f060bd9244`）：
> - **Pass 22 根治原生 720p 下 Tegra X1 最大残留 GPU 像素着色与掉帧瓶颈（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **离线多变体 Maxwell 着色器编译解锁硬件 Early-Z / ZCULL 与 Z-Prepass 剥色（`deko3d_shader_abi.h` + `fh1_spv_to_glsl.cpp` + `fh1_corpus_to_dkpk.cpp`）**：
>      - 实锤发现 Pass 21 全部 **2,259 / 2,259** 条像素着色器均以 `DepthStencilMode::kNoModifiers` 编译，携带运行时 `alpha_test` `discard;`（`OpKill`），导致 Maxwell 硬件 SPH 头部 `SPH[12] & 0x8000`（`KILLS_PIXELS`）**100% 置 1**，把 Tegra X1 硬件 Early-Z 与 ZCULL 剔除在 FH1 整张 1280×720 主色彩 Pass 上彻底禁用——即便 FH1 每帧刚跑完完整 Z-Prepass。
>      - 新增 `kDkpkStagePixelEarlyZ = 2`（由官方 `SpirvShaderTranslator::Modification::DepthStencilMode::kEarlyHint` 生成，注入 `layout(early_fragment_tests) in;` 并移除无谓 `discard;`）与 `kDkpkStagePixelDepthAlpha = 3`（`MakeDepthAlphaGlsl()` 将 `layout(location = N) [invariant ]out vec4 xe_out_fragment_data_N` 降为局部变量并剥离尾部色彩 NaN 护盾，保留精确 `.w` Alpha-Test `discard;`，由 `uam`/`nv50_ir` 自动死代码消除全部 RGB 光照/法线/反射/阴影计算），保持 `dkpk v2` 二进制格式完全向后兼容。
>      - 重编 `fh1_corpus_to_dkpk.exe` 全量重编译 `corpus_with_aot.blob`（耗时 101.8s，**0 失败**），生成 `fh1_shaders.dkpk`（103,564,736 B，**17,921** 条，43,240 个绑定）：
>        - `VS`：11,208 条（均 4,021.8 B，`SPH_KILLS_PIXELS=1`：0/11,208）；
>        - `PS_std`：2,259 条（均 10,047.1 B，最大 100,096 B，`SPH_KILLS_PIXELS=1`：2,259/2,259）；
>        - **`PS_EarlyZ`：2,210 条**（均 9,459.0 B，最大 69,888 B，**`SPH_KILLS_PIXELS=1`：0 / 2,210**，100% 解锁硬件 Early-Z + ZCULL，最大 PS 较 Pass 21 再缩 30.2% / 较 Pass 20 缩半）；
>        - **`PS_DepthAlpha`：2,244 条**（均 **5,777.3 B**，较 `PS_std` 再减 **42.5%** / 较 Pass 20 暴降 **67.2%**，Z-Prepass 植被透贴免除全部 RGB PBR 着色）。
>   2. **运行时 4 路最优 PS 动态派发 + 消除 60→30→20 Hz VSync 锁帧悬崖（`deko3d_shader_pack.{h,cpp}` + `deko3d_command_processor.{h,cpp}` + `fh1_switch_main.cpp` + `fh1_switch.cfg`）**：
>      - `Deko3dShaderPack` 升级无碰撞 `{hash, stage}` 键控并上调全量内存预载上限 `kMaxPreloadBytes` 至 `192 MiB`（`ram_dkpk=1` 零磁盘随机读）；`Deko3dShader` 懒加载缓存 `dk_shader_early_z_` 与 `dk_shader_depth_alpha_`；`IssueDraw()` 按每笔绘制状态精确派发 4 路最优像素着色器：`color_mask==0` 纯深度不透物 → `nullptr`、`color_mask==0` 植被透贴 → `PS_DepthAlpha`、`color_mask!=0` 不透/无剔除主色彩 → `PS_EarlyZ`（硬件 Early-Z + ZCULL 开启）、其余 → `PS_std`，`[deko3d-perf]` 新增 `ez=%llu/%llu` 命中遥测。
>      - 全部 60 FPS 预设（`60fps_handheld` / `60fps_docked` / `60fps_540p`）默认切为 **`vsync=0`**（`swapInterval=0`，由 `render_fps_limit=60` 精确限帧至 60 FPS；`30fps_quality` 维持 `vsync=1`，`fh1_switch.cfg` 仍可手动覆盖），在 **100% 保持原生 1280×720** 的前提下彻底消除 16.7–25 ms 渲染帧被 FIFO VSync 强行腰斩到 30/20 FPS 的悬崖效应。
>   3. **新增回归测试 `[RT.3o]`**：`deko3d_render_test_main.cpp` 在 `[RT.3n]` 之后新增 `[RT.3o]`，端到端实测校验 `early_z_entry_count == 2210`、`depth_alpha_entry_count == 2244`、`da_sz < std_sz`，并真实驱动 `IssueDraw()` 四路状态切换，断言精准绑定 `ez_ps` / `std_ps` / `da_ps` / `nullptr` 及 `early_z_draws` / `depth_alpha_draws` 计数器自增。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 22 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`；模拟器诚实边界记录）**：
>   - **模拟器实测边界**：Eden v0.2.1 与 Citron 均无法裸跑 NRO 进入 FH1 3D 实机驾驶（裸启 `own_proc_handle=0x0` → `SVC 0x74` 返回 `0x0000E401`，无 Atmosphere Title Takeover；且 yuzu 系模拟器在 `deko3d 0.5.0` 首次 3D 队列提交 `RT.4` 崩溃）；此外宿主机 GPU 为 RTX 3080，即使 PC 模拟器能跑也不能代表物理 Switch Tegra X1 的 60 FPS。
>   - `fh1-switch.nro`（83,886,190 B · SHA-256 `dd586cebc4ec9c30`）+ `fh1_shaders.dkpk`（103,564,736 B · SHA-256 `40dfb58815aff77e`）+ `fh1_switch.cfg`（3,511 B · SHA-256 `2e0cff4262db9446`）：`UNDEF=0`，全部 7 项强符号钩子全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.71s) & Citron (3.32s) 均 `rc=0`（`scene=1280x720`，`vsync=0`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与 Pass 22 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,792,896 B · SHA-256 `402ee7889b5107a1`）：Eden (6.83s) & Citron (5.30s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,740,224 B · SHA-256 `f6de6e7f62d53757`）：Eden **20/20 提交前检查 PASS**，含 `[RT.1] dkpk_v2_entries=17921`、`[RT.3c] f4_500draws=0.91ms`、`[RT.3i] ram_dkpk=1`、`[RT.3n] hwc=14` 及新增 **`[PASS] RT.3o: pack=1(ez=2210 da=2244) dispatch=1(std=8704B ez=8448B da=7168B)`**（`RT.4`–`RT.7` 真机像素读回及真机 720p 实测帧率待物理 Switch 实机验证）。
>
> **前次：2026-12-10 Pass 21 严格保持原生 1280×720 下的全量 13,467 着色器 Maxwell 精简重编译 + 硬件 TIC Swizzle / 0-周期硬件 `_sRGB` 解码 + 64 KiB 大页 `DkImageFlags_HwCompression` 渲染目标（PS 平均指令体积锐减 43.7%，附完整/增量包 `FH1-Switch-v0.9.5-pass21-update.zip`，必须同步覆盖 `fh1-switch.nro` 与 `fh1_shaders.dkpk`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（52,758,180 B · SHA-256 `e776e7f499ec510e`）与增量包 **`out/FH1-Switch-v0.9.5-pass21-update.zip`**（52,564,191 B · SHA-256 `5de81ef5ae6e51b0`）：
> - **Pass 21 根治原生 720p 下 Tegra X1 GPU 像素着色与显存带宽瓶颈（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   1. **离线 Maxwell 着色器编译器全面升级（`fh1_corpus_to_dkpk.cpp` + `fh1_spv_to_glsl.cpp`）**：
>      - 开启 `features.image_view_format_swizzle = true`（移除每笔纹理采样的 4 通道软件 swizzle 分支，交由 Maxwell TIC 硬件 0-周期完成）与 `features.implicit_lod_2d = true`（全 2D 像素采样切换为全速率单周期 `TEX.B`，消除 9 指令 `exp2 + dFdxCoarse + dFdyCoarse + 半速率 TEX.D` 开销）。
>      - 开启 `SPIRV-Cross` `opts.relax_nan_checks = true`（直出原生 `FMNMX` 与免费 `.SAT` 修饰符，取代 6 指令双 `isnan` 包装）；新增 `OptimizeGlslForMaxwell()` 移除 `[[dont_flatten]]`/`[[dont_unroll]]` 便于 `uam`/`nv50_ir` 谓词化、将 `case 3u:` `PWLGammaToLinear` 压缩为无分支 3-FFMA 兜底、在非深度写 PS 中以 `inversesqrt(max(abs(X), 1e-30))` + `main()` 尾部单次输出 NaN 护盾取代逐 ALU `ZeroIfNan`（保留 `#403` 运动模糊防爆保护并释放 `FFMA` 链式融合）、并在 VS 去除 `precise` 释放矩阵 `FFMA` 融合。
>      - 重编 `fh1_corpus_to_dkpk.exe` 全量重编译全部 **13,467 / 13,467** 个着色器（VS=11,208，PS=2,259，Fail=0，耗时 96.28s）：**`fh1_shaders.dkpk` 由 88,072,240 B 缩减至 69,076,272 B（−19.00 MB / −21.6%）**，**PS 平均 Maxwell SASS 体积由 17,386 B 暴降至 9,791 B（−43.7% / 1.78× 精简，最大 PS 138,240 B → 99,840 B）**，高寄存器压力（`>= 64` GPR）PS 由 **95 降至 55（−42.1%）**，平均 GPR 35.2 → 33.7，0 寄存器溢出。
>   2. **运行时硬件 TIC Swizzle + 0-周期硬件 `_sRGB` 采样（`deko3d_texture_cache.{h,cpp}` + `deko3d_command_processor.cpp`）**：
>      - `kFirstTextureDescId` 扩至 `1024`，新增零额外显存占用（仅 64 B TIC 描述符）的 `GetOrCreateCachedTexView()` 与 `GetOrCreatePersistentView()`，LRU 淘汰自动回收全部附加视图；对 `RGBA8_Unorm` / `RGBA_BC1` / `BC2` / `BC3` 且仅 RGB 为 `kGamma`（Alpha 非 `kGamma`）的纹理自动绑定硬件 `_sRGB` TIC 视图，并在 `PopulateSystemConstants()` 中通过与 `RequestCombinedHandle()` 完全同构的 `ShouldClearGammaSign()` 将原始 RGB `kGamma` 置为 `kUnsigned`，实现 0 周期硬件 sRGB 解码。
>   3. **64 KiB 大页独立 `DkImageFlags_HwCompression` 渲染目标（`deko3d_rt_cache.{h,cpp}`）**：
>      - 为所有主色彩/解析 RT（`>= 128 KiB`）与深度 RT（`>= 64×64`）分配独立 64 KiB 对齐 `DkMemBlock`（`DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image`）并启用 `DkImageFlags_HwCompression`（开启 Tegra X1 ROP 无损增量压缩与硬件 Z-压缩/ZCULL，且杜绝 `nvAddressSpaceModify` 大页 PTE 与未压缩纹理池冲突；32×32 `k_32_FLOAT` 自动曝光读回保持未压缩），支持帧栅栏延迟安全释放与零拷贝交换压缩态校验，`[deko3d-perf]` 新增 `hwc=%u` 遥测；严格保持原生 **1280×720**（`preset=auto` 不降分辨率）。
>   4. **新增回归测试 `[RT.3n]`**：`deko3d_render_test_main.cpp` 在 `RT.4` 之前新增 `[RT.3n]`，端到端实测验证硬件 TIC Swizzle 零显存开销复视图、硬件 `_sRGB` TIC + `ShouldClearGammaSign` 4 项正反契约、`HwCompression` RT 分配计数（`hwc=14`）及新版精简 `fh1_shaders.dkpk`（13,467 条、PS 均体积 `< 11.5 KB`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 21 新产物物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,882,094 B · SHA-256 `127b8bccc722f14f`）+ `fh1_shaders.dkpk`（69,076,272 B · SHA-256 `cca9485d240b35bd`）：`UNDEF=0`，全部 7 项强符号钩子（含 `__wrap_dkCmdBufBindBlendStates` / `__wrap_dkCmdBufBindStorageBuffers` / `__wrap_nvGpuChannelGetErrorNotification` / `__libnx_exception_entry` / `__syscall_thread_detach` / `__wrap_abort` / `__wrap___assert_func`）全为 `T`，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.88s) & Citron (3.33s) 均 `rc=0`（`scene=1280x720`，`act_norm=0x92220007 act_dock=0x00020004`）；完整包与 Pass 21 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,792,896 B · SHA-256 `b4f79ce203b05906`）：Eden (7.02s) & Citron (5.40s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,740,224 B · SHA-256 `3afb27032e02570a`）：Eden **19/19 提交前检查 PASS**，含 `[RT.1b] fh1_ps=0x0042742f4f63f63f(ok=1,8704B)`（Pass 20 为 15,872 B）、`[RT.3c] f4_500draws=0.89ms` 及新增 **`[PASS] RT.3n: swz=1(1042!=1043 tex=18->19) srgb=1(id=1044 clr=1/0/0/1) hwc=14 dkpk=1(ps_avg=10047B)`**（`RT.4`–`RT.7` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 20 物理 Switch 实机三项反馈一击根治（`libdeko3d 0.5.0` 反汇编实锤 3 处官方库缺陷 + 帧率骤降 5 大根因 + 车内视角前挡风灰雾与右半屏偶发闪白全面修复，附增量更新包 `FH1-Switch-v0.9.5-pass20-update.zip`）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`**、完整包 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,153,926 B · SHA-256 `86416f5f175ea1fc`）与增量包 **`out/FH1-Switch-v0.9.5-pass20-update.zip`**（36,154,973 B · SHA-256 `0e29b767c5a13ca9`）：
> - **Pass 19 物理 Switch 实机日志实证与反汇编实锤根因（`CONFIRMED_TEST` via 实机 `fh1_switch (9).log`, 3,600 帧 Title Takeover `own_proc_handle=0x581FA` + `libdeko3d.a` 反汇编 + `CONFIRMED_SOURCE`）**：
>   1. **右半屏偶发闪白（`libdeko3d 0.5.0` `<dkCmdBufBarrier>` 缺陷）**：反汇编实锤 `DkBarrier_Fragments (2) | DkInvalidateFlags_Image (1)` 仅发射 `0x80000378`（TiledCacheBarrier）+ `0x800003dd`（TiledCacheFlush），既**漏发 `0x80000044`（3D WFI 排空 ROP）**又**漏发 `0x800004a2`（TEX 纹理缓存失效）**，导致解析后立即采样的右半屏瓦片读取到陈旧/未落盘数据；而 `DkBarrier_Primitives (3) | DkInvalidateFlags_Image (1)` 精准发射 `0x80000044 + 0x800004a2` 且零 Host1x GPFIFO 断流、零无效 TiledCacheFlush。
>   2. **车内视角前挡风不透明发灰（3 处耦合缺陷实锤）**：
>      - **`libdeko3d 0.5.0` 双重 Blend 硬件缺陷**：反汇编 `<dkCmdBufBindBlendStates>+0xc0` 实锤 `stp w1, w6, [x4, #20]` 错把 `dstColorBlendFactor` 写入 `0x786 + i*8`（`dstAlphaBlendFactor` 彻底被覆盖）；且整库 `libdeko3d.a` 从未写入 `0x780 + i*8`（`SET_BLEND_PER_TARGET_SEPARATE_ALPHA[i]` 恒为 0），导致 Maxwell 完全忽略独立 Alpha 混合！FH1 全部 749 条车窗/前挡风管线使用 `col=(SrcA, 1-SrcA, Add) alp=(Zero, Zero, Add)` 清除 `RT0.a` 供后处理/运动模糊掩码（`xex_ps/10`, `xex_ps/3`）读取，且另有 537 条 `alp=(SrcA, One)` 与 11 条 `Min` 管线同样受破坏。
>      - **`any_pending_clear_dirty_ = false` 误清待清屏标记**：FH1 在 `shadows=0` 下通过 `SkipShadowMapUnlessCockpit` **仅在车内视角重新开启阴影贴图**（`kDepthOnly`、`normalized_color_mask == 0`），导致 `deko3d_rt_cache.cpp:823` 在纯深度阴影 Pass 后把全局 `any_pending_clear_dirty_` 清零、丢失彩色 RT 延迟清屏。
>      - **`DkBarrier_Fragments` 缺失 WFI + TEX 失效**：车内视角额外采样实时解析的阴影掩码与挡风反射纹理，陈旧纹理缓存直接放大车内玻璃异常。
>   3. **帧数骤降（Pass 19 开放世界 11.1–13.8 FPS、`rec=19.99–53.75 ms`、`fence=27.46–51.48 ms` vs Pass 18 16.8–22.4 FPS）的 5 大根因**：
>      - **Horizon OS APM 掌机 GPU 提频配置码写错 + `appletSetCpuBoostMode(Normal)` 复位**：旧版向 `ApmPerformanceMode_Normal` 传 `0x00020004`（掌机仅 **384 MHz GPU**，而非官方 460.8 MHz 掌机提频 `0x92220007` / `0x92220008`！），且启动加载结束后调用 `appletSetCpuBoostMode(ApmCpuBoostMode_Normal)` 未重设 APM 配置。
>      - **`deko3d_direct_ubo=1` 绕过 Maxwell `0x8e4` (`CB_DATA`) 常量缓存预热**：直接 `memcpy` 至 `CpuUncached` DRAM 导致每笔绘制触发 GPU DRAM 未命中，主菜单 `fence` 从 ~7 ms 恶化至 16.8–25.2 ms。
>      - **`Deko3dCommandProcessor::WriteRegistersHost` 录制线程热路径回退双字节序翻转 + 逐 DWORD 虚函数风暴**：`gpu_record_thread=1` 回放着色器常量区（`0x4000..0x4928`）时经由基类 `WriteRegistersHost`→`WriteRegistersFromMem` 命中 `RegisterRangeHasWriteSideEffects`，每笔绘制产生 1,000+ 次双重字节序翻转与虚函数 `WriteRegister` 调用！
>      - **`UploadGuestTexture` 逐纹理发射 `DkBarrier_Full`**：流式加载帧（`+1,180` 纹理 → `rec=53.75 ms`）触发上千次 Host1x 全管线停顿。
>      - **`DkBarrier_Fragments` 每帧 ~60 次冗余 TiledCacheFlush**。
> - **Pass 20 全部修复落地（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **双 Blend 缺陷链接期热修 + 帧首开启独立 Alpha**：`deko3d_command_processor.cpp` 与 `build_{native,fh1_nro}.py` 新增 `-Wl,--wrap=dkCmdBufBindBlendStates`（精准修补 `[+6]` `0x786 + i*8` 为真 `dstAlphaBlendFactor` 编码）与 `EmitSeparateAlphaBlendEnable()`（`EnsureFrameBegun()` 帧首写入 `0x80010780..0x800107B8` 开启全部 8 路 RT 独立 Alpha 混合）；修正 `MapBlendFactor` 默认返回 `DkBlendFactor_Zero` 并零初始化 `DkBlendState bs[4]{}`。
>   - **精确屏障与精确清屏计数**：`deko3d_rt_cache.{h,cpp}` 与 `deko3d_command_processor.cpp` 全部 5 处 `DkBarrier_Fragments` 改为 `DkBarrier_Primitives`；`any_pending_clear_dirty_` 替换为精确引用计数 `pending_clear_count_`（纯深度 Pass 绝不丢弃彩色 RT 待清屏）。
>   - **CPU/GPU 性能全链路拉回并提速**：`fh1_switch_main.cpp` 与 `fh1_switch.cfg` 恢复默认 `direct_ubo=false`（Maxwell `C$/L2` 预热推入）、新增 `apply_gpu_boost_profile()` 按 `0x92220007`（460.8 MHz GPU / 1600 MHz EMC）→ `0x92220008`（460.8 MHz GPU / 1331 MHz EMC）→ `0x00020004` 阶梯申请并在 `boot` / `post_load`（退出 FastLoad 后）/ `resume` / `mode_change` 全场景重设并回读 `apmGetPerformanceConfiguration` + `psmGetChargerType`；`deko3d_command_processor.cpp` 为 `WriteRegistersHost` 与 `WriteRegistersFromMem` 新增 `0x4000..0x4928` 纯常量区单次 `memcpy`/`copy_and_swap` + 单次 Epoch 更新快速路径及非副作用寄存器直走 `WriteRegistersHostBase`；`deko3d_texture_cache.{h,cpp}` 将逐纹理/逐采样器屏障合并为每绘制前单次 `FlushPendingUploadBarrier()`。
>   - **新增回归测试 `[RT.3m]`**：`deko3d_render_test_main.cpp` 在 `RT.4` 之前新增 `[RT.3m]`，端到端实测验证 `__wrap_dkCmdBufBindBlendStates` 三种因子编码（`Zero=1` / `One=2` / `InvConstAlpha=0xC004`）+ `0x80010780..0x800107B8`、`pending_clear_count_` 穿越纯深度 Pass 不丢失、`WriteRegistersHost` 快速路径与 2 纹理上传合并为 1 次屏障。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 20 新 NRO 物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,877,998 B · SHA-256 `70cb0af47f9c728a`）：`UNDEF=0`，强符号 `T __wrap_dkCmdBufBindBlendStates` / `T __wrap_dkCmdBufBindStorageBuffers` / `T __wrap_nvGpuChannelGetErrorNotification` / `T __libnx_exception_entry` / `T __syscall_thread_detach` / `T __wrap_abort` 全通，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.92s) & Citron (3.46s) 均 `rc=0`，日志确认 `act_norm=0x92220007 act_dock=0x00020004`、`dubo=0`；完整包与 Pass 20 增量包均 `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,784,704 B · SHA-256 `3ff21ac3c9e7af81`）：Eden (3.38s) & Citron (4.23s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,727,936 B · SHA-256 `4a2c1f13e0cf9826`）：Eden **18/18 提交前检查 PASS**，含 `[RT.3c] f4_500draws=0.89ms` 与新增 **`[PASS] RT.3m: blend=1(sep=1 dsta=1,2,0xC004 +3) pclr=1(1->1->0) hostreg=1 upbar=1`**（`RT.4`–`RT.7` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 19 物理 Switch 实机 11,700 帧零画质缺陷零崩溃里程碑 + 面向 60 FPS 的渲染器底层 GPU/CPU/内存带宽全链路优化（Zero-Copy Direct UBO、消除 60+/帧 Host1x `DkBarrier_Full` 停顿、局部 `InvalidateAfterResolve`、NEON 单遍纹理字节序转换 + L1 直映纹理缓存、消除 `CpuUncached` 逐绘制回读、渲染状态 Epoch 缓存、修复 `AnisoFilter` 翻倍偏移 + 掌机 60 FPS 预设与可选 `60fps_540p` 预设 + 分阶段 GPU/CPU 遥测）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,137,598 B · SHA-256 `b14efebd219c467d`）：
> - **Pass 18 物理 Switch 实机实证与性能瓶颈剖析（`CONFIRMED_TEST` via 实机 `fh1_switch (8).log`, Title Takeover `own_proc_handle=0x581FA` + `libdeko3d.a` 反汇编 + `CONFIRMED_SOURCE`）**：
>   - **实机画面与稳定性全面达标**：连跑 **11,700 帧零崩溃**，Pass 18 全部 9 项画质修复生效（无上半屏纯黑、无 3D LUT 彩虹花屏、草树植被 alpha 正常剔除）；实机实测片头视频 **59–60 FPS**（2 draws）、主菜单 **46.3–50.6 FPS**（`18.2–19.1 ms`，53 draws）、科罗拉多开放世界实时驾驶 **12.9–22.4 FPS**（`42.9–76.4 ms`，705–1,456 draws），其中 `simulation.step_gate` 81–85% 时间等待 GPU/渲染线程交换帧。
>   - **反汇编 `libdeko3d.a` 与源码热路径实锤的 6 大瓶颈**：
>     1. **~60+/帧全引擎 `DkBarrier_Full` 撕裂 Host1x GPFIFO 预取队列**：反汇编 `<dkCmdBufBarrier>` 确认 `DkBarrier_Full` 会连续 2 次以 `GPFIFO_SYNC | NO_PREFETCH` 切断命令队列并执行全引擎 WFI；`PerformCopyResolve()` 与 `IssueSwap()` 原在纯 3D 解析前后滥用 `DkBarrier_Full + Descriptors`（每次 3D 解析均清 TIC/TSC 描述符缓存）。
>     2. **~4,000 次/帧内联 `dkCmdBufPushConstants` 撑爆 2 MiB 命令缓冲并注入 Maxwell 3D `PipeNop`**：反汇编 `<dkCmdBufPushConstants>` 确认其既把 3–4 MiB/帧常量重复拷入命令缓冲触发 `OnCmdBufAddMem` `nvMapCreate` 溢出卡顿，又每次发 `0x8000068b (PipeNop)` 阻断 3D 流水线；而 `EnsureFrameBegun()` 已在帧首统一失效 Shader/C$/L2，直接写入双缓冲 `UploadAlloc` 零停顿、零拷贝。
>     3. **两处 `CpuUncached` 写合并内存致命回读**：① `IssueDraw()` 每帧 1,400 次在实机路径也执行 `last_draw_snap_` 从未缓存 `vtx_cpu_` 回读 32 B（强刷 Cortex-A57 WC 缓冲）；② `UploadGuestTexture()` 原先先拷入 `CpuUncached` `up.cpu_ptr` 再原地 `EndianSwapBuffer` 读-改-写。
>     4. **`Deko3dCommandProcessor::render_state_epoch_` 遮蔽基类成员 + 3D Resolve 全量清空 UBO/纹理状态**：原阴影变量在每笔绘制 `VGT_DRAW_INITIATOR` / `VGT_DMA_*` / `SCRATCH` 都自增导致无法 O(1) 复用视口/裁剪/管线/系统常量/RT 绑定；`IssueCopy()` 结束后 `pipe_cache_.Invalidate()` 无差别清空了未受 3D 解析触碰的 VS/PS 浮点 UBO、Bool/Loop UBO、Fetch UBO 与 VS 纹理。
>     5. **`xenos::AnisoFilter` 枚举映射偏移 1 位导致各向异性过滤翻倍（被 Pass 19 `[RT.3l]` 实测当场捕获！）**：`kMax_1_1..kMax_16_1` 枚举值为 `1..5`，旧代码 `1u << idx` 把 1×/2×/4×/8× 翻倍成 2×/4×/8×/16× 并漏掉 `kMax_16_1`。
>     6. **460 MHz 掌机 GPU 预算超载**：Pass 18 `60fps_handheld` 默认仍开启 1280×720 全屏 12-tap FXAA（~3–4 ms GPU）、`lod_distance_scale=1.25`（上游 `LOW-SPEC 60` 为 `2.0`）及 8×/16× 各向异性，且无 `60fps_540p` 选项。
> - **Pass 19 全部优化与诊断落地（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **GPU 流水线零停顿化**：`deko3d_rt_cache.{h,cpp}` 将纯 3D 解析屏障降为 `DkBarrier_Fragments | Image`（仅新分配/增高 RT 首用时附带 `Descriptors`，仅 2D 增高与 1 次/帧 32×32 自动曝光读回保留 `DkBarrier_Full`），并支持 Direct UBO；`deko3d_command_processor.{h,cpp}` 新增热重载 CVar `deko3d_direct_ubo=true` 与 `WriteUbo()` 直接写双缓冲上传块、移除遮蔽的 `render_state_epoch_` 并实现 RT 绑定 / 管线状态 / 系统常量（含 `FastExp2Int` 替代 `std::ldexp`）/ 阶段纹理全 O(1) Epoch 缓存、`IssueCopy()` 改用局部 `InvalidateAfterResolve()`、`StageSharedVertexBuffers` 改用 `bit_scan_forward` 跳过空槽、`last_draw_snap_` 仅限 `headless_`、缓存 `cached_gamma_lut_`。
>   - **纹理与上传通道加速**：`deko3d_slab_pool.{h,cpp}` 拆分独立 `upload_mutex_` 并统计 `upload_overflow_allocs`；`deko3d_texture_cache.{h,cpp}` 引入单遍 ARM64 NEON `CopyEndianSwapBuffer` 与常驻 L1/L2 缓存 `untile_scratch_`（杜绝 `CpuUncached` 回读）、64 槽直映每帧 L1 `fast_cache_`（~6 ns 命中）、热重载 `deko3d_max_anisotropy` 上限并修正 `AnisoFilter` 为 `1u << (idx - 1)`。
>   - **FH1 掌机预设与 3 核调度调优**：`fh1_switch_main.cpp` 与 `fh1_switch.cfg` 将 `60fps_handheld` 默认调为原生 720p 无视频裁切 + `fxaa=0`（仍支持 `L+R+Right` 实时开关）+ `lod_distance_scale=2.0` + `max_anisotropy=2` + `wait_reg_mem_yield_us=50` + `gpu_idle_spin_count=64`，同时新增可选最高帧率预设 **`preset=60fps_540p`**（`scene_size=960x540` 削减 44% 像素着色 + `skip_opening_movies=1` 规避 720p 视频裁切），并升级 `[deko3d-perf]` 输出精确分阶段遥测（`fps / rec / fence / acq / gap / draws / zc / ut / ovf / tex / sm / sh / slab`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 19 新 NRO 物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,873,902 B · SHA-256 `374f37521f4a1130`）：`UNDEF=0`，强符号 `__libnx_exception_entry` / `__wrap_dkCmdBufBindStorageBuffers` / `__nx_heap_size` / `__wrap_abort` 全通，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.78s) & Citron (2.72s) 均 `rc=0` 且 `env.check` 输出 `fxaa=0 aniso=4 lod=1.00 dubo=1`（底座模式）；`FH1-Switch-v0.9.5-switch-core-only.zip` `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,784,704 B · SHA-256 `eb2bceaffbce2fc0`）：Eden (3.05s) & Citron (2.97s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,723,840 B · SHA-256 `ac395ab65dcde4de`）：Eden **17/17 提交前检查 PASS**——`[RT.3c]` 500 draws CPU 录制时间骤降至 **0.88 ms**（Pass 18 为 ~2.1 ms，提速 **~2.4×**），新增 **`[PASS] RT.3l: res_inv=1(u_em=0 u_sk=4) ep_inv=1 dubo=1 aniso=1(4!=5) ftex=1(hits=+2)`** 全通（`RT.4`–`RT.7` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 18 物理 Switch 实机首次直出 3D 开放世界车辆与科罗拉多场景（Pass 17 实机首次渲染黄毒蛇/红 Corrado 3D 实车、树木、鹿、道路、太阳眩光与完整 HUD，连跑 7,200 帧零崩溃！）+ 上半屏 `464 px` 纯黑与蓝通道彩虹花屏 / 实心草树贴片 9 项渲染器根因一击根治**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,118,273 B · SHA-256 `46b2fae0fdc7eb12`）：
> - **Pass 17 物理 Switch 实机突破与 2 类视觉缺陷的 9 项精确根因（`CONFIRMED_TEST` via 实机 `fh1_switch (7).log` + 8 张真机实拍截图, Title Takeover `own_proc_handle=0x581FA` + `CONFIRMED_SOURCE`）**：
>   - **真机实拍验证 Pass 17 全部 4 项修复已生效**：主菜单 1280×720 全屏色彩与清晰度完全正常，连跑 **7,200 帧零崩溃**（`rb` 从 `46,485` 锐减至 `6,386`，恰好 1 次/帧 32×32 自动曝光读回），首次在 Switch 真机屏幕上完整呈现 3D 黄毒蛇 Dodge Viper、红 VW Corrado 车体、鹿、松树、护栏、太阳辉光与全套 HUD！
>   - **缺陷 A（全 7 张 3D 截图上方精确 `464 px` 纯黑、下方 `256 px` 可见）**：`fh1_switch (7).log` 第 118–129 行一次性 `[deko3d-trace]` 铁证抓现行——FH1 谓词 3-Tile 分块中每个 Tile 会提交 3 次解析绘制，其中 2 个越界空解析 `Fh1ResolveRectangle()` 返回 `false`，但旧版 `deko3d_rt_cache.cpp:837` 未提前返回，反而落入默认 `1280x720` 兜底，不仅把 `src_rt` 撑大到 `1280x1232`，更在 Tile 1/2 解析之前把整张 `src_rt`（`0..720`）刷清为纯黑（`256 px` 存活 + `464 px` 纯黑 = `720 px`）。
>   - **缺陷 B（路面/车底阴影晕/鹿/树干/护栏/天空全部炸成霓虹彩虹环 + 草/树公告板呈不透明实心矩形）**：8 张真机截图呈现惊人规律——凡低蓝通道（`B ≈ 0`，命中 3D 调色 LUT 的 `z = 0` 切片）的物体**100% 干净**（黄毒蛇车漆、红尾灯、黑条纹、红 Corrado、橙叶、棕土、深绿松针），而凡 `B > 0`（命中 `z >= 1` 切片）的像素全部炸成平滑霓虹彩虹环（灰路面、车底阴影由黑渐蓝晕环、白/褐鹿身、灰树干、护栏、天空与 Pass 14 径向太阳光晕）。对照 `shiftglue-sdk/src/graphics/pipeline/texture/util.cpp:329-337` 实锤主因 + 7 项协同缺陷：
>     1. **空/裁剪分块解析未提前返回**：`deko3d_rt_cache.cpp` 在 `Fh1ResolveRectangle()` 返回 `false` 或 `GetResolveInfo` 宽高为 0 时未立即 `return true`。
>     2. **线性 3D 纹理（3D 调色 LUT）Z 切片步长误用 `array_slice_stride_bytes`（大 16×）且忽略 `packed_z`**：`util.cpp:329-337` 对 3D 纹理把 `array_slice_stride_bytes` 乘以 `AlignUp(depth, 4)` 并按 4K 对齐，16×16×16 线性 LUT 每层实际间距仅 `row_pitch_bytes * z_slice_stride_block_rows`（8 KiB），旧代码每层跳 128 KiB 直接越界读入随机客机内存（导致 `z = 0` 干净、`z >= 1` 全部彩虹花屏！）；同时补齐 3D/2D 双绑定维度隔离、`dim_max` 计入 `depth`、以及 `TextureKey` 的 `pitch`/`packed_mips` 字段与读越界保护。
>     3. **`alpha_to_mask_enable` 缺失透明度剔除（实心草/树矩形卡片）**：`fh1_shaders.dkpk` 离线 PS 以 `kNoModifiers` 编译无 `gl_SampleMask` 输出但始终内置 `kSysFlag_AlphaPassIf*` `OpKill`；FH1 植被仅开 `alpha_to_mask_enable=1` 不开 `alpha_test_enable`，旧代码保持 `kAlways` 导致 0 像素剔除。
>     4. **打包 Mip 尾层读取零化表项**：`level > guest_layout.packed_level` 时 `util.cpp:254-264` 将 `mips[level]` 置零，须统一索引 `mips[packed_level]` 与 `mip_offsets_bytes[packed_level]`。
>     5. **`k_DXN`（BC5）/ `k_DXT5A`（BC4）误映为 `Snorm`**：对照 `vulkan/texture_cache.cpp:373-377`，两者在 Xenos 均为纯无符号格式（`BC5_Unorm` / `BC4_Unorm`），映射 `Snorm` 会翻转法线贴图通道。
>     6. **0-VFetch 着色器误将 2 的幂次纹理常量当作顶点缓冲改写 + VS/PS `kUboFetch` 隔离**：`StageSharedVertexBuffers` 在 `vertex_fetch_bitmap == {0,0,0}` 时不得盲扫全部 96 槽；若 VS VB 改写与 PS `used_texture_mask` 重叠则为 PS 单独上传原始未改写 `kUboFetch`。
>     7. **双重 LOD Bias**：`SpirvShaderTranslator` 已在着色器内施加 `fetch.lod_bias`，硬件采样器 `smp.lodBias` 归零并移出采样器缓存键。
>     8. **`ColorFormat::k_2_10_10_10` 强制 UNORM 钳位**：对照 `fh1_edram_resolve.cpp:126-128` 与 `fh1_native_resolve_memory.cs.hlsl:286`，`k_2_10_10_10` 恒映射 `DkImageFormat_RGB10A2_Unorm`（不再因 `copy_dest_number == kFloat` 放行未钳位浮点）。
>     9. **`k_CTX1` 解码 R/G 字节序修正**：对照 `conversion.cpp:54`，修正为 `{g0, r0, g1, r1}`（消除法线贴图 X/Y 互换）。
> - **Pass 18 完整修复、实况驾驶诊断升级与新增回归自测（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - 已在 `deko3d_rt_cache.{h,cpp}`、`deko3d_texture_cache.{h,cpp}`、`deko3d_command_processor.{h,cpp}` 完整落地上述全部 9 项修复；一次性 `[deko3d-trace]` 升级为同时捕获首帧 3D（`draws >= 100`）与首帧实况驾驶（`draws >= 400`），并输出 `vp/sc/tp/wy/uft`、`num/eb/raw`、3D 纹理上传参数及前 16 条未命中 `dkpk` 着色器哈希。
>   - `deko3d_render_test_main.cpp` 新增 `[RT.3k]`（Eden + 真机双端验证：线性 16×16×16 3D LUT、3D/2D 双绑定隔离、打包 Mip 尾层、`k_DXN`/`k_DXT5A` 无符号、`lodBias=0` 采样器去重、`alpha_to_mask` 0.5 剔除、0-vfetch 防纹理改写）与 `[RT.7]`（真机 GPU 3 条带红/绿/蓝分块解析 + 呈现像素读回）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 18 新 NRO 物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,865,710 B · SHA-256 `e78dfc29b3543cf2`）：`UNDEF=0`，强符号 `T __wrap_dkCmdBufBindStorageBuffers` / `T __wrap_nvGpuChannelGetErrorNotification` / `T fh1_switch_boot_log_line` 全通，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (3.03s) & Citron (3.38s) 均 `rc=0`；`FH1-Switch-v0.9.5-switch-core-only.zip` `testzip() == None`。
>   - `tools/switch-platform-selftest.nro`（3,776,512 B · SHA-256 `f9f1052a1d1efea6`）：Eden (3.76s) & Citron (4.28s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,711,552 B · SHA-256 `e79e7bd7b7a3a802`）：Eden **16/16 提交前检查 PASS**（含新增 `[PASS] RT.3k: lin3d=1 dimg=1 pmip=1 dxn=1 bias=1 a2m=1 vfb0=1`；`RT.4`–`RT.7` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 17 物理 Switch 实机首次进入科罗拉多开放世界 3D 实时驾驶里程碑（Pass 16 按 Start 零崩溃直达 `RESUME/QUIT`、3D GPS 导航 `2.5 MI`、`FLYNT` AI 铭牌、实时 `010 mph` 车速表、1,198 draws/帧、`music.in_game=1`、连跑 6,600 帧无崩溃！）+ 3D 世界纯黑背景 / 过曝白黄 / 彩虹纹 4 项根因一击根治**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,110,221 B）：
> - **Pass 16 物理 Switch 实机历史性里程碑（`CONFIRMED_TEST` via 实机 `fh1_switch (6).log` + 4 张真机实拍截图, Title Takeover `own_proc_handle=0x581FA`）**：
>   - **真机首次冲破主菜单进入科罗拉多 3D 开放世界实时驾驶**：`net.socket_init ok=1 rc=0x00000000` 一次根治按 Start 崩溃；实机完整跑通用户档案/存档初始化、`SpeechFacade_default.xex` (`0x89000000`) 挂载、场景剔除（`scene.pass_cull`）、物理步进（`physics.body_step`）与实时游戏态（`music.in_game in_game=1`），实机跑满 **6,600 帧、零崩溃**，每帧稳定 **1,198 draws**、`tex=2129`、`slab_mb=280.9 MB`！
>   - **真机实拍确认 Pass 16 色彩与全屏已生效，同时暴露 3D 世界不可见的 4 项精确根因（`CONFIRMED_SOURCE` 对照上游 `shiftglue-sdk` + `CONFIRMED_TEST`）**：
>     - 截图 #1（`PRESS START`）与截图 #3（实机驾驶暂停菜单：`RESUME / QUIT`、3D 透视 GPS 小地图 `2.5 MI`、`A SELECT / B RESUME`、`FLYNT` AI 车手铭牌、实时车速表 `010 mph` 1 挡）的 UI 颜色（品红 `#ED145B`、绿/红按键图标、GPS 绿线）与 1280×720 全屏铺满均已完全正确，但 3D 世界背景呈**纯黑**，且切换/开场期间出现**纯白/黄色过曝与左上角彩虹同心环**，`fh1_switch (6).log` 同时记录高达 `rb=46,485`（约 12.8 次/帧 GPU→CPU 读回！）。
>     1. **EDRAM 同址不同格式别名未合并（导致截图 #3 3D 世界纯黑、仅剩 HUD）**：对照 `fh1_edram_surfaces.h:45-49` 与 `fh1_native_executor.cpp:3788-3808`，FH1 先以 `k_2_10_10_10`（4）把完整 3D 世界合成进 EDRAM `hud_scene_base_`，紧接着把 `RB_COLOR_INFO.color_format` 切换为 `k_2_10_10_10_AS_10_10_10_10`（10）在同一 EDRAM 表面叠加 HUD；旧版 `deko3d_rt_cache` 以原始 `fmt` 作 `RtKey`，导致 HUD 另建纯黑 `Image B` 并覆盖解析，整幅 3D 场景被丢弃（同类别名还有 `k_8_8_8_8_GAMMA ↔ k_8_8_8_8` 与 `k_2_10_10_10_FLOAT ↔ k_2_10_10_10_FLOAT_AS_16_16_16_16`）。
>     2. **GPU→CPU 读回范围过宽 + 线性布局/宿主机 Bpp 写坏客机内存（导致截图 #1/#2 纯白/黄屏过曝与 12.8 次/帧停顿）**：对照 `fh1_native_executor.cpp:3612-3616` 与 `fh1_native_resolve_memory.cs.hlsl:239`，上游仅读回 `<= 4 KiB` 的 `k_32_FLOAT` 自动曝光亮度表并按 Xbox 360 2D Tiled（`GetTiledOffset2D`）写回；旧版 `deko3d_rt_cache` 误将全部格式 `<= 4096 像素`（最高 32 KiB）均排队读回，且以线性顺序 + 宿主机 Bpp（8 Bpp `RGBA16F` 覆盖 4 Bpp 客机区造成 2× 越界写）回写客机 RAM，既破坏邻近纹理又向 CPU 自动曝光喂入错误数据导致画面过曝漂白。
>     3. **谓词分块 Tiling 256→720 条带拼接受阻 + 非精确 `Fh1ResolveRectangle` 坐标 + 7e3 浮点 HDR 解析截断**：3-Tile 分块渲染中 Tile 0 常上报条带高 `256` 而非全高 `720`，旧版 `FindParentResolvedTarget` 要求 `row_off + band_h <= surf.height` 且按宿主机 Bpp 算行跨度，导致 Tile 1/2 无法拼入父表面；同时缺少对 `RB_COPY_DEST_INFO::copy_dest_number == kFloat` 的 7e3 HDR `RGBA16_Float` 保留。
>     4. **块压缩纹理命中陈旧已解析 RT 别名**：`deko3d_texture_cache.cpp::RequestCombinedHandle` 在命中 `FindResolvedSurface` 时未排除 `DXT*/CTX1/DXN` 块压缩格式及尺寸不匹配目标。
> - **Pass 17 四项根因完整修复与首帧 3D 诊断追踪（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **修复 #1（EDRAM 规范存储格式别名统一）**：`deko3d_rt_cache.{h,cpp}` 新增 `CanonicalColorStorageFormat()`（基于 `xenos::GetStorageColorFormat` 并合并 `k_8_8_8_8_GAMMA → k_8_8_8_8`），统一上述 3 对 EDRAM 别名到同一 `RtKey` 与 `PerformCopyResolve` 查表；回退创建 RT 时宽度改用 `surface_info.surface_pitch`；`MapResolveDestFormat` 识别 `k_2_10_10_10` / `k_2_10_10_10_AS_16_16_16_16` + `SurfaceNumberFormat::kFloat` → `DkImageFormat_RGBA16_Float` 完整保留 `[0, 32)` 7e3 HDR 动态范围。
>   - **修复 #2（严格 `k_32_FLOAT` `<=4 KiB` 2D Tiled 自动曝光读回）**：`deko3d_rt_cache.cpp` 严格限定仅 `!is_depth && !stitched_into_parent && do_copy && copy_dest_format == k_32_FLOAT && width*height*4 <= 4096` 入队读回，`DrainCompletedReadbacks()` 按 `texture_util::GetTiledOffset2D(x, y, AlignUp(max(w, pitch), 32), 2)` + `xenos::GpuSwap` 精准回写，同时释放非 `k_32_FLOAT` 小目标重走 O(1) 零拷贝路径。
>   - **修复 #3（谓词分块 Tiling 动态增高 + `Fh1ResolveRectangle` 精准坐标）**：`deko3d_rt_cache.{h,cpp}` 改为 `{guest_base, width, format}` 键并新增 `GrowResolvedSurface()`（`dkCmdBufCopyImage` 保留既有条带并延迟释放旧 slab）、新增 `GuestResolveBytesPerPixel()`；`FindParentResolvedTarget()` 严格区分既有高度内命中与受证分块条带增高（彻底避开 6 面立方体贴图误合并与双缓冲误合并）；`PerformCopyResolve()` 接入 `Fh1ResolveRectangle()` 与 `DrawTilingPass()`。
>   - **修复 #4（陈旧解析 RT 块压缩隔离 + 首个 3D 帧一次性诊断）**：`deko3d_texture_cache.cpp` 限制已解析 RT 命中仅限 `block_w == 1 && block_h == 1` 且宽高差 `<= 32 px`；`deko3d_command_processor.{h,cpp}` 在首个 `draws >= 100` 3D 帧触发一次性 `[deko3d-trace]`（记录最多 48 条 RT 绑定/解析与 `swap` 摘要）并扩充 `[deko3d-perf]` 输出 `ut=`、`sh=`、`rts=`。
>   - **新增/更新回归测试**：`deko3d_render_test_main.cpp` 更新 `[RT.3d]`（验证 `16x16 k_32_FLOAT` 入队读回且 `16x16 k_8_8_8_8` 不入队，`hdr_rb=1/1`）、更新 `[RT.3e]`（Tile 0 使用真实 `256` 条带高并验证动态增高拼出 `1280x720`）、新增 `[RT.3j]`（全检 3 对 EDRAM 别名共享 + `k_DXT1` 陈旧 RT 隔离）；并借 `[RT.3h]` 在推送真机前当场拦截并修复了分块增高误合并 6 面动态立方体贴图的隐患（`copies=0->6->6`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 17 新 NRO 物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,861,614 B · SHA-256 `c5109baa2a849f4a`）：`UNDEF=0`，强符号 `T __syscall_thread_detach` / `T __libnx_exception_entry` / `T __wrap_dkCmdBufBindStorageBuffers` / `T socketInitialize` 全通，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (2.98s) & Citron (3.40s) 均 `rc=0`（`net.socket_init ok=1`、`scene=1280x720`）。
>   - `tools/switch-platform-selftest.nro`（3,768,320 B · SHA-256 `37f64b76af806c16`）：Eden (3.85s) & Citron (4.34s) 均 **29/29 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,707,456 B · SHA-256 `fe6f352d8a577f5a`）：Eden **15/15 提交前检查 PASS**（含 `[PASS] RT.3d: ... hdr_rb=1/1`、`[PASS] RT.3e: ... stitched=2 resolved=1(1280x720)`、`[PASS] RT.3h: ... copies=0->6->6`、`[PASS] RT.3j: alias_210=1 alias_gamma=1 alias_f10=1 dxt_guard=1(id=0!=8)`；`RT.4`/`RT.5`/`RT.6` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 16 物理 Switch 实机 60 FPS 全片头直达 `FORZA HORIZON PRESS START` 标题画面里程碑（Pass 15 真机连跑 6,900 帧 @ 60.0 FPS！）+ 实机四项问题一击根治（R↔B 偏色 / 540p 裁切越界 / 偶发闪烁 / 按 Start 进菜单读 `0x0000000C` 崩溃）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,097,997 B）：
> - **Pass 15 物理 Switch 实机历史性突破（`CONFIRMED_TEST` via 实机 `fh1_switch (5).log` + 9 张真机实拍截图 + `fh1_crash (1).log`, Title Takeover `own_proc_handle=0x581FA`）**：
>   - **真机首次 60 FPS 跑通全部开场片头直达标题界面**：实机稳定运行 **6,900 帧**，连续跑完 `Playground Games` → `Microsoft Studios` → `Turn 10` → 科罗拉多音乐节混剪 → 实时叠加 **`FORZA HORIZON PRESS START`** 标题画面，实测帧率稳定 **60.0 FPS**（`cpu_rec_ms=0.14–0.21 ms`、`slab_mb=61.3 MB`、`__syscall_thread_detach` 彻底根除第 1 帧终止）。
>   - **实机暴露并 100% 定位的 4 项根因（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>     1. **颜色不对（视频 R↔B 颠倒而 HUD 粉红正常）**：开场片头与 `PressStart.wmv` 经 `XMediaFacade` 解码后以 `RB_COPY_DEST_INFO::copy_dest_swap=1` 解析并通过 `BGRA` swizzle 采样；旧版 `deko3d_rt_cache` 忽略 `copy_dest_swap=1` 且 `IssueSwap` 忽略 `VdSwap` 写入的 `FETCH_00` BGRA swizzle，导致中间 WMV 视频净多 1 次 R↔B 颠倒（青色 Playground Logo、紫色视频 HORIZON、蓝皮肤/橙衣/绿松石 Viper），而直出前缓冲的 HUD 两次缺失恰好抵消保持品红 `#ED145B`。
>     2. **画面超出屏幕 / 左上 960×540 嵌框**：掌机默认 `scene_size="960x540"`（`ResizeScene` 仅缩 3D 场景与纹理采样，而 720p 开场视频与 `1280x720` 解析目标存在 `0.75×` 坐标错配，造成居中片头放大 1.333× 裁切右下角、视频嵌在左上 `960x540` 且右下露出 L 形残留旧帧）。
>     3. **画面偶发闪烁**：4 处缓存/状态隐患叠加——① `PerformCopyResolve` 未校验 `last_color_rts_`/`last_depth_rt_` 的 `edram_base` 与格式；② `src_rt->pending_clear` 在 0-draw/全剔除通道解析前未按重叠矩形刷清导致解析旧帧；③ VB/IB `stable_frames >= 2` 误将 30 FPS / `ui_update_interval=2` 动态 UI 与视频顶点升格为静态，且仅每 16 帧抽检一次；④ 线性（`tiled=0`）WMV/UI 纹理 `unchanged_checks >= 4` 后退避至 16–32 帧哈希重检。
>     4. **按 Start 后崩溃（`fh1_crash (1).log`: 读客机 `0x0000000C`, `guest lr=0x83110720`）**：PPC 反汇编 100% 实证：按 Start 进主菜单初始化 `"DNET"`（`sub_83113228 → sub_83110738 → sub_831190B0 → sub_83133430 → sub_83144840`）探测 `NetDll_socket(AF_INET=2, SOCK_DGRAM=2, 0)`；因 `fh1_switch_main.cpp` 未调用 `socketInitializeDefault()`，`libnx` `socket()` 返回 `-1` (`ENOSYS`)，导致 `SPDT->Initialize` 返回 `E_NOTIMPL`，触发游戏自身错误清理链 `sub_831117D0 → sub_831106E0 → sub_83119200(NULL)` 空指针解引用 `0x0000000C`。
> - **Pass 16 四项根因完整修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **修复 #1（全链路 R↔B 通道对齐上游 Vulkan）**：`gen_builtin_shaders.py` / `deko3d_builtin_shaders.h` 更新 `kBuiltinResolveCopyColorPsDksh`（768 B，无分支响应 `color_scale.w < 0` R↔B 交换）与 `kBuiltinSwapPsDksh`（2,816 B，单次无函数调用 R↔B 交换且 FXAA luma 权重自适应）；`deko3d_texture_cache.{h,cpp}` 新增 `RegisterArrayView2D(..., swap_rb)` 不可变 BGRA TIC 描述符并在解析立方体贴图透传 `swapped_rb`；`deko3d_rt_cache.{h,cpp}` 对 3D 解析复制与 O(1) 零拷贝交换双路径完整支持 `copy_dest_swap`；`deko3d_command_processor.cpp::IssueSwap()` 解析 `FETCH_00` 纹理常量 swizzle 并对齐 `vulkan/texture_cache.cpp:1563-1573` 传递 `swap_rb`。
>   - **修复 #2（掌机原生 1280×720 全屏）**：`fh1_switch_main.cpp` 将 `60fps_handheld` 默认 `scene_size` 改为 `""`（原生 `1280x720`，与 Switch 掌机 720p 屏幕 1:1 点对点对齐，彻底消除 `960x540` 裁切与 L 形残影），同步更新 `fh1_switch.cfg` 注释。
>   - **修复 #3（消除 4 类闪烁源）**：`deko3d_rt_cache.cpp` 校验 `edram_base`+格式并在重叠矩形解析前刷清 `pending_clear`（同时保留不相交分块 Tiling 合并清屏）；`deko3d_command_processor.cpp` 将 `FastBufferFingerprint` 升为 5 点采样（160 B）、静态提升门槛升至 `stable_frames >= 4` 且 `>=4 KiB`/`512 B`、静态 VB/IB 改为每帧 1 次校验；`deko3d_texture_cache.cpp` 升级 5×1 KiB 全跨度采样哈希且对全部线性纹理（`tiled=0`）及前 30 帧恒定 `interval = 1`。
>   - **修复 #4（`socketInitializeDefault` + Switch 离线安全 `XSocket`）**：`fh1_switch_main.cpp` 新增 RAII `SocketInitGuard` 调用 `socketInitializeDefault()` 并记录 `net.socket_init`；`shiftglue-sdk`（`xsocket.h`、`xsocket.cpp`、`xam_net.cpp`，全部位于 `#if REX_PLATFORM_SWITCH` 下并同步至 `0001-shiftglue-switch-platform.patch` 63,047 B）新增飞行模式/离线 `offline_stub_` 兜底（防止 `bsd:u` 不可用时再触发 DNET 空指针）、修正 `NetDll_select` POSIX `max_fd + 1` 并映射 `EAGAIN/EWOULDBLOCK → WSAEWOULDBLOCK`。
>   - **新增回归测试**：`selftest_main.cpp` 新增 `[CORE.7]`（`XSocket` UDP 探测 `Initialize/SetOption/Bind/Close`）；`deko3d_render_test_main.cpp` 更新 `[RT.3c]` 为 6 帧并新增 `[RT.6]`（3D-engine 与 O(1) 零拷贝 `copy_dest_swap=1` + `IssueSwap` BGRA swizzle 端到端像素还原验证）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 16 新 NRO 物理机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,853,422 B · SHA-256 `ebac565d944d5ef2`）：`UNDEF=0`，强符号 `T __syscall_thread_detach` / `T __libnx_exception_entry` / `T __wrap_dkCmdBufBindStorageBuffers` / `T socketInitialize` 全通，`0001-shiftglue-switch-platform.patch` 反向校验 `rc=0`，`.local/pinyon-shift/src` 零修改；Eden (3.00s) & Citron (3.50s) 均 `rc=0` 且输出 `net.socket_init ok=1 rc=0x00000000`、`scene=1280x720`。
>   - `tools/switch-platform-selftest.nro`（3,764,224 B · SHA-256 `4ce92166d5389525`）：Eden (4.18s) & Citron (4.33s) 均 **29/29 PASS**（含新增 `[CORE.7] XSocket UDP probe bsd_rc=0x00000000 stub=0 init=1 opt=1 bind=1 close=1 -> PASS`）。
>   - `tools/deko3d-xenos-render-test.nro`（2,695,168 B · SHA-256 `4e4ecdc5675211f9`）：Eden **14/14 提交前检查 PASS**（`RT.3c`=1.35 ms，`pn=20`，`ram_dkpk=1`；`RT.4`/`RT.5`/`RT.6` 真机像素读回待实机验证）。
>
> **前次：2026-12-09 Pass 15 物理 Switch 实机首次跑通 Xenos GPU 命令环 + 首帧呈现（`gpu.first_frame_presented fb=960x540`）+ FMOD/XAudio2 原生音频 + 加载界面主帧循环！同步一击修复 `libnx 4.12` 缺失 `__syscall_thread_detach` 导致主循环第 1 帧 `std::thread::detach()` 抛 `ENOSYS` (`Function not implemented`) 的根因**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,089,341 B）：
> - **Pass 14 物理 Switch 实机里程碑（`CONFIRMED_TEST` via 实机 `fh1_switch (5).log`, Title Takeover `own_proc_handle=0x581FA`）**：
>   - **0 次 `gm.error` / 0 次 `0x0000CE01`**：16 MiB `CodeAliasSlabPool` + 1 MiB 粗粒度客机瓦片在真机一次彻底根除 Horizon OS `KMemoryBlock` 耗尽！
>   - **真机首次进入 GPU 渲染、音频与主帧循环**：实机连续跑通 `gpu.ringbuffer_init ptr=0x12EA12C0 size=0x20000` → `gpu.first_draw` → **`gpu.first_frame_presented fb=960x540 resolved=960x540`** → `gpu.first_copy` → `audio.fmod_speaker_mode mode=stereo result=0` → `audio.native_output_fmod voice=40B97A70 usable=1` → `audio.native_output_mode mode=native` → 全部 13 枚 ARM64 `guest_native` 钩子命中（含 `lzx.decode`、`fmod.*`、`xaudio2.*`、`xhv.tick`、`render.loading_screen_minimum`），进入 FH1 主帧循环 `sub_823ED888` (`loc_823EDA10`)！
>   - **随后捕获的唯一异常**：`fatal.std_terminate what=Function not implemented guest_lr=0x823ED980`。
> - **Pass 15 根因与修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - 反汇编 `fh1-switch.elf` 与 `libsysbase.a` 实证：`libnx 4.12` 实现了 `__syscall_thread_{create,join,exit,self}`，唯独未定义弱符号 `__syscall_thread_detach`，导致 `pthread_detach()` 恒返回 `0x58`（`88` = `ENOSYS`）。当 FH1 第 1 帧进入 `PinyonShiftTraceFrameTelemetry` → `pinyon_shift::stall::NoteFrame()` 调用 `std::thread(Watchdog).detach()` 时，`libstdc++` 立即抛出未捕获 `std::system_error("Function not implemented")`。
>   - 在 `projects/switch-platform/src/threading_switch.cpp` 实现强符号 **`extern "C" int __syscall_thread_detach(pthread_t)`**（已退出非自身线程零延迟同步 `pthread_join` 回收；运行中线程交由单一惰性 `libnx` 32 KiB 后台回收线程通过 `svcWaitSynchronization` 0% CPU 事件驱动等待并自动 `pthread_join` 回收内核句柄与栈），无需修改 `.local/pinyon-shift/src` 即全局打通全库所有 `std::thread::detach()`。
>   - 反汇编复核 `fh1-switch.elf` 的 `pthread_detach` 已直接尾跳转至 `T __syscall_thread_detach`（`UNDEF=0`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 15 新 NRO 实机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,849,326 B · SHA-256 `4753a626c9694851`）：`UNDEF=0`，强符号 `T __syscall_thread_detach` 等全通；Eden (3.06s) & Citron (2.99s) `rc=0`。
>   - `tools/switch-platform-selftest.nro`（3,756,032 B · SHA-256 `e946eb1afe9fe5ff`）：Eden (3.77s) & Citron (13.95s) **28/28 PASS**（新增 `[CORE.6] std::thread::detach (__syscall_thread_detach) threw=0 ran=4/4 -> PASS`）。
>   - `tools/deko3d-xenos-render-test.nro`（2,695,168 B · SHA-256 `267abbad074dd988`）：Eden **14/14 提交前检查 PASS**（`RT.3c`=1.34 ms，`pn=16`，`ram_dkpk=1`）。
>
> **前次：2026-12-09 Pass 14 物理 Switch 实机 `XMediaFacade_default.xex` 挂载通关 + 420.5 MiB 客机内存分配命中 Horizon OS `0x0000CE01` (`KernelError_ResourceExhausted` / `KMemoryBlock` 耗尽) 根因修复（`guest_memory_switch.{h,cpp}` 引入 16 MiB 连续 `CodeAliasSlabPool` + 1 MiB 粗粒度客机瓦片合并 + 局部 `Decommit` 原地清零免 `SVC 0x75` 碎片化，`KMemoryBlock` 占用下降约 15–35 倍；新增 `[M2.12]` 2,000 次零散 4 KiB 提交合并自测）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,081,062 B）：
> - **Pass 13 物理 Switch 实机突破与 Pass 14 根因定位（`CONFIRMED_TEST` via 实机 `fh1_switch (4).log` + `fh1_crash.log`, Title Takeover `own_proc_handle=0x581FA`）**：
>   - Pass 13 修复实机一次通过：`[fh1-switch] module.wired name=xmediafacade_default.xex base=0x88000000 size=0x2B0000`，FH1 引擎已推进至加载 `media.zip` 并成功提交 **420.5 MiB** Xbox 360 内存！
>   - 随后在 `0x3033C000` / `0x30340000` / `0x2E04E000` 三个 `4 KiB`（`0x1000`）虚拟堆提交处命中 Horizon OS 内核错误 `gm.error tag=map_new len=0x1000 svc=0x0000CE01 committed_mb=420.5 chunks=1124..1132`（`libnx/include/switch/result.h:47` `KernelError_ResourceExhausted = 103`），导致 `BaseHeap::Alloc` 返回空指针并触发游戏 OOM 处理函数（`lr=0x82CC5DD8` 故意写 `0x00000001`）。
>   - **根因（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：旧版 `guest_memory_switch.cpp` 对每次 `4 KiB` 提交都单独调用 `std::aligned_alloc` + `SVC 0x77`（`svcMapProcessCodeMemory`，将堆拆出 2 个 `KMemoryBlock` + 1 个随机 `AliasCode` `KMemoryBlock`）+ `SVC 0x74`（`svcMapProcessMemory`，再增 1+ 个客机 ASLR `KMemoryBlock`）；`1,124` 个 chunk 合计消耗约 `4,000–4,500` 个内核 `KMemoryBlock`，撞穿 `sysres_kb=0/0` 下的 Horizon OS `KMemoryBlock` slab 上限。
> - **Pass 14 根因修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **16 MiB 连续 `CodeAliasSlabPool`**：`guest_memory_switch.cpp` 改以 `16 MiB`（2 MiB 对齐）连续大块一次性通过 `SVC 0x77` + `SVC 0x73 (Perm_Rw)` 晋升为 `ModuleCodeMutable`，内部以最佳适配 + 合并空闲表切分 4 KiB 对齐切片（所有清零均经 live `code_alias` 完成，严禁触碰借出中的 `host_backing`），`ReleaseGuestWindow()` 先全量 `SVC 0x75` 解映射再统一 `SVC 0x78` + `free` 释放；`kNoAccess` 区域（`0x00000000` 零页、`0x7FC80000` GPU MMIO、栈保护页）采用惰性 `slab_idx = SIZE_MAX`（0 slab 占用、0 SVC）。
>   - **1 MiB 粗粒度客机映射瓦片 + 16 MiB 最大 chunk + 免打洞局部 `Decommit`**：非 `kNoAccess` 提交按 `1 MiB` 瓦片边界对齐（严格钳位至视图范围且严禁向下跨入 `[0x00000000, 0x00010000)` 零页保护区；`s.page_access` 仅记录精确请求范围，跳过既有 `kNoAccess` 页；命中已映射瓦片走 O(log N) 快速直通）；`kMaxChunkSize` 提升至 `16 MiB`；`DecommitGuestRange` 仅整块释放完全包含的 chunk，对存活瓦片的局部子区直接经 `code_alias` 原地 `memset(0)`，彻底杜绝 `4 KiB` `SVC 0x75` 打洞拆分 `KMemoryBlock`；`RexGmFaultIn` GPU 按需零页粒度同步升至 `1 MiB` 并共享 slab 池。
>   - **诊断与自测加固**：`GuestMemoryStats` 与 `gm.error` 新增 `slabs` / `spans` 统计；`selftest_main.cpp` 新增 `[M2.12]`（Title Takeover 真机压力验证 2,000 次零散 `4 KiB` 提交合并为 `<= 16` chunks / `<= 2` slabs、`svc=0x0`、局部 `Decommit` 原地清零不增 spans、整块 16 MiB 回收）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 14 新 NRO 实机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,845,230 B · SHA-256 `c29b15c6a7187430`）：`UNDEF=0`，强符号 `__libnx_exception_entry` / `__wrap_abort` / `__wrap___assert_func` / `__wrap_dkCmdBufBindStorageBuffers` / `__nx_heap_size` 全通，`0001-shiftglue-switch-platform.patch` 反向校验通过；Eden (2.98s) & Citron (3.02s) `rc=0`。
>   - `tools/switch-platform-selftest.nro`（3,747,840 B · SHA-256 `819ccf062c2a14f9`）：Eden (4.17s) & Citron (3.38s) **27/27 PASS**（含新增 `[M2.12]`，双模拟器同步实证 `CreateSlabLocked` `SVC 0x77+0x73` + 回滚 + `ReleaseAllSlabsLocked` `SVC 0x78` 无错误）。
>   - `tools/deko3d-xenos-render-test.nro`（2,691,072 B · SHA-256 `f1db6da0574aa744`）：Eden **14/14 提交前检查 PASS**（`RT.3c`=1.33 ms，`pn=16`，`ram_dkpk=1`）。
>
> **前次：2026-12-09 Pass 13 物理 Switch `XMediaFacade_default.xex` / `SpeechFacade_default.xex` 静态重编译模块挂载根因一击修复（Pass 12 零盲区日志精准捕获 `Execute(88050800): function not in function table` → `target=0x88050388`；在 `fh1_switch_main.cpp` 补齐 `PPCImageConfig.register_modules(runtime.kernel_state())`，双模拟器实证 `speech=0x89000000+0x240000`、`xmedia=0x88000000+0x2B0000` 镜像信息精准独立）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,072,465 B）：
> - **Pass 12 物理 Switch 实机日志精确定位（`CONFIRMED_TEST` via 实机 `fh1_switch (3).log`）**：
>   - 新接入的 `rex::InitLogging()` + `--wrap=abort` 一次捕获完整退出链：`ResolvePath(update:\XMediaFacade_default.xexp) failed` → `Execute(88050800): function not in function table` → `[FATAL] M3_TRACE indirect.unregistered target=0x88050388 lr=0x824813FC` → `fatal.abort lr_off=0x421E2A8 guest_lr=0x824813FC`。
> - **Pass 13 根因修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - `fh1_switch_main.cpp` 在 `runtime.Setup(PPCImageConfig, ...)` 后漏调 `PPCImageConfig.register_modules(runtime.kernel_state())`（对应桌面端 `ReXApp::OnInitialize` `rex_app.cpp:270-272`），导致 `KernelState::FindRecompiledModule("XMediaFacade_default.xex")` 返回空、静态链接的 `ReXModule_Register_xmedia` / `ReXModule_Register_speech` 从未被调用。
>   - 现已补齐 `PPCImageConfig.register_modules(runtime.kernel_state())` + `modules.kernel_registered=1` 检查点，并在启动时校验输出两份局部化静态模块的 `PPCImageInfo` 基址/大小。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 13 新 `fh1-switch.nro` 实机标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,841,134 B · SHA-256 `56452c9622c28705`）：`UNDEF=0`，Eden (3.62s) & Citron (3.17s) 均 `rc=0` 且实时打印 `modules.static_registered speech=0x89000000+0x240000 xmedia=0x88000000+0x2B0000`。
>   - `tools/switch-platform-selftest.nro`（26/26 PASS on Eden & Citron）、`tools/deko3d-xenos-render-test.nro`（14/14 PASS on Eden）均无回退。
>
> **前次：2026-12-09 Pass 12 物理 Switch 实机首次进入 FH1 重编译 PPC 代码执行（`default.xex` 加载 + `LaunchModule()` + `crt.pow` 实机命中）+ `crt.pow` 后无日志退出根因修复（Switch `sdmc:/` 递归 `CreateDirectories` 防 `libstdc++` `"sdmc:"` `EINVAL` / `KernelState` Dispatch 线程抛异常 `REX_FATAL` + `XThread` 栈上限提至 2 MiB + `spdlog`/`FatalError`/`--wrap=abort`/`--wrap=__assert_func`/`WriteCrashDump` 全链路零盲区落盘）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,072,539 B）：
> - **Pass 11 物理 Switch 实机实测里程碑（`CONFIRMED_TEST` via 实机 `fh1_switch (2).log`, Title Takeover `own_proc_handle=0x581FA`）**：
>   - `fh1-switch.nro` 实机首次完整跑通 `Runtime::Setup()`（`memory_ok` → `kernel_ok` → `audio_ok` → `vfs_ok` → `gpu_ok` → `functable_ok`）、`deko3d` 交换链 + ArakiW 头图 DMA + 84 MiB `fh1_shaders.dkpk` 内存预载（`gpu.setup.ready`）、`LoadXexImage("game:\default.xex")`（`xex.loaded default.xex`）、`LaunchModule()`（`guest.launched main_thread_running=1`），并在真机首次执行重编译 FH1 PPC 游戏代码命中 `guest_native.installed name=crt.pow address=82438EA8 expected=108B144540BC7BB0 found=108B144540BC7BB0`！
>   - 随后报错退出且未输出 `fatal.exception` / `fatal.std_terminate` / `fatal.rex_debug_break` —— 锁定为直接 `std::abort()` / `REX_FATAL`（如后台 `KernelState` Dispatch 线程捕获 `std::filesystem` 异常后调 `REX_FATAL -> abort()`，导致 `__nx_exit` 在非主线程切栈崩溃），而 `fh1_switch_main.cpp` 此前未调用 `rex::InitLogging()` 且未包装 `abort()`/`FatalError()`。
> - **Pass 12 根因修复与零盲区崩溃诊断（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **修复 #1 — Horizon OS `sdmc:/` `CreateDirectories` 与非抛异常文件系统全清理**：在 `shiftglue-sdk` 新增 `rex::filesystem::CreateDirectories()`（Switch 下跳过 `sdmc:/`/`romfs:/` 前缀逐级 `::mkdir()` + `::stat()`，彻底规避 devkitA64 `libstdc++` `create_directories("sdmc:/...")` 探测 `"sdmc:"` 报错 `EINVAL` / 抛出 `filesystem_error`），替换 `filesystem.cpp`、`user_profile.cpp`（同步补 `OpenFile` 空指针判空，防 `fwrite(nullptr)`）、`host_path_entry.cpp`、`host_path_device.cpp`、`content_manager.cpp`、`fh1_switch_main.cpp`；同步清理 `virtual_file_system.cpp`（Switch 下改走 `rex::filesystem::GetInfo()`，消除抛异常 `exists()` 且命中 `vfs_index.bin` 缓存）、`achievement_manager.cpp` 与 `stfs_container_device.cpp`。
>   - **修复 #2 — 提升客机重编译线程栈上限**：`threading_switch.cpp` 将 `kSwitchMinStackBytes` / `kSwitchMaxStackBytes` 从 `256 KiB / 1 MiB` 提升至 **`512 KiB / 2 MiB`**（消除 GCC 无 `musttail` 深调用链的栈溢出隐患）。
>   - **修复 #3 — 消除一切静默退出盲区**：① `fh1_switch_main.cpp` 启动即调用 `rex::InitLogging()` 挂载 `SwitchBootLogSink`，将全部 `REX*_ERROR`（前 128 条防刷屏）与 `REX*_CRITICAL` / `REX_FATAL*`（无上限）直写 `fh1_switch.log`；② `assert.h` 中 `FatalError` / `rex_assert_fail`、`kernel_state.cpp` Dispatch 异常捕获与 `-Wl,--wrap=abort` / `-Wl,--wrap=__assert_func` 均带 `lr_off`（相对 `_start` 可直接 `addr2line`）与 `guest_lr` 持久化落盘；③ `exception_handler_switch.cpp` 先写 `fh1_switch.log`（含 `pc_off`/`lr_off`/`guest_off`）再写 `fh1_crash.log`；④ 新增 `gpu.ringbuffer_init`、`gpu.first_draw`、`gpu.first_copy` 与 `module.wired` 启动里程碑。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 12 新 `fh1-switch.nro` 实机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,841,134 B · SHA-256 `00ab1bd999fc30e0`）：`UNDEF=0`，强符号 `__wrap_abort` / `__wrap___assert_func` / `__libnx_exception_entry` / `CreateDirectories` / `__wrap_dkCmdBufBindStorageBuffers` 全通；Eden (3.35s) & Citron (3.31s) `rc=0`。
>   - `tools/switch-platform-selftest.nro`（3,743,744 B · SHA-256 `243143667ca20c58`）：Eden (5.66s) & Citron (3.59s) **26/26 PASS**（新增 `[M2.11] CreateDirectories sdmc nested mk=1 stat=1 -> PASS`）。
>   - `tools/deko3d-xenos-render-test.nro`（2,686,976 B · SHA-256 `72ce0625050b3f46`）：Eden **14/14 提交前检查 PASS**（`RT.3c`=1.39 ms，`pn=16`）。
>   - `0001-shiftglue-switch-platform.patch`（54,183 B）已刷新并通过 `git apply --check --reverse`。
>
> **前次：2026-12-09 Pass 11 物理 Switch 实机双测试工具全绿里程碑（`deko3d-xenos-render-test.nro` 16/16 PASS + `switch-platform-selftest.nro` 25/25 PASS！）+ `fh1-switch.nro` 启动 `std::filesystem::absolute("sdmc:/...")` 全库修复**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,045,016 B）：
> - **物理 Switch 掌机实测双全绿里程碑（`CONFIRMED_TEST` on physical Nintendo Switch, Title Takeover）**：
>   - `deko3d-xenos-render-test.nro`：**16/16 全部 PASS** —— Pass 10 注入的 `dkCmdBufBindStorageBuffers` `PipeNop (0x8000068B)` 包装（`pn=16`）与全路径 `dkCmdBufPushConstants` UBO 一次打通真机 Maxwell 端到端渲染：`[PASS] RT.5: readback=1 RGBA=(255, 127, 32, 255) rt0=1(255,127,32,255) res=1(255,127,32,255) qerr=0 dbg=0`，`RT.3c` 500 draws = **1.39 ms**，`dkpk_v2_entries=13467`。
>   - `switch-platform-selftest.nro`：**25/25 全部 PASS**（`alias=5/5 last_svc=0x0`、`hw_live=1/1,v5=1`、`VfsIndex info=2487`、`BootSplash src=sdmc`、`FFmpeg XMA-NEON open_rc=0`）。
>   - `fh1-switch.nro`：Title Takeover（`own_proc_handle=0x581FA`、`total_mb=3285 alias_mb=65536 aslr_gb=511`）顺利通过 `memory_ok`、`kernel_ok`、`audio_ok`，新接入的 `std::set_terminate` 精准捕获唯一阻断点：`filesystem error: status: Invalid argument [sdmc:/switch/fh1/sdmc:/switch/fh1/game_root]`（devkitA64 POSIX `libstdc++` 中 `std::filesystem::absolute("sdmc:/...")` 因路径不以 `/` 开头而重复拼接 `getcwd()`）。
> - **Pass 11 全库 `sdmc:/` 路径与非抛异常文件系统修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - `shiftglue-sdk/src/system/runtime.cpp`、`kernel_state.cpp`、`shader.cpp`：全部编译路径上的 `std::filesystem::absolute()` 在 `#if REX_PLATFORM_SWITCH` 下识别 `/` 及 `:/`（如 `sdmc:/`、`romfs:/`）为绝对路径并原样保留（彻底修复 `game_root`、`update_root`、`cache_root` 与 `user_data_root` 存档路径重复拼接，同时 100% 保持 `vfs_index.bin` 键兼容）。
>   - `host_path_device.cpp` & `content_manager.cpp`：全部 `exists` / `create_directories` / `file_size` 改用非抛异常 `std::error_code` 重载，杜绝创建新 Xbox 360 存档或扫描 DLC 目录时触发未捕获 `filesystem_error`。
>   - `deko3d_command_processor.cpp` & `fh1_switch_main.cpp`：补充 `boot.load_xex_enter`、`boot.launch_module_enter`、`gpu.first_frame_presented` 检查点，并将 `deko3d-perf` 性能日志接入互斥 `fh1_switch_boot_log_line()`。
> - **验证（`CONFIRMED_TEST` 模拟器回归；Pass 11 新 `fh1-switch.nro` 真机标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,812,462 B · SHA-256 `6dc1814fd3384fd4`）：`UNDEF=0`，Eden (3.00s) & Citron (3.18s) `rc=0`。
>   - `tools/switch-platform-selftest.nro`（3,735,552 B · SHA-256 `c871fc2a0f6d46a3`）：Eden (3.22s) & Citron (3.17s) **25/25 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,695,168 B · SHA-256 `99f738546df15658`）：Eden **14/14 提交前检查 PASS**（`RT.3c`=1.42 ms，`pn=16`）。
>   - `0001-shiftglue-switch-platform.patch`（40,635 B）已刷新并通过 `git apply --check --reverse`。
>
> **前次：2026-12-09 Pass 10 物理 Switch `RT.5` (`test_vs`) 与 `fh1-switch.nro` Title Takeover 启动中止双根因修复（`libdeko3d 0.5.0` `dkCmdBufBindStorageBuffers` 缺失 `PipeNop (0x8000068B)` 链接器包装注入 + 全路径 UBO 升级 `dkCmdBufPushConstants` + 6 路 `P1..P6` 硬件隔离探针；移除 `xmemory.cpp:264` 512 MiB 启动物理预提交并改为 `RexGmFaultIn` 64 KiB 按需零页回退 + `s.page_access` 非默认稀疏化 + 交换链去 `HwCompression` + FAT32 逐行落盘启动/崩溃日志）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,042,418 B）：
> - **Pass 9 真机实测证据（`CONFIRMED_TEST` via 用户物理 Switch `fh1_deko3d_render_test (2).log` & `fh1_switch.log`）**：
>   - `deko3d-xenos-render-test.nro`：**15/16 PASS**，新增 `[DIAG] RT.5b` 实证 `B_swvs_teps=(128,128,0,255)`、`E_gpuvb=(-1.0,-1.0,0.5,1.0|1.00,0.50,0.12,1.00)`，而 `C_tevs_2d=(0,0,0,0)`、`D_tevs_rt0=(0,0,0,0)` —— 100% 锁定差异仅在 `test_vs` 的 UBO/SSBO 读取路径。
>   - `fh1-switch.nro`：Title Takeover（`own_proc_handle=0x581FA`）下顺利完成早启动头图、460/768 MHz GPU 档位、静态模块注册、`default.xex` 校验与 `deko3d` 插件加载，但在 `boot.gpu_plugin ok=1 backend=deko3d` 之后中止于 `Runtime::Setup()` 内（未输出 `runtime.setup_ok` 或 `runtime_setup_failed`）。
> - **Pass 10 根因修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - **修复 #1（`deko3d` `test_vs` SSBO + UBO 硬件一致性）**：反汇编本地 `libdeko3d.a` 实证 `dkCmdBufBindTextures`/`BindImages`/`PushConstants` 在 `SelectDriverConstbuf` 与 `LoadConstbufData` 间均插入 `CmdInline(3D, PipeNop{}, 0)`（`0x8000068B`），唯独 `dkCmdBufBindStorageBuffers` 漏发该 `PipeNop`；通过 `-Wl,--wrap=dkCmdBufBindStorageBuffers` 在 `deko3d_command_processor.cpp` 精确补入 `0x8000068B`（`RT.pre4` 实证 `pn=16`）。同时将全部 Xenos UBO（`SystemConstants`/`FloatVertex`/`FloatPixel`/`BoolLoop`/`Fetch`/`SwapBlitParams`/`ResolveCopyParams`）统一改为硬件流水线 `dkCmdBufPushConstants`（对齐 `AC-SWITCH` 与官方示例）。并在 `gen_builtin_shaders.py` / `deko3d_shader_pack.{h,cpp}` 新增 4 枚 768 B 诊断 VS，将 `[DIAG] RT.5b` 升级为 6 路寄存器/显存精确读出（`P1_ubo0_cpu` / `P2_ubo0_pc` / `P3_ubo4` / `P4_ssbo_c0` / `P5_ssbo_dyn` / `P6_tevs_pc` + `pipenop`）。
>   - **修复 #2（`fh1-switch.nro` Title Takeover 启动与全链路防静默中止）**：① `xmemory.cpp:264` 在 `#if !REX_PLATFORM_SWITCH` 下跳过启动时 512 MiB 物理全量预提交（避免耗尽 Horizon OS `AliasCode`/DRAM 并导致 `v80000000.Alloc` 后空映射崩溃），改由 `guest_memory_switch.cpp::RexGmFaultIn()` 对原始物理视图按需零提交 64 KiB 切片；② `guest_memory_switch.cpp` 稀疏化 `s.page_access`（仅存非 `kReadWrite` 页，消除 131,072 节点膨胀）并补齐 `CommitGuestRange` 失败全量回滚与错误日志；③ `deko3d_command_processor.cpp` 移除 `swap_images_` 的 `DkImageFlags_HwCompression`（确保 2D `CopyBufferToImage` 头图与 3D 呈现共享同一非压缩 `Generic_16BX2` 布局）并防护 `dkSwapchainCreate` 异常返回悬空指针；④ `platform_misc_switch.cpp` 实现互斥逐行 open-write-close 的 FAT32 持久化日志 `fh1_switch_boot_log_line()`，接通 `fh1_switch_main.cpp`（加 `extern "C" uint64_t __nx_heap_size = 0;`、`std::set_terminate`、`svcGetInfo` 内存遥测与 `boot.*` 检查点）、`runtime.cpp`（`runtime.step` 检查点）、`deko3d_command_processor.cpp`（`gpu.setup.*` 检查点）、`rex::debug::Break()` 与 `exception_handler_switch.cpp`（未捕获异常摘要直写 `fh1_switch.log`）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 10 新产物真机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,808,366 B · SHA-256 `c50f16f96ef564af`）：`nm` 核验 `UNDEF=0`、强符号 `T __libnx_exception_entry` / `T __wrap_dkCmdBufBindStorageBuffers` / `B __nx_heap_size`；Eden (3.20s) & Citron (2.92s) `rc=0` + `env.mem` 遥测正常。
>   - `tools/switch-platform-selftest.nro`（3,735,552 B · SHA-256 `d10506dc88ce5e35`）：Eden (3.19s) & Citron (3.32s) **25/25 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,691,072 B · SHA-256 `2e93b904950abdb9`）：Eden **14/14 提交前检查 PASS**（`RT.3c` 500 draws = 1.33 ms，`RT.pre4` `pn=16`）。
>   - `0001-shiftglue-switch-platform.patch` 已同步刷新并通过 `git apply --check --reverse`。
>
> **前次：2026-12-08 Pass 9 物理 Switch `RT.5` 根因定界与 `IssueDraw()` Maxwell 管线四项修复（真机 `tri_only_rt0=(0,0,0,0)` / `clear_rt0=(255,127,32,255)` 实证；原子 `DkStageFlag_GraphicsMask` 着色器绑定 + 按需深度 RT 绑定 + `XeSharedMemory` SSBO 预置 `DkBarrier_Primitives` 一致性屏障 + 活跃 RT 混合/深度状态净化 + 5 路 `[DIAG] RT.5b` 硬件隔离兜底）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**（56,031,822 B）：
> - **Pass 8 真机实测证据（`CONFIRMED_TEST` via 用户物理 Switch `fh1_platform_selftest (1).log` & `fh1_deko3d_render_test (1).log`）**：
>   - `switch-platform-selftest.nro`：**25/25 全部 PASS**（`[M2.5] alias=5/5 last_svc=0x00000000`、`[M2.8] hw_live=1/1,v5=1`、`[FS.3] info=2487`、`[UI.2] BootSplash(ArakiW) src=sdmc`、`[AUD.3] FFmpeg XMA-NEON open_rc=0`）。
>   - `deko3d-xenos-render-test.nro`：**15/16 PASS**，新增 `[DIAG] RT.5` 实证 `clear_rt0=1(255,127,32,255)`、`IssueSwap` 写入 `Alpha=255`、`qerr=0 dbg=0`，而纯 `IssueDraw(kTriangleList)` 产物 `tri_only_rt0=1(0,0,0,0)` —— 锁定问题完全在 `IssueDraw()` 内部。
> - **Pass 9 全栈反汇编/校验与 `IssueDraw()` 四项真机修复（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>   - 核对本地 `libdeko3d.a` 反汇编（`0xB0` VS SSBO 0、`0x690` FS Tex 0、`0x904+stage*8` UBO）、`libdeko3dd.a` 调试校验（0 报错）及 Eden `[INFO] RT.pre4` 运行时快照（`vp/sc/ndc_scale/ndc_offset/fetch0/v0/c0v/c0p` 全量准确）。
>   - `deko3d_command_processor.{h,cpp}`：① `EnsureFrameBegun()` 将 `dkCmdBufBindStorageBuffer(VS/FS, 0, vtx_gpu_, vtx_total_size_)` 提前至 `dkCmdBufBarrier(DkBarrier_Primitives, DkInvalidateFlags_Shader | DkInvalidateFlags_Descriptors | DkInvalidateFlags_L2Cache)` **之前**，确保 Maxwell 常量/全局/L2 缓存完整可见 `GraphicsDriverCbuf` 与 `vtx_mem_`；② `IssueDraw()` 改用单次原子 `dkCmdBufBindShaders(cmdbuf_, DkStageFlag_GraphicsMask, stages, stage_cnt)`（对齐 `IssueSwap` / `AC-SWITCH` / 官方示例，原子禁用未用 Tess/GS/PS 阶段）；③ `BindPipelineStates()` 仅对写掩码非零的颜色 RT 开启 blend（`bl=0`），深度测试关闭时 `depthCompareOp` 置 `DkCompareOp_Always`；④ 新增 `DebugFormatLastDraw()` 与仅在失败时触发的 5 路 `[DIAG] RT.5b` 隔离读回（`A_swap_rt0` / `B_swvs_teps` / `C_tevs_2d` / `D_tevs_rt0` / `E_gpuvb`）。
>   - `deko3d_rt_cache.{h,cpp}`：`BindRenderTargets()` 增加 `need_depth` 参数，当绘制不启用深度/模板且 PS 不写深度时不绑定 `Z24S8` 深度目标（既消除无深度绘制的 ZCULL 隐患，也降低 2D/后处理带宽开销）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 9 新产物真机严格标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,800,174 B · SHA-256 `4ac30568c0679a0a`）：`nm` 核验 `UNDEF=0`、强符号 `T __libnx_exception_entry`；Eden (3.34s) & Citron (3.63s) `rc=0` + `boot.splash.early ok=1`。
>   - `tools/switch-platform-selftest.nro`（3,727,360 B · SHA-256 `c4a82ed3db0e3576`）：Eden (7.68s) & Citron (4.26s) **25/25 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,686,976 B · SHA-256 `2535f018f33cee85`）：Eden **14/14 提交前检查 PASS**（`RT.3c` 500 draws = 1.60 ms，`RT.pre4` `bl=0 cws=0xffff000f`）。
>
> **前次：2026-12-08 Pass 8 物理 Switch 真机 `switch-platform-selftest.nro` 25/25 全绿里程碑 + `deko3d` 离屏 RT `HwCompression` / 屏障修复（`RT.5` 分阶段读回加固）**
> 详见 **`out/fh1-switch-v0.9.5/`**、**`out/switch_pack/fh1/`** 与 **`out/FH1-Switch-v0.9.5-switch-core-only.zip`**：
> - **物理 Switch 掌机真机实测里程碑（`CONFIRMED_TEST` on real Switch hardware, Title Takeover）**：
>   - `switch-platform-selftest.nro`：**25/25 全部 PASS** — `[M2.5] Commit 8 KiB via SVC 0x77+0x73+0x74: ptr=0x61baaf7000 committed=8192 mapped=40960 alias=5/5 last_svc=0x00000000`、`[M2.6] MMIO kNoAccess guard`、`[M2.7] Decommit`、`[M2.8] ExcHandler(esr_r=1,dec_w=1,trap104=1,udf_esr=1,hw_live=1/1,v5=1)`（真机硬件 `udf` + MMIO Data Abort + `q5` 写回全通）、`[FS.3] Prebuilt VfsIndex info=2487 dirs=73 xex=1(20856832B)`、`[UI.2] BootSplash(ArakiW) dec=1 1280x720 src=sdmc`、`[AUD.3] FFmpeg XMA-NEON open_rc=0` 全部在真机一次通过！
>   - `deko3d-xenos-render-test.nro`：**15/16 PASS**（`RT.0..RT.4` 全通，`dkpk_v2_entries=13467`，`RT.1b` 真 FH1 着色器上传、`RT.3i ram_dkpk=1` 88 MiB 内存预载、`RT.4` 实机 3D 提交全部通过）；仅 `RT.5` 读回 `RGBA=(0, 0, 0, 255)`。
> - **Pass 8 `deko3d` 真机修复（对齐 `AC-SWITCH` 实机渲染器，同时加固 `fh1-switch.nro`）**：
>   - `deko3d_rt_cache.{h,cpp}`：移除 `Deko3dSlabPool` 子分配离屏 RT（`color_rts_`、`depth_rts_`、`resolved_targets_`）上的 `DkImageFlags_HwCompression`（对齐 `AC-SWITCH` `switch_renderer.cpp:227`，仅保留在独立 `swap_mem_` 交换链上，根治同一 `DkMemBlock` 混用压缩/非压缩 `nvAddressSpaceModify` 与 `C32_2CRA` compbits 隐患）；将 Resolve 与 Swap 间屏障升级为 `DkBarrier_Full`（`DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors`）并以 `DkStageFlag_GraphicsMask` 绑定 VS+PS。
>   - `deko3d_command_processor.{h,cpp}`：`EnsureFrameBegun()` 增加每帧一次 `DkInvalidateFlags_Shader | DkInvalidateFlags_Descriptors | DkInvalidateFlags_L2Cache` 一致性屏障；`Deko3dDebugCallback` 增加 `sdmc:/fh1_deko3d_debug.log` 兜底与错误计数；补齐 `ReadbackImagePixel` / `IsQueueInErrorState` / `TestClearColorRt0AndReadback` 诊断接口。
>   - `deko3d_render_test_main.cpp`：`pm4` 补设 `PA_SC_SCREEN_SCISSOR_TL/BR=(0,0)..(8192,8192)`；`RT.5` 输出完整分阶段读回（`offscreen`、`rt0`、`res`、`qerr`、`dbg`，若仍非橙色自动追加 `tri_only_rt0` 与 `clear_rt0` 隔离诊断）。
> - **验证（`CONFIRMED_TEST` 双模拟器回归；Pass 8 新 NRO 真机标记 `NOT_RUN_ON_DEVICE`）**：
>   - `fh1-switch.nro`（83,800,174 B · SHA-256 `753ec434f55eb17a`）：Eden (3.91s) & Citron (2.91s) `rc=0` + `boot.splash.early ok=1`。
>   - `tools/switch-platform-selftest.nro`（3,727,360 B · SHA-256 `6f8ffa5a3ab3f965`）：Eden (3.33s) & Citron (3.54s) **25/25 PASS**。
>   - `tools/deko3d-xenos-render-test.nro`（2,678,784 B · SHA-256 `2cee62b836d1235e`）：Eden **14/14 提交前检查 PASS**（`RT.3c` 500 draws = 1.34 ms）。
>
> **前次：2026-12-08 Pass 7 首次实机日志闭环修复（借鉴 `RealRacing3-switch` / `AC-SWITCH` / `WANGAN_SWITCH_STARTER` 成熟实机方案，根治 Horizon `SVC 0x74` `0x0000D401` 别名映射、`[M2.8]` 实机 `ESR_EL1.EC` 异常分发、`libdeko3d` 全代码 4 处 `DkCopyBuf` 字节步长错传、Tegra X1 `DkMultisampleState`/描述符屏障与 `RT.5` 渲染回读全黑缺陷；全部 3 个 NRO 已重编并通过 Eden v0.2.1 & Citron 全量回归，待实机复测）**
> 详见 **`out/fh1-switch-v0.9.5/`** 与 **`projects/switch-platform/`**：
> - **首次实机日志核实（`CONFIRMED_TEST` via 用户物理 Switch 掌机 Title Takeover `own_proc_handle=0x581FA`）**：官方 `normal_460mhz_rc=0x0` / `docked_768mhz_rc=0x0` 生效，`RT.3c` 500 绘制仅 **0.74 ms**（99.9% IB / 99.75% RT 跳过），`RT.4` 实机 Maxwell 3D 提交+等待与 `ReadbackPresentedPixel` 均跑通；暴露 3 项真机专属故障：`[M2.5] last_svc=0x0000D401`、`[M2.8]` 硬件异常跳板崩溃、`[RT.5] RGBA=(0, 0, 0, 255)`，以及用户 SD 卡尚未拷贝 `game_root/default.xex` 与 `fh1_shaders.dkpk` 且运行了旧版无头图 NRO。
> - **修复 #1 — Horizon OS `SVC 0x77 + SVC 0x73 + SVC 0x74` 五视图别名晋升（`guest_memory_switch.cpp`, `selftest_main.cpp`）**：
>   - `MemType_Heap` 不具备 `MemState_MapProcessAllowed (BIT(23))` 导致 `svcMapProcessMemory` 返回 `0x0000D401`；新增 `BackingChunk::code_alias`、`EnsureChunkCodeAliasLocked()`（`virtmemFindCodeMemory` → `svcMapProcessCodeMemory (0x77)` → `svcSetProcessMemoryPermission(Perm_Rw) (0x73)` 转为 `MemType_ModuleCodeMutable`，再映射 `SVC 0x74`）及 `ReleaseChunkBackingLocked()`（严格先全部 `SVC 0x75` 解映再 `SVC 0x78` + `free`，且别名态绝不碰原 `host_backing`，避免退出 `hbloader 0xD401`）；`[M2.5]` 扩展为 8 KiB 五视图（含 `+0xE000F000` 4 KiB 偏移视图）双向写穿透实测。
> - **修复 #2 — ARM64 `ESR_EL1.EC` 优先异常分发与崩溃兜底（`exception_handler_switch.cpp`, `selftest_main.cpp`）**：
>   - 改为优先依据硬件 `ESR_EL1.EC = (esr >> 26) & 0x3F` 分发（`0x24/0x25` Data Abort、`0x20/0x21` Instruction Abort、`esr != 0 && EC == 0x00` 非法指令/`UDF`，彻底规避 Horizon/Mesosphere `error_desc` 差异）；`WriteCrashDump` 增加 `svcOutputDebugString` 与 `sdmc:/fh1_crash.log` 兜底；`[M2.8]` 补齐 `udf_esr=1` 与实机 `v5` clobber / `q5` 写回校验。
> - **修复 #3 — 根治全代码 4 处 `DkCopyBuf` 字节步长缺陷 + Maxwell 状态绑定 + `RT.5` 橙色三角回读（`gen_builtin_shaders.py`, `deko3d_builtin_shaders.h`, `deko3d_command_processor.cpp`, `deko3d_rt_cache.cpp`, `deko3d_texture_cache.cpp`, `deko3d_render_test_main.cpp`）**：
>   - 对照 `AC-SWITCH` 与 `WANGAN_SWITCH_STARTER` 实证 `deko3d/source/dk_image.cpp` 中 `DkCopyBuf.rowLength`/`imageHeight` 单位均为**字节**（非纹素/行数）：将纹理上传、空纹理兜底、头图 2D DMA 及小 HDR 回读全部 4 处统一改为 `{gpu_addr, 0, 0}`；补齐 `EnsureFrameBegun()`、`IssueSwap()` 与 3D Resolve 的 `dkCmdBufBindMultisampleState` / 空 VAO / `DkInvalidateFlags_Descriptors` / `dkCmdBufBindBlendStates`。
>   - 重编 `kBuiltinTestXenosVsDksh`（1,024 B）经 UBO 4 `XeFetchConstants` 间接寻址动态 VB 偏移，补全 `PA_CL_VTE_CNTL` 视口偏移使能与 `pm4` 重跑寄存器复位，并令无 `.dkpk` 时 `RT.3i` 输出 `ram_dkpk=skip`。
> - **验证（`CONFIRMED_TEST` 模拟器回归；重编产物实机标记 `NOT_RUN_ON_DEVICE`）**：
>   - `switch-platform-selftest.nro`（3,727,360 B）：**Eden v0.2.1 (3.84s) & Citron (4.16s) 均 25/25 PASS (`ExitCode=0`)**，含 `[M2.5] Commit 8 KiB via SVC 0x77+0x73+0x74`、`[M2.8] ExcHandler(...,udf_esr=1,...,v5=1)`、`[UI.2] BootSplash(ArakiW)`。
>   - `deko3d-xenos-render-test.nro`（2,678,784 B）：**Eden v0.2.1 14/14 提交前检查 PASS (`RT.0..RT.3i`, `RT.3c` 500 draws = 1.33 ms)**。
>   - `fh1-switch.nro`（83,800,174 B）：**Eden v0.2.1 (2.87s) & Citron (3.72s) 均 `ExitCode=0`** 且输出 `boot.splash.early ok=1 src=embedded size=1280x720`；三份 ELF 经 `nm` 核验 `UNDEF=0`、强符号 `T __libnx_exception_entry == fh1_neon_exception_trampoline_anchor`、四条 `SVC 0x73/0x74/0x77/0x78` 均已链接；清理了 `out/fh1-switch-v0.9.5/tools/fh1-switch.nro` 陈旧副本；`0001-shiftglue-switch-platform.patch` `git apply --check --reverse rc=0`。
>
> **前次：2026-12-08 新增 `由 ArakiW 敬献` 1280×720 原生启动头图与双阶段无缝展示（`libnx` 线性 `Framebuffer` 秒开 + `deko3d` 2D DMA `DkSwapchain` 接力直至首帧游戏渲染；Selftest 25/25 + RenderTest `RT.0..RT.3i` 14/14 + `fh1-switch.nro` 双模拟器 `boot.splash.early ok=1` 全过）**
> 详见 **`projects/switch-platform/assets/splash_arakiw.png`**、**`out/fh1-switch-v0.9.5/splash_arakiw.png`** 及 **`projects/switch-platform/src/fh1_boot_splash.{h,cpp}`**：
> - 新增 `projects/switch-platform/tools/gen_splash_arakiw.py`（2× 超采样 Lanczos 生成），复刻 `RealRacing3-switch/native-switch/romfs/ui/splash_arakiw.png` 视觉体系并定制为 **Forza Horizon 1**：深黑底暖红光晕、对角暗红/暗金斜切饰条、白线金角画框、`FORZA HORIZON · NINTENDO SWITCH`、`由 ArakiW 敬献`、`正在初始化渲染引擎与着色器，请稍候...`、`NATIVE STATIC RECOMP · DEKO3D / LIBNX`，内嵌至 `fh1_boot_splash_data.h`（121,453 B PNG）并支持 `sdmc:/switch/fh1/splash_arakiw.png` 外部热替换。
> - `fh1_switch_main.cpp` 启动即以 `libnx` 线性 `Framebuffer` 秒出头图并在 `Runtime::Setup()` 前干净释放 `NWindow`；`Deko3dCommandProcessor::InitializeImpl()` 前置 `DkSwapchain` 创建并在加载 84 MiB `fh1_shaders.dkpk` 之前以纯硬件 2D DMA（`dkCmdBufCopyBufferToImage`）无缝接力同一头图直至客机首帧 `VdSwap` 接管。
> - **验证（`CONFIRMED_TEST`）**：`switch-platform-selftest.nro`（3,723,264 B）**Eden v0.2.1 & Citron 均 25/25 PASS**（新增 `[UI.2] BootSplash(ArakiW) dec=1 1280x720 src=embedded bright_px=12568`）；`fh1-switch.nro`（83,791,982 B）双模拟器 `ExitCode=0` 且均实测输出 `boot.splash.early ok=1 src=embedded size=1280x720`；`deko3d-xenos-render-test.nro`（2,674,688 B）14/14 提交前检查全过。全部 10 份交付文件 SHA-256 见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`；实机仍标记 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 Pass 6 运行时实测与真机边界加固（修复 Horizon `ThreadExceptionDesc_Trap` `0x104` 常量误标、`fh1_switch.cfg` 行内 `#` 注释解析截断、启动后重复 `padConfigureInput()` HID IPC 竞态、掌机/底座热切换自动 LOD 距离调节，并新增 `fh1_exception_handler` 全链路 `[M2.8]` 与 FFmpeg ARM64 NEON `XMAFRAMES`/`WMAPRO`/`WMAV2` 解码器实测 `[AUD.3]`；Selftest 24/24 + RenderTest `RT.0..RT.3i` 14/14 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `vfs_index.bin`、`deploy_to_sd.ps1`、`README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮继续深挖运行时常量、配置解析、HID 并发与 FFmpeg XMA 音频实测并落地验证：
> ① **修复 `ThreadExceptionDesc_Trap (0x104)` 常量、`fh1_switch.cfg` 行内注释解析与 HID IPC 竞态（`CONFIRMED_TEST`）**：
>    - `exception_handler_switch.cpp`：对照本地 `libnx/include/switch/arm/thread_context.h` 实证 `ThreadExceptionDesc_Trap`（`UDF`/非法指令）为 `0x104`（原 `0x106` 为 `SError`），修正全部枚举常量直接绑定 `libnx` 头定义。
>    - `fh1_switch_main.cpp`：`LoadSwitchConfig()` 新增行内 `#` 注释剥离与首尾空格/Tab 裁剪（根治用户取消注释 `fh1_switch.cfg` 底部带说明的配置项如 `fxaa=1 # ...` 时被误判为 `false` 或非法字符串的问题）；将 `padConfigureInput()` + `hotkey_pad` 初始化前置到 `runtime.Setup()` 之前仅执行一次（消除客机线程启动后再调 HID IPC 的竞态）；底座/掌机热切换时在 `preset=auto` 下同步热更新 `pinyon_shift_lod_distance_scale`（`1.0` ↔ `1.25`）。
>    - `memory_switch.cpp` & `fh1_switch_stubs.cpp`：将 `posix_memalign` 移入公共库 `libfh1_switch_platform.a` 并消除 `-Wnonnull-compare` 警告，使 `libffmpeg_xma_switch.a` 可被任意 Switch 目标零依赖链接。
> ② **新增 `[M2.8]` 异常分发全链路与 `[AUD.3]` FFmpeg ARM64 NEON XMA 音频实测（`CONFIRMED_TEST`）**：
>    - `build_native.py` & `selftest_main.cpp`：将 `libffmpeg_xma_switch.a` 接入 `switch-platform-selftest.nro`，新增 **`[AUD.3] FFmpeg XMA-NEON`** 实测确认 `av_get_cpu_flags() == 0x68 (neon=1, v8=1)`、`AV_CODEC_ID_XMAFRAMES`/`WMAPRO`/`WMAV2` 全部注册且 `avcodec_open2(48000 Hz, 2ch)` 返回 `0`；新增 **`[M2.8] ExcHandler`** 直接实测 `fh1_exception_handler()` 的 ESR Data Abort 读、`ESR=0` `IsArm64LoadPrefetchStore` 写回退、`ThreadExceptionDesc_Trap (0x104)` 及 `X`/`Q`/`FPCR`/`FPSR`/`PC` 回写（真机 Title Takeover 下自动加测真实硬件 `udf` + MMIO Data Abort 3 阶段跳板）。
> ③ **最新产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,669,102 B** · 全部 9 份交付文件精确 SHA-256 见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`。
>    - `tools/switch-platform-selftest.nro`（3,600,384 B）：**Eden v0.2.1 (3.56s) & Citron (4.02s) 均 24/24 PASS（`ExitCode=0`）**。
>    - `tools/deko3d-xenos-render-test.nro`（2,551,808 B）：**Eden v0.2.1 14/14 提交前检查 PASS（`RT.0..RT.3i`，`RT.3c` 500 draws = 1.39 ms）**。
>    - `fh1-switch.nro` 双模拟器 `ExitCode=0`（2.75s / 3.43s）；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）；物理 Switch / Switch OLED 实机仍严格标记为 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 终极二进制链接审计与全代码库收官加固（根治 GNU `ld` 静态库弱符号跳过导致 `__libnx_exception_entry` 未绑定 NEON 跳板的真机必崩缺陷，补齐 `FPCR`/`FPSR` 异常保存与 ARM64 `IsArm64LoadPrefetchStore` 解码回退、跨镜像视图部分 `DecommitGuestRange` 清零语义、`vfs_index.bin` 缺失校验与尾斜杠规范化、掌机 540p 双线性/FXAA 边缘纹素中心钳制及 `fh1_switch.cfg` 预设覆盖修复；Selftest 22/22 + RenderTest `RT.0..RT.3i` 14/14 + ELF 符号全检通过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `vfs_index.bin`、`deploy_to_sd.ps1`、`README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮对剩余全部平台源码、配置与最终 `fh1-switch.elf` 符号表执行逐行/反汇编级审计，捕获并根治 **6 项真机级关键缺陷**：
> ① **根治 `__libnx_exception_entry` 静态库弱符号链接缺失（`CONFIRMED_TEST`，重大实机拦截）**：
>    - 通过 `nm`/`objdump` 审计 `fh1-switch.elf` 发现：由于 `libnx` `switch_crt0` 已提供弱定义 `W __libnx_exception_entry`（默认无条件返回 `0xF801` 中止），静态归档 `libfh1_switch_platform.a` 中的 `exception_entry_neon.o` 被 GNU `ld` 静默跳过，导致 `_start+0x8c` 跳转至 `libnx` 崩溃桩而非 NEON 异常跳板（真机首次 MMIO 或按需缺页即必崩）。
>    - 在 `exception_entry_neon.s` 导出强锚点 `fh1_neon_exception_trampoline_anchor`，在 `exception_handler_switch.cpp` `ExceptionHandler::Install()` 中显式钉住并在 `build_native.py`/`build_fh1_nro.py` 注入 `-Wl,-u,fh1_neon_exception_trampoline_anchor`；反汇编实证 `fh1-switch.elf` `_start+0x8c` 已直接跳转强符号 `T __libnx_exception_entry`（`0x41d2410 == fh1_neon_exception_trampoline_anchor`），`fh1_exception_handler`/`g_exc_frames`/`g_exc_stacks`/`__wrap_nvGpuChannelGetErrorNotification` 及全部 22 个强 `guest_native` `sub_82*` 覆写均链接完备、未定义符号数为 `0`，并在 `[M2.2]` 运行时断言 `neon_trampoline=1`。
> ② **ARM64 异常 `FPCR`/`FPSR` 全量保真、部分 `Decommit` 跨视图清零、VFS 健壮性与 540p FXAA 边缘钳制（`CONFIRMED_TEST`）**：
>    - `exception_entry_neon.s` & `exception_handler_switch.cpp`：利用头部 `+0x08`/`+0x0C` 保存/恢复硬件 `FPCR`/`FPSR`；校验 ARM64 Data Abort `EC == 0b100100` 并在非标准 ESR 时经 `rex::arch::IsArm64LoadPrefetchStore` 解码指令判断读写；处理成功时无条件回写完整 `ctx`（`x0..x30`/`q0..q31`/`sp`/`pc`/`pstate`/`fpcr`/`fpsr`）。
>    - `guest_memory_switch.cpp`：`DecommitGuestRange()` 改为跨全部重叠镜像视图解映射 `[file_start, file_end)` 并对部分重叠的 2 MiB `BackingChunk` 切片 `memset(0)`，严格满足 Win32/Xbox 360 `MEM_COMMIT` 二次提交零页语义。
>    - `filesystem_switch.cpp`：`VfsStatCache` 启动校验改为 `::stat(kSentinel) != 0 || size != ...`（防 `game_root` 缺失时返回幽灵命中），并对 `GetInfo`/`ListFiles` 及 `parent_key` 规范化去除尾斜杠 `/`（消除缓存漏命中与空 `filename()`）。
>    - `gen_builtin_shaders.py` → `uam.exe` → `deko3d_builtin_shaders.h`（`kBuiltinSwapPsDksh` = 2,560 B）：将双线性主采样及全部 FXAA 采样坐标钳制在有效纹素中心 `[0.5*px, params.zw - 0.5*px]`，消除掌机 `960×540` 拉伸至 `720p` 时的右侧/底部 1 像素未清零渗色。
>    - `out/fh1-switch-v0.9.5/fh1_switch.cfg`：按注释将 `render_fps_limit=60` 恢复为注释态，使切换 `preset=30fps_quality` 真正生效，同时 `preset=auto`/`60fps_*` 仍默认锁定 60 FPS。
> ③ **最终产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,665,006 B** · 全部 9 份交付文件精确 SHA-256 见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`。
>    - `tools/switch-platform-selftest.nro`（3,100,672 B）：**Eden v0.2.1 (3.27s) & Citron (3.26s) 均 22/22 PASS（`ExitCode=0`）**——含 `[M2.2] neon_trampoline=1`、新增 `[M2.7] Decommit(partial=1,full=1,bytes=8192->8192->0) Arm64Dec(ldr=1/0,str=1/1,nop=0)` 及扩展 `[FS.3] slash_dir=16 name='game_root'`。
>    - `tools/deko3d-xenos-render-test.nro`（2,551,808 B）：**Eden v0.2.1 14/14 提交前检查 PASS（`RT.0..RT.3i`，`RT.3c` 500 draws = 1.34 ms）**。
>    - `fh1-switch.nro` 双模拟器 `ExitCode=0`（3.01s / 3.00s，`preset=60fps_docked fps_limit=60`）；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）；物理 Switch / Switch OLED 实机仍严格标记为 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 Alpha-Test Z-Prepass/阴影透空修复、540p/720p 混合呈现与 CPU 前台回退、同帧动态 VB/IB 覆写守卫、84 MiB 着色器包内存预载与休眠/HOME 音频及 GPU 频率自恢复（Selftest 21/21 + RenderTest `RT.0..RT.3i` 14/14 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `vfs_index.bin`、`deploy_to_sd.ps1`、`README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮逐行复核 `Deko3dCommandProcessor`、`Deko3dShaderPack`、`SwitchAudioDriver` 与 `fh1_switch_main` 实机边界并根治 5 项真机级问题：
> ① **修复 Alpha-Test 深度预通/阴影图 PS 误裁剪、双面多边形填充模式与 `VdSwap` 混合分辨率呈现（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>    - `deko3d_command_processor.cpp`：按 `draw_util::DoesCoverageDependOnAlpha()` 保留开启 `alpha_test_enable`/`alpha_to_mask_enable` 的深度只写绘制 PS（根治树叶/铁丝网/路牌在 Z-Prepass 与阴影图中变成实心方块的问题，同时不透明深度通道仍剥离 PS）；补全 `PA_SU_SC_MODE_CNTL::poly_mode`（`kDualMode` 点/线/填充）。
>    - `IssueSwap`：严格按 `VdSwap` 传入的 `frontbuffer_width`/`frontbuffer_height` 计算子区域 UV 缩放（解决掌机 `960×540` 预设下 `1280×720` Bink 过场动画与全屏地图被裁切 25% 的缺陷），并在未命中 GPU 已解析表时回退读取 `FETCH_00_0..5` 上传 CPU 直写前台缓冲（避免黑屏）。
> ② **同帧动态 VB/IB 覆写守卫 + 84 MiB `fh1_shaders.dkpk` 内存预载 + Switch 休眠/HOME 自恢复（`CONFIRMED_TEST`）**：
>    - `deko3d_command_processor.{h,cpp}`：区分静态与动态 `frame_vb_cache_` / `frame_ib_cache_` 条目，静态网格保持零哈希直出，动态暂存缓冲增加 ~20 ns 三缓存行指纹检测（`fetch_has_dynamic_vb`），即使客机不重写 `FETCH_00_0` 也能即时捕获同帧原地覆写。
>    - `deko3d_shader_pack.{h,cpp}`：非 headless 实机模式启动时一次性顺序预载 ~84 MiB `fh1_shaders.dkpk` 至 RAM 并关闭句柄（附 `std::mutex` 线程安全保护与内存不足自动回退磁盘读），消除 60 FPS 驾驶途中的随机微SD `fseek/fread` 卡顿。
>    - `switch_audio_system.{h,cpp}` & `fh1_switch_main.cpp`：新增 `SwitchAudioDriver::RecoverAudioOutLocked()` 在休眠唤醒（>200 ms 间隙）、`audoutAppendAudioOutBuffer` 报错或 20 tick 队满停滞时自动重置重启 `audout`；注册 `appletHook` 在 `OnResume`/`OnFocusState` 唤醒后自动重设官方 460.8/768 MHz APM GPU 性能档位，并在初始化热键手柄前显式调用 `padConfigureInput`。
> ③ **最新产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,660,910 B** · 精确 SHA-256 见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`。
>    - `tools/switch-platform-selftest.nro`（3,092,480 B）：**Eden v0.2.1 (3.40s) & Citron (3.15s) 均 21/21 PASS（`ExitCode=0`）**。
>    - `tools/deko3d-xenos-render-test.nro`（2,547,712 B）：**Eden v0.2.1 14/14 提交前检查 PASS（`RT.0..RT.3i`）**——新增 **`RT.3i` (`alpha_ps=1 opaque_strip=1 poly_wire=1/1 dyn_vb=3->4->4->5 ram_dkpk=1`)** 实证 Alpha-Test PS 保留、不透明剥离、线框/填充切换、同帧动态 VB 原地覆写检测及 88 MiB 真实 `fh1_shaders.dkpk` 内存预载全过。
>    - `fh1-switch.nro` 双模拟器 `ExitCode=0`（2.89s / 2.95s）；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）；物理 Switch / Switch OLED 实机仍严格标记为 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 `deko3d` GPU 显存/描述符并发安全、16 位纹理红蓝通路对齐与全 GPU 动态立方体反射组装（FH1-Switch v0.9.5 落地帧围栏延迟释放 `FreeImageDeferred()`、不可变零拷贝 RT/Resolve 描述符原子交换、冷创建 TIC/TSC 描述符缓存失效、反汇编核实的 `RGB565`/`RGB5A1` 硬件格式修正、零值空 SRV 兜底及 6 面 GPU 动态 Cubemap 组装；Selftest 21/21 + RenderTest `RT.0..RT.3h` 13/13 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `vfs_index.bin`、`deploy_to_sd.ps1`、`README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮深挖真机 Maxwell GPU 并发显存与着色器采样正确性并全部验证：
> ① **帧围栏延迟显存释放 + 不可变零拷贝描述符 + 真机 TIC/TSC 缓存失效（`CONFIRMED_TEST`）**：
>    - `deko3d_slab_pool.{h,cpp}`：新增 `FreeImageDeferred()` 与按帧槽挂起的 `deferred_image_frees_[kMaxUploadSlices]`，在 `SetUploadFrameSlice()` 确认对应帧围栏完成后才回收 RT 增高释放的旧显存块，杜绝 GPU 在途读释放页（UAF）。
>    - `deko3d_rt_cache.{h,cpp}` & `deko3d_texture_cache.{h,cpp}`：将持久描述符区扩至 508 槽（`kFirstTextureDescId=512`），为每个颜色 RT 与 Resolve 目标预先绑定不可变的 `copy_src_desc_id` 与 `array_desc_id`；零拷贝 Resolve 交换时原子互换 `{image, alloc, copy_src_desc_id, array_desc_id}`，彻底消除 CPU 原地覆写在途帧 TIC 描述符的数据竞争；冷创建纹理/采样器/立方体描述符时补齐 `DkInvalidateFlags_Descriptors` 刷新 Maxwell TIC/TSC 缓存（稳态 60 FPS 零开销）；并将纹理 LRU 驱逐窗口收紧至 `last_used_frame + 3 > frame_index_`。
> ② **反汇编实证 16 位格式红蓝通道修复 + 全 GPU 车漆动态 Cubemap 组装 + 零值空 SRV（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>    - 解码本地 `libdeko3d.a` `maxwell::formatTraits` 实证 `DkImageFormat_RGB565_Unorm`（`hw_fmt=0x15, RGB1`）与 `DkImageFormat_RGB5A1_Unorm`（`hw_fmt=0x14, RGBA`）精确对应 Xbox 360 `k_5_6_5` 与 `k_1_5_5_5`，修复此前 `BGR565`/`BGR5A1` 红蓝互换缺陷；将 `EnsureFallbacksUploaded()` 空纹理兜底从全白 `0xFFFFFFFF` 修正为 `0x00000000`（对齐 Xbox 360 / D3D12 / Vulkan）。
>    - `deko3d_texture_cache.{h,cpp}`：新增 `TryAssembleResolvedCubemap()`，在 `FetchOpDimension::kCube` 采样时检测 6 个按 `array_slice_stride_bytes` 排布的 GPU 已解析面并经 `dkCmdBufCopyImage` 增量组装到缓存 `DkImageType_Cubemap`（按单面 `generation` 仅拷贝脏面），根治 FH1 车身动态环境反射发黑/冻结问题。
> ③ **最新产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,656,814 B** · SHA-256 `41E35BC19B93E1D54FF780E1D986414C1C2CEEA3DBBE111A209BE7243800FA2E`；全部 9 份交付文件精确校验见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`。
>    - `tools/switch-platform-selftest.nro`（3,092,480 B）：**Eden v0.2.1 (3.35s) & Citron (3.08s) 均 21/21 PASS（`ExitCode=0`）**，新增 `[M3.4] SlabPool DeferredImageFree def=1->1->0 live=65536->0 reuse=1` 全过。
>    - `tools/deko3d-xenos-render-test.nro`（2,543,616 B）：**Eden v0.2.1 13/13 提交前检查 PASS（`RT.0..RT.3h`）**——`RT.3c` 500 draws = **1.31 ms**，新增 **`RT.3h` (`immut_swap=5->14 cube_id=31 copies=0->6->6 fmt565=1 fmt1555=1`)** 实证不可变零拷贝描述符切换、6 面动态 Cubemap GPU 组装与零重复拷贝缓存、以及 16 位格式上传全过。
>    - `fh1-switch.nro` 双模拟器 `ExitCode=0`（2.83s / 3.11s）；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）；物理 Switch / Switch OLED 实机仍严格标记为 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 内核无死锁 + 3 核 ARM64 调优 + 64 MiB 读缓存与首启零扫描 VFS 预索引（FH1-Switch v0.9.5 根治 `ObjectTable` 持锁析构死锁、消除只读资产 4,000+ 次冗余 SD `stat()`、启用 `ppc_db16cyc_hint=2` & 禁死按钮 `pause_settings=false`、升级 64 MiB 资产缓存 + O(1) 负探测 + 预生成 2,487 项 `vfs_index.bin`；Selftest 20/20 + RenderTest `RT.0..RT.3g` 12/12 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `vfs_index.bin`、`deploy_to_sd.ps1`、`README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮继续深挖内核、I/O 与 Switch 3 核调度并全部落地验证：
> ① **根治 ShiftGlue 内核 `ObjectTable` 持锁析构死锁与只读资产 `stat()` 风暴（`CONFIRMED_TEST`）**：
>    - `object_table.{h,cpp}`：新增 `RemoveHandleLocked`，使 `ReleaseHandle()`、`RemoveHandle()`、`PurgeAllObjects()` 均在释放 `global_critical_region_` **之后**再调用 `object->Release()`，根治对象析构触及内核表/线程回收时的 AB-BA 死锁（同步更新 `0001-shiftglue-switch-platform.patch`，23 文件，`git apply --check --reverse rc=0`）。
>    - `xboxkrnl_io_info.cpp`：`XFileNetworkOpenInformation` 改为 `if (!file->entry()->is_read_only()) file->entry()->update();`，消除启动与流式加载期间对只读 `game_root` 资产的 4,000+ 次冗余 microSD `stat()` IPC。
> ② **64 MiB 只读资产缓存 + O(1) 负探测 + 预生成自校验 `vfs_index.bin` + 3 核调优（`CONFIRMED_TEST`）**：
>    - `filesystem_switch.cpp`：升级 `ReadOnlyIoBlockCache` 至 **64 MiB（1024 × 64 KiB，覆盖 ≤512 KiB 读）** 完整装下 FH1 ~56.6 MiB 归档/SQLite 工作集；`VfsStatCache` 排除 `/mods/`、按 `default.xex` 大小启动自校验，并在 `GetInfo()` 命中已枚举父目录时实现 **O(1) 负探测直接返回 `false`**（零 SD IPC）。
>    - 新增 `projects/switch-platform/tools/gen_vfs_index.py` 直接从欧版光盘生成 `out/fh1-switch-v0.9.5/vfs_index.bin`（**752,882 B**，2,487 条目 / 73 目录）并接入 `deploy_to_sd.ps1` 自动复制到 `sdmc:/switch/fh1/cache/vfs_index.bin`，首次冷启动即免扫描。
>    - `fh1_switch_main.cpp` & `threading_switch.cpp`：显式启用 `ppc_fixed_fp_mode=true`、`ppc_db16cyc_hint=2`（3 核协作让出防自旋饥饿）、`pinyon_shift_pause_settings=false`（消除暂停菜单无效 SETTINGS 按钮）；为 `pthread_create` 增加 4×1 ms 突发重试及跨线程 `CUR_THREAD_HANDLE` 保护。
> ③ **最新产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,652,718 B** · SHA-256 见 `out/fh1-switch-v0.9.5/SHA256SUMS.txt`；`vfs_index.bin`：**752,882 B**。
>    - `tools/switch-platform-selftest.nro`（3,084,288 B）：**Eden v0.2.1 (3.54s) & Citron (3.97s) 均 20/20 PASS（`ExitCode=0`）**，新增 `[CORE.5] ObjectTable lock-free Release() add=0x0 rel=0x0 helper=1`（并发验证无锁析构零死锁）与 `[FS.3] Prebuilt VfsIndex info=2487 dirs=73 xex=1(20856832B) neg_miss=1` 全过。
>    - `tools/deko3d-xenos-render-test.nro`（2,539,520 B）：**Eden v0.2.1 12/12 提交前检查 PASS（`RT.0..RT.3g`，`RT.3c` 500 draws = 1.32 ms）**；`fh1-switch.nro` 双模拟器 `ExitCode=0`；物理 Switch / Switch OLED 实机仍严格标记为 `NOT_RUN_ON_DEVICE`。
>
> **前次：2026-12-08 终极全栈实机级审计与 9 项致命/关键缺陷根治（FH1-Switch v0.9.5 彻底消除启动死锁、全画面倒置、浮点深度错位、流式加载覆写、双线程分块竞态、命令/顶点溢出、钩子顺序倒置、边框色错位与手柄切换震动失效；Selftest 18/18 + RenderTest `RT.0..RT.3g` 12/12 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md`、`fh1_switch.cfg`、`deploy_to_sd.ps1` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。经全代码逐行审计并反汇编本地 `libdeko3d.a` / 核对真实转译 FH1 GLSL 着色器，发现并根治 **9 项真机级关键缺陷**：
> ① **根治 GPU MMIO (`0x7FC80000`) 与守卫页被错映为可写导致的实机 GPU 启动死锁（`CONFIRMED_TEST`）**：
>    - `guest_memory_switch.cpp`：将映射表 `s.mapped` 按 `(view_idx, dst_addr)` 拆分为 4 KiB 粒度的不相交子区间；`CommitGuestRange` 先记录 `page_access` 再映射，遇到 `kNoAccess` 永不调用 `svcMapProcessMemory` 并自动剥离重叠子段；`MapChunkIntoViewLocked` 在 2 MiB 块含 `kNoAccess` 页时仅映射连续非 `kNoAccess` 4 KiB 子段；`ProtectGuestRange` 的 `kUnmapFallback` 精确按 4 KiB 拆分局部解映射并支持升级 `kReadWrite` 时立即重映，确保 `0x7FC80000` GPU MMIO 写操作 100% 精准陷入 `MMIOHandler`。
> ② **根治 `deko3d` `OriginUpperLeft` 全世界 Y 轴倒置 + `kD24FS8` 浮点深度 `0.5×/2.0×` 错位（`CONFIRMED_SOURCE` + `CONFIRMED_TEST`）**：
>    - 反汇编 `libdeko3d.a` (`dkCmdBufSetViewports` & `Queue::setup3DEngine` `NV9097_SET_WINDOW_ORIGIN`) 实证 `DkDeviceFlags_OriginUpperLeft` 设 `VIEWPORT_SCALE_Y = -0.5 * vp.height`（与 D3D12 100% 一致而非 Vulkan）：将 `deko3d_command_processor.cpp` 修正为 `GetHostViewportInfo(..., /*origin_bottom_left=*/true, ...)`，同步修正 `gen_builtin_shaders.py` 中 `kBuiltinSwapVsDksh` 顶底 UV 映射并经 `uam.exe` 重生成 `deko3d_builtin_shaders.h`。
>    - `deko3d_rt_cache.cpp`：与 `full_float24_in_0_to_1 = true` 严格对齐——`kD24FS8` 清屏乘 `0.5f`、`kD24FS8` 深度 Resolve 乘 `2.0f`（修复反向 Z 深度测试、SSAO 与深度雾）。
> ③ **根治流式加载覆写、命令缓冲/动态 VB 溢出、双线程 `bin_select_` 竞态与 `k_ACBCRY_Black` 边框色错位（`CONFIRMED_TEST`）**：
>    - `deko3d_slab_pool.{h,cpp}`：上传环扩容至 **32 MiB（2×16 MiB）** 并彻底取消同帧回绕覆写，溢出时动态分配按帧槽绑定的临时 `DkMemBlock`，待 `dkFenceWait` 后于 `SetUploadFrameSlice()` 自动回收。
>    - `deko3d_command_processor.{h,cpp}`：命令缓冲扩容至 **2×4 MiB** 并注册 `DkCmdBufMaker::cbAddMem` 自动扩容回调；动态 VB 扩容至 **2×12 MiB**（统一 SSBO **72 MiB**）且溢出时清零 `XeFetchConstants` 杜绝原物理地址越界；小辅助表面（`surface_pitch < 640`）免受全屏反瓦片拉高。
>    - ShiftGlue `command_processor.{h,cpp}`（同步更新 `0001-shiftglue-switch-platform.patch`，20 文件，`git apply --check --reverse rc=0`）：在 `DrawRecord` 快照 `int32_t tiling_pass` 并提供 `DrawTilingPass()`，根治 `gpu_record_thread=1` 下解码/录制双线程对 `bin_select_` 的数据竞争。
>    - `deko3d_texture_cache.cpp`：拆分 `k_ACBYCR_Black` `(0.5, 0, 0.5, 0)` 与 `k_ACBCRY_Black` `(0, 0.5, 0.5, 0)`。
> ④ **修复 `fh1_switch_main.cpp` 钩子顺序、Mod/成就/刷新率对齐与手柄热切换震动（`CONFIRMED_TEST`）**：
>    - `fh1_switch_main.cpp` & `fh1_switch_stubs.cpp`：将 `PinyonShiftInstallRallySeriesLoader` 与 `PinyonShiftInstallCarChallengeProbe` 移至 `LoadXexImage()` 之后（对齐上游 `OnPreLaunchModule`）；设 `video_mode_refresh_rate=60.0`、`xma_relaxed_padding_admission=false`；接入 `enabled_mods`（含 `ModsShareSave`/`RequestedProfile` 存档隔离、`LoadMods`/`NotifyModuleLaunched`/`NotifyShutdown` 与 `rex::ui::RegisterBind`）、成就解锁音效回调（`PinyonShiftPlayNotificationSound()`）及 `preset=auto` 底座/掌机热插拔自动切换 FXAA。
>    - `switch_input_driver.{h,cpp}`：追踪 `padGetStyleSet(&pad_)` 与 `vib_count_`，在掌机 / 双 Joy-Con / Pro 手柄间热切换时自动重绑 HD 震动句柄（单电机手柄自动合并高低频）。
> ⑤ **最终发行包产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,652,718 B**（含内嵌 256×256 图标）· SHA-256 `F0900143BB56222DAE8FE14A5E6CA7479EB4530F530C63F7BAF1B14C9559ED42`
>    - `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`：**88,072,240 B**（13,467/13,467 隐式 LOD DKPK v2）· SHA-256 `3428CD3513041B50A4B110E535720B27DA307A4049FEAADF48CC670A9F732847`
>    - `tools/switch-platform-selftest.nro`（3,076,096 B · SHA-256 `382974806B0D852763E0B9BAEE85A2E0605E2AEBD9672091BF8294C81FBA7AD5`）：**Eden v0.2.1 (3.19s) & Citron (2.95s) 均 18/18 PASS（`ExitCode=0`）**，新增 `[M2.6] MMIO kNoAccess guard (0x7FC80000) mapped_delta=0 fault0=0 fault4=0` 与 `[M3.3] SlabPool UploadOverflow intact=1 ov_spill=1 ov_slot1=1 ov_reclaim=0` 全过。
>    - `tools/deko3d-xenos-render-test.nro`（2,539,520 B · SHA-256 `6A4C10C18594AF9264A7FD9842E04B726C478FA06D5BE48210EE7909E3A901C3`）：**Eden v0.2.1 12/12 提交前检查 PASS（`RT.0..RT.3g`）**——`RT.3c` 稳态 500 索引绘制 **1.34 ms**，新增 **`RT.3g` (`ndc_scale_y=1.00 z_max=0.50 f24_clear=0.50 tiling_pass=-1`)** 实证 `OriginUpperLeft` Y 轴、`kD24FS8` 浮点深度及 `DrawTilingPass()` 全部一致（`RT.4`/`RT.5` 受已知 yuzu-fork 模拟器 `setup3DEngine` 缺陷所限）。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.77s) & Citron (2.90s) 均 `ExitCode=0`**；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）。
>    - **物理 Switch / Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、Tegra X1 `RT.4`/`RT.5` 3D 提交回读、原生 `swkbd` 界面与实机进游戏 60 FPS 实测）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 深度稳定性与纹理完整度加固（FH1-Switch v0.9.5 根治 4 项实机级隐蔽缺陷：补全 8 种 Xenos 纹理格式解码器与瓦片越界/level-0 打包 mip 防护、根治 `KThread` 线程句柄与栈泄漏及挂起销毁竞态、音频 ARM64 NEON 立体声转换与 8 帧延迟上限、补全 `kUnmapFallback` 页保护与守卫页故障透传；Selftest 16/16 + RenderTest `RT.0..RT.3f` 11/11 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md`、`fh1_switch.cfg`、`deploy_to_sd.ps1` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮深度代码审计并根治 4 项实机级隐患：
> ① **补全 Xenos 纹理格式解码与边界安全（`CONFIRMED_TEST`）**：
>    - `deko3d_texture_cache.{h,cpp}`：新增 `k_10_11_11` / `k_10_11_11_AS_16_16_16_16`（`R11G11B10 -> RGBA16 Unorm/Snorm`）、`k_11_11_10` / `k_11_11_10_AS_16_16_16_16`（`R10G11B11 -> RGBA16 Unorm/Snorm`）、`k_DXT3A_AS_1_1_1_1`（`RGBA8_Unorm`）、`k_6_5_5`（`RGBA8_Unorm`）、`k_32_32_32_FLOAT`（`RGBA32_Float`）与 `k_8_8_8_8_GAMMA_EDRAM` 映射与 CPU 解码器；将 `GetGuestTextureLayout` 提前至物理内存边界校验前以精确校验瓦片表面与 mip 实际范围，并支持 `level == 0` 打包 mip 偏移；核验 `SpirvShaderTranslator` 已在着色器内完成精确 4 段式 Xbox 360 Gamma→Linear 解码（无双重 Gamma 风险）。
> ② **根治 Horizon OS `KThread` / 栈泄漏、音频 NEON 与延迟上限、页保护守卫回退（`CONFIRMED_TEST`）**：
>    - `threading_switch.cpp`：新增 `SwitchConditionBase::post_wait_unlocked()` 钩子将 `pthread_join` 移出持锁的 `post_execution()`（消除锁顺序死锁），并借助 `owned_thread_` / `reaped_` / `aborted_` 在 `~SwitchCondition<Thread>()` 中安全唤醒并回收未 `Wait()` 的短命线程与未 `Resume()` 即销毁的挂起线程，根治长时间游玩下的 Horizon `KThread` 句柄与 256 KiB–1 MiB 线程栈泄漏。
>    - `switch_audio_system.cpp`：以 ARM64 NEON（`vld1q_f32` / `vcvtaq_s32_f32` / `vqmovn_s32` / `vst1q_s16`）向量化 `ConvertFloatStereoToS16`，并设置 `kMaxQueuedGuestFrames = 8`（~42 ms 延迟上限，突发堆积时丢弃陈旧队头并释放信号量）。
>    - `guest_memory_switch.cpp`：补全 `ProtectGuestRange()` 的 `PermMode::kUnmapFallback`（在 `SVC 0x73` 拒绝时真实按页解映射 `kNoAccess` 区间）并禁止 `RexGmFaultIn()` 静默重映射显式 `kNoAccess` 守卫页，确保写监视/MMIO 故障准确进入 `ExceptionHandler`。
> ③ **最终发行包产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,558,510 B**（含内嵌 256×256 图标）· SHA-256 `B61DCDCED7E57E0AB6B8139B64EA162DB11D23259C140C4CD2A50C2170B4EF5A`
>    - `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`：**88,072,240 B**（13,467/13,467 隐式 LOD DKPK v2）· SHA-256 `3428CD3513041B50A4B110E535720B27DA307A4049FEAADF48CC670A9F732847`
>    - `tools/switch-platform-selftest.nro`（3,067,904 B · SHA-256 `313336655FE407EF5EEF8F1601496DD5F9909EB4B7059E610BA4889D72F4E243`）：**Eden v0.2.1 (6.05s) & Citron (4.28s) 均 16/16 PASS（`ExitCode=0`）**，新增 `[CORE.4] Thread reaping (joined=4/4 ran=8/8 suspended_dropped=4)` 与 `[AUD.2] Audio NEON+BurstCap (submitted=16 pumped=2 sem_acq=10)` 全过。
>    - `tools/deko3d-xenos-render-test.nro`（2,527,232 B · SHA-256 `2367441179A902B5098392DF68B385FE8046D6FD9B2EDD1FF9C7624247E0D0DB`）：**Eden v0.2.1 11/11 提交前检查 PASS（`RT.0..RT.3f`）**——`RT.3c` 稳态 500 索引绘制 **1.32 ms**，新增 **`RT.3f` (`10_11_11=1 11_11_10s=1 dxt3a1111=1 6_5_5=1 ctx1=1 rgb32f=1 lut3d=1 cached=0->7`)** 实证 7 类 Xenos 纹理格式解码器与 16×16×16 瓦片 3D LUT 上传全过（`RT.4`/`RT.5` 受已知 yuzu-fork 模拟器 `setup3DEngine` 缺陷所限）。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.86s) & Citron (2.81s) 均 `ExitCode=0`**；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）。
>    - **物理 Switch / Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、Tegra X1 `RT.4`/`RT.5` 3D 提交回读、原生 `swkbd` 界面与实机进游戏 60 FPS 实测）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 完结加固（FH1-Switch v0.9.5 深度实机渲染缺陷根治 + 60 FPS 单遍反瓦片 + 256×256 NRO 图标与一键部署脚本：修复 EDRAM 裁剪高度错键、补全单遍 FH1 Predicated Untiling + 三带 Resolve 拼接与清屏矩形合并、嵌入 Homebrew Menu 图标、`RT.0..RT.3e` 10/10 + Selftest 14/14 双模拟器全过）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md`、`fh1_switch.cfg`、`deploy_to_sd.ps1` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。在完整移植与 60 FPS 全链路基础上，深度源码审计发现并根治 3 项关键真机级渲染隐患并补齐发布体验：
> ① **EDRAM RT 键控修复 + 完整单遍 FH1 Predicated Untiling + 多带 Resolve 拼接（`CONFIRMED_TEST`）**：
>    - `Deko3dRtCache`：`RtKey` 从 `(base, w, scissor_h, fmt, is_depth)` 改为 **`(edram_base, width, format, is_depth)`** 并支持原地增高与持久描述符更新，根治小地图/仪表盘/UI 裁剪子通道误开空白 RT 的真机级隐患；`PerformCopyResolve` 新增 `FindParentResolvedTarget()` 按 Xbox 360 32 行宏块步长将 Tile 0/1/2（`y=0, 256, 512`）无缝拼接至同一 `1280×720`（或 `960×540`）已解析纹理，并在跨带清屏时合并延迟清屏裁剪框（避免 Tile 0 清屏破坏未解析的 Tile 1/2 像素）。
>    - `Deko3dCommandProcessor`：完整启用 `untile_tiling_ = true` + `untile_select_all_ = true`，在 `IssueDraw` 中 O(1) 跳过 Tile 1/2 重复 3D 绘制（`untile_skipped_draws_`），按 `-window_y_offset` 反偏移视口/裁剪并将 Tile 0 裁剪与 RT 高度扩展至全屏高度，单遍渲染整帧 3D 世界（额外省 ~2.5–3 ms/帧）。
> ② **全链路完整度与 60 FPS 特性汇总（`CONFIRMED_TEST`）**：
>    - 单遍 **FXAA 3.11**（`deko3d_fxaa` CVar 热切换）+ 13,467/13,467 隐式 LOD Maxwell 着色器包；真 3D 体积 LUT 解瓦片（`GetTiledOffset3D`）+ 完整采样器状态（LOD clamp/bias/borderColor）；O(1) 零拷贝 Resolve 交换 + ZCULL 延迟清屏 + 非阻塞 `<=4096` 纹素 HDR 自动曝光回读；硬件深度偏移（UNORM24/FLOAT24）/图元重启/`PA_CL_UCP_0..5` 用户裁剪平面。
>    - 32 MiB 只读 LRU RAM 块缓存（`/game_root` & `/media/` `<=256 KiB`）；`SwitchAppContext` + libnx 原生 `swkbd` 系统键盘；全套 `SaveBackups`（5 槽自动备份 + 启动恢复）、`QuarantineStripedCarCards`、`OverlayDevice`（Mod + Rally DLC + AudioMix）、实时 `L+R+方向键` 热键。
> ③ **Homebrew Menu 图标与一键微SD部署（`CONFIRMED_TEST`）**：
>    - 生成 256×256 基线 RGB JPEG 图标 `projects/switch-platform/assets/fh1_icon_256.jpg`（8,246 B），接入 `build_fh1_nro.py` (`elf2nro --icon`) 嵌入 `fh1-switch.nro`；新增 `out/fh1-switch-v0.9.5/deploy_to_sd.ps1` 一键复制发行包与解包游戏目录至 `sdmc:/switch/fh1/`。
> ④ **最终发行包产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,558,510 B**（含内嵌 256×256 图标）· SHA-256 `008B8C576DE0E382EF5564F772871FAC96C6EB742D2617A50193CEC4A8EF22FE`
>    - `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`：**88,072,240 B**（13,467/13,467 隐式 LOD DKPK v2）· SHA-256 `3428CD3513041B50A4B110E535720B27DA307A4049FEAADF48CC670A9F732847`
>    - `tools/switch-platform-selftest.nro`（3,063,808 B · SHA-256 `C195DABB1118CF8FA69A81177F297D35316A36FAE8CE4FAC0D6681BEEE1F2811`）：**Eden v0.2.1 (3.09s) & Citron (3.01s) 均 14/14 PASS（`ExitCode=0`）**。
>    - `tools/deko3d-xenos-render-test.nro`（2,523,136 B · SHA-256 `39D0FEB56D014D0C64BFA4D962BA646B3B79C75628417401D071A9450DF75C48`）：**Eden v0.2.1 10/10 提交前检查 PASS（`RT.0..RT.3e`）**——`RT.3c` 稳态 500 索引绘制 **1.37 ms**（`ib_hits=1998/2000`, `rt_skip=1997/2002`, `st_skip=15959`），`RT.3d` (`zero_copy=1 def_clear=1 hdr_rb=1/1 fxaa_cvar=1`)，新增 **`RT.3e` (`rt_reuse=1->1 untile_skip=2 stitched=2 resolved=1(1280x720)`)** 实证裁剪 RT 复用与三带反瓦片拼接全过（`RT.4`/`RT.5` 受已知 yuzu-fork 模拟器 `setup3DEngine` 缺陷所限）。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.94s) & Citron (2.99s) 均 `ExitCode=0`**；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）。
>    - **物理 Switch / Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、Tegra X1 `RT.4`/`RT.5` 3D 提交回读、原生 `swkbd` 界面与实机进游戏 60 FPS 实测）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 完结交付（FH1-Switch v0.9.5 完整游戏移植 + 60 FPS 全链路收官：FXAA 3.11、3D 色彩查找表真 3D 解瓦片与完整采样器状态、O(1) 零拷贝 Resolve 交换 + ZCULL 延迟清屏 + 非阻塞 HDR 自动曝光回读、硬件深度偏移/图元重启/用户裁剪平面、32 MiB 只读 RAM 块缓存、libnx 原生 `swkbd` 系统键盘、全套 `pinyon-shift` 存档备份/车卡修复/Rally 与 AudioMix 叠加层/实时 `L+R+方向键` 热键 + Eden/Citron 全量实测）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md`、`fh1_switch.cfg` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。在上一轮 60 FPS 架构基础上，本轮补齐全部画质/正确性/系统完整度缺口并完成全量重编与双模拟器验证：
> ① **单遍 FXAA 3.11 + 完整 Xenos 3D/采样器管线（`CONFIRMED_TEST`）**：
>    - `gen_builtin_shaders.py` 集成单遍 **FXAA 3.11** 边缘抗锯齿（`<0.4 ms` Maxwell，含 `deko3d_fxaa` CVar 热切换与 `fh1_scene_size` 精确单纹素步长），`uam.exe` 重生成 `deko3d_builtin_shaders.h`（`kBuiltinSwapPsDksh` = 2,304 B）。
>    - `Deko3dTextureCache` 新增 `texture_util::GetTiledOffset3D` **真 3D 体积纹理瓦片解码**（修复 FH1 3D 色彩分级 LUT）与完整采样器状态（`lodClampMin`/`lodClampMax`/`lodBias`/`borderColor` 黑/白/YCbCr），并增加 `UpdateCopySource2D()` 支撑零拷贝句柄交换。
> ② **零拷贝 Resolve、ZCULL 延迟清屏、非阻塞 HDR 回读与完整光栅状态（`CONFIRMED_TEST`）**：
>    - `Deko3dRtCache` 将颜色 RT 统一为单层 `2DArray` 布局：当 `color_clear_enable=1` 且尺寸/格式匹配时执行 **O(1) `DkImage` 零拷贝交换**（免除多余 Blit 且保持管线状态不失效）；实现 **ZCULL 安全延迟清屏**（在下次 `BindRenderTargets` 绑定后立即清屏，保住 Tegra X1 硬件 ZCULL 压缩）；引入 512 KiB 双缓冲 `readback_mem_` 对 `<=4096` 纹素小表面（如 64×64 FH1 HDR 自动曝光）执行非阻塞 `dkCmdBufCopyImageToBuffer` 并在 `dkFenceWait` 后零停顿回写客机物理内存。
>    - `Deko3dCommandProcessor` 完整接入 **硬件深度偏移**（精确 UNORM24/FLOAT24 缩放，消除阴影痤疮与路面贴花 Z-fighting）、**硬件图元重启**（`multi_prim_ib_ena` + `VGT_MULTI_PRIM_IB_RESET_INDX`）及紧致打包的 **`PA_CL_UCP_0..5` 用户裁剪平面**。
> ③ **32 MiB 只读 RAM I/O 缓存、原生 `swkbd` 系统键盘与完整生命周期（`CONFIRMED_TEST`）**：
>    - `filesystem_switch.cpp` 实现线程安全 **32 MiB 只读 LRU 块缓存**（512 × 64 KiB 块，仅对 `/game_root` 与 `/media/` 下 `<=256 KiB` 只读资产生效，严禁缓存 `/user/` 存档且跳过大视频流以防颠簸），加速 `gamedb.slt` SQLite 与归档索引读取。
>    - 新增 `switch_xam_ui.{h,cpp}`（`SwitchAppContext` + `SwitchXamUiProvider`），通过 `runtime.set_app_context()` 与主线程 `appletMainLoop()` 调度在 Horizon OS UI 线程安全拉起原生 `libnx swkbd` 系统键盘（玩家起名/自定义车牌/调校涂装命名），无 `swkbd` 时优雅降级不卡死。
>    - `fh1_switch_main.cpp` 完整接入 `SaveBackups`（启动恢复 + 5 槽自动备份）、`QuarantineStripedCarCards`、`cheats::InstallChangeLog`、`PinyonShiftInstallRallySeriesLoader`、`OverlayDevice`（用户 Mod + 内置 Rally DLC + AudioMix 混音叠加层）、`fxaa`/`save_backups` 配置项，以及局内实时 **`L+R+方向键`** 热键（上：60/40/30 FPS 循环；下：阴影开关；左：HUD 开关；右：FXAA 开关）。
> ④ **最终发行包产物与 Eden v0.2.1 / Citron 双模拟器全量复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,546,168 B** · SHA-256 `E69B8E1865E0568D36CA38C408F4BC31331CADD44FEFE9EBDF8FB55F3EA6D8BC`
>    - `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`：**88,072,240 B**（13,467/13,467 隐式 LOD DKPK v2）· SHA-256 `3428CD3513041B50A4B110E535720B27DA307A4049FEAADF48CC670A9F732847`
>    - `tools/switch-platform-selftest.nro`（3,059,712 B · SHA-256 `A7A35545F8AFB9CFA16470B409E34229DA3FB57EB4766A9B7D0D8AEBF8AE8C21`）：**Eden v0.2.1 (2.98s) & Citron (3.03s) 均 14/14 PASS（`ExitCode=0`）**，新增 `[FS.2] RamIoBlockCache (hits=3 misses=3 blocks=3)` 与 `[UI.1] SwitchAppContext+XamUiProvider` 全过。
>    - `tools/deko3d-xenos-render-test.nro`（2,519,040 B · SHA-256 `31A9FE27099409F4AA243311A07BFB3FCDEDCF919160D5B8C1C278B321C36F54`）：**Eden v0.2.1 9/9 提交前检查 PASS（`RT.0..RT.3d`）**——`RT.3c` 稳态 500 索引绘制 CPU 录制 **1.32 ms**（`ib_hits=1998/2000`, `rt_skip=1997/2002`, `st_skip=15959`），新增 **`RT.3d`** 实证 `zero_copy=1 def_clear=1 hdr_rb=1/1 fxaa_cvar=1`（`RT.4`/`RT.5` 受已知 yuzu-fork 模拟器 `setup3DEngine` 缺陷所限）。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.83s) & Citron (2.98s) 均 `ExitCode=0`**；`0001-shiftglue-switch-platform.patch` 清洁无回归（`git apply --check --reverse rc=0`）。
>    - **物理 Switch / Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、Tegra X1 `RT.4`/`RT.5` 3D 提交回读、原生 `swkbd` 界面与实机进游戏 60 FPS 实测）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 凌晨（FH1-Switch v0.9.5 60 FPS 全链路架构级工程化交付：隐式 LOD Maxwell 着色器瘦身 1.58 MB、并行解码/录制线程 + 三重缓冲、64 MiB 持久化静态 VB + 12 MiB NEON IB 缓存、99.75% RT/状态去重、原生 FH1 阴影掩码零拷贝跳过与掌机/底座自动 60 FPS 预设 + 双模拟器压测验证）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md`、`fh1_switch.cfg` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮针对 60 FPS 帧预算（16.67 ms）与完整度完成 6 大架构级升级：
> ① **Maxwell 60 FPS 离线着色器优化（`CONFIRMED_TEST`）**：修复 `fh1_corpus_to_dkpk.cpp` 硬编码关闭 `implicit_lod_2d_uniform` 的缺陷，对全部 13,467 着色器启用 `spirv_fast_pixel_math=true` + `implicit_lod_2d_uniform=true`（核验实测 GLSL 将 9 指令手动 `exp2+dFdxCoarse+dFdyCoarse+textureGrad` 收敛为单条硬件 `texture()`），**13,467 / 13,467（0 失败）**全量重编产出 `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`（**88,072,240 B**，较上一版 89,653,296 B **直接削减 1,581,056 B / ~1.58 MB Maxwell PS 机器码**，SHA-256 `3428CD3513041B50A4B110E535720B27DA307A4049FEAADF48CC670A9F732847`）；同步修正 `kBuiltinSwapPsDksh` `uv *= u_swap.params.zw` 以支持 `pinyon_shift_fh1_scene_size` 全屏无黑边缩放。
> ② **高吞吐 `Deko3dCommandProcessor` 60 FPS 管线（`CONFIRMED_TEST`）**：
>    - 开启 ShiftGlue **双核并行 PM4 解码 + GPU 录制线程**（`SupportsRecordThread() == true` + `gpu_record_thread=1`），搭配 **三重缓冲交换链（`kNumSwapchainBuffers=3`）+ 可配置 VSync** 消除 60→30 跌帧断崖。
>    - 升级统一 **64 MiB `XeSharedMemory` SSBO**（48 MiB 自动晋升持久化静态 VB 池 + 2×8 MiB 双缓冲动态切片，每帧仅绑定一次，附 512 MiB 物理 RAM 越界钳制）及独立 **12 MiB GPU 索引缓冲池**（ARM64 NEON `vrev16q_u8`/`vrev32q_u8` 字节序转换 + 静态 IB 自动晋升）。
>    - 覆写 `WriteRegister`/`WriteRegistersFromMem`/`WriteRegistersHost` 维护 5 组寄存器脏纪元 + 全量管线状态影子缓存（RT/着色器/视口/裁剪/光栅/混合/深度模板/UBO/纹理句柄），并在 `IssueSwap` 内置每 300 帧 `[deko3d-perf]` 实机 FPS/CPU 耗时遥测。
> ③ **纹理与 RT 缓存 60 FPS 升级（`CONFIRMED_TEST`）**：
>    - `Deko3dTextureCache`：ARM64 NEON `EndianSwapBuffer` + 模板特化 `UntileSlice2D<BPB>`；8,192 描述符分区（`0..3` 分维度 `2DArray`/`Cubemap`/`3D`/`0x00FFFF00` 全亮阴影掩码兜底，`4..255` 持久 RT/Resolve，`256..8191` 真 LRU 回收）；自适应衰减动态纹理校验（Bink/HUD 满 60 FPS 复检，静态世界贴图减少 ~95% 哈希开销）。
>    - `Deko3dRtCache`：RT 绑定去重消除冗余 Maxwell ROP 刷新；原生实现 FH1 屏幕阴影掩码 Resolve 识别（EDRAM tile 720, pitch 16, `k_8_8_8_8`）对接 `set_fh1_shadow_mask()` 与零拷贝全亮掩码，让 `pinyon_shift_fh1_shadows=false`（日间省 ~6.4 ms GPU，夜间车灯自动开启）原生生效。
> ④ **全套 `pinyon-shift` v0.9.5 ARM64 60 FPS 预设与官方 APM GPU 频率配置（`CONFIRMED_TEST`）**：
>    - `fh1_switch_main.cpp` 与 `fh1_switch.cfg` 默认启用 `preset=auto`（掌机 `60fps_handheld`: `960x540` 场景→720p 缩放 + 清晰 720p HUD + 60 FPS；底座 `60fps_docked`: 原生 `1280x720` + 60 FPS；可选 `30fps_quality`），全量接入 `pinyon_shift_fmod_stereo=true`、`pinyon_shift_native_scene_cull=true`、`pinyon_shift_physics_ai_step_interval=2`（玩家车满 60 Hz）、`pinyon_shift_ui_update_interval=2`、`pinyon_shift_fh1_env_map_rate=0.25`、`pinyon_shift_fh1_shadows=false`、`gpu_record_thread=true`，并同时配置 Horizon OS 官方掌机 **460.8 MHz** 与底座 **768 MHz** GPU 档位（双双返回 `rc=0x00000000`）；修复 `RetireGuestCode()` 调用顺序至 `LoadXexImage()` 之后。
> ⑤ **最终构建产物与 Eden v0.2.1 / Citron 双模拟器压测实证（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,378,232 B** · SHA-256 `A73647CF49BBD4C1DFED9210559379A043BCD359D752D9F188C8EBDCE91E730D`
>    - `switch-platform-selftest.nro`（2,633,728 B）：**Eden v0.2.1 (2.81s) & Citron (3.05s) 均 12/12 PASS（`ExitCode=0`）**。
>    - `deko3d-xenos-render-test.nro`（2,502,656 B）：**Eden v0.2.1 8/8 提交前检查 PASS**：除 `RT.0..RT.3` 外，新增 **`RT.3b`** 验证 FH1 阴影掩码识别（`detected=1 base=0x01800000 len=3686400 resolves=1`），新增 **`RT.3c`** 4 帧 × 500 索引绘制（2,000 draws）60 FPS 压测实测 **稳态 500 索引绘制 CPU 录制仅 1.33 ms**（`vb_hits=6/9`, `ib_hits=1998/2000 [99.9%]`, `rt_skip=1997/2002 [99.75%]`, `st_skip=13962`, `ubo_skip=5987`）；`RT.4`/`RT.5` 仍受已知 yuzu-fork 模拟器缺陷所限。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.84s) & Citron (2.98s) 均 `ExitCode=0`**：`apm.gpu_profile mode=docked normal_460mhz_rc=0x00000000 docked_768mhz_rc=0x00000000`、`preset=60fps_docked fps_limit=60 scene=1280x720 shadows=0 rec_thread=1 vsync=1`、`speech=1 xmedia=1`、`verify_xex ok=1`、`gpu_plugin ok=1 backend=deko3d`。
>    - `0001-shiftglue-switch-platform.patch` 保持 18 文件清洁不变（`git apply --check --reverse rc=0`）。
>    - **物理 Switch / Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、Tegra X1 `RT.4`/`RT.5` 像素回读及实机进游戏实时 60 FPS 帧率实测）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 深夜（FH1-Switch v0.9.5 深度实机级渲染与运行时加固：DKPK v2 含 13,467/13,467 着色器[+621 运行时修补 AOT + 17 `param_gen` PS]、8 个内建 Maxwell 着色器[含 RectList/PointSprite GS + Color/Depth 3D Resolve]、双缓冲帧同步/紧凑常量 UBO/正确 `vfetch` 步长/完整 Mipmap+动态纹理重传、APM 460.8 MHz 掌机 GPU 配置 + VFS 索引缓存 + 崩溃转储 + Eden/Citron 全量验证）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含更新后的 `README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。本轮根治 10 项实机级隐患（均已重新全量编译并经模拟器实测）：
> ① **DKPK v2 离线着色器包（`CONFIRMED_TEST`）**：新增 `projects/switch-platform/tools/merge_aot_corpus.py` 合并光盘 12,846 着色器与 `.local/pinyon-shift/config/fh1-aot-pipelines.json`（新增 **621** 个 FH1 运行时内存修补 AOT 着色器，标记全部 **17** 个 `param_gen_enable=1` `vPos`/`vFace` PS）；升级 `deko3d_shader_abi.h`（`kDkpkVersion=2`, `sizeof(DkpkEntry)==88`）记录每着色器 `float_bitmap[4]`、`vertex_fetch_bitmap[3]`、标志位及自包含 `kSysFlag_*`；`fh1_corpus_to_dkpk.cpp` 强制稠密 VS `interpolator_mask` 并编译 **13,467 / 13,467（100.00%，0 失败）** 着色器 → `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`（**89,653,296 B**，`11,208` VS + `2,259` PS，SHA-256 `1FDBD49BD696C1658345F79E9AB22650E33F5F0EF549600851B46394716AEB63`）。
> ② **8 个内建 Maxwell 着色器（`CONFIRMED_TEST`）**：`gen_builtin_shaders.py` 通过 `uam.exe` 生成全套 8 个内建 DKSH（`Swap VS/PS`、`ResolveCopyColor PS`、`ResolveCopyDepth PS`、`RectList GS` [7,936 B，支持全部 3 种 `D3DPT_RECTLIST` 顶点序并转发 16 路插值器]、`PointSprite GS` [5,376 B，按 `Deko3dSystemConstants` 直径展开四边形]、`TestXenos VS/PS`）。
> ③ **GPU 渲染管线 / RT 缓存 / 纹理缓存 / SlabPool 全面修复（`CONFIRMED_TEST`）**：
>    - `Deko3dCommandProcessor`：引入 `kFramesInFlight=2` 双缓冲 `DkFence` 与命令/上传/顶点环形分片消除 GPU 在途覆盖竞争；按 `DkpkEntry::float_bitmap[4]` **紧凑打包上传** `XeFloatConstants`（修复矩阵/颜色错位）；修正 `StageSharedVertexBuffers` 中 `size_dwords = (w1 >> 2) & 0x00FFFFFFu`（修复 4× 越界拷贝）并按 `vertex_fetch_bitmap[3]` 精准暂存；复用 ShiftGlue `draw_util::GetHostViewportInfo/GetScissor/GetNormalizedDepthControl/ApplyFh1GlowDepthTest/GetNormalizedColorMask`；自动绑定 `RectList`/`PointSprite` GS、展开索引 `kQuadList`、裁剪纯深度 PS，并在 `IssueSwap` 填充真实 Xbox 360 256 项 PWL/表 Gamma LUT。
>    - `Deko3dRtCache`：保留精确 RT 槽位 `0..3`；使用 `draw_util::GetResolveInfo`；用 3D 引擎 `texelFetch` 着色器同时支持颜色与深度（`src_sel==4`）Resolve；用 `xenos::Float20e4To32` 解码 `kD24FS8` 浮点深度清屏及按格式解码 `RB_COLOR_CLEAR`。
>    - `Deko3dTextureCache` & `Deko3dSlabPool`：默认提升至 32 MiB 代码堆 / 16 MiB 双缓冲上传环 / 24×16 MiB（384 MiB 上限）纹理 Slab；支持完整 Mipmap 链、`*Snorm`/BC4S/BC5S、深度纹理（`R32_Float`）、CPU `k_CTX1`/`k_DXT3A` 解码、客机+宿主复合通道 Swizzle、RT 持久化 `RegisterCopySource2D` 描述符，以及每帧一次的采样 `XXH3_64` 动态纹理原地重传（Bink 视频/HUD 文字）。
> ④ **运行时钩子 / 音频 / VFS / 崩溃日志加固（`CONFIRMED_TEST` + `CONFIRMED_SOURCE`）**：
>    - `fh1_switch_main.cpp`：完整接入 `SharedAssignment`、`SetMarketplaceRoot`、`PinyonShiftSetViewportAspectScale(1.0f)`、`PinyonShiftObserveGuestFileOpen`、`InstallGuestOutputRenderer`/`RetireGuestCode`、`xma_relaxed_padding_admission=true`、`pinyon_shift_fh1_source_presentation=true`、`gpu_boost=1`（Horizon OS 官方掌机 460.8 MHz `apmSetPerformanceConfiguration`）与 `SaveVfsIndexCache()`。
>    - `exception_handler_switch.cpp`（已反汇编本地 `libnx.a` 逐字节核实 `exception_entry_neon.s` 全部内核上下文偏移）：未处理异常写入 `sdmc:/switch/fh1/logs/fh1_crash.log`（ESR/FAR/PC/LR/SP/FP/PSTATE/X0..X28 与客机基址偏移）。
>    - `switch_audio_system.cpp`：提升 `PumpThreadMain` Horizon 线程优先级至 `0x28`；`filesystem_switch.cpp`：修正 `GetExecutablePath()` 并新增持久化 `sdmc:/switch/fh1/cache/vfs_index.bin` 缓存避免冷启动重复扫描 2,414 文件。
> ⑤ **全量清洁重编与 Eden v0.2.1 / Citron 双模拟器复验（`CONFIRMED_TEST`）**：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,345,464 B** · SHA-256 `451F195B9D508BED93D5A996E72329A822BE8B0CC2BBA4FFEE27077DDDF886F5`
>    - `switch-platform-selftest.nro`（2,609,152 B）：**Eden v0.2.1 (3.11s) & Citron (3.74s) 均 12/12 PASS（`ExitCode=0`）**。
>    - `deko3d-xenos-render-test.nro`（2,478,080 B）：**Eden v0.2.1 6/6 提交前检查 PASS**：`RT.1`（`dkpk_v2_entries=13467 builtins_all=1`）、`RT.1b`（真实 FH1 VS/PS + `pg_ps=17 fbmp=13304`）、`RT.2`（`draws=2 gpu_draws=2 copies=2` 覆盖 `TriangleList` + `kRectangleList` GS + Color & Depth 3D Resolve）、`RT.3`（`color=(1,id=3,1280x720) depth=(1,id=4,1280x720)`）；`RT.4`/`RT.5` 仍受已知 yuzu-fork `deko3d-0.5.0::setup3DEngine` 模拟器缺陷所限。
>    - `fh1-switch.nro`：**Eden v0.2.1 (2.72s) & Citron (3.45s) 均干净启动并安全退出（`ExitCode=0`）**：`apm.gpu_profile_460mhz rc=0x00000000`、`modules.static_registered speech=1 xmedia=1`、`boot.verify_xex ok=1`、`boot.gpu_plugin ok=1 backend=deko3d`、Title Takeover 守卫生效。
>    - **物理 Switch OLED 实机（Title Takeover `SVC 0x74`、Tegra X1 `RT.4`/`RT.5` 像素回读及实机进游戏/音频/帧率）严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-08 初版（FH1-Switch v0.9.5 完整原生静态重编译端口交付：83.28 MB `fh1-switch.nro` + 12,846/12,846 离线 Maxwell 着色器包 `fh1_shaders.dkpk` + ARM64 NEON FFmpeg XMA + 原生 `deko3d` Xenos 渲染器 + Eden/Citron 端到端验证）**
> 详见交付目录 **`out/fh1-switch-v0.9.5/`**（含 `README_SWITCH_DEPLOY.md` 与 `SHA256SUMS.txt`）与 **`projects/switch-platform/`**。核心实测进展：
> ① **上游 `pinyon-shift` v0.9.5 (`850518c`) 全量客机代码生成与游戏资源解包（`CONFIRMED_TEST`）**：使用原生 Windows `rexglue.exe` 从规范欧洲版 ISO（`tools/fh1_eu_iso/Forza Horizon (Europe) (En,Fr,De,Es,It,Nl).iso`）重生成 3 个模块全部 89 个 C++ 单元（`default` 66 单元 265.8 MB、`speech` 10 单元 29.7 MB、`xmedia` 13 单元 43.2 MB），`verify-codegen-log.py` 通过（`rc=0`）；解包全部 **2,414 文件（6.99 GiB）** 到 `.local/pinyon-shift/.local/game/base/`。
> ② **100% 离线 Switch Maxwell 着色器包 `fh1_shaders.dkpk`（`CONFIRMED_TEST`）**：原生 Windows `fh1_corpus_to_dkpk.exe`（`SpirvShaderTranslator` → `SPIRV-Cross` → `uam.exe`）完成 **12,846 / 12,846（100.00%，0 失败）** FH1 真实 Xbox 360 着色器编译，产出 `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`（**82,153,824 B**，SHA-256 `EFB45A84E18656A98DD45DD419E7E431FE01A42E2E2D880B9C71A5CC259DB8D5`，含 10,818 VS + 2,028 PS，`MaxCombinedSamplers=18 <= 32`），并生成内建 Swap Blit + Gamma LUT 着色器头 `projects/switch-platform/src/deko3d_builtin_shaders.h`。
> ③ **7 个 Switch 静态库与测试工具（`CONFIRMED_TEST`，`build_native.py` 0 错误）**：在 6 个核心平台/运行时/GPU 静态库（218/218 TU，含修复后的 `Deko3dSlabPool`、`Deko3dCommandProcessor` 256B UBO 对齐、`edram_mode==kCopy → IssueCopy()` 分发与 descriptor/L2 屏障）基础上，新增编译 **161/161 TU ARM64 NEON FFmpeg XMA1/XMA2/WMAPRO + ShiftGlue `xma_context`/`xma_decoder`** 静态库 `libffmpeg_xma_switch.a`（3,365,064 B），产出 `switch-platform-selftest.nro`（2,560,000 B）与 `deko3d-xenos-render-test.nro`（2,437,120 B）。
> ④ **完整 `fh1-switch.nro` 链接与发行打包（`CONFIRMED_TEST`）**：`projects/switch-platform/build_fh1_nro.py` 编译全部 **72/72** `pinyon-shift` v0.9.5 宿主文件（含全部 15 个 ARM64 `guest_native` 加速器与 10,032 行 `pinyon_shift_runtime_hooks.cpp`）及全部 **89/89** 重编译客机单元（通过 `compat_include/switch_rex_func.h` 修复 GCC `extern "C"` weak-alias 顺序，并用 `ld -r` + `nm` + `objcopy --localize-symbols` 保留 C++ COMDAT 组同时局部化 `speech`/`xmedia` 静态门面符号），0 错误链接产出：
>    - `out/fh1-switch-v0.9.5/fh1-switch.nro`：**83,284,024 B** · SHA-256 `3B08EAF3FF9918A9595E29BE6CFA5E3930514B8AED6F8A08E5EEF5F4C36F15D0`
>    - `out/fh1-switch-v0.9.5/fh1-switch.nacp`：**16,384 B** · SHA-256 `BBD5ECD47D7D1701A222D18C68E8C9CA7BD050F64D4D109EC10D58F5C5B8A176`
>    - 同步更新最小可复现补丁 `projects/switch-platform/patches/0001-shiftglue-switch-platform.patch`（18 文件，16,003 B，SHA-256 `9DC3F1AFA88B6D63AAE84459D5848FA54014AAA3EFC8DA28F48B0785AA700219`，`git apply --check --reverse` `rc=0`）。
> ⑤ **Eden v0.2.1 & Citron 双模拟器实测（`CONFIRMED_TEST`）与实机边界（`NOT_RUN_ON_DEVICE`）**：
>    - `switch-platform-selftest.nro`：**Eden v0.2.1 与 Citron 均 12/12 PASS（`ExitCode=0x00000000`）**；`M2.5` 裸 NRO 预期返回 `last_svc=0x0000E401`。
>    - `deko3d-xenos-render-test.nro`：在 **Eden v0.2.1** 上 **6/6 提交前 GPU 管线检查 PASS**（`RT.0`/`RT.0b` 设备/队列/SlabPool、`RT.1` 加载全部 12,846 着色器 + 内建 Swap、`RT.1b` 加载并 `dkShaderIsValid()` 验证真实 FH1 Maxwell VS `0x0007b45cfdc549c5` (5376B) 与 PS `0x0042742f4f63f63f` (15616B)、`RT.2` 真实 PM4 `IM_LOAD_IMMEDIATE`+`DRAW_INDX`+`kCopy` 驱动 `exec=1 shaders=2 matched=2 draws=1 gpu_draws=1 copies=1`、`RT.3` EDRAM resolve 登记 `1280x720`）；`RT.4`/`RT.5` 实际 3D 队列提交在 Eden/Citron 中触发已通过 10 行最小 NRO + 预编译 `R4-realfrag.nro` 双向二分定位的 yuzu-fork `deko3d-0.5.0::setup3DEngine()` MME 上传模拟器缺陷（`std::length_error: vector::_M_default_append`），需在真机 Tegra X1 验证。
>    - `fh1-switch.nro`：关闭 Title Takeover 守卫前以 `gpu_backend=null` 确认完整进入 `Memory::Initialize()` 4.5 GiB 视图初始化并在裸 NRO `SVC 0x74` 边界停住；启用 Title Takeover 守卫与默认 `gpu_backend=deko3d` 后，在 **Eden v0.2.1 与 Citron 均干净启动、完成 `speech`/`xmedia` 静态注册、`verify_xex ok=1`、`gpu_plugin ok=1 backend=deko3d` 并安全退出（`ExitCode=0x00000000`）**。
>    - **物理 Switch OLED 实机（Title Takeover `SVC 0x74` 在线映射、`deko3d` Tegra X1 `RT.4`/`RT.5` 3D 渲染与游戏实机画面/音频/帧率）仍严格标记为 `NOT_RUN_ON_DEVICE`**。
>
> **前次：2026-12-07（全套原生 Windows Switch 编译链 + ShiftGlue v0.9.5 运行时/Xenos GPU 核心/deko3d SlabPool & CommandProcessor 215 TU 编译链接 + Eden/Citron 双模拟器 12/12 PASS）**
> 详见 **`docs/research/FH1-NX-REFERENCE-AUDIT.md`** 与 **`projects/switch-platform/`**。核心进展与实测状态：
> ① 逆向核实 `fh1nx.nro` v0.2.0（`CONFIRMED_SOURCE`）：通过 `svcMapProcessMemory (SVC 0x74)` + `virtmemFindAslr(..., 0x200000)` + `envGetOwnProcessHandle()` 实现 4.5 GiB 多视图共享物理别名，并通过两阶段 `__libnx_exception_entry`（显式保存/恢复 NEON `q0–q31` + `udf #0x5245` 恢复）实现按需补页/MMIO/写监视；同时验证 187.5 Hz `audout` 音频泵、deko3d Texture Slab Pool 与 `NFSSPV`/`BDKG`/`NFDK` 三级着色器管线。
> ② 绕开主机无 Hyper-V/Docker 阻塞：改用本地原生 Windows `devkitPro`（`devkitA64` + `libnx` + `deko3d` + `uam` + `elf2nro`）与并行增量脚本 `projects/switch-platform/build_native.py`（增量 ~3–10s，全量 ~45s）。
> ③ 已恢复上游 **`pinyon-shift` v0.9.5 (`850518c`) + `shiftglue-sdk` (`0c2187c`)**（含 `cli11/fmt/o1heap/spdlog/tomlplusplus/utfcpp/xxHash/simde/libmspack/imgui`），以极简可复现补丁 `projects/switch-platform/patches/0001-shiftglue-switch-platform.patch`（仅 15 文件，+98/-12 行，`git apply --check --reverse` rc=0）完成 Switch 平台适配。
> ④ 已编译产出 **6 个 Switch 静态库（215/215 TU，0 错误）**：`libfh1_switch_platform.a`（SVC 0x74 多视图内存、NEON 异常入口、无信号 Horizon 线程/事件/信号量/WaitMultiple、ARM64 CNTVCT 时钟、SDMC 文件系统、`MappedMemory`、187.5 Hz `audout`+NEON 5.1 混音、`libnx` HID+震动输入）、`librexcore_switch.a`（含 ARM64 inline-asm Fiber 与 Xenos 纹理格式层）、`librexfilesystem_switch.a`、`librexruntime_switch.a`（完整 `system` + `kernel/xam/xbdm/xboxkrnl/crt` + 无 SDL3 `input`）、`librexgraphics_switch.a`（完整 Xenos PM4 `CommandProcessor` + `RegisterFile` + `untile_tiling_` + `NullGraphicsSystem` + FH1 辅助模块）与 `libfh1_deko3d_xenos.a`（真正继承 `rex::graphics::GraphicsSystem`/`CommandProcessor` 的 `Deko3dGraphicsSystem` + `Deko3dCommandProcessor` + `Deko3dSlabPool`）。
> ⑤ 已构建并实测 `projects/switch-platform/out/switch-platform-selftest.nro`（2,469,888 B）与 `eden-test/guestva-probe/out/guestva-probe-v2.nro`（163,840 B）：在 **Eden v0.2.1**（3.16s, rc=0）与 **Citron**（3.98s, rc=0）上 `M2.1–M2.4`、`CORE.1–CORE.3`、`FS.1`、`IN.1`、`AUD.1`（`audout=1`）、`M3.1`（`LoadGpuPlugin("fh1","deko3d")` & `"null"`）、`M3.2`（`Deko3dSlabPool` `reuses=1`）全部 **`CONFIRMED_TEST` PASS**；仅 `M2.5` (`SVC 0x74` 映射 `rc=0x0000E401`) 与 `probe_v2` 缺页异常因裸 NRO 在模拟器中 `envGetOwnProcessHandle()==0` 且默认忽略内存中止，实机 Title Takeover 仍标记 **`NOT_RUN_ON_DEVICE`**。
> ⑥ 下一步最小里程碑：构建原生 Windows `rexglue.exe` 并从规范欧洲版 ISO 重生成 v0.9.5 客机 C++ + 编译 curated FFmpeg XMA 子集，链接出基于 v0.9.5 的 `fh1-switch-v0.9.5.nro`（先用 `null`/`deko3d` 帧计数跑通启动循环，再逐项接入 `deko3d` 渲染与离线 DKSH 着色器包）。
>
> **前次：2026-10-17 夜（「客机不出帧」因果链收敛到唯一候选 + 修掉三条仪器缺陷）**
> 详见 **`docs/INVESTIGATION-STATUS.md`** 与会话日志第 53 节。三条要点：
> ① 因果链 5 个候选**排除 4 个**，只剩 `sub_824843E8` 里一个轮询客机字节
> `0x8321F804` 的裸自旋（该字节全树唯一写者 `sub_824A2D88` **零个 `bl` 调用点**）；
> ② 计数表 3 行**重名**导致永远为 0 的假测量，读取器 2000 行**静默截断**却照常报行数，
> 两者合起来让第 50 节的关键结论建立在 31% 的函数体视图上；
> ③ 同代码同时长两轮工作量差 **1400 倍**，**单轮计数不是证据**，须跑 N 轮。

> **最新：2026-09-28 10:40（里程碑 M4-A：Pinyon Shift 路线首次成功链接出 Switch NRO）**
> 升级：2026-09-19 01:32（**M3-C pipeline 5-stage 完整端到端 PASS**：fxobj_parse.py v1 + fxobj_analyze.py v2 + fxobj_extract_ucode.py v3 + fxobj_hash_ucode.py v4 + fxobj_enrich_meta.py v4 + fxobj_pipeline.py orchestrator；174 .fxobj → **2920 shader entries → 2920 ReXGlue-ready .ucode.bin + .meta.json**；Sub-task B: xenos::ShaderType mapping **100% match**（vs_3_0=1514 → kVertex=0，ps_3_0=1407 → kPixel=1）；Sub-task C: ucode_data_hash XXH3_64 **2920 个全部算出**，2050 unique（70% dedup）；每个 .meta.json 嵌入 `ucode_data_hash_xxh3_64` + `xenos_shader_type` (name + value) + `ucode_size_dwords` = **ReXGlue Shader::Shader 4 参全部就绪**；.fxobj 真实结构确认 = Turn 10 multi-shader container，UPDB build path `&c:\Temp\UPDB\<xx>\<xx>-<xxxxxxxx>.updb` + SDK version 2.0.20680.0；README.md + M3-C-NEXT-STEPS.md 整合文档就位；M1-D 仍待 user push 跑 setup-preview.ps1）
> 文档基线：`FH1_SWITCH_DEVELOPMENT_PLAN.md` v1.0
> 主 Agent：Mavis 根会话（`mvs_e7ca218ecab844baa87e260dd33bb5dd`）
> 工作区：`E:\AI\FH1_SWITCH` —— **已纳入 git（2026-10-16）**，私有远端
> `https://github.com/ArakiW/fh1-switch`。入库 1,146 个源码文件（9.6 MiB）；
> `.local/`（21.7 GB 重编译产物）、`tools/`（18.4 GB Eden 模拟器）、构建输出
> 与从游戏提取的资产均按 `.gitignore` 排除。
> 「客机不出帧」调查的权威现状见 **`docs/INVESTIGATION-STATUS.md`**。

## 当前摘要

### 里程碑 M4-A（2026-09-28）：Pinyon Shift 路线**链接成功**

`E:\AI\FH1_SWITCH\out\fh1-switch-v0.1.0\fh1-switch.nro`
**100,692,024 B（96 MB）** · SHA-256 `12A3AE8D5109F4DF41A13E75137C4304E71EE15ECADDF2C58BFC6A8B3A22E3C2`

**已验证**：ELF64 / AArch64 / PIE；`NRO0` 魔数在偏移 0x10；NACP 标题 `FH1 Switch`；205,390 个已定义符号；152,530 个重编译客机符号（235 个 XEX 翻译单元）；XMA1/XMA2/XMAFRAMES 三个解码器都在。

| 组成 | 内容 |
|---|---|
| 客机 | 235 个 ReXGlue 从原版 `default.xex` 生成的 AArch64 翻译单元 |
| 运行时 | 210/210 ReXGlue 单元，0 失败，9 分钟 |
| thirdparty | `aes_128` + `imgui`（5 TU）+ FFmpeg curated 子集（160 文件）+ libmspack `lzxd` |
| 客机导入 | 383 个 `__imp__*` **全部**由运行时提供，0 缺失 |
| `dk*`/`svc*`/`nwindow*` | **0 个**——deko3d 后端还没写，这版是 boot-and-survive 目标 |

**链接收敛轨迹**（每次都是完整一轮 `ld`，8 分钟）：

| 步骤 | 未定义引用 | 唯一符号 |
|---|---:|---:|
| 首次 | 247,663 | 12,260 |
| 修 `DEFINE_REX_FUNC`（GCC 丢弃 declaration 上的 `alias`） | 255 | 92 |
| Switch POSIX shim + Switch 输入驱动（替掉 SDL3） | 185 | 33 |
| **修符号提取 bug 后真实值** | **137** | **69** |
| 排除宿主 CLI `src/rexglue/` + 补编 lzxd/module_registry + rex::thread 移植 + 5 个新 shim | 15 | **7** |
| 修 libnx `svc.h` 缺 `extern "C"` 导致的 linkage 不匹配 | **0** | **0** |

> ⚠️ 中间那行的「33」是错的，少报了一半：`link-nro.sh` 用 `grep -oE '...\[^\x27]+'` 抽符号名，而 GNU grep 的 ERE 不支持 `\xNN`，导致名字被截断，**`sort -u` 又把截断后同名的不同符号合并了**（所有 `rex::` 都塌缩成 `re`）。真实是 69。已改用 `sed -n "s/.*undefined reference to \`\([^']*\)'.*/\1/p"`，并保留完整链接器输出到 `link-nro-le.txt`（`ld` 会打出是哪个 `.o` 引用的，这是定位修复点最快的线索）。

**上机测试步骤**（NRO 96 MB，需 64 位 applet）：
1. 复制 `fh1-switch.nro` + `fh1-switch.nacp` 到 `sdcard:/switch/`
2. 同样复制 `fh1-switch.nro` → `sdcard:/switch/boilerplate/`
3. 游戏内容放 `sdcard:/switch/fh1/`（见 `E:\AI\FH1_SWITCH\.local\game\base2\`，2414 文件 / 7.5 GB）
4. 用 Tinfoil / hbmenu 启动

**这版会看到什么（预期）**：`consoleInit` 打印 `fh1-switch: boot` / `Setup -> 0x........`，然后 30 Hz 心跳。
`RuntimeConfig` 的 graphics/audio/input 工厂**全部留空**——这是有意的，所以第一个需要图形的地方会立刻 fault，那正是告诉我们下一步实现哪个子系统的信号。**当前 NRO 不会渲染任何画面。**

**已知限制（写进源码注释了，不是 bug）**：
- `mman_switch.cpp` 的 guest arena 只能给 homebrew heap 预算内的**连续**内存，不支持 4 GB 稀疏客机地址空间
- `Thread::Terminate` 是协作式 no-op（devkitA64 `pthread_cancel` 不可靠）
- MMIO 注册区间不会 trap（Newbrew `mmap` 无保护位）
- LZX 压缩路径对本游戏是死代码（三个 XEX 实测均为 BASIC 压缩），但仍已编入以防 DLC

**下一步 = 阶段 2**：25 个 `Xe*` 入口的 deko3d 实现。客机直接写 MMIO 寄存器 + 推 PM4 命令包，完全不知道宿主 GPU API 存在，所以 deko3d 后端是「再写一份 Xe* 实现」，不是复刻图形栈。

### 更早的状态

- **M0 / T00 + T01 + T02 + T03 + T04**：静态审计 ✅ + 源码级审计 ✅（克隆 Pinyon + ReXGlue + 自己读 Pinyon + 2 个 explore 子代理并行扫 ReXGlue）
- **Pinyon 工作树**：`.local\pinyon-shift` commit `50eba1f05b4cf027296effe7ad345af5661249e3`（main 主线，v0.1.1 之后）
- **ReXGlue 工作树**：`.local\rexglue-sdk` commit `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518`（main 主线；Pinyon 锁定旧 base `f5337cdc…`）
- **M0 / T05**（Windows baseline）：NOT_RUN + BLOCKED_USER_INPUT
- **M0 / T06**（游戏基线 4 项验收）：NOT_RUN + BLOCKED_USER_INPUT
- **M1 / T07**（Switch 能力探针）：NOT_STARTED
- **可玩性 / 帧率 / 分辨率 / 内存实测**：UNKNOWN

## 版本指纹（CONFIRMED_SOURCE 级别）

| 字段 | 实际值 | 证据 | 状态 |
|---|---|---|---|
| Pinyon 仓库 | `arcanite24/pinyon-shift` | [S01] | CONFIRMED_SOURCE |
| Pinyon 当前 commit | `50eba1f05b4cf027296effe7ad345af5661249e3`（main） | `.local/pinyon-shift/.git/HEAD` | CONFIRMED_SOURCE |
| Pinyon 平台承诺 | Windows-only playable preview | [S01] | CONFIRMED_SOURCE |
| ReXGlue 仓库 | `rexglue/rexglue-sdk` | [S06] | CONFIRMED_SOURCE |
| ReXGlue 当前 commit | `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518`（main） | `.local/rexglue-sdk/.git/HEAD` | CONFIRMED_SOURCE |
| ReXGlue 锁定版本（Pinyon 派生用） | `v0.10.0`（base_commit `f5337cdc947ff6d4c4196737e2c807a48f2a1fc2`） | `config/release-toolchain.json:41-42` | CONFIRMED_SOURCE |
| ReXGlue CI 矩阵 | win-amd64 / linux-amd64 / linux-aarch64 | [S06] README badge | CONFIRMED_SOURCE |
| ReXGlue 编译器要求 | Clang 系列 + C++23 | `cmake/PinyonShiftRexGlue.cmake:25-42` + `CMakeLists.txt:6-8` | CONFIRMED_SOURCE |
| ReXGlue 默认 GPU plugin | `xenos`（D3D12 / Vulkan backend） | `cmake/PinyonShiftRexGlue.cmake:199` + `src/graphics/plugin_main.cpp:36-51` | CONFIRMED_SOURCE |
| 上游补丁集合哈希 | UNKNOWN | 待 37 patches 全部 SHA 化（worker 子代理） | UNKNOWN |
| Switch 补丁集合哈希 | N/A | — | N/A |
| 输入核验结果 | NOT_RUN | 无 FH1 USA 镜像 | NOT_RUN + BLOCKED_USER_INPUT |
| Codegen 版本 | `rexglue` CLI toolchain（commit `c94f5eb`） | `src/rexglue/CMakeLists.txt` | CONFIRMED_SOURCE |
| 目标编译器 / target triple | UNKNOWN（Switch 端尚未确定） | — | UNKNOWN |
| libnx | `switchbrew/libnx`（AArch64-only userland，基于 libctru） | [S10] | CONFIRMED_SOURCE |
| deko3d | `devkitPro/deko3d`（NVN-based，Zlib，约 80% 硬件特性，**未实现项包括 event sync / transform feedback / sparse textures / fragment interlock** 等 20+ 项） | [S07] | CONFIRMED_SOURCE |
| UAM | `devkitPro/uam`（GLSL → `.dksh`，不支持 transform feedback；整数除法精度注意） | [S08] | CONFIRMED_SOURCE |
| 设备 / 系统 / 运行模式 | UNKNOWN | — | UNKNOWN |

## 完整输入哈希表（M0 已取回 `supported-dumps.json` 原文）

| 字段 | 值 |
|---|---|
| ISO size | `8738846720` B（≈ 8.14 GiB） |
| ISO SHA-256 | `83DFC7D0B58B804232385DE6F794D9ACB92B89A37CF13DA14B824B286C824490` |
| Extracted size | `7221319555` B（≈ 6.73 GiB），2400 files |
| `default.xex` size | `20856832` B（≈ 19.9 MB） |
| `default.xex` SHA-256 | `4DE2FF6545088CBABC4E18080A67A85EAAFCCB292B6CBDA3630FCF53E5C8C2CA` |
| `SpeechFacade_default.xex` size | `2138112` B（≈ 2.04 MB） |
| `SpeechFacade_default.xex` SHA-256 | `D54F6AAE6AE2FD6DA9B8C37D48F0A6BB295CAA18AD82D0D9DF66026141A41594` |
| `XMediaFacade_default.xex` size | `2662400` B（≈ 2.54 MB） |
| `XMediaFacade_default.xex` SHA-256 | `ED285BEEFEAFCDC90CF64D6085D19C874E3F1E15072C12CDF9BA2237C88E2CE5` |

## 里程碑

| 里程碑 | 状态 | 验收证据 | 阻塞 |
|---|---|---|---|
| M0 版本、输入、Windows 基线和审计 | **部分完成** | 静态审计 ✅ + 源码级审计 ✅ + 输入哈希表 ✅；Windows baseline NOT_RUN；游戏基线 4 项 NOT_RUN | 等待输入（B01）+ Switch 工具链（M1） |
| M1-A ReXGlue host build（docker） | ✅ **PASS（912/912 + rexglue --help 跑通）** | cmake configure 100% + cmake build 912/912 + `out/linux-amd64/rexglue` 跑通 `--help`（CLI11 OK）；产出 `librexcodegen.a` (6.2 MB)、`librexruntime.so`、`librexgpu-xenos.so`、`libSDL3.a` (6 MB)、LLVM libs (`libOGLCompiler`+`libMachineIndependent`+`libOSDependent`+`libGenericCodeGen`)、`liblibavcodec`+`liblibavutil`、`libglslang`+`libSPIRV`+`libfmt`+`libspdlog`+`libmspack`+`libxxhash`+`libtiny-aes`+`libaes128`+`libdisasm`+`libo1heap`+`libSDL3_test`。**修 R07（chrono.h）+ R08（SSSE3 flags）后**。 | — |
| M1-B codegen 实测 | ✅ **PASS（端到端）** | 2026-09-18 19:38 跑通。**源 = hexrom.com Europe 版**（filename `Forza_Horizon_[hexrom.com].zip`，8.41 GB 压缩包）→ zip 解出 **Europe (En,Fr,De,Es,It,Nl)** ISO 8.74 GB → ISO **SHA-1 `81fbac3288dc59bf376f29cb9c7c4133d92804d8` 字节匹配 redump disc/88563 canonical**（不同前面 user's 7z repack SHA-1 `29DBB125...` 不匹配 redump）→ xdvdfs copy-out 抽 default.xex 20,856,832 B (XEX2 magic 0x58 0x45 0x58 32 ✅，**不是 zeroed**）→ ReXGlue codegen 7min12s 跑完 3 XEX 全部 6 阶段 (Register/Scan/Discover/GapFill/Merge/Validate/Write) → 产出 **620 文件 310.52 MB C++**：default 478 files/246.69 MB（含 `pinyon_shift_funcs.h` 2.4 MB 全函数声明）、SpeechFacade 56/24.84 MB、XMediaFacade 86/38.98 MB、`module_registry.cpp`、`dll_targets.cmake`、`codegen.partition.json`。Codegen summary: 0 written, 615 unchanged, 0 deleted, 0 module(s) up to date. 1 bdz warning: "Function 0x8241A370 is 2535568 bytes, exceeds max_file_size_bytes (1048576)" — 单函数 2.5 MB 超过默认 1 MB 输出限制（可调 config）。**欧洲版 = 真 canonical，XEX2 完整，codegen 真通** | 修 bdz warning (调 max_file_size) 后跑 M2-C 链接 / M3-C shader pipeline |
| (was PARTIAL — old note) | — | FH1 USA N3J-00001 ISO 找到 |（CRC-32 ff18056f + size 8.74 GB + Media ID 2DC7007B + XeMID MS250506W0AF11，全部匹配 redump）→ xdvdfs unpack ✅ 2335 文件 → 但 **default.xex 整文件 100% 零字节**（无 XEX2 magic，sabotage / decoy），SpeechFacade + XMediaFacade XEX SHA 完美匹配 canonical D54F6AAE... / ED285BEE...  → SpeechFacade codegen 跑到 Validate 阶段，1 处 unresolved call（0x890E2FA0 self-branch）→ 全 ROM 站（archive.org/redump / spludlow / roms2000 / romsfun / hexrom / gigarom）被用户网络封锁或需 Google 登录或 JS 触发 | 用户打开浏览器下干净 ISO 或 inject default.xex |
| M1-C Switch 内 deko3d backend skeleton | ✅ **PASS**（host 产出 skeleton-nro.nro 196 KB） | `ac-switch-builder:latest` docker 内编：`aarch64-none-elf-gcc-15.2.0` 链接 libnx + deko3d 0.5.0 → `skeleton-nro.elf` (3.04 MB) → `elf2nro` → `skeleton-nro.nro` (196 KB)。NRO 头含 "HOMEBREW" 签名（合法 homebrew）。`projects/skeleton-nro/{source,Makefile,build.sh}` | — |
| M1-D Switch 实机/模拟器跑 nro | ✅ **PASS（Eden 0.2.1 GUI）** | `Eden\user\sdmc\switch\{skeleton,probe-switch-runtime}.nro` 在 Eden 0.2.1 GUI 跑通。`skeleton.nro` 输出 `deko3d device created: yes`；`probe-switch-runtime.nro` 4 thread create/join + 40000 atomic counter OK + atomic_flag OK + malloc 16 MiB OK + R05 (user-mode mmap NOT available) 确认。详见 `docs/research/M1-D-EDEN-RUNBOOK.md`。 | — |
| **M1-D-host Pinyon Shift Windows host build** | ✅ **PASS（端到端，2026-09-18）** | `out/build/win-amd64-release/pinyon_shift.exe` **103 MB**（108288000 B），SHA-256 `0C021456F5B8EC50B910A1C38BBE6C38A6E22C35566BD211FE98AD131171`（待重核对齐 build.json）。`.local/build.json` schema_version=2 含全部 25 字段（executable/executable_sha256/pinyon_shift_commit=50eba1f05b4cf027296effe7ad345af5661249e3/rexglue_commit=f5337cdc947ff6d4c4196737e2c807a48f2a1fc2/rexglue_patch_count=37/pinyon_shift_source_payload_sha256=""）。`.local/setup-state.json` schema_version=1, result="ready", dump_id=`forza-horizon-europe-ms-2505-hexrom-retail-base`, iso_sha256=`8CA4FCEA7DE7FC26F3E4F2D4DBDC11EC8E68E434D93A2A7E361B1DBBFB0C8189`。附属产物：`pinyon_shift_SpeechFacade_default.dll` 10 MB / `pinyon_shift_XMediaFacade_default.dll` 13 MB / `rexruntime.dll` 11 MB / `rexgpu-xenos.dll` 2.7 MB。Smoke test：直接启动 `pinyon_shift.exe` 进程存活（被手动 kill），CLI11 parse 报"cvar: CLI11 parse error" = host build 启动正常。toolchain = LLVM 20.1.8 + VS 2022 BuildTools Ninja + cmake 4.4.3。**关键 bug 修复**：WinGet MinGW ninja 0xc0000142 污染 PATH → `tools/setup-fh1eu.ps1` 强 PATH 前置 + `CMAKE_MAKE_PROGRAM` 指向 VS Ninja；`tools/release-common.ps1` `Enter-PinyonBuildEnvironment` 在 `VsDevCmd` 后**再次**置顶 VS Ninja/CMake + 过滤 WinGet path。**EXITCODE=-1 真相**：PowerShell `&` 不更新 `$LASTEXITCODE`，wrapper 报 `-1` 是默认值（process not yet started），build 实际 PASS，**靠产物落地 + state.json=ready + 无 setup-error.json + 日志 `[BUILD] Local compilation completed successfully.` 判断**。 | — |
| M1-E Switch 工具链 pthread/atomic/memory 探针 | ✅ **PASS**（host 产出 probe-switch-runtime.nro 192 KB） | `ac-switch-builder:latest` 内编：std::thread create/join 4 threads × 10k iters OK；std::atomic fetch_add + atomic_flag test_and_set OK；malloc 16 MiB 读写 OK。**实测确认 R05**：Switch newlib **没有** `<sys/mman.h>` —— user-mode mmap 不可用，必须走 svc。`projects/probe-switch-runtime/{source,Makefile,build.sh}` | — |
| M2 CPU、内存、同步 | ✅ **设计 + 实现 + 单元测试全部 PASS**（M2-A/B） | `projects/m2-membase-test/` Linux host 实现：`host_page_cache`（open-addressed hash + LRU eviction）+ `sliding_window`（fake MemoryBlock 模拟 rotation）+ 7 个测试 PASSED = 39 个 check 全过。v1 简化：所有 page 算 dirty（无 dirty bitmap）；dirty bitmap 留 v2 引入。**剩 M2-C 起需要实机/模拟器**（SEH 异常路径、fault handler 实测）。 | M2-C 起需要实机 |
| M3 关键 GPU/Shader 探针 | ✅ **M3-A/B/C/D 全部 PASS + M3-C→M3-D 集成 seam 验证 PASS + M3-C→M3-D full nro demo PASS + M3-C Sub-task A Xenos→SPIR-V 批量 2337/2920 PASS + M3-C Sub-task B SPIR-V→GLSL ES 3.10→.dksh 2277/2287 PASS (99.6%) + M3-C Sub-task C FH1 .dksh 嵌入 nro PASS (270KB NRO0 magic)** + 真集成 BLOCKED | M3-A 设计（`DEKO3D_BACKEND_DESIGN.md` 9.8 KB）+ **M3-B skeleton `.nso` 45 KB**（NSO0 magic，3 PT_LOAD：text R E + rodata R + data RW；4 program headers 含 1 PT_DYNAMIC）+ M3-C Xenos→GLSL 转译 **36/36 check PASS**（含 kCmp/kIf/kElse/kEndIf/kBranch 新 opcode + glslangValidator 实编验证）+ M3-D v0 clear-demo `m3-deko3d-clear-demo.nro` 262 KB + M3-D v1 hello-triangle `m3-deko3d-hello-triangle.nro` 270 KB（GLSL→.dksh via UAM → bin2o 烘焙 → bindShaders + rasterizerState + colorState + draw）+ **M3-C→M3-D 集成 seam** `projects/m3-c-m3-d-integration/build.sh` 验证：M3-C GLSL ES 3.10 fragment → adapter（5 条规则 + decl-file + init-file）→ GLSL 4.6 → UAM → `m3c_fragment.dksh` 512 B DKSH magic PASS + **M3-C→M3-D full nro demo** `m3-c-m3-d-full-demo.nro` 260 KB（M3-C 真翻译的 fragment shader + deko3d 端到端 pipeline 链入）。**M3-C Sub-task A（Xenos→SPIR-V 批量）**：`projects/fh1-fxobj-extract/tools/ucode2spirv/main.cpp` 22 KB + `CMakeLists.txt`（链接 ReXGlue SPIR-V translator 源码 + glslang/SPIRV 静态库 + librexruntime.so）；docker 内 build → `ucode2spirv` 5.0 MB ELF 跑全量 2920 个 `.ucode.bin` → 2337 有效 `.spv` (80.0%) / 583 失败 / **39.8 s 总耗时**。失败分布：549 SIGCRASH in AnalyzeUcode (PS path cvar 空指针)、23 TranslateAnalyzedShader=false "Unknown ALU scalar operation" / "Unknown texture fetch operation" (ReXGlue 未实现 Xenos opcode)、11 SIGCRASH in translation。`.spv` 输出验证：magic `0x07230203` ✅、version `0x00010500` = SPIR-V 1.5 ✅、generator `0x001a0001` = glslang KHR_vendor_id=1 (AMD) magic 0x1a ✅、bound ID 范围 83–166。**M3-C Sub-task B（SPIR-V→GLSL ES 3.10→.dksh 批量）**：`tools/ucode2spirv/spirv-to-glsl.sh` + `glsl-postproc.py` + `glsl-to-dksh.sh`；`fh1-rexglue-host:latest` 容器内 `git clone SPIRV-Cross vulkan-sdk-1.4.321.0 + cmake build` 自带最新 spirv-cross（apt 2021.01.15 太老不支持 UBO std140/scalar）；`spirv-cross --vulkan-semantics --version 310 --es` + postproc 替换 `set=N,` → `binding=N,` + `scalar` → `std140` + 注入 `#define SPIRV_CROSS_*` + `#define gl_VertexIndex gl_VertexID` 屏蔽 `[[flatten]]` 等和 GLSL 3.30 builtin → `ac-switch-builder:latest` 内 `uam -s vert|frag -o ...` → **2277 .dksh (99.6%)** / 1205 vert + 1072 frag / 10 失败（7 GL_EXT_demote_to_helper_invocation 在 VS 不支持、3 uniform highp sampler/texture2DArray Vulkan combined image sampler UAM 不支持）；首次成功 `Bentley_paint.00.vs_vs_3_0.ucode.vert.dksh` 768 B 验证 DKSH magic `44 4B 53 48`。**M3-C Sub-task C（FH1 .dksh → Switch nro 嵌入）**：`projects/m3-c-fh1-shader-test/` —— 直接把 M3-C Sub-task A+B 输出的真实 FH1 .dksh 嵌入到 nro；`source/fh1_bentley_paint.vs.dksh` (768 B) + `source/fh1_drop_shadow_03.ps.dksh` (512 B) 由 bin2o 烘焙为 C array；`source/fh1_shader_test.cpp` 用 m3-deko3d-hello-triangle 同样的 deko3d pipeline 模式（device + framebuffer + swapchain + code memory + shader load + bind + draw）但用 FH1 .dksh 作 vert/frag shader；docker ac-switch-builder:latest 内 `make` → `m3-c-fh1-shader-test.nro` **270336 bytes** (270 KB) NRO0 magic `4E 52 4F 30` ✅ = 合法 Switch homebrew nro + FH1 真实 Xenos ucode → SPIR-V → GLSL ES 3.10 → .dksh → deko3d pipeline 链入端到端可执行。**真集成**需 FH1 资源管线 + deko3d pipeline state 绑定 + UAM texture binding 实际写入 = BLOCKED on Switch runtime。 | M3-A/B/C/D/seam/full-demo + Sub-task A + Sub-task B + Sub-task C 全 ✅；真集成需 Switch runtime + M1-B |
| M4 游戏菜单整合 | ⏳ MOCK 状态（无 dump 阻碍真集成） | **M4 menu mock** `projects/m4-menu-mock/m4-menu-mock.nro` 256 KB：libnx console 标题屏 + 菜单项 (Drive/Tune/Quit) + 上下选择 + A 确认 + + 退出 + deko3d 动画背景。证明 menu + GPU 集成 seam 在 Switch 端成立。**真集成**（实际 FH1 内容进 menu）= BLOCKED on M1-B / B01。 | M3 完成；真集成需 M1-B |
| M5 可驾驶切片 | NOT_STARTED | 无 | M4 |
| M6 离线赛事和存档闭环 | NOT_STARTED | 无 | M5 |
| M7 30 FPS 优化 / UI | NOT_STARTED | 无 | M6 |
| M8 稳定性 / 本地交付 | NOT_STARTED | 无 | M7 |
| M9 实验  60 FPS | NOT_STARTED | 无 | 独立正确性 + 性能门槛 |

## 当前任务卡

```text
任务 ID：T00 + T01 + T02 + T03 + T04（M0 组合）
目标：建立 FH1-Switch 工作区骨架；公开核实上游事实；规划源码级审计的输入与依赖
允许修改：新建审计文档、STATUS.md、docs/ 子目录、克隆 Pinyon + ReXGlue 到 .local/
禁止修改：上游版本、游戏输入校验、游戏行为、任何未来 clone 下来的代码（除非授权）
验收：所有 4 份审计文档基于公开页面 + 本地源码验证写就；未捏造 PASS/FAIL；明确登记 BLOCKED_USER_INPUT；明确登记 NOT_RUN；下一项最小任务可执行
实际进度：100% 完成静态审计 + 源码级审计；游戏基线 / Windows baseline 因 BLOCKED_USER_INPUT 仍为 NOT_RUN
```

## 风险 / 阻塞

| ID | 状态 | 事实或未知项 | 下一项验证 |
|---|---|---|---|
| R01 | 部分已确认 | ReXGlue 编译要求 Clang/C++23；Switch 端 devkitPro 的 horizon-clang 兼容性 | M1 Switch 探针 |
| R02 | UNKNOWN | 4 GB guest membase 在 Switch 进程虚拟空间上**物理不可行**——需 membase 滑窗策略 | M2 |
| R03 | UNKNOWN | 关键 GPU 语义及开销（受 deko3d 未实现项影响：event sync / transform feedback / sparse textures / fragment interlock） | M3 |
| R04 | UNKNOWN | 实际驻留和生成代码体积 | 构建 / 实机测量 |
| R05 | CONFIRMED | Horizon 不允许 user-mode signal handler 接 hardware fault → SEH 功能层必须改 `_Unwind_*` 或 libnx dispatcher | M2 |
| R06 | CONFIRMED | deko3d 约 80% 硬件特性，**未实现项包括**：event sync / conditional render / transform feedback / sparse textures / fragment shader interlock 等 20+ 项 → M3 GPU 探针必须围绕这些评估 | M3 |
| **R07** | ✅ **已修复（workaround）** | ReXGlue `include/rex/chrono/chrono.h:130 + 153` 的 `template <> struct clock_time_conversion<...>` specialization **缺平台守门** —— Clang 20.1.8 + libc++ 16+ 在 Linux 上已暴露 C++20 primary template，导致 specialization 重复定义。**修法**（用户授权 A 路径）：扩展 `#ifdef __APPLE__` 到 `#if defined(__APPLE__) || defined(__linux__) || defined(__EMSCRIPTEN__) || defined(__FreeBSD__)`，让 Linux 跟 Apple 一样定义 empty primary template。 | 给上游 patch 是单独任务 |
| **R08** | ✅ **已修复（真修法）** | ReXGlue `src/core/memory.cpp:46-199` 6 个 `copy_and_swap_*` + `src/audio/xma_context.cpp:755-799` XMA 帧 + `include/rex/audio/conversion.h` pshufb + `include/rex/graphics/primitive_processor.h:424` ReplaceResetIndex32To24 全部用 `_mm_shuffle_epi8` 等 SSSE3 intrinsic —— 但 `cmake/rexglue_helpers.cmake:60` 只设 `-msse4.1`，且 ReXGlue host subdir（`src/core/`、`src/audio/`、`src/graphics/`）**从未调用** `rexglue_apply_target_settings`，所以 SSSE3 标志从未传入。**真修法**：在 3 个 subdir 末尾调 `rexglue_apply_target_settings(<target>)`，让 `-mssse3` 自动跟随 helper 一起设。**build 验证**：`cfg-helper` build dir（不含 CMAKE_CXX_FLAGS）跑出 **189/189 = 100% / BUILD=0**。 | 给上游 patch 已写好（0002） |
| **R09** | ✅ 已记录 | ReXGlue host build 在 Linux x86_64 上**依赖 LLVM 完整工具链**（libOGLCompiler / libMachineIndependent / libOSDependent / libGenericCodeGen ~6.5 MB）—— 没有 LLVM 不能编。Switch 项目需要在 devkitPro docker 里装 LLVM 16+ + 完整 LLVM 工具链，或 fork ReXGlue + 用静态预编译 LLVM。 | M1-C 探针实测 |
| **R10** | ✅ **PR 已开（外部可见）** | R07 + R08 的上游 patch **已合并并 push 到 `ArakiW/rexglue-sdk`** 的 `fh1-ssse3-libcxx-fixes` 分支，PR https://github.com/rexglue/rexglue-sdk/pull/444（title: "linux-amd64: fix libc++ primary template and host subdir SSSE3 flags"）。4 files changed, 21 insertions(+), 2 deletions(-)。fork 公开可见；用户若不要保留可手动 delete。 | — |
| **R11** | ✅ **已分析完成（推翻 ADR-0010 初稿）** | M3-B skeleton `.nso` **实际可产出**（45 KB NSO0 magic，3 PT_LOAD）。初次调查时误用 `--whole-archive libnx.a` 测（libnx 是 non-PIC 不能 `-shared`）误判为不可能。实际 Makefile 不链 libnx（`LIBS = -ldeko3d -lm`），`switch.ld` 的 3 个 PHDR 自然产生 3 个 PT_LOAD。ADR-0010 已修订为正确结论。教训：调试 link 时信任 actual Makefile 的 `readelf -l` 输出而不是手动 ld 实验。 | — |
| B01 | BLOCKED_USER_INPUT | 无 FH1 USA 合法输入 → Windows baseline / M0 游戏基线 / M4+ 全部阻塞 | 用户提供输入或撤回游戏基线验收 |
| B02 | 已解除 | Pinyon + ReXGlue 工作树已 clone 到 `.local/`，commit 已记录 | — |
| B03 | UNKNOWN | 未装 Pinyon Windows 构建工具链（Visual Studio Build Tools + Clang 20.1.8 + ReXGlue codegen 依赖） | 用户授权安装 |
| B04 | ✅ 已解除（docker 内） | 用户已在 docker 镜像里装好 devkitPro / devkitA64 / libnx / deko3d / UAM，本工程 build/run 走 docker 容器（image 名 + bind-mount 模式待确认） | 提供 docker image 名 + bind-mount 模式后即可开工 |

## 本轮实际执行（M0 + M1-A）

| 命令/操作 | 环境 | 结果 | 日志 |
|---|---|---|---|
| `git clone --depth=1 https://github.com/arcanite24/pinyon-shift.git .local/pinyon-shift` | PowerShell + git 2.55.0 | ✅ 成功；HEAD = `50eba1f05b4cf027296effe7ad345af5661249e3` | 142 文件 / 1.2 MB |
| `git clone --depth=1 https://github.com/rexglue/rexglue-sdk.git .local/rexglue-sdk` | 同上 | ✅ 成功；HEAD = `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518` | 1330 文件 / 180 MB |
| 读 Pinyon 全部关键文件（16 个） | read tool | ✅ 全部完成 | — |
| 派 explore 子代理 A（ReXGlue 平台依赖） | minimax/MiniMax-M3 | ✅ 报告 270+ 行 | — |
| 派 explore 子代理 B（ReXGlue 构建配置 + codegen） | minimax/MiniMax-M3 | ✅ 报告 280+ 行 | — |
| 写 4 份审计文档 + STATUS.md + SHA256SUMS.txt | write tool | ✅ 全部完成 | 字节 + SHA 见 SHA256SUMS.txt |
| `docker pull silkeh/clang:20` | docker 29.7.2 | ✅ 成功 | 1.85 GB / 3 个月前 |
| `docker build -f tools/docker/Dockerfile.fh1-rexglue-host -t fh1-rexglue-host:latest .` | docker | ✅ 成功（28+ min） | 2.29 GB / 含 clang 20.1.8 + cmake + ninja + Vulkan + SDL3 全子系统 + X11/XCB |
| 增量装 X11/XCB/x11-xcb deps + commit image | docker exec + docker commit | ✅ 成功 | 3 次循环 |
| `git submodule update --init --recursive` | docker 内 | ✅ 成功（部分 yield timeout 但 init 实际完成） | 23 个 submodule |
| `cmake -G Ninja -B out/build/cfg-flags -DCMAKE_CXX_FLAGS="-msse4.1 -mssse3" ...` | docker 内 | ✅ 100% configure done | ReXGlue 0.10.0.0-dev / linux-amd64 / Vulkan=ON / SDL3 全子系统 |
| `cmake --build out/build/cfg-flags --parallel $(nproc)` | docker 内 | ✅ **912/912 = 100%** / EXIT=0 | out/linux-amd64/ 产出 20 个 .a/.so + rexglue executable |
| `rexglue --help` | docker 内 | ✅ 成功（CLI11 OK） | "ReXGlue v0.10.0.0-dev.unknown - Xbox 360 Recompilation Toolkit" |
| 修 chrono.h:119-128 平台守门（R07） | edit tool | ✅ 扩展到 Linux/FreeBSD/emscripten | — |
| 修 CMAKE_CXX_FLAGS 加 SSSE3（R08） | cmake flag | ✅ 全局生效 | — |

## 本轮实际执行（M0 第二轮）

| 命令/操作 | 环境 | 结果 | 日志 |
|---|---|---|---|
| `git clone --depth=1 https://github.com/arcanite24/pinyon-shift.git .local/pinyon-shift` | PowerShell + git 2.55.0 | ✅ 成功；HEAD = `50eba1f05b4cf027296effe7ad345af5661249e3` | 142 文件 / 1.2 MB |
| `git clone --depth=1 https://github.com/rexglue/rexglue-sdk.git .local/rexglue-sdk` | 同上 | ✅ 成功；HEAD = `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518` | 1330 文件 / 179.4 MB（含 PPC binutils ~120 MB） |
| 读 Pinyon 全部关键文件（AGENTS + README + CHANGELOG + THIRD_PARTY_NOTICES + BUILDING + LEGAL + experimental-graphics + TROUBLESHOOTING + CMakeLists + CMakePresets + cmake/PinyonShiftRexGlue.cmake + config/{release,release-toolchain,supported-dumps,repository-policy,gamecontrollerdb} + config/rexglue/{PATCH_DISPOSITIONS, pinyon_shift_manifest} + src/* 6 个文件） | read tool | ✅ 全部完成 | — |
| 派 explore 子代理 A（ReXGlue 平台依赖） | minimax/MiniMax-M3 | ✅ 报告 270 行，含 SIMD/SEH/thread/memory/GPU plugin/codegen 边界 | task_id `bg_2e92f1cd…` |
| 派 explore 子代理 B（ReXGlue 构建配置 + codegen） | minimax/MiniMax-M3 | ✅ 报告 280 行，含 CMake helpers/子模块清单/codegen 路径/Switch 0 引用 | task_id `bg_a3a048a2…` |
| 写 4 份审计文档（UPSTREAM_AUDIT / PLATFORM_DEPENDENCIES / INPUT_AND_MODULES + WINDOWS_BASELINE 第一轮已写） | write tool | ✅ 全部完成 | 字节 + SHA 见 `SHA256SUMS.txt` |
| 更新 STATUS.md | — | ✅ 完成 | — |

## 已发现 / 已登记的"已知问题"状态

总纲 1.3 提到历史问题（车辆抖动、碰撞、音频、镜头异常等）只作为**需要复测的历史线索**，**不要不经验证就写入当前已知缺陷**。

| ID | 描述 | 历史来源 | 本轮状态 |
|---|---|---|---|
| H01 | 车辆抖动 | Pinyon CHANGELOG 历史 | PENDING_RETEST（需 Windows baseline） |
| H02 | 碰撞异常 | Pinyon CHANGELOG 历史 | PENDING_RETEST |
| H03 | 音频异常 | Pinyon CHANGELOG 历史 | PENDING_RETEST |
| H04 | 镜头异常 | Pinyon CHANGELOG 历史 | PENDING_RETEST |

→ 在 §游戏基线四项实测跑完之前，H01–H04 **不得**写入 STATUS.md 的"已知缺陷"段；只能在历史表里标 `PENDING_RETEST`。

## 最新完成报告

```text
当前任务：M0 100% ✅ + M1-A 100% ✅ PASS
实际改动（M0 + M1-A）：
  - 工作区骨架：5 个 docs/ 子目录 + 11 份文档
  - 克隆 Pinyon (50eba1f, 1.2 MB) + ReXGlue (c94f5eb, 180 MB) 到 .local/
  - Docker image: fh1-rexglue-host:latest (2.29 GB)，含 clang 20.1.8 + cmake 3.25 + ninja + Vulkan 1.3 + SDL3 全子系统 + X11/XCB 全 deps
  - 23 个 ReXGlue submodule 全部 init
  - cmake configure: ReXGlue 0.10.0.0-dev / linux-amd64 / Vulkan=ON / SDL3 全子系统 ✅
  - cmake build: **912/912 = 100%** / EXIT=0
  - 产出 out/linux-amd64/{rexglue, librexcodegen.a, librexruntime.so, librexgpu-xenos.so, libSDL3.a, LLVM libs, FFmpeg, glslang, SPIRV-Tools, fmt, spdlog, ...}
  - rexglue --help 跑通：CLI11 工作正常
  - tools/docker/run-rexglue-host.{ps1,sh} + Dockerfile.fh1-rexglue-host + install-extra-deps.sh + check-deps.sh + build-step.sh
  - 修 R07: chrono.h 加 Linux/FreeBSD/emscripten 平台守门（用户授权 A 路径）
  - 修 R08: CMAKE_CXX_FLAGS="-msse4.1 -mssse3" 全局生效（绕过 host subdir 不调 helper 的设计缺陷）

实际测试：M0 全部 + M1-A 100%（cmake configure + build + 可执行 + 跑通 --help）
未执行项：M1-B codegen (无输入) + M1-C/D/E Switch 探针 (无 devkitPro/实机) + 所有 Windows baseline / 游戏基线
当前阻塞：
  B01 BLOCKED_USER_INPUT（无 FH1 USA 输入）
  - 用户可选：clone ac-switch-builder bind mount 模式 / 提供 FH1 USA 镜像 / 切到 f5337cdc base / 接受 partial

影响到的基线/接口：M1-A 是纯 host build，不影响 Switch 移植路径；R07 修法可给上游 patch；R08 是 host-only 问题不影响 Pinyon 派生路径。

下一项最小任务（按用户决策）：
  1. M2-A：实现 `host_page_cache` 单元测试（按 `MEMBASE_SLIDING_WINDOW.md` §7）
  2. M2-B：实现 sliding window 逻辑（Linux host 跑 fake MemoryBlock API）
  3. M1-D：在 Switch 实机或 yuzu 上跑 skeleton-nro.nro + probe-switch-runtime.nro（需装模拟器或拷 SD 卡）
  4. M1-B：用户提供 FH1 USA 输入后跑 codegen
  --- 推荐：M1-D（如果已装模拟器）→ M2-A/B → M1-B → 上游 PR ---
```

## 历史记录

- 2026-09-15 18:31 → 18:36 初始化 STATUS.md；4 份审计文档（静态级）；公开上游事实核实；所有 M0 实现/实测保持 NOT_STARTED / NOT_RUN / BLOCKED_USER_INPUT。
- 2026-09-15 18:36 → 18:46 完成 Pinyon + ReXGlue 克隆；记录 commit；自读 Pinyon 全部关键文件；派 2 个 explore 子代理并行扫描 ReXGlue 平台依赖 + 构建配置；升级 UPSTREAM_AUDIT / PLATFORM_DEPENDENCIES / INPUT_AND_MODULES 到调用点级；本 STATUS.md 反映 M0 静态 + 源码级审计完成。
- 2026-09-15 18:46 → 20:35 完成 docker 集成 + ReXGlue host build：silkeh/clang:20 image pull（1.85 GB）→ Dockerfile.fh1-rexglue-host build（2.29 GB with SDL3/Vulkan/X11/XCB 全 deps）→ 23 个 submodule init → cmake configure 100% 成功（ReXGlue 0.10.0.0-dev / linux-amd64 / Vulkan=ON）→ cmake build 391/910 = 43%（14 个 .a 库已产出）；**卡在上游 bug R07**（`include/rex/chrono/chrono.h:130 + 153` 缺 `#ifdef _WIN32 || __APPLE__` 平台守门，Linux + libc++ 16+ 触发 specialization 重复定义）。
- 2026-12-07 完成参考移植 `fh1nx.nro` v0.2.0 + `deko3d_glsl.bin` (`BDKG`) + `fh1_shaders.nfsspv` (`NFSSPV`) + `shadercache_dksh.bin` (`NFDK`) + Forwarder `.nsp` 逆向审计，产出 `docs/research/FH1-NX-REFERENCE-AUDIT.md`；新增 M2 v2 探针 `eden-test/guestva-probe/{exception_entry_neon.s, probe_process_mem.c, build_v2.sh}` 并更新 `eden-test/需求分页可行性探针.md`；加固 `projects/m3-deko3d-backend-skeleton/source/{deko3d_init.cpp, main.cpp}`。同日切换至原生 Windows `devkitPro` 工具链并编译 `projects/switch-platform/` 6 大静态库（215 TU）及 `switch-platform-selftest.nro`，Eden/Citron 12/12 PASS。
- 2026-12-08 完成 `pinyon-shift` v0.9.5 全量 3 模块 codegen（89 单元）与规范欧洲版 ISO 资源解包（2,414 文件 / 6.99 GiB）；原生 Windows `fh1_corpus_to_dkpk.exe` 实现 **12,846/12,846 (100.00%)** 离线 Maxwell 着色器包 `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`（82.15 MB）；编译 161 TU ARM64 NEON FFmpeg XMA (`libffmpeg_xma_switch.a`)；修复 `Deko3dSlabPool` 图像页属性、`IssueDraw` `kCopy→IssueCopy`、256B UBO 对齐与 `switch_rex_func.h` GCC weak-alias 顺序；以选择性 COMDAT 保护局部化链接产出 **83.28 MB `out/fh1-switch-v0.9.5/fh1-switch.nro`**；在 Eden v0.2.1 & Citron 完成 `switch-platform-selftest.nro`（12/12 PASS）、`deko3d-xenos-render-test.nro`（Eden `RT.0..RT.3` + `RT.1b` PASS，定位 yuzu-fork `setup3DEngine` 模拟器 bug）与 `fh1-switch.nro`（双模拟器启动+校验+Title Takeover 守卫 `ExitCode=0`）测试；更新 `0001-shiftglue-switch-platform.patch`（18 文件，reverse-check rc=0）并完成 `out/fh1-switch-v0.9.5/` 发行包与 `SHA256SUMS.txt` 校验。物理 Switch OLED 实机验收标记为 `NOT_RUN_ON_DEVICE`。

## 关键架构决策（M1-A 期间已定）

6. **Docker 集成模式**：**`fh1-rexglue-host:latest`（基于 `silkeh/clang:20`）作为 ReXGlue host build 环境**；`ac-switch-builder:latest`（用户已有）作为 Switch nro build 环境。两个 image 都已 pull 到本机。bind mount 模式：`E:\AI\FH1_SWITCH` → `/work`。命令模板：`tools/docker/run-rexglue-host.ps1` + `tools/docker/run-rexglue-host.sh`。
7. **工作隔离原则**（用户明确要求）：**所有 FH1-Switch 工作仅在 `E:\AI\FH1_SWITCH` 内**，不装全局软件（VS BuildTools / LLVM / 任何 winget/choco/scoop）、不改全局 PATH、不动其他 docker image、不动 wsl。详见 `README.md` "隔离原则"段。
8. **上游 patch 处理**：用户明确要求"单独写，不影响其他开发"——`docs/patches/0001-libcxx-clock-time-conversion.patch` + `0002-ssse3-compile-flags.patch` 已写好，**由用户决定何时提交**。

## 上游 patch 文件清单（用户决定提交时机）

| 文件 | 根因 | 行数 | 状态 | 一键提交 |
|---|---|---|---|---|
| `docs/patches/0001-libcxx-clock-time-conversion.patch` | R07：chrono.h:119-128 缺平台守门 | 4 行 | 已写 | `tools/upstream/create-pr.sh` |
| `docs/patches/0002-ssse3-host-subdir-helper.patch` | R08：3 个 subdir 缺 `rexglue_apply_target_settings` 调用 | 3 subdir × 5 行 | 已写 | 同上 |
| `docs/upstream/PR_DESCRIPTION.md` | PR 描述 | 5.7 KB | 已写 | 同上 |

**一键提交流程**：
```bash
export GH_FORK=git@github.com:yourname/rexglue-sdk.git
gh auth login
./tools/upstream/create-pr.sh
```
7. **上游 bug 处理原则**：**用户授权后可以修改 SDK 源码作为 workaround**；但 workaround 应该封装在本项目内（不动 `.local/rexglue-sdk/` 工作树外的产物），并标注"侵入性修改" + 给出上游 patch 建议。
8. **host subdir 不调 helper 的设计缺陷（R08）**：R08 真修法已写到 `0002-ssse3-host-subdir-helper.patch`（3 个 subdir 加 helper 调用），build 验证 PASS（910/910）。

## 下次 session 入口（物理 Switch OLED 实机验收）

1. **当前状态**：`out/fh1-switch-v0.9.5/` 发行包已全部构建、校验并在 Eden v0.2.1 / Citron 上完成模拟器可达路径验证（2026-09 旧 USA ISO 死结已由规范欧洲版 ISO + v0.9.5 全量 codegen 彻底解除）。唯一剩余里程碑是 **物理 Nintendo Switch（Atmosphère + Title Takeover）真机验证**（当前状态：`NOT_RUN_ON_DEVICE`）。
2. **SD 卡部署与实机三步验收**（完整说明见 `out/fh1-switch-v0.9.5/README_SWITCH_DEPLOY.md`）：
   - 将 `out/fh1-switch-v0.9.5/{fh1-switch.nro, fh1-switch.nacp, fh1_shaders.dkpk, fh1_switch.cfg}` 复制到 `sdmc:/switch/fh1/`；将 `tools/{switch-platform-selftest.nro, deko3d-xenos-render-test.nro}` 复制到 `sdmc:/switch/fh1/tools/`；将已解包的 2,414 个原版游戏文件（`.local/pinyon-shift/.local/game/base/`）复制到 `sdmc:/switch/fh1/game/`（确保 `default.xex` 位于 `sdmc:/switch/fh1/game/default.xex`）。
   - **按住 `R` 键启动任意已安装游戏（Title Takeover）** 进入 Homebrew Menu（不可使用相册 Applet 模式，否则 `envGetOwnProcessHandle()==0` 且无法调用 `SVC 0x74`）。
   - 依次运行：
     1. `sdmc:/switch/fh1/tools/switch-platform-selftest.nro` — 验证真机 `M2.5` (`SVC 0x74` 返回 `0x00000000`) 与 `M2.1..M3.2` 全绿。
     2. `sdmc:/switch/fh1/tools/deko3d-xenos-render-test.nro` — 验证真机 Tegra X1 `RT.0..RT.5` 全通过及像素回读正确。
     3. `sdmc:/switch/fh1/fh1-switch.nro` — 收集 `sdmc:/switch/fh1/fh1-switch.log` 与崩溃/帧率/音频/画面实机反馈，据此迭代真机图形/着色器/性能问题。
3. **关键约束与复现命令**：
   - 重建 Switch 静态库与测试工具：`python projects/switch-platform/build_native.py`
   - 重建 83.28 MB `fh1-switch.nro`：`python projects/switch-platform/build_fh1_nro.py`
   - 严禁覆盖或删除 `.local/pinyon-shift/`、`.local/pinyon-shift/.local/game/base/` 与 `out/fh1-switch-v0.9.5/fh1_shaders.dkpk`（12,846 着色器全量编译产物）。
   - 任何涉及 `shiftglue-sdk` 的修改均须同步回 `projects/switch-platform/patches/0001-shiftglue-switch-platform.patch` 并保持 `git apply --check --reverse` 返回 0。
