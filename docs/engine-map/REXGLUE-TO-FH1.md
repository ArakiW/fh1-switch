# Engine map — ReXGlue modules ↔ FH1-Switch paths

> 把 ReXGlue 上游模块映射到本工程的具体推进位置。
> 详见 `docs/research/UPSTREAM_AUDIT.md` (顶层审计) 和 `PLATFORM_DEPENDENCIES.md` (调用点级)。

## Layer 1: ReXGlue core (不需 Switch 改动)

| ReXGlue 模块 | 作用 | FH1-Switch 状态 |
|---|---|---|
| `src/codegen/` (52 文件) | PPC → C++ 静态重编译 | ⏸ 准备：M1-B 等用户输入 |
| `src/rexglue/CLI/main.cpp` + commands/ | CLI 工具入口 | M1-A 验证：rexglue.exe --help 跑通 |
| `src/core/exception_handler.cpp` | 平台 SEH/SIGNAL 抽象 | R05 设计：Switch 走 `__Unwind_*` Itanium ABI |
| `src/core/host_page_cache` | ❌ **不存在**（这是本工程新建） | ✅ M2-A 实现 |
| `src/core/sliding_window` | ❌ **不存在**（这是本工程新建） | ✅ M2-B + M2-C v2 dirty bitmap + Linux fault handler demo |
| `src/system/xmemory.cpp` | guest backing 抽象 | M2 决定用 mmap 滑窗；Switch 端改用 `svcCreateMemoryBlock` |

## Layer 2: ReXGlue host build (`host_page_cache` + `sliding_window` + codec)

| ReXGlue 模块 | Linux x86_64 状态 | Switch (aarch64) 状态 |
|---|---|---|
| `rexcore` lib | ✅ build + test PASS（910/910） | ⚠️ 需 R08 fix（host subdir 调 `rexglue_apply_target_settings`） |
| `rexcodegen` lib | ✅ build PASS | 同上 |
| `rexruntime` lib + `rexgpu-xenos` plugin (vulkan) | ✅ build PASS | ⚠️ 需 deko3d backend (M3) |

## Layer 3: ReXGlue Switch port

| 模块 | 状态 | 备注 |
|---|---|---|
| `pinyon_shift_attach_rexglue` Switch wrapper | ⏸ 设计 | 框架层 helper（替换 SDL3 → libnx） |
| `rexglue_setup_switch_target` | ⏸ 待 M3 | 新增 helper（libnx + deko3d） |
| `rexgpu-deko3d` plugin | ⚠️ v0 skeleton .elf PASS（332 KB） | NSO 打包 v1 待修；Xenos→GLSL translator 待 M3-C |
| `rexgpu-deko3d` ABI 验证 | ⚠️ v0 ABI contract + deko3d device probe PASS | Eden GUI 跑通（`deko3d device created: yes`） |

## Layer 4: Switch homebrew shell

| 组件 | 状态 | 备注 |
|---|---|---|
| `skeleton.nro` (M1-C) | ✅ PASS in Eden | 196 KB，deko3d + libnx + nro format |
| `probe-switch-runtime.nro` (M1-E) | ✅ PASS in Eden | 192 KB，pthread + atomic + malloc + R05 |
| `m3-deko3d-backend-skeleton.elf` | ⚠️ v0 编译 PASS | 332 KB；NSO 限制 v1 修 |
| `hbmenu.nro` | ❌ **未装** | Eden 用户需自己装（推荐 Atmosphere 的 `hbmenu` 套件） |
| `atmosphere` (sysmodules) | ✅ 已装 | `Eden\user\sdmc\atmosphere\contents\` |
| Switch OS NAND dump | ✅ 已存在 | `Eden\user\nand\system\` |
| 23.0.0 固件 dump | ✅ 已配置 | `Eden\firmware\23.0.0\` |
| `prod.keys` | ✅ 已配置 | `Eden\keys\prod.keys` |

## 跨层依赖图

```
[Pinyon Shift host] --(fork)-> [FH1-Switch host wrapper]
                              |
                              v
                       [ReXGlue runtime]
                              |
            +-----------------+-----------------+
            |                 |                 |
       [rexcore]      [rexcodegen]      [rexruntime + rexgpu-xenos]
            |                 |                 |
            +-----------------+                 |
                              |                 |
                              v                 v
                       [host_page_cache]   [rexgpu-deko3d plugin]
                       [sliding_window]         (M3)
                              |
                              v
                       [Switch host ABI]
                       (libnx + deko3d + nro)
```

## 关键调用点

- `src/ui/rex_app.cpp:317` —— 唯一调用 `rex::system::LoadGpuPlugin`
- `include/rex/system/gpu_plugin.h` —— ABI 合同
- `src/graphics/plugin_main.cpp:36-51` —— factory entry（Switch 端需新写 deko3d 后端）
- `src/system/xmemory.cpp:319-348` —— guest backing（M2 目标）
- `src/codegen/manifest/` —— ReXGlue 编译 manifest（M1-B 入口）