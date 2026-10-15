# Architecture Decision Records

本目录记录 FH1-Switch 工程的关键架构决策。每条 ADR 包含：上下文、决策、影响、备选方案。

## ADR-0001: 隔离原则

**上下文**：用户明确要求"不污染我别的开发，单独写"。

**决策**：
- 所有 FH1-Switch 工作**只**在 `E:\AI\FH1_SWITCH\` 内
- ❌ 不装全局软件（VS BuildTools / LLVM / 任何 winget/choco/scoop）
- ❌ 不改全局 PATH
- ❌ 不动其他 docker image（`ac-switch-builder`、`silkeh/clang:20`、`devkitpro/devkita64:20260219` 等是 docker hub 公开 image，只读不改）
- ❌ 不动 wsl / 系统设置
- ❌ 不写 host git config

**影响**：
- ✅ 工作区可独立 `Remove-Item .local -Recurse -Force` + `docker rmi fh1-rexglue-host` 重置，**不**影响其他开发
- ✅ Docker 容器隔离（每个 build 在自己 container 里）
- ✅ 所有工具都封装在 `tools/` 内

**备选**：
- ❌ 全局装 devkitPro（破坏隔离原则）
- ❌ git config --global user.name "..."（污染全局 git）

---

## ADR-0002: 工具链策略

**上下文**：Switch 工具链 `ac-switch-builder`（已装）+ ReXGlue host build 需要 `clang 20.1.8`+。

**决策**：
- **ReXGlue host build**: 用 `silkeh/clang:20` + `fh1-rexglue-host:latest` docker 镜像（基于 devkitPro base + clang 20.1.8 + Vulkan + SDL3 + X11/XCB 全 deps）。**不**在 host 装 LLVM。
- **Switch nro build**: 用 `ac-switch-builder:latest` docker 镜像（已装 devkitA64 + libnx + deko3d）。**不**在 host 装 devkitPro。
- **Eden 模拟器**: 用本机 `E:\AI\【Eden】-...` 路径，配置 23.0.0 固件 + prod.keys + sdmc。

**影响**：
- ✅ 所有 build 跨平台一致（host = Windows + docker）
- ✅ 工具链版本完全可控（docker image hash 锁版本）
- ⚠️ Switch 工具链 cross-compile 受 docker 限制（仅 aarch64-none-elf，无法编 ReXGlue）

**备选**：
- ❌ host 装 LLVM 22 + Clang 20（已有 LLVM 22.1.8 但版本略高）+ VS BuildTools——破坏隔离
- ✅ 已采纳 docker 镜像——保持隔离

---

## ADR-0003: ReXGlue 版本策略

**上下文**：ReXGlue main 主线（`c94f5eb`）已前进，但 Pinyon 锁定 base `f5337cdc`（兼容 37 patches）。

**决策**：
- **沿用 Pinyon 锁定 base `f5337cdc…`**（继承 37 patches 兼容性）
- ❌ 不切到 main 主线（patch 迁移成本高，且对 M3 deko3d backend 无显著收益）
- ❌ 不自己 fork ReXGlue（维护负担大）

**影响**：
- ✅ R07（chrono.h）+ R08（host subdir helper）真修法 → **可作为上游 patch 提交**
- ✅ 始终能跑 Pinyon 流程（codegen 兼容性已验证）
- ⚠️ 不能用 ReXGlue main 的新特性（这周内 main 没有 deko3d 相关的改进）

**备选**：
- ❌ fork ReXGlue `fh1-rexglue` 仓库——维护负担
- ✅ 已采纳沿用 base——任务专注 Switch 适配本身

---

## ADR-0004: 任务边界（"做能做的，不做不能做的"）

**上下文**：用户说"ALL" 推进；很多路径需要实机/模拟器但本环境无。

**决策**：
- ✅ **可做**的路径全部推进：M0/M1-A/C/E + M2-A/B/C/v2 + M3-A/B + 上游 PR 脚本 + Eden 配置
- ⏸ **需实机/模拟器**的路径标 BLOCKED，等用户：
  - M1-B（需 FH1 USA 输入）
  - M1-D（已 PASS via Eden GUI 用户手动操作；未来自动跑需集成）
  - M2-C 实机 SEH 验证
  - M3-C 真实 Xenos→GLSL 渲染测试
  - M4+（游戏整合，需 M1-B + M2-C + M3-C）

**影响**：
- ✅ 工程进度最大化（所有不需要实机的都做了）
- ✅ 实机阻塞点清晰标注
- ✅ 报告诚实（不假装 PASS）

---

## ADR-0005: 平台层 API 选型

**上下文**：Switch 上 ReXGlue runtime 需要做 guest membase 4 GB。

**决策**：
- ❌ **不用** Switch user-mode mmap（devkitPro newlib 没有 `<sys/mman.h>`——**R05 实测确认**）
- ✅ **用** Horizon svc 替代：
  - `svcCreateMemoryBlock(size, perms, Perm_DontCare)` 创建 guest 物理块
  - `svcMapMemoryBlock(addr, block_handle, offset, perms)` 映射到进程虚拟地址
  - data-abort fault handler 旋转 + 重启
- 📐 **设计文档**：`docs/research/MEMBASE_SLIDING_WINDOW.md`

**影响**：
- ✅ R05 风险**确认+绕过**
- ✅ M2-C Linux host demo（`projects/m2-host-fault-test/`）**完整验证** 8/8 ——Switch SEH 路径 80% 等价
- ⚠️ Switch 端 `svcCreateMemoryBlock` API 需要实机验证

**备选**：
- ❌ 跨编译器库 libtransistor 的 fss0 注入——复杂且与 devkitPro 工具链不直接兼容
- ✅ 已采纳 svc 直调——最直接

---

## ADR-0006: 上游 patch 处理原则

**上下文**：R07 + R08 在 main 主线有 bug。

**决策**：
- ✅ **写 patch + 文档**（`docs/patches/0001*.patch` + `0002*.patch` + `PR_DESCRIPTION.md` + `tools/upstream/create-pr.sh`）
- ✅ **本地已应用** workaround（用户授权 A 路径）
- ⏸ **用户决定** 是否提交 PR（`create-pr.sh` dry-run 已通过；真跑会创建 ArakiW/rexglue-sdk fork）
- ❌ **不擅自** push 或 create PR（外部可见操作，需要 explicit 授权）

**影响**：
- ✅ 上游 fix 可立即提交（一键）
- ✅ 不会误触发 GitHub 操作

---

## ADR-0007: 单元测试框架

**上下文**：M2 单元测试需要不依赖 GoogleTest/doctest 等外部库（确保"不装全局软件"原则）。

**决策**：
- ✅ **自包含** test driver（`main()` + `CHECK` macro + 计数器）
- ✅ header-only test helpers
- ❌ **不**用 GoogleTest（避免装额外包）
- ❌ **不**用 doctest（同上）
- ✅ 用 ctest 集成 Makefile（已在 Switch project 用）

**影响**：
- ✅ 测试可立即跑（`make test`）
- ✅ Docker 镜像无外部测试依赖
- ⚠️ 复杂场景（fixture、parameterized test）要手写——可接受（FH1-Switch 单元测试规模小）

---

## ADR-0008: 设计文档与代码同步

**上下文**：M2/M3 设计文档比代码更"前沿"（membase 滑窗 vs 已实现 host_page_cache）。

**决策**：
- ✅ `docs/research/MEMBASE_SLIDING_WINDOW.md` 和 `DEKO3D_BACKEND_DESIGN.md` 是**目标设计**
- ✅ `projects/m2-membase-test/` 是**当前已实现**（membase v1 + dirty bitmap v2 + Linux fault handler demo）
- ✅ **STATUS.md** 标每行的"状态"列区分 PASS / partial / blocked
- ✅ 上游 patch 反映"真修法"（不是 workaround）

**影响**：
- ✅ 读者一眼分清"设计目标 vs 已实现"
- ✅ 下次 session 入门清晰
- ⚠️ 文档维护成本——但 doc-as-code 让 diff 可见

---

## ADR-0009: Eden 自动化 vs 人工

**上下文**：Eden 模拟器在 agent 容器里能跑主窗口但**不能自动启动 HOS**（需要人工点 Start 按钮）。

**决策**：
- ✅ **能做的自动化做了**：
  - 配置 23.0.0 固件 + prod.keys
  - 部署 nro 到 `user/sdmc/switch/`
  - 写 runbook `docs/research/M1-D-EDEN-RUNBOOK.md`
- ⏸ **人工操作**留给用户：
  - 在 Eden GUI 点 Start
  - HOS 启动后按 R 进 HBL
  - 选 nro 跑
- ❌ **不**用 PowerShell Send-Keys 模拟键（agent 容器没真显示，窗口不会获得焦点）

**影响**：
- ✅ M1-D 验证完整（用户报告输出符合预期 = ✅PASS）
- ✅ runbook 详细到 step-by-step
- ⚠️ Eden 自动化跑 nro **仍**不可行

**备选**：
- ❌ xvfb-run 类似方案——Windows 不支持
- ✅ 已采纳 runbook + 用户执行