# M3-C Translator Next Steps — 整合今晚发现

> 创建：2026-09-19 01:08
> 状态：fxobj 抽 ucode 完成 ✅，translator 接入是下一步

## 今晚 deliver

| 产物 | 路径 | 数量 |
|---|---|---|
| `fxobj_parse.py` v1 | `projects/fh1-fxobj-extract/tools/fxobj_parse.py` | 1 file (6 KB) |
| `fxobj_analyze.py` v2 | 同上 | 1 file (6.7 KB) |
| `fxobj_extract_ucode.py` v3 | 同上 | 1 file (4 KB) |
| `parsed.json` v1 metadata | `projects/fh1-fxobj-extract/parsed.json` | 865.5 KB |
| `analyzed.json` v2 entries | `projects/fh1-fxobj-extract/analyzed.json` | 14.6 MB |
| `ucode/*.ucode.bin` | `projects/fh1-fxobj-extract/ucode/` | 2920 files (2.27 MB) |
| `ucode/*.meta.json` | 同上 | 2920 files |

## .fxobj 真实结构（已确认）

每个 .fxobj = Turn 10 multi-shader container：
- 80 字节 container header
- 每个 entry:
    - ASCII metadata 块（constant names / sampler names / UPDB path / profile / SDK version）
    - 紧跟 Xenos microcode binary region（big-endian 32-bit dwords，4-byte aligned）

典型 entry 示例（ApendagesLogo.00）：
- Profile: `vs_3_0`
- UPDB path: `&c:\Temp\UPDB\87\87231192-425ebadd.updb`
- Constants: `matVInv`, `matW`, `matWInvT`, `matWVP`
- Ucode region: `0x349b..0x367b` (480 bytes / 120 dwords)
- SDK version: `2.0.20680.0`

## ReXGlue SDK 已有 translator（关键节省）

不需要从零写 Xenos shader translator。ReXGlue SDK 已有完整移植：

| 文件 | 作用 |
|---|---|
| `src/graphics/pipeline/shader/shader.cpp` | `Shader::Shader(xenos::ShaderType, uint64_t ucode_data_hash, const uint32_t* ucode_dwords, size_t ucode_dword_count, std::endian ucode_source_endian)` — 接受 big-endian Xenos ucode dword array |
| `src/graphics/pipeline/shader/dxbc_translator.cpp` | Xenos → DXBC（D3D12 backend） |
| `src/graphics/pipeline/shader/spirv_translator.cpp` | Xenos → SPIR-V（Vulkan backend） |
| `src/graphics/pipeline/shader/translator_disasm.cpp` | 反汇编 |

License: BSD（Xenia original，Tom Clay 2026 adapted for ReXGlue runtime）。

## M3-C 真正剩余工作（3 个 sub-task）

### Sub-task A: Switch 端 translator 接入

**问题**:ReXGlue translator 输出 Vulkan/D3D12 SPIR-V/DXBC，Switch 用 **deko3d**（不是 Vulkan），需要走 SPIR-V → GLSL ES 3.10 路径。

**步骤**:
1. 跑 ReXGlue translator 把 2920 个 .ucode.bin → 2920 个 SPIR-V binary
2. 用 `glslang` (ReXGlue 已依赖) 或 `SPIRV-Cross` 把 SPIR-V → GLSL ES 3.10
3. 用 UAM (`devkitPro/uam`) 把 GLSL ES 3.10 → `.dksh` binary shader
4. Switch runtime 用 `dkShaderCreate` 加载 .dksh

**复杂度**:glslang / SPIRV-Cross 转换是 well-known 路径（已 ship 在 Vulkan 移植项目里）。

### Sub-task B: Xenos ucode hash + type 解析

每个 .ucode.bin 需要附上 type (vertex/fragment) 才能喂 ReXGlue `Shader::Shader(xenos::ShaderType, ...)`。

**当前**:`.meta.json` 含 `type: vs | ps`（从 vs_3_0 / ps_3_0 profile 字符串推断）。

**需验证**:xenos::ShaderType enum 是否覆盖 `vs_3_0` / `ps_3_0` / `vs_4_0` / `ps_4_0` / `cs_5_0`（XenosRecomp 已 ship）。

### Sub-task C: ucode_data_hash 字段

ReXGlue `Shader` 构造函数第二个参数 `uint64_t ucode_data_hash` 是 shader cache key。

**当前**:没有自动 hash，需要计算每个 .ucode.bin 的稳定 hash（SHA-256 truncated 或类似）。

**公式**:Xenia 用 `XXH64` 或 `crc32c`，见 `src/graphics/pipeline/shader/shader.h` hash 计算。

## Switch port 端到端路径

```
.fxobj (174 files)
  ↓ fxobj_extract_ucode.py
.ucode.bin (2920 files, big-endian, 4-byte aligned)
  ↓ ReXGlue translator (build via setup-preview.ps1)
SPIR-V binary (2920 files)
  ↓ SPIRV-Cross 或 glslang remap
GLSL ES 3.10 source
  ↓ UAM (devkitPro/uam)
.dksh binary (2920 files, Switch native shader)
  ↓ dkShaderCreate at runtime
Switch deko3d pipeline
```

## 下一步行动（按 ROI 排序）

1. **Sub-task C** (hash 计算) — 30 min，纯 Python，no external deps
2. **Sub-task A step 1** (ReXGlue translator build) — 需要先 build pinyon_shift.exe (1-2h)
3. **Sub-task A step 2** (SPIR-V → GLSL ES) — 已有工具，30 min
4. **Sub-task A step 3** (UAM compile) — 5 min/file × 2920 = ~5 days automated
5. **Sub-task B** (Xenos ShaderType mapping) — 30 min

## 风险

| Risk | Mitigation |
|---|---|
| ReXGlue `xenos::ShaderType` 不完全匹配 vs_3_0/ps_3_0 | 看 `include/rex/graphics/xenos.h` enum |
| SPIRV-Cross 输出 deko3d 不吃的 GLSL ES | 用 UAM 自带 GLSL 兼容性选项 |
| UAM 不支持某些 Xenos shader feature（Xenos is shader model 3.0 + Adreno extensions） | 已 ship path：FH4/FH5 在 ReXGlue emulator 跑通 |
| Switch 4 shader 数量限制（deko3d 文档） | 每个 shader 是独立 .dksh，理论上无限 |

## 工具链 ready 状态

| 工具 | ready | 备注 |
|---|---|---|
| ReXGlue SDK | ✅ 已 clone + codegen 跑通 | commit `c94f5eb` |
| `.local/rexglue` junction | ✅ 已创建 | 指向 `rexglue-sdk` |
| `setup-preview.ps1` | ✅ 脚本就绪 | toolchain 未装，1-2h setup |
| VS Build Tools | ❌ 未装 | 需 user 主动启动 setup |
| LLVM 20.1.8 | ❌ 未装 | 250 MB download |
| glslang | ✅ 已 include 在 ReXGlue | via thirdparty |
| SPIRV-Cross | ❌ 未装 | 独立 toolchain |
| UAM (devkitPro/uam) | ✅ 在 ac-switch-builder docker | 已验证 |
| deko3d | ✅ 在 ac-switch-builder docker | 已验证 |

## 关键 blocker**: VS Build Tools + LLVM install（1-2h，user push）。

未阻塞时一切都在 ready 状态。