# M0 / M1 / M2 / M3 验收门槛

> 本文件是 `FH1_SWITCH_DEVELOPMENT_PLAN.md` §12 验收门槛的工作区实例化。
> 详见 `STATUS.md` 的实时状态表。本文件**只**记录"完成"门槛。

## M0 — 版本、输入、Windows 基线和审计 ✅

| 产物 | 路径 | 状态 |
|---|---|---|
| 4 份调用点级审计文档 | `docs/research/{UPSTREAM_AUDIT,PLATFORM_DEPENDENCIES,INPUT_AND_MODULES}.md` + `docs/testing/WINDOWS_BASELINE.md` | ✅ 100% |
| Pinyon Shift 源码工作树 | `.local/pinyon-shift/` (commit `50eba1f05b4cf027296effe7ad345af5661249e3`, 142 文件 / 1.2 MB) | ✅ |
| ReXGlue SDK 源码工作树 | `.local/rexglue-sdk/` (commit `c94f5ebdcb3c9d1a460ca48e04f9758448f8d518`, 1330 文件 / 180 MB / 23 submodules) | ✅ |
| R07 + R08 上游 PR 脚本 | `docs/patches/{0001,0002}*.patch` + `tools/upstream/create-pr.sh` + `docs/upstream/PR_DESCRIPTION.md` | ✅ ready（gh CLI 已 login ArakiW） |

## M1 — Switch 工具链 / 能力探针

| 子阶段 | 状态 | 产物 |
|---|---|---|
| M1-A ReXGlue host build | ✅ 910/910 | `out/linux-amd64/rexglue` (4.4 MB) + `librexcodegen.a` (6.2 MB) + 18 个其他库 |
| M1-B codegen 实测 | ⛔ BLOCKED_USER_INPUT（需 FH1 USA ISO） | `tools/codegen/setup.sh`（ISO 校验 + extract + codegen）就绪 |
| M1-C Switch nro skeleton | ✅ 196 KB | `projects/skeleton-nro/skeleton-nro.nro` |
| M1-D Eden 模拟器跑 nro | ✅ **PASS**（Eden 0.2.1 GUI 验证） | 输出：`deko3d device created: yes` + pthread/atomic/malloc/R05 全 OK |
| M1-E Switch pthread/atomic/memory 探针 | ✅ 192 KB | `projects/probe-switch-runtime/probe-switch-runtime.nro` + R05 确认 |

## M2 — CPU、内存、同步

| 子阶段 | 状态 | 产物 |
|---|---|---|
| M2 设计 | ✅ 11.9 KB | `docs/research/MEMBASE_SLIDING_WINDOW.md` |
| M2-A host_page_cache | ✅ PASS | open-addressed hash + LRU + atomic counters |
| M2-B sliding_window | ✅ PASS | fake MemoryBlock rotation + dirty bitmap v2 |
| M2-C Linux fault handler demo | ✅ PASS 8/8 | `projects/m2-host-fault-test/` 证明 SIGSEGV→mprotect→siglongjmp 设计在 host 等价 |
| M2-C 实机 SEH | ⛔ 需实机 | Switch 数据中止 → SEH → mprotect rotate |
| M2-D 30 FPS gate | ⛔ 需实机 + 真实游戏 | 待 M5+ |

## M3 — 关键 GPU/Shader 探针

| 子阶段 | 状态 | 产物 |
|---|---|---|
| M3-A 设计 | ✅ 9.8 KB | `docs/research/DEKO3D_BACKEND_DESIGN.md` |
| M3-B plugin skeleton | ⚠️ v0 .elf PASS（332 KB）；NSO 打包 v1 需修 elf2nso 3-PT_LOAD 限制 | `projects/m3-deko3d-backend-skeleton/m3-deko3d-backend-skeleton.elf` |
| M3-C Xenos→GLSL translator | ⛔ 需真实 GLSL 渲染 | 真实 GLSL 转译 + GLSL ES 3.10 输出 |
| M3-D 真实游戏 load | ⛔ 需实机 + M1-B | M5+ |

## M4–M9（占位）

- M4: 游戏菜单整合（需 M2 + M3）
- M5: 可驾驶切片（需 M4）
- M6: 离线赛事 + 存档闭环（需 M5）
- M7: 30 FPS 优化 + UI（需 M6）
- M8: 稳定性 + 本地交付（需 M7）
- M9: 实验 60 FPS（需独立正确性 + 性能门槛）