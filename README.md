# FH1-Switch — Forza Horizon (Nintendo Switch Native Port)

> **《极限竞速：地平线（Forza Horizon 1）》Nintendo Switch 原生静态重编译移植工程**
> 基于 **ReXGlue SDK** + **Pinyon Shift** + 原生 **deko3d / libnx / ARM64 NEON** 后端构建。
>
> **免责声明**：本仓库**仅包含原创开源代码、构建脚本与工程文档**，不包含任何受版权保护的游戏资产、Xbox 360 映像、着色器二进制包或主机密钥。

---

## 当前版本亮点（v0.9.5 · Pass 34）

- **原生 1280×720（720P）高清输出**：掌机与底座模式均保持原生 720P 分辨率，完整支持 Joy-Con / Pro 手柄与系统截屏录屏。
- **原生 Maxwell GPU（deko3d）渲染管线**：
  - 支持 21,982 支预编译原生 Maxwell 着色器（AOT `.dkpk`）与 3D 色彩 LUT、动态日夜光影、车内驾驶舱仪表盘与后视镜。
  - Pass 32–34 全面修复白屏闪烁、车轮旋转折纸/底部尖刺（32-bit `0x00FFFFFF` 图元重启归一化）、小地图导航白块/隔帧闪烁、以及路人/对手车辆远景剔除闪烁。
- **ARM64 / NEON 原生性能优化**：
  - 去除客体访存多余 `volatile` 与循环屏障，配合高频函数 ARM64/NEON 原生接管（含 FMOD 音频混音与 128B 未对齐拷贝）。
  - Horizon 3 核无饥饿线程调度、4 路 ARM64 硬件 CRC32C 缓冲哈希、NEON 着色器缓存与 L1 纹理缓存。
- **游戏内实时快捷组合键（随时按 `L + R + 方向键`）**：
  - `L + R + ↑`：一键切换目标帧率模式（60 / 40 / 30 FPS）
  - `L + R + ↓`：实时开关日光阴影
  - `L + R + ←`：一键隐藏 / 显示界面 HUD（纯净拍照模式）
  - `L + R + →`：实时开关抗锯齿
- **FAT32 原生双 NSP 轻量化打包（`hacBrewPackLZ` LZ4 压缩，总计 6.19 GiB）**：
  - `1_ForzaHorizon_Base_Main.nsp`（2.62 GiB 主程序 + 着色器包）
  - `2_ForzaHorizon_Data_DLC.nsp`（3.57 GiB 独立数据 AOC DLC，存档与主程序完全解耦，后续升级仅需更新 1 号包）
  - 单文件均小于 4 GiB，FAT32 内存卡可直接拷贝并用 DBI / Tinfoil / Awoo 原生安装。
- **原生启动页**：内嵌 1280×720「由 ArakiW 敬献」启动页，启动 ~20 ms 即亮屏显示，着色器加载期间全程不黑屏。

---

## 核心工程目录

```text
FH1_SWITCH/
├── README.md                             # 项目说明
├── STATUS.md                             # 完整开发日志、Pass 演进记录与验证结果
├── projects/
│   ├── switch-platform/                  # Switch 原生平台层、deko3d 后端、构建与打包工具
│   │   ├── src/                          # deko3d 渲染器、纹理/RT 缓存、音频/输入/线程/内存/启动页
│   │   ├── tools/                        # AOT 着色器打包、VFS 索引生成、FAT32 双 NSP (LZ4) 打包脚本
│   │   ├── patches/                      # Pinyon Shift 平台适配补丁
│   │   ├── assets/splash_arakiw.png      # 原生启动画面
│   │   ├── build_native.py               # Switch 平台库与自测/渲染回归构建脚本
│   │   ├── build_fh1_nro.py              # FH1 Switch 主程序重编译与链接脚本
│   │   └── build_ffmpeg_switch.py        # XMA2 音频解码 FFmpeg 交叉编译脚本
│   ├── nro-slimming/                     # NRO 精简与符号扫描工具
│   ├── fh1-fxobj-extract/                # Xbox 360 着色器提取与分析脚本（仅源码）
│   └── m3-deko3d-backend-skeleton/       # 早期 deko3d 后端原型与自测骨架
└── docs/                                 # 架构决策（ADR）、上游审计与里程碑文档
```

> 详细技术进展、实测数据与各 Pass 验证记录见 [`STATUS.md`](STATUS.md)。

---

## 回归与验证（Pass 34）

| 验证项 | 结果 |
|---|---|
| `deko3d-xenos-render-test.nro`（RT.0–RT.12 GPU 像素读回回归） | **39 / 39 PASS** |
| `switch-platform-selftest.nro`（Eden / Citron 平台自测） | **34 / 34 PASS** |
| `hacBrewPackLZ --verify`（Base + DLC 双 LZ4 NSP 校验） | **ALL OK** |
| Ryujinx Vulkan 纯双 LZ4 NSP 实跑驾驶验证 | 双包挂载正常（`romfs2=1 cars=1`），画面无白块/无折纸车轮/无车辆闪烁，公路驾驶可达 58–60 FPS |

> 注：`hacBrewPackLZ` 压缩 NSP 需要支持 LZ4 NCA 节的现代运行环境（Atmosphère 实机、Ryujinx、Citron 正常；旧版 Eden v0.2.1 暂不支持 LZ4 压缩节）。

---

## 致谢

由 **ArakiW** 敬献。

感谢开源社区与上游项目的基石工作：
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)
- Pinyon Shift 社区与 [KazekiKitten/fh1-nx](https://github.com/KazekiKitten/fh1-nx) 提供的公开优化思路参考（本仓库全部实现均为 100% 净室 BSD-3-Clause 独立编写）
- [devkitPro / libnx / libdeko3d](https://github.com/devkitPro)
- [hacBrewPackLZ](https://gitlab.com/ismaellozanoperezserrano/hacbrewpacklz)
