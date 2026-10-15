# FH1-Switch 开发文档包：从这里开始

> **最近更新**：2026-09-18（v2.x 增量状态）
>
> 这是项目第一轮启动指令的入口文档。如果你正在接手这个工程：
> 1. 先读本文件了解历史边界
> 2. 再读 `STATUS.md` 了解**当前**的 milestone / 风险 / 阻塞状态
> 3. 关键入口：`docs/research/M3-COMPLETE-ROADMAP.md`（GPU / shader 完整路线图）
> 4. 所有 ADRs 在 `docs/decisions/`
> 5. agent memory 在 `~/.minimax/agents/mavis/memory/MEMORY.md`（下次冷启动会读）

## 当前快照（2026-09-18）

| 维度 | 状态 |
|---|---|
| **M0 审计** | ✅ 100% PASS |
| **M1 docker + 探针** | ✅ A/C/D/E 全部 PASS；B（codegen 实测）= BLOCKED on B01 |
| **M2 membase** | ✅ A/B/v2 100% PASS；C = BLOCKED on real Switch |
| **M3 GPU/Shader** | ✅ **A/B/C/D 全部 PASS**（含 M3-C→M3-D full nro demo 端到端跑通）|
| **M4 菜单整合** | ⏳ MOCK 已出（m4-menu-mock.nro 256 KB）；**真集成** = BLOCKED on M1-B |
| **M5–M9** | NOT_STARTED（依赖 M1-B） |
| **上游 PR** | https://github.com/rexglue/rexglue-sdk/pull/444 OPENED |
| **docker 镜像** | `fh1-rexglue-host:latest`（2.35 GB）+ `ac-switch-builder:latest`（2.79 GB） |
| **可玩的 .nro** | skeleton-nro / probe-switch-runtime / clear-demo / hello-triangle / full-demo / m4-menu-mock（6 个） |
| **总工程** | 335 entries in SHA256SUMS.txt all clean，10 ADRs，agent memory 14 个 FH1 entry |

详见 `STATUS.md`。

---

# FH1-Switch 开发文档包：从这里开始

版本：2026-09-15 / v1.0（原始 M0 启动版）

## 包内文件

| 文件 | 用途 |
|---|---|
| `FH1_SWITCH_DEVELOPMENT_PLAN.md` | 开发总纲，包含事实核验、工程布局、技术路线、UI 和 M0～M9 验收 |
| `AGENTS_SWITCH.md` | 编码 Agent 的工程约束，须先与真实仓库规则核对 |
| `STATUS.template.md` | 初始状态模板，全部实现/实测状态从未执行开始 |
| `STATUS.md` | **当前**里程碑状态（每次 session 更新） |
| `START_HERE.md` | 本说明和第一轮启动指令 |

这些是开发文档，不包含 FH1 源码、游戏资源、构建脚本实现或可玩的 Switch 程序。

## 放置方式

在真实 Pinyon Shift 工作区中放入开发总纲和 `AGENTS_SWITCH.md`。先检查已有文件，避免覆盖同名改动。

仓库原有 `AGENTS.md` 必须保留并先读；本包不通过覆盖它来改变上游规则。只有确认不冲突后，才将适用条款合并或在任务中明确要求阅读 `AGENTS_SWITCH.md`。

尚无 `STATUS.md` 时，可将 `STATUS.template.md` 复制为 `STATUS.md`。已有状态文件时只做合并，保留原有证据和历史记录。

文档的工程目录树是目标设计，不要求一次性建完全部目录。

## 交给 Codex 的第一段话

```text
请阅读当前工作区的真实 AGENTS.md、README.md、构建文档，
以及 FH1_SWITCH_DEVELOPMENT_PLAN.md、AGENTS_SWITCH.md 和 STATUS.md。
先检查文件是否存在和 git 工作区状态，不覆盖已有修改。

本轮执行 M0 的可执行部分：核实 Pinyon/ReXGlue 的版本、补丁、模块和平台依赖；
有匹配的用户本地输入及环境时，按上游流程建立 Windows 基线。
没有素材或硬件则明确标为 BLOCKED/NOT_RUN，继续不依赖它们的审计。

重点查 SSE/AVX、SEH、固定地址映射、Clang/C++ 运行库、线程、
GPU 接入点、Shader 路线，以及 speech/xmedia 模块依赖。
每条判断必须有真实文件/符号依据，未知项保留 UNKNOWN。

不全面改写引擎，不做完整 UI，不重写赛车物理，不绕过输入校验，
不编造 Switch 构建或实机成功记录。

最后交付：审计文档、实际测试结果、STATUS 更新、前三个阻塞点，
以及下一项最小的 Switch 工具链/能力探针任务。
```

## 本阶段应该拿到什么

应该拿到一份有真实版本和符号定位的审计，以及实际执行过的 Windows 结果或明确的阻塞说明。

不应该拿到一堆没有调用者的空接口、没有实测却写着“已支持 Switch”的 README，或修改白名单后强行通过的输入核验。

## 两条重要边界

Pinyon 当前明确承诺的是 Windows 预览，不是现成 Switch 移植。相关一手证据见总纲第 1 节及第 18 节。

30 FPS、动态分辨率和实验 60 FPS 是开发目标，不是性能保证。先通过工具链、地址空间和 GPU 探针，再投入完整游戏整合。
