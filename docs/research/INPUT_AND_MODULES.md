# INPUT_AND_MODULES — 输入版本与模块核验清单（M0）

> 状态：M0 / T01 / T02 — **已取回 `config/supported-dumps.json` 原文**
> 创建：2026-09-15（M0 第一版 未取回原文）→ 升级 2026-09-15（M0 第二版 已取回原文）
> 数据来源：`.local/pinyon-shift/config/supported-dumps.json`（Pinyon commit `50eba1f05b4cf027296effe7ad345af5661249e3`）
> 状态词典：见 `UPSTREAM_AUDIT.md` 顶部

## 1. 现状

| 字段 | 实际值 |
|---|---|
| 用户是否提供 FH1 USA 基础零售盘 | **未确认**（请向用户询问） |
| 本机是否存在 ISO/XEX/已校验文件 | **否**（`BLOCKED_USER_INPUT`） |
| 已运行过 `setup-preview.ps1 -VerifyOnly` | **否**（`NOT_RUN`） |
| 已获取主模块 SHA-256 | **是**（CONFIRMED_SOURCE，已取回 [S13] 原文） |

## 2. 上游支持的输入（CONFIRMED_SOURCE，全部来自 `supported-dumps.json`）

来自 `.local/pinyon-shift/config/supported-dumps.json`：

### 2.1 Dump 元数据

| 字段 | 上游值 | 状态 |
|---|---|---|
| Dump ID | `forza-horizon-usa-ms-2505-retail-base` | CONFIRMED_SOURCE |
| 状态 | `locally_verified_not_redump_hash_matched` | CONFIRMED_SOURCE — 注意：**不是** redump 哈希，是 Pinyon 自己维护的"locally verified" |
| 平台 | Xbox 360 | CONFIRMED_SOURCE |
| 地区 | USA | CONFIRMED_SOURCE |
| serial | `MS-2505` | CONFIRMED_SOURCE |
| Title ID | `4D5309C9` | CONFIRMED_SOURCE |
| 语言 | 18 种：English / Japanese / French / German / Spanish / Italian / Dutch / Portuguese / Swedish / Norwegian / Danish / Finnish / Chinese / Korean / Polish / Russian / Czech / Hungarian | CONFIRMED_SOURCE |

### 2.2 镜像哈希

| 字段 | 值 | 单位 |
|---|---|---|
| ISO size | `8738846720` | 字节 ≈ **8.14 GiB** |
| ISO SHA-256 | `83DFC7D0B58B804232385DE6F794D9ACB92B89A37CF13DA14B824B286C824490` | — |

### 2.3 提取元数据

| 字段 | 值 |
|---|---|
| 工具 | `extract-xiso` |
| skip system update | `true` |
| file count | `2400` |
| size bytes | `7221319555` ≈ **6.73 GiB** |

### 2.4 三个 XEX 模块哈希（**关键**）

| guest_path | role | size bytes | SHA-256 |
|---|---|---|---|
| `default.xex` | **entrypoint**（主 XEX） | `20856832` ≈ 19.9 MB | `DB40DF605ADE49A612B35A7A24C38F6004BCB17A88ED6B48288DE16DF9E3987C` |
| `SpeechFacade_default.xex` | candidate_module（facade） | `2138112` ≈ 2.04 MB | `D54F6AAE6AE2FD6DA9B8C37D48F0A6BB295CAA18AD82D0D9DF66026141A41594` |
| `XMediaFacade_default.xex` | candidate_module（facade） | `2662400` ≈ 2.54 MB | `ED285BEEFEAFCDC90CF64D6085D19C874E3F1E15072C12CDF9BA2237C88E2CE5` |

### 2.5 Repository Policy（来自 `repository-policy.json`，与本工程相关）

| 字段 | 值 |
|---|---|
| `match` | `exact_sha256_and_size` |
| `unknown_dump_action` | `reject` |
| `system_update_extraction` | `skip` |
| `original_input_mutation` | `never` |
| `max_public_file_bytes` | `5242880` (5 MiB) |
| `forbidden_extensions` | `.iso` `.xex` `.live` `.pirs` `.stfs` `.exe` `.dll` `.pdb` `.dmp` `.etl` `.trace` `.obj` `.lib` `.zip` |
| `forbidden_path_segments` | `.local` `.legal` `private` `references` `assets` `game` `generated` `sdk` `build` `out` |
| `forbidden_file_name_patterns` | `^TU_` |
| `forbidden_magic_ascii` | `XEX2` `MZ` |

→ 本工程的所有公共提交**必须**遵守此 policy（与总纲 17 章一致）。

## 3. 三个生成模块的依赖关系（CONFIRMED_SOURCE）

来自 `cmake/PinyonShiftRexGlue.cmake:102-112` + `.local/pinyon-shift/config/rexglue/pinyon_shift_manifest.toml`：

| 模块 | codegen 输入 | codegen 输出目录 | includes |
|---|---|---|---|
| `default` (主 XEX) | `.local/game/base/default.xex` | `.local/generated/default/` | `analysis/main-xex.toml` (15168 B) |
| `speech` (SpeechFacade) | `.local/game/base/SpeechFacade_default.xex` | `.local/generated/speech/` | `analysis/speech-facade.toml` (380 B) |
| `xmedia` (XMediaFacade) | `.local/game/base/XMediaFacade_default.xex` | `.local/generated/xmedia/` | `analysis/xmedia-facade.toml` (435 B) |

**CMake 强制**：`cmake/PinyonShiftRexGlue.cmake:102-112` 在 configure 时对三个 `sources.cmake` 做 FATAL_ERROR 检查：
- 缺 `default/sources.cmake` → FATAL_ERROR "Local generated source is missing"
- 缺 `speech/sources.cmake` → FATAL_ERROR
- 缺 `xmedia/sources.cmake` → FATAL_ERROR

**为何三个都必须到位**：总纲 3.1 + `config/rexglue/pinyon_shift_manifest.toml` 注释明确：
> M4 route trace 20260714T163417Z proves the campaign loads SpeechFacade and immediately dispatches its registered code. M2 trace 20260713T210328Z proved the same behavior for XMediaFacade during front-end video playback.

→ 三个模块在游戏运行期都被实际使用（主流程 + 战役 + 开场视频），不能只搬主 XEX。

## 4. 输入核验流程（待执行）

来自 `tools/setup-preview.ps1` + `docs/BUILDING.md`：

```powershell
# Pinyon 主仓库（上游）命令，本工程不重复实现：
Set-Location .local/pinyon-shift
$IsoPath = "D:\GameDumps\FH1\your-disc.iso"
if (-not (Test-Path -LiteralPath $IsoPath)) {
    throw "Local game input is missing."
}
.\tools\setup-preview.ps1 -IsoPath $IsoPath -VerifyOnly
```

**本轮未执行**（NOT_RUN）：

| 项 | 状态 |
|---|---|
| `git clone` Pinyon | ✅ 已完成（`50eba1f`） |
| `git rev-parse HEAD` 记录精确 commit | ✅ 已记录到 `docs/research/upstream-sources/PINYON_COMMIT.txt` |
| 找到合法 FH1 USA 镜像 | ⛔ BLOCKED_USER_INPUT |
| `setup-preview.ps1 -VerifyOnly` | ⛔ NOT_RUN（无输入 + 无 Pinyon Windows 工具链） |
| 记录主模块 + facade 模块的精确 SHA-256 与大小 | ✅ 已记录（CONFIRMED_SOURCE，来自 supported-dumps.json） |

## 5. 哈希表（本轮已填）

```text
# 等 Pinyon supported-dumps.json 原文取回后填以下字段：
main_module_filename     = default.xex
main_module_size_bytes   = 20856832
main_module_sha256       = DB40DF605ADE49A612B35A7A24C38F6004BCB17A88ED6B48288DE16DF9E3987C
speech_module_filename   = SpeechFacade_default.xex
speech_module_size_bytes = 2138112
speech_module_sha256     = D54F6AAE6AE2FD6DA9B8C37D48F0A6BB295CAA18AD82D0D9DF66026141A41594
xmedia_module_filename   = XMediaFacade_default.xex
xmedia_module_size_bytes = 2662400
xmedia_module_sha256     = ED285BEEFEAFCDC90CF64D6085D19C874E3F1E15072C12CDF9BA2237C88E2CE5
iso_size_bytes           = 8738846720
iso_sha256               = 83DFC7D0B58B804232385DE6F794D9ACB92B89A37CF13DA14B824B286C824490
extracted_size_bytes     = 7221319555
extracted_file_count     = 2400
```

## 6. Switch 项目对输入的特殊处理

| 关注点 | Switch 移植必须做的 |
|---|---|
| 输入路径 | 永远不进入本工程公共提交；用 libnx 的 `sdmc:` 路径或自定义 mount path |
| 哈希校验 | Switch 上 `sha256` 可以走 `mbedtls_md_file` 或 Switch native hash API |
| 提取工具 `extract-xiso` | Switch 端**不需要**——因为 codegen 在 host 完成（Win/Linux），Switch 上只跑生成的 C++ + ReXGlue runtime + deko3d backend |
| Pinyon `setup-preview.ps1` | Switch 项目**不调用**——这是 Pinyon Windows host 的脚本 |
| Codegen 输出位置 | Switch 项目**沿用** `.local/generated/{default,speech,xmedia}/`（Pinyon 已用）；但 codegen 跑在 host，不在 Switch 上 |
| Facade SHARED → STATIC | `cmake/PinyonShiftRexGlue.cmake:227` 改 `SHARED` 为 `STATIC`（Switch Homebrew 不能 dlopen） |

## 7. 分发与法律边界（重申）

来自 `docs/LEGAL.md` + `THIRD_PARTY_NOTICES.md` + `config/repository-policy.json` + 总纲 1.4 / 2.3 / 17：

- ❌ 不得把 ISO / XEX / 资源 / 生成翻译代码 / 完整游戏二进制 提交到本仓库
- ❌ 不得把 `supported-dumps.json` 白名单改宽松
- ❌ 不得把核验函数改成永远成功
- ❌ 不得把用户存档/密钥/崩溃转储/路径泄露到公开发布包
- ✅ 输入路径不进入任何公开发布物
- ✅ 用户本地构建步骤与设备/启动模式在最终本地交付说明里单独列（总纲 17.3）
- ✅ Repository policy 的 `max_public_file_bytes = 5242880` (5 MiB) 是公共文件硬上限

## 8. 下一步（依赖用户输入）

| 选项 | 用户操作 | 产出 |
|---|---|---|
| A | 提供 FH1 USA 基础零售盘本地路径（SHA-256 匹配 `83DFC7D0...`） | 解除 `BLOCKED_USER_INPUT`；可尝试 `setup-preview.ps1 -VerifyOnly`（**M0 不强制执行 Windows 预览构建**） |
| B | 暂不提供输入 | 维持 `BLOCKED_USER_INPUT`；继续做不依赖输入的源码级审计与平台依赖研究 |
| C | 撤回 M0 游戏基线，仅做 M0 的审计部分 | 不变 STATUS.md 的"M0 审计"项；M0 "Windows baseline" 标记 NOT_RUN |

> **强烈建议**：在用户决策之前，本项目**不执行任何 setup-preview.ps1**，不下载任何 FH1 镜像，不接受任何"Pinyon 自带的 sample XEX"路径作为输入——这一切都违反 [S01][S11][S13] 的明确边界。

## 9. 术语澄清

- **dump** = Xbox 360 镜像的完整副本（ISO 格式）
- **XEX** = Xbox 360 Executable（Xbox 360 的可执行文件格式）
- **guest XEX** = 被重编译的 XEX（Xbox 360 二进制）→ 生成 `*_recomp.{N}.cpp`
- **facade XEX** = `SpeechFacade_default.xex` + `XMediaFacade_default.xex`，被主 XEX 动态加载的模块
- **codegen output** = `<manifest_dir>/generated/<xex_stem>/`，含 13 类文件（见 `UPSTREAM_AUDIT.md` §4.4）
- **Redump** = 第三方游戏哈希数据库；Pinyon 不依赖 Redump
- **"locally_verified_not_redump_hash_matched"** = Pinyon 自维护哈希，未与 Redump 对齐