# FH1-Switch

> ReXGlue SDK (Xbox 360 → C++ static recompilation) + Pinyon Shift (host + launcher)
> 适配到 Nintendo Switch (deko3d / libnx) 的研究/移植项目。
>
> **本工作区是隔离项目**：所有源码、构建产物、docker 镜像都在 `E:\AI\FH1_SWITCH` 之内，
> 不会污染其他开发环境（不装全局软件、不改全局 PATH、不动其他 docker image / wsl 状态）。

## 项目状态

最近更新：**2026-09-18 13:39**（v0 重置 — M4 menu mock 闭环 + v36-pattern dual path 落地）

| 里程碑 | 状态 |
|---|---|
| M0 静态 + 源码级审计 | ✅ 100%（4 份调用点级审计文档 + 完整输入哈希表） |
| M1-A docker 内 ReXGlue host build | ✅ 100%（912/912 + `rexglue --help` 跑通） |
| M1-B codegen 实测 | ⛔ BLOCKED_USER_INPUT（无 FH1 USA 输入，user 确认"没光盘，别问了"） |
| M1-C Switch deko3d skeleton | ✅ PASS（nro 196 KB 已产出，Eden HBL 跑通） |
| M1-D Switch 实机/模拟跑 nro | ✅ PASS（Eden 0.2.1 GUI 跑通，user-driven） |
| M1-E Switch pthread/atomic/memory 探针 | ✅ PASS（nro 192 KB + R05 确认） |
| M2-A/B membase 测试 | ✅ 56/56 PASS |
| M2-C SEH fault handler（host demo）| ✅ 8/8 PASS（real Switch SEH BLOCKED on 硬件） |
| M3-A deko3d backend design | ✅ 9.8 KB design doc |
| M3-B skeleton plugin (.nso) | ✅ 45 KB NSO0 magic，3 PT_LOAD segments |
| M3-C Xenos→GLSL translator | ✅ **36/36** check PASS（5 个新 opcode：kCmp/kIf/kElse/kEndIf/kBranch） |
| M3-D v0 clear-demo | ✅ 256 KB nro |
| M3-D v1 hello-triangle（with shaders）| ✅ 264 KB nro |
| M3-C → M3-D 集成 seam | ✅ 真 `TranslateToGlsl()` + adapter + UAM → 512 B DKSH .dksh |
| M3-C → M3-D full nro demo | ✅ 260 KB nro（M3-C 真翻译的 fragment shader 跑 Switch）|
| M4 menu mock | ⏳ 256 KB nro（libnx console + deko3d 背景；**真集成** BLOCKED on M1-B）|
| M5–M9 | NOT_STARTED（依赖 M1-B）|
| 上游 PR | 🟢 https://github.com/rexglue/rexglue-sdk/pull/444 OPENED |

**关键工程产物**：
- 10 ADRs（`docs/decisions/`）
- 335 entries in `SHA256SUMS.txt` all clean
- 2 docker images：`fh1-rexglue-host:latest`（2.35 GB）+ `ac-switch-builder:latest`（2.79 GB）
- 6 个可跑的 .nro（skeleton/probe/clear/triangle/full-demo/menu-mock）

详见 [`STATUS.md`](STATUS.md)。

## 隔离原则（重要）

本工程**只**动 `E:\AI\FH1_SWITCH` 范围内的东西：
- ✅ 在 `E:\AI\FH1_SWITCH\.local\` 下 clone 上游仓库（Pinyon Shift + ReXGlue SDK）
- ✅ 在 `E:\AI\FH1_SWITCH\.local\rexglue-sdk\` 下安装 git submodule
- ✅ 新 docker image：`fh1-rexglue-host:latest`（独立命名空间）
- ✅ 新 docker container：`fh1-rexglue-host-tmp`（临时，安装新 lib 后即删除）
- ❌ 不安装 Visual Studio Build Tools / LLVM / 任何 winget / choco / scoop 包
- ❌ 不修改全局 PATH
- ❌ 不修改其他 docker image（`ac-switch-builder:latest`、`silkeh/clang:20`、`devkitpro/devkita64:20260219` 等是 docker hub 公开 image，只读不改）
- ❌ 不修改 wsl / 任何全局工具
- ❌ 不写 host git config（user.name / user.email / default branch 等）

如要"重置" FH1-Switch 项目到原始状态：
```powershell
# 仅删 FH1-Switch 自有产物（不影响其他开发）
Remove-Item 'E:\AI\FH1_SWITCH\.local' -Recurse -Force       # 删 clone 的仓库
docker rmi fh1-rexglue-host:latest                          # 删派生 image
# （可选）重启 docker desktop 清掉 fh1-rexglue-host-tmp 临时容器
```

## 工作区结构

```
E:\AI\FH1_SWITCH\
├── README.md                       # 本文件（项目入口）
├── STATUS.md                       # 当前状态 + 阻塞 + 决策 + 历史
├── AGENTS_SWITCH.md                # 上游工作流的 Agent 规则（本工程遵守）
├── FH1_SWITCH_DEVELOPMENT_PLAN.md  # 上游工作流总纲（10 milestones）
├── START_HERE.md                   # 上游工作流入口指南
├── STATUS.template.md              # STATUS.md 模板
├── SHA256SUMS.txt                  # 全部文档 SHA-256 校验
├── .gitignore                      # 隔离 .local/ + build 产物
├── docs\
│   ├── research\
│   │   ├── UPSTREAM_AUDIT.md         # 上游公开事实核查（调用点级）
│   │   ├── PLATFORM_DEPENDENCIES.md  # 平台依赖调用点表（Tier 1/2/3/4）
│   │   ├── INPUT_AND_MODULES.md      # 输入版本 + 模块哈希
│   │   └── upstream-sources\         # 原始 commit permalink + 文件摘录
│   ├── testing\
│   │   └── WINDOWS_BASELINE.md       # Windows baseline 验收模板
│   ├── decisions\                    # 关键架构决策（M0 + M1-A 已用）
│   ├── milestones\                   # M0/M1..M9 验收门槛追踪
│   ├── engine-map\                   # engine 模块 ↔ 游戏子系统的对应表
│   └── patches\                      # 上游 patch（R07 + R08 修复）
│       ├── 0001-libcxx-clock-time-conversion.patch
│       └── 0002-ssse3-compile-flags.patch
├── tools\docker\                   # Docker 集成脚本
│   ├── Dockerfile.fh1-rexglue-host   # 基于 silkeh/clang:20 的 ReXGlue host build 镜像
│   ├── run-rexglue-host.ps1         # Windows 端入口
│   ├── run-rexglue-host.sh          # 容器内入口
│   ├── install-extra-deps.sh        # 增量装 X11/XCB deps
│   ├── check-deps.sh                 # 验证 deps
│   └── build-step.sh                 # 单线程 build + 日志写回 host
└── .local\                          # 隔离的 git clone（不入公共提交）
    ├── pinyon-shift\                # Pinyon Shift 源码 + 37 patches
    │                                # commit: 50eba1f05b4cf027296effe7ad345af5661249e3
    └── rexglue-sdk\                 # ReXGlue SDK 源码 + 23 submodules
                                     # commit: c94f5ebdcb3c9d1a460ca48e04f9758448f8d518
                                     # 含本地 workaround: chrono.h + rexglue_helpers.cmake
```

## 如何 build（验证 SDK 整体可编译）

### 一次性：拉 + build docker image

```powershell
cd E:\AI\FH1_SWITCH
docker build -f tools\docker\Dockerfile.fh1-rexglue-host -t fh1-rexglue-host:latest .
```

第一次约 28 分钟（apt install clang/cmake/ninja/Vulkan/SDL3 全 deps）。
后续 layer cache 命中只需 30-60s。

### 增量：rebuild ReXGlue host

```powershell
cd E:\AI\FH1_SWITCH
.\tools\docker\run-rexglue-host.ps1 -BuildImage   # 仅当 Dockerfile 改了
# 或者增量 build：
.\tools\docker\run-rexglue-host.ps1              # cmake build 增量续编（已编过的 .a/.so cache 命中）
```

### 直接跑 docker 命令（脚本之外）

```powershell
# configure + build 一步到位
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' -w /work/.local/rexglue-sdk fh1-rexglue-host:latest bash -c '
  cmake -G Ninja -B out/build/cfg-x -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS="-msse4.1 -mssse3" -DCMAKE_C_FLAGS="-msse4.1 -mssse3" \
        -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_USE_VULKAN=ON \
        /work/.local/rexglue-sdk &&
  cmake --build out/build/cfg-x --parallel $(nproc)
'
```

`-DCMAKE_CXX_FLAGS="-msse4.1 -mssse3"` 是 workaround（绕过 host subdir 不调 helper 的 bug），
见 `docs/patches/0002-ssse3-compile-flags.patch`。

### 跑 `rexglue`

```powershell
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' fh1-rexglue-host:latest \
    /work/.local/rexglue-sdk/out/linux-amd64/rexglue --help
```

## 关键发现（M0 / M1-A）

详见 [`docs/research/UPSTREAM_AUDIT.md`](docs/research/UPSTREAM_AUDIT.md) §4 + [`docs/research/PLATFORM_DEPENDENCIES.md`](docs/research/PLATFORM_DEPENDENCIES.md) Tier 1/2。

**最重要的发现**：

1. **ReXGlue 主线 `c94f5eb` ≠ Pinyon 锁定 base `f5337cdc`**——Pinyon 锁旧 commit 是有意为之（37 patches 兼容性）。Switch 项目**先沿用 f5337cdc**。
2. **GPU plugin 是 runtime-loadable + 完美可替换**：唯一调用点 `src/ui/rex_app.cpp:317`，ABI 合同在 `include/rex/system/gpu_plugin.h`。Switch 端 host C++ 0 行修改即可新增 `rexgpu-deko3d.nso`。
3. **4 GB guest membase 在 Switch 上物理不可行**（`REX_MEMORY_SIZE 0x100000000ull` 在 `resources/templates/codegen/pch_h.inja:147`）—— 需要 Xenia 移动端滑窗 membase 策略。
4. **deko3d 约 80% 硬件特性**：未实现项包括 event sync / conditional render / transform feedback / sparse textures / fragment shader interlock 等 20+ 项。

## 上游 patch（待你决定提交）

两个 patch 文件已准备好：

- [`docs/patches/0001-libcxx-clock-time-conversion.patch`](docs/patches/0001-libcxx-clock-time-conversion.patch)（4 行修改 `include/rex/chrono/chrono.h`，根因 R07）
- [`docs/patches/0002-ssse3-compile-flags.patch`](docs/patches/0002-ssse3-compile-flags.patch)（1 行修改 `cmake/rexglue_helpers.cmake`，根因 R08）

由你决定何时/是否提交给 ReXGlue 上游。

## 下一步候选

1. **M1-D**：在 Switch 实机（或 yuzu）上跑 `skeleton-nro.nro` + `probe-switch-runtime.nro`——需要装模拟器（**不擅自装**）或拷到 Switch 的 `sdmc:/switch/` 目录
2. **M2-A**：实现 `host_page_cache` 单元测试（按 `docs/research/MEMBASE_SLIDING_WINDOW.md` §7）
3. **M2-B**：实现 sliding window 逻辑（Linux host 跑 fake MemoryBlock API）
4. **M1-B**：你提供 FH1 USA 输入后跑 codegen
5. **上游 patch 提交**：跑 `tools/upstream/create-pr.sh`（设置 `GH_FORK` 环境变量后一键 fork + push + PR）

## 上次 session 入口

读 `STATUS.md` 末尾"下次 session 入口"段，那里记录了不要重做的事 + 已缓存的 docker image / submodule / build dir。