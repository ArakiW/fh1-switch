# fh1-fxobj-extract — M3-C fxobj → Xenos ucode extraction

> 创建：2026-09-19 01:32
> 状态：fxobj parse + analyze + extract + hash 100% PASS，ReXGlue translator 接入是下一步

## 目标

把 Forza Horizon 1 (X360) 的 174 个 `.fxobj` Turn 10 shader container 文件,拆成 2920 个纯 Xenos microcode binaries + 自描述 metadata,给 ReXGlue SDK 的 `Shader::Shader(xenos::ShaderType, uint64_t ucode_data_hash, const uint32_t* ucode_dwords, size_t ucode_dword_count, std::endian::big)` 直接吃。

## Pipeline (5 stage, 一键 orchestrator)

```
.fxobj (174 files, 21.19 MB)
   │
   ▼  Stage 1: fxobj_parse.py     →  parsed.json (865 KB, header + ASCII strings)
   │
   ▼  Stage 2: fxobj_analyze.py   →  analyzed.json (14.6 MB, per-entry segmentation)
   │
   ▼  Stage 3: fxobj_extract_ucode.py  →  ucode/<name>.<idx>.<type>_<profile>.ucode.bin
   │                                       (2920 files, 2.27 MB raw Xenos ucode)
   │                                       + .ucode.meta.json (2920 files)
   │
   ▼  Stage 4: fxobj_enrich_meta.py    →  +ucode_data_hash_xxh3_64 +xenos_shader_type
                                          ReXGlue-ready
```

**一键跑全部**:
```bash
python tools/fxobj_pipeline.py projects/fh1-fxobj-extract/shaders \
                                   --out projects/fh1-fxobj-extract
```

## 工具列表

| Stage | Tool | Input | Output |
|---|---|---|---|
| 1 | `fxobj_parse.py` v1 | 174 `.fxobj` | `parsed.json` (header + ASCII) |
| 2 | `fxobj_analyze.py` v2 | `parsed.json` | `analyzed.json` (entry segmentation) |
| 3 | `fxobj_extract_ucode.py` v3 | `analyzed.json` | `.ucode.bin` + `.ucode.meta.json` |
| 4 | `fxobj_enrich_meta.py` v4 | `.ucode.bin` + `.ucode.meta.json` | enriched `.ucode.meta.json` |
| 全 | `fxobj_pipeline.py` orchestrator | `shaders/` | 全部 4 stage |

## .fxobj 真实结构（已确认）

每个 .fxobj = Turn 10 multi-shader container：
- 80 字节 container header (magic `00 00 01 01` BE / `0x01010000` LE)
- Body 多 entry，每个 entry:
    - ASCII metadata 块（constant names / sampler names / UPDB path / profile / SDK version）
    - 紧跟 Xenos microcode binary region（big-endian 32-bit dwords, 4-byte aligned）

### Profile 分布
| Profile | Count |
|---|---|
| `vs_3_0` | 1514 (vertex shader) |
| `ps_3_0` | 1407 (pixel shader) |

100% match Xenos GPU SM3.0-only 限制。

### UPDB build path 模式
所有 entry 引用 `&c:\Temp\UPDB\<xx>\<xx>-<xxxxxxxx>.updb` 路径，说明 Turn 10 在 Xbox 360 build server 上跑内部 build system。

### SDK version
`2.0.20680.0` (Xbox 360 XDK 2.0.20680 build)。

### 第一个 dword pattern
每个 ucode binary 第一个 dword 是 control flow opcode（Xenos `kExec` 系列）。例：`ApendagesLogo.00.vs_vs_3_0.ucode.bin` 第一个 dword = `0x0000005D` (exec + alloc pattern)。

## ReXGlue SDK 已实现 translator

不需要从零写 Xenos shader translator。ReXGlue SDK 已有完整移植：

| 文件 | 作用 |
|---|---|
| `src/graphics/pipeline/shader/shader.cpp` | `Shader::Shader(xenos::ShaderType, uint64_t ucode_data_hash, const uint32_t* ucode_dwords, size_t ucode_dword_count, std::endian ucode_source_endian)` — 接受 big-endian Xenos ucode |
| `src/graphics/pipeline/shader/dxbc_translator.cpp` | Xenos → DXBC（D3D12） |
| `src/graphics/pipeline/shader/spirv_translator.cpp` | Xenos → SPIR-V（Vulkan） |
| `src/graphics/pipeline/shader/translator_disasm.cpp` | Xenos → 反汇编文本 |

License: BSD（Xenia original，Tom Clay 2026 adapted）。

## Switch port 端到端路径

```
.fxobj (174 files)
   ↓ fxobj_pipeline.py
.ucode.bin (2920 files, big-endian, ReXGlue-ready)
   ↓ ReXGlue translator (pinyon_shift.exe 跑起)
SPIR-V binary (2920 files)
   ↓ SPIRV-Cross 或 glslang remap
GLSL ES 3.10 source
   ↓ UAM (devkitPro/uam)
.dksh binary (2920 files, Switch native shader)
   ↓ dkShaderCreate at runtime
Switch deko3d pipeline
```

## M3-C Sub-task 状态

| Sub-task | 状态 | 详情 |
|---|---|---|
| **A: ReXGlue translator 输出** | 🔴 待 M1-D build | 需要先 build `pinyon_shift.exe` (1-2h, user push) |
| **B: ShaderType mapping** | ✅ DONE | vs_3_0→kVertex=0, ps_3_0→kPixel=1, 100% match |
| **C: ucode_data_hash (XXH3_64)** | ✅ DONE | 2920 个 hash, 2050 unique (70% dedup), 2050 dedupe ratio |

## 数据统计

- **输入**:174 .fxobj files, 21,219,403 bytes (~20.23 MB)
- **输出**:2920 .ucode.bin files, 2,267,720 bytes (~2.21 MB)
- **Average entry per file**: 2920/174 = 16.8
- **Avg ucode per entry**: 776 bytes (~194 dwords)
- **Hash dedup**: 70% (2050 unique / 2920 total)

## 工具链 ready 状态

| 工具 | ready | 备注 |
|---|---|---|
| ReXGlue SDK | ✅ | commit `c94f5eb` |
| `.local/rexglue` junction | ✅ | 指向 `rexglue-sdk` |
| `setup-preview.ps1` | ✅ 脚本就绪 | toolchain 未装 |
| VS Build Tools | ❌ | 需 user 主动启动 setup |
| LLVM 20.1.8 | ❌ | 250 MB download |
| glslang | ✅ include 在 ReXGlue | via thirdparty |
| SPIRV-Cross | ❌ | 独立 toolchain,未装 |
| UAM (devkitPro/uam) | ✅ 在 ac-switch-builder docker | 已验证 |
| deko3d | ✅ 在 ac-switch-builder docker | 已验证 |
| xxhash (Python) | ✅ | 4.0.1 |

**关键 blocker**: VS Build Tools + LLVM install（1-2h，user push）。未阻塞时一切都在 ready 状态。

## 下一步（按 ROI 排序）

1. **跑 M1-D setup-preview.ps1**（1-2h，user push）→ 出 `pinyon_shift.exe`
2. **Sub-task A step 1**: ReXGlue translator 把 2920 .ucode.bin → SPIR-V
3. **Sub-task A step 2**: SPIRV-Cross 转 GLSL ES 3.10
4. **Sub-task A step 3**: UAM compile → .dksh

## 文件清单

```
projects/fh1-fxobj-extract/
├── README.md                                       ← 本文件
├── M3-C-NEXT-STEPS.md                              ← 路线图 + 风险
├── parsed.json                                     ← v1 output (865 KB)
├── analyzed.json                                   ← v2 output (14.6 MB)
├── tools/
│   ├── fxobj_parse.py        (v1, 6 KB)
│   ├── fxobj_analyze.py      (v2, 6.7 KB)
│   ├── fxobj_extract_ucode.py (v3, 4 KB)
│   ├── fxobj_hash_ucode.py   (v4 alt, 1 KB)
│   ├── fxobj_enrich_meta.py  (v4, 2.5 KB)
│   └── fxobj_pipeline.py     (orchestrator, 3.4 KB)
├── shaders/                                        ← 174 .fxobj (21.19 MB, read-only)
└── ucode/                                          ← 2920 .ucode.bin + .meta.json (2.27 MB)
```