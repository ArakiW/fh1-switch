# WINDOWS_BASELINE — Windows 参照构建与游戏基线（M0）

> 状态：M0 / T03 — **完全未执行**
> 创建：2026-09-15
> 结论：当前无法建立 Windows baseline，原因 = `BLOCKED_USER_INPUT` + 工具链未安装。
> 状态词典：见 `UPSTREAM_AUDIT.md` 顶部

## 1. 现状

| 字段 | 实际值 |
|---|---|
| 当前主机 OS | Windows（区域 cn，PowerShell） |
| 已安装 Pinyon 构建工具链 | **否**（未尝试；不主动安装，遵循"无 explicit 同意不安装软件"规则） |
| 已 clone Pinyon 工作树 | **否**（`NOT_RUN`，等用户授权） |
| 有 FH1 USA 合法输入 | **否**（`BLOCKED_USER_INPUT`） |
| Windows 构建基线 | `NOT_RUN` |
| Windows 游戏基线（菜单/驾驶/赛事/保存） | `NOT_RUN` + `BLOCKED_USER_INPUT` |

→ 本文档**不假装有 PASS/FAIL**，只列待执行的命令清单和预期产物。

## 2. M0 验收门槛（来自总纲 12 节）

> 至少完成菜单、驾驶、赛事和保存/恢复的基线尝试，每项有 PASS/FAIL/NOT_RUN。

→ 当前四项均为 `NOT_RUN`，**M0 游戏基线验收尚未启动**。继续做不依赖游戏输入的源码审计是允许的（总纲 M0 阻塞处理）。

## 3. 待执行的命令清单（仅作准备，未跑）

下列命令**仅记录**，**未执行**：

```powershell
# === 主机环境清单（5.1 节要求）===
$PSVersionTable.PSVersion
Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber
Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion
git --version
# 上游锁定工具版本（待 Pinyon 锁定表取回）

# === clone Pinyon 到本地工作区根（未授权） ===
# Set-Location E:\AI\FH1_SWITCH
# git clone https://github.com/arcanite24/pinyon-shift.git .local\pinyon-shift
# if ($LASTEXITCODE -ne 0) { throw "Clone failed; do not continue." }
# Set-Location .local\pinyon-shift
# git rev-parse HEAD | Out-File E:\AI\FH1_SWITCH\docs\research\upstream-sources\PINYON_COMMIT.txt

# === clone ReXGlue SDK 工作树 ===
# git clone https://github.com/rexglue/rexglue-sdk.git .local\rexglue-sdk
# Set-Location .local\rexglue-sdk
# git rev-parse HEAD | Out-File E:\AI\FH1_SWITCH\docs\research\upstream-sources\REXGLUE_COMMIT.txt

# === 输入核验（用户必须提供合法 FH1 USA 镜像）===
# $IsoPath = "D:\GameDumps\FH1\your-disc.iso"
# if (-not (Test-Path -LiteralPath $IsoPath)) {
#     throw "Local game input is missing."
# }
# .\tools\setup-preview.ps1 -IsoPath $IsoPath -VerifyOnly

# === 上游文档与 Windows baseline 流程请遵守 Pinyon 自身的 BUILDING.md，本项目不复制粘贴 ===
```

## 4. 主机环境清单字段模板（M0 完成时填）

```text
# os_version            =
# os_build              =
# gpu_name              =
# gpu_driver_version    =
# git_version           =
# powershell_version    =
# pinyon_locked_tool_versions =  (待 Pinyon release-toolchain.json 取回)
# pinyon_commit         =
# rexglue_base_commit   =
# patch_set_hash        =
# input_manifest_hash   =
# free_disk_gb_pre      =
# free_disk_gb_post     =
```

## 5. 构建产物 manifest（M0 完成时填）

来自总纲 5.5：

```text
# pinyon_commit                       =
# rexglue_base_commit                 =
# upstream_patch_hash                 =
# switch_patch_hash                   =
# input_manifest_hash                 =
# codegen_version                     =
# codegen_config_hash                 =
# compiler_version                    =
# target_triple                       =
# compiler_flags                      =
# libnx_version                       =
# deko3d_version                      =
# uam_version                         =
# shader_translator_version           =
# output_sha256                       =
```

## 6. 游戏基线四项验收表（M0 完成时填）

| 项目 | 命令/操作 | 结果 | 日志路径 | 备注 |
|---|---|---|---|---|
| 冷启动到菜单 | 上游 `.\tools\launch-preview.ps1` | NOT_RUN | — | 无输入阻塞 |
| 同一车辆静止观察 | 游戏内"自由漫游 → 选车 → 静止" | NOT_RUN | — | 无输入阻塞 |
| 固定路线高速驾驶 | 手柄按键脚本或人工操作 | NOT_RUN | — | 无输入阻塞 |
| 存档/恢复 | 游戏中触发保存 → 重启 → 读档 | NOT_RUN | — | 无输入阻塞 |

→ 当前所有单元格均 `NOT_RUN`。**禁止**填 PASS 或 FAIL 直到对应命令实际跑过。

## 7. 当前已发现 / 已登记的"已知问题"状态

总纲 1.3 提到历史问题（车辆抖动、碰撞、音频、镜头异常等）只作为**需要复测的历史线索**，**不要不经验证就写入当前已知缺陷**。

| ID | 描述 | 历史来源 | 本轮状态 |
|---|---|---|---|
| H01 | 车辆抖动 | Pinyon CHANGELOG 历史 | 待 Windows baseline 实测后重新登记 |
| H02 | 碰撞异常 | Pinyon CHANGELOG 历史 | 同上 |
| H03 | 音频异常 | Pinyon CHANGELOG 历史 | 同上 |
| H04 | 镜头异常 | Pinyon CHANGELOG 历史 | 同上 |

→ 在 §6 的四项实测跑完之前，H01–H04 **不得**写入 `STATUS.md` 的"已知缺陷"段；只能在历史表里标 `PENDING_RETEST`。

## 8. 当前阻塞（前三）

| 阻塞 ID | 描述 | 解除条件 |
|---|---|---|
| B01 | 无 FH1 USA 合法输入 | 用户提供 ISO 路径（`BLOCKED_USER_INPUT`） |
| B02 | 无 Pinyon / ReXGlue 源码 clone | 用户授权 clone（磁盘占用约 1–3 GB） |
| B03 | 无 Pinyon 构建工具链（Visual Studio + Windows SDK + Vulkan SDK / D3D12 + ReXGlue codegen 依赖） | 用户授权安装 |

## 9. 不做的事情（重申约束）

- ❌ 不下载 FH1 镜像（违反 [S01][S11][S13]）
- ❌ 不放宽 `supported-dumps.json` 白名单
- ❌ 不改核验函数为永远成功
- ❌ 不主动 winget/choco 安装工具链（无 explicit 同意）
- ❌ 不在 Windows 上跑 Switch ARM64 工具链
- ❌ 不把生成的 FH1 派生 C++ / 资源 / 二进制放进公共仓库
- ❌ 不编造 PASS / FAIL / 帧率 / 内存数字

## 10. 下一步动作（按依赖顺序）

1. **B02**：询问用户是否同意 clone Pinyon + ReXGlue 工作树到 `.local/`
2. **B03**：询问用户是否同意安装 Pinyon 构建所需 Windows 工具链
3. **B01**：询问用户是否拥有 FH1 USA 基础零售盘且愿意在本地核验（不要求把镜像搬上云/分享）
4. 三者任意解除后，本文档 §3–§6 的命令模板按顺序执行，结果写到对应单元格
5. 跑完后把本文件的最终值 mirror 到 `STATUS.md` 的"M0"行 + 版本指纹表