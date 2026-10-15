# M1-D-host launch runbook

> 适用：在用户真实 Windows 桌面 session 启动 `pinyon_shift.exe` 加载 Forza Horizon (Europe dump, XEX2) 验证 host build 真集成。
> 不适用：headless / SSH / RDP-only session（Qt / D3D12 host 需要 GPU surface）。

## 1. 状态

| 项 | 状态 | 证据 |
|---|---|---|
| M1-A ReXGlue host build (docker) | ✅ PASS | `out/linux-amd64/rexglue` 912/912 build + `--help` 跑通 |
| M1-B ReXGlue codegen 实测 | ✅ PASS | Europe ISO → 620 文件 310 MB C++，3 XEX 全跑通 7m12s |
| M1-C Switch deko3d skeleton.nro | ✅ PASS | `skeleton-nro.nro` 196 KB，HOMEBREW 签名 |
| M1-D Switch 实机/模拟器跑 nro | ✅ PASS | Eden 0.2.1 GUI（详见 `M1-D-EDEN-RUNBOOK.md`） |
| **M1-D-host Pinyon Shift Windows host build** | ✅ **BUILD PASS** / ⏳ **RUNTIME 待用户 GUI 验证** | `pinyon_shift.exe` 103 MB（sha256 verified）, `.local\setup-state.json` ready；**唯一缺口** = 在 desktop session 真启动 exe 看是否进 codegen + D3D12 渲染 |

## 2. 桌面 session 启动步骤

### 2.1 一键启动（推荐）

从桌面 PowerShell（**有 display**）执行：

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass `
  -File E:\AI\FH1_SWITCH\projects\m1-d-host-launch\launch-fh1-desktop.ps1
```

helper 会：
1. 校验 `pinyon_shift.exe` / 4 个 DLL / `default.xex` / XEX2 magic
2. 校验 `build.json` 与 disk-side sha256 一致
3. 自动设置 `PINYON_SHIFT_GAME_ROOT=E:\AI\FH1_SWITCH\.local\game\base`
4. 用 `Start-Process` + tee stdout/stderr 启动 exe
5. 30 秒内若退出 → 立即打印 runtime.log tail 帮你定位
6. 30 秒后仍在 → 视为 boot 成功，wait for user close

### 2.2 手动启动（如果 helper 不工作）

```cmd
cd /d E:\AI\FH1_SWITCH\.local\pinyon-shift\out\build\win-amd64-release
set PINYON_SHIFT_GAME_ROOT=E:\AI\FH1_SWITCH\.local\game\base
pinyon_shift.exe
```

> **必须** 在 `out\build\win-amd64-release\` 目录下启动，否则找不到 sibling DLL（`rexruntime.dll` / `rexgpu-xenos.dll` / `pinyon_shift_*Facade_default.dll`）。

### 2.3 DryRun 模式（不动 exe，仅做 pre-flight + 打印）

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass `
  -File E:\AI\FH1_SWITCH\projects\m1-d-host-launch\launch-fh1-desktop.ps1 -DryRun
```

## 3. 预期 log 内容

启动后看 `E:\AI\FH1_SWITCH\.local\pinyon-shift\logs\runtime.log`，应该看到这些事件（按时间顺序）：

| 时间 | 事件 | 含义 |
|---|---|---|
| `0–1 s` | `paths.configured` | `game=E:\AI\FH1_SWITCH\.local\game\base`, config_schema=4, log=...runtime.log |
| `~1 s` | `logging.ready` | perf_csv 已设，renderer=d3d12 |
| `~3 s` | `runtime.setup.begin` | `gpu_plugin=xenos`, graphics/audio/input requested |
| `~5–8 s` | `xex.loaded` | `title_id=4D5309C9`（FH1 Europe title_id） |
| `~8 s` | `runtime.setup.complete` | memory/vfs/kernel/graphics/audio/input 全 = 1 |
| `~9 s` | `guest.launch.begin` | guest thread 即将 launch |
| `~10 s` | `guest.thread.prepared` | thread_id=... |
| `持续` | `guest.thread.exit` 或 no more events | 主菜单/loading screen 跑起来了 |

**codegen 输出** 在 `E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\` 已经预先存在（13 MB `pinyon_shift_init.cpp`）—— 启动时 host 直接 reuse，不会再跑 codegen。

**D3D12 渲染** 通过 `rexgpu-xenos.dll` 2.7 MB 完成；窗口内应该出现 FH1 的 splash / EGO / Turn 10 启动画面。

## 4. 失败模式对照

| 现象 | 原因 | 修复 |
|---|---|---|
| `pinyon_shift.exe` 没启动 / "找不到 DLL" | CWD 不在 build dir | 切到 `out\build\win-amd64-release\` 再启动 |
| `Unsupported configuration` 弹窗 | `pinyon_shift.toml` schema 不对 | 删 `E:\AI\FH1_SWITCH\.local\pinyon-shift\state_root\pinyon_shift.toml`（helper 会自动重建） |
| `D3D12 device creation failed` | 缺 Vulkan / D3D12 runtime / 没显卡 | 装最新 Windows GPU driver；Vulkan runtime from LunarG |
| 启动 30 s 内退出 / exit code ≠ 0 | 缺 DLL / VCRedist / crash on startup | helper 会自动 dump stdout/stderr/runtime.log tail |
| 窗口出现但黑屏 / 卡 splash | `rexgpu-xenos.dll` 解码失败 | 截屏贴图 + `user\log\` dump → M3 GPU 探针任务 |
| 出现菜单但 UI 卡住 | input backend 失败 | `pinyon_shift.toml` 改 `input_backend = "null"` 临时跳过 |
| Window opens, splash plays, but no rendering | 缺 deko3d-like host GPU backend | ReXGlue 0.10 + xenos plugin 必须有 D3D12 backend；Eden 0.2.1 已 PASS 这条路，但 host build 缺一两条 deko3d-only path |

## 5. 验证通过后的状态写入

如果一切正常（窗口出现 + splash + 菜单），在 desktop session 跑：

```powershell
@{
    m1_d_host_runtime = "PASS"
    validated_at_utc  = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    evidence          = @(
        "E:\AI\FH1_SWITCH\.local\pinyon-shift\logs\runtime.log: xex.loaded title_id=4D5309C9",
        "E:\AI\FH1_SWITCH\.local\pinyon-shift\logs\runtime.log: guest.thread.prepared"
    )
} | ConvertTo-Json |
    Set-Content -LiteralPath 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\runtime-state.json' -Encoding UTF8
```

我会读这个文件 + runtime.log 的事件序列，确认 M1-D-host runtime 状态从 BUILD PASS → **RUNTIME PASS**。

## 6. 不在范围内

- **deko3d Switch native shader pipeline** = M3-C（已 80% 端到端 PASS），不在这份 runbook
- **Eden 加载 FH1 NSP** = 需先做 XEX→NSP pack，独立任务
- **headless 自动化启动** = **永远做不到**（Qt / D3D12 需要 display），不要尝试 RDP / Xvfb 之类的 hack