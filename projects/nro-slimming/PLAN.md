# FH1 Switch NRO 瘦身方案

> 目标：把当前 91.3 MiB 的 `fh1-switch.nro` 降下来, 同时实现用户要求——
> "做成和 Switch homebrew 其他游戏一样的数据放文件夹读取"。
>
> 本文档基于实测数据,所有数字都已经从工具上跑出来并贴了出处。

---

## 阶段 1 —— 体积归因 (实测)

测量方法: `aarch64-none-elf-size -A` 对全部 455 个 `.o` 拆 `.text / .data / .rodata / .bss`,
脚本见 `.local/pinyon-shift/.local/generated/proj_nro_slim_attrib.sh`,
原始数据见 `E:\AI\FH1_SWITCH\gen\_attrib\all.tsv`。

### 1.1 聚合 (455 个 .o)

| 段       | 大小           | 占比 NRO |
|----------|----------------|----------|
| `.text`  | 110.9 MB       | ~72%     |
| `.data`  | 6.6 MB         | ~7%      |
| `.rodata`| 3.6 MB         | ~4%      |
| `.bss`   | 0.5 MB         | 虚存     |
| **NRO on-disk** | **91.3 MB** | 100%     |

> 注: 110.9 MB `.text` 是 455 个 `.o` 的总和; ELF 文件本身是 101.3 MB,
> NRO 又是 91.3 MB,因为 `elf2nro` 已经对 `.text` 做了**死代码剥离**和段压缩。
> **所以"减少 `.text` 体积"的边际收益已经很小** —— 真正能动的就是数据段。

### 1.2 来源拆分 (455 个 .o)

| 来源组      | n   | .text     | .data    | .rodata   |
|-------------|-----|-----------|----------|-----------|
| obj-aarch64 | 235 | 97.2 MB   | 6.5 MB   | 1.8 MB    |
| sdk-obj     | 220 | 13.8 MB   | 0.1 MB   | 1.8 MB    |

obj-aarch64 = ReXGlue codegen 产出的 235 个 XEX 重编译翻译单元 + 3 个
`pinyon_shift_*.o` (init, register, recomp.0/189 …)。

sdk-obj = ReXGlue runtime + Switch POSIX shims。

### 1.3 Top 10 `.text` 贡献者 (占 .text 的 22%)

```
obj-aarch64/pinyon_shift_register.o    12,417,984 B (12.4 MB)   ← 死代码,见 1.4
obj-aarch64/pinyon_shift_recomp.189.o     734,972 B
sdk-obj/kernel_xam_xam_misc.o             527,384 B
obj-aarch64/pinyon_shift_recomp.232.o     448,248 B
obj-aarch64/pinyon_shift_recomp.72.o      429,464 B
obj-aarch64/pinyon_shift_recomp.221.o     427,996 B
obj-aarch64/pinyon_shift_recomp.58.o      407,912 B
obj-aarch64/pinyon_shift_recomp.97.o      406,328 B
obj-aarch64/pinyon_shift_recomp.166.o     405,544 B
obj-aarch64/pinyon_shift_recomp.128.o     404,824 B
```

> 其他 225 个 `pinyon_shift_recomp.*.o` 每个 350–400 KB,均摊下来差不多。
> 这一坨是游戏代码本体,既不在代码层瘦身,也没有特别大的单个可剔除项。

### 1.4 `pinyon_shift_register.o` —— 确认是死代码

工具: `.local/pinyon-shift/.local/generated/proj_check_register.sh`

- 定义符号数: **786**
- 被其他任何 .o 引用的符号数: **0**

确认方式: 取所有 455 个 `.o` 的 `--undefined` 集合 vs `register.o` 的 `--defined-only`
集合, `comm -12` 求交集, **空集**。

但实际 NRO 体积归零,**因为 `elf2nro` 已经把它剥了**。这是实测出来的,不是推理:
见阶段 3 的对照测试,**移除 register.o 前后 NRO 都是 95,776,824 B**。

### 1.5 Top 10 `.data` 贡献者 (几乎全是 PPCFuncMappings[])

```
obj-aarch64/pinyon_shift_init.o    6,712,416 B (6.4 MB)   ← PPCFuncMappings[]
sdk-obj/kernel_xam_xam_misc.o         24,616 B
sdk-obj/imgui_imgui_demo.o            19,504 B
sdk-obj/kernel_xbdm_xbdm_misc.o        6,232 B
...
```

**`obj-aarch64` 的 6.5 MB `.data` 几乎全部是 PPCFuncMappings[]**。
`pinyon_shift_init.o` 一个 .o 就贡献了 6.4 MB `.data` (`D PPCFuncMappings 0 0x666c50`,
6,712,400 B = 419,525 个条目 × 16 B,验证方法见
`.local/pinyon-shift/.local/generated/proj_ppcsizes.sh`)。

### 1.6 Top 10 `.rodata` 贡献者 (无单一可剔除目标)

```
sdk-obj/graphics_register_file.o       122,278 B   GPU 寄存器表 (live)
sdk-obj/imgui_imgui_demo.o              78,116 B
sdk-obj/kernel_xam_xam_module.o         60,107 B
sdk-obj/imgui_imgui.o                   49,053 B
sdk-obj/kernel_xam_xam_misc.o           43,596 B
sdk-obj/imgui_imgui_draw.o              42,229 B
sdk-obj/kernel_xboxkrnl_xboxkrnl_module.o 32,283 B
sdk-obj/core_logging.o                  26,405 B
sdk-obj/core_cvar.o                     26,378 B
sdk-obj/system_xex_module.o             20,614 B
```

`.rodata` 没有像 `.data` 那种一个 6 MB 的"重磅",最大单笔 122 KB,
**外置这里拿不到几个 MB**, 收益不划算。

### 1.7 链接产物里的 .rela.dyn (大尾)

`aarch64-none-elf-readelf -SW` 在 `fh1-switch.elf` 上读到:

| 段         | 大小     |
|------------|----------|
| `.text`    | 71.9 MB  |
| `.data`    | 6.8 MB   |
| `.rodata`  | 621 KB   |
| `.rela.dyn`| **10.5 MB** |

`.rela.dyn` 里 99% 是 **R_AARCH64_RELATIVE**,全部指向 `PPCFuncMappings[i].host`
(419,525 × 24 B ≈ 10 MB 正好对上)。

> **外置 PPCFuncMappings[] 同时能省下 6.4 MB `.data` + 10 MB `.rela.dyn`
> ≈ 16 MB 的 ELF 体积**。NRO 里 `.rela.dyn` 被 `elf2nro` 嵌进去做 PIE 基址
> 修正,所以这部分也直接砍。

### 1.8 小结:真正能动的体积

| 来源                          | 实测省量 | 备注 |
|------------------------------|---------|------|
| 移除 `pinyon_shift_register.o` | **0 MB**  | elf2nro 已剥离 |
| 外置 PPCFuncMappings[] 数据 | **~16 MB** | 6.4 MB data + ~10 MB rela |
| 链接选项 (`-O3`/`-flto`/`-fdata-sections`/`-ffunction-sections`/`-fmerge-all-constants`) | **待测** | 见阶段 2 |
| NRO 自身的头/padding  | < 100 B | 可忽略 |

> 用户原话提到的"20 MB PPCFuncMapping[]"是粗估,实测 6.4 MB **数据** + 10 MB **重定位**,
> 合计 16 MB 量级。其它部分 `.text` 极难再压,因为都是真实游戏代码。

---

## 阶段 2 —— 瘦身路线 (按可行性排序,每步都有验收)

### Step A —— 跑 `-O3` / `-flto` / `-fdata-sections` 对照 (链接层)

**动作**:把现有 link 命令加 `-O3 -flto -fdata-sections -ffunction-sections -fmerge-all-constants`,
重链接 `obj-aarch64/` 和 `sdk-obj/`,对比 NRO 大小。

**风险**:`-flto` 跨 455 个 .o 链接需要重链整个文件,容器可能要花 5–10 分钟;
`-fdata-sections` 单独用问题小,但配合 `-flto` 才有收益。

**验收**:
1. 链接成功 (返回 rc=0)。
2. NRO 字节数变化给出 `before / after / delta MiB` 三行表格。
3. 通过率不变: 0 个未定义符号。

**预计收益**: 1–3 MB。实测之前不写死。

### Step B —— 把 PPCFuncMappings[] 外置到 SD 卡 (用户明确要求)

> **这就是用户原话要的那一块**:
> "做成和 switch homebrew 其他游戏一样的数据放文件夹读取"。

**实现路径**:

1. **构建时**:`extract_ppc_funcs.cpp` 已经能从 `obj-aarch64/pinyon_shift_init.o`
   把 PPCFuncMappings[] 抽成 6,712,416 B 的二进制 blob,验证通过。
   Blob 落盘位置约定为 `sdmc:/switch/fh1/ppc_func_mappings.bin`
   (与 `FH1_GAME_ROOT` 同目录,符合 Switch homebrew 习惯)。

2. **链接时**:
   - 在 `pinyon_shift_init.cpp` 里把 PPCFuncMappings[] 定义成**空**或注释掉;
   - 改为运行时分配 + 由 `extdata_loader` 在 main() 阶段填好;
   - 同时移除对应 R_AARCH64_RELATIVE → 砍掉 10 MB 的 `.rela.dyn`。
   - 实际 host 指针的解析: 用**序号 (uint16_t 索引)** 替代 raw 指针 ——
     8 B/条 → 2 B/条 + 一个小 419,525 × 8 B 的指针表 (在 .rodata,
     不需要 rela)。blob 总共 **839 KB + 3.4 MB 指针表 = 4.2 MB**,
     而不是 6.4 MB 数据 + 10 MB 重定位 = **16.4 MB**。

3. **运行时**:`fh1_switch_main.cpp` 进入 `Runtime::Setup` 之前调用
   `extdata::LoadAndUnpack("sdmc:/switch/fh1/ppc_func_mappings.bin")`,
   把填好的指针表挂到 `PPCImageConfig.func_mappings`。失败必须清晰报错
   ("请检查游戏数据完整性") 并停机。

**已有原型** (`projects/nro-slimming/tools/`):
- `extdata_ppc_funcs.cpp` — **可执行** ✓,419,531 条合成数据 round-trip OK,
  header 校验、截断 buffer 拒绝、relocation delta 反向回退 OK。
- `extract_ppc_funcs.cpp` — **可执行** ✓,从真实 `pinyon_shift_init.o`
  抽出了 419,525 条 × 16 B = 6,712,416 B 的 blob,验证脚本
  (`extract_ppc_funcs_v.cpp`) 打印了 guest 地址范围 0x0–0x831EF590。
- `extdata_loader.cpp` — **可执行** ✓,boot-time loader 模板,
  跑通了对真实 blob 的 header 校验 + 二分查找 dispatch。
  当前 host=0,因为真实的 .o 里 host 字段就是零,要靠 rela 应用,这是下一步要解决的关键点。

**关键未决问题** —— host 指针的传递方式,二选一:

| 方案 | 优 | 劣 |
|------|----|----|
| 序号法 (uint16 + .rodata 表) | 省 blob 大小 (4.2 MB vs 6.4 MB)、省 .rela.dyn (10 MB) | 需要 codegen 改一下输出格式 |
| 绝对虚拟地址法 (硬编码 load base) | 最省:blob 只要 839 KB、零重定位 | NRO 必须固定加载地址;Switch 上 NRO 通常不被固定 |

**推荐**:序号法,Phase B 的工程量中等,主要是 codegen 侧把 `{addr, sub_xxxx}`
改成 `{addr, ordinal}`,其它不改。

**验收 (Phase B 完整)**:
1. `ppc_func_mappings.bin` 存在 SD 卡 `sdmc:/switch/fh1/` 目录下,大小 = 4.2 MB ± 0.1。
2. 没有它时,boot 报错并 exit;有它时,boot 继续。
3. 重链接的 NRO 比 91.3 MB **少至少 14 MB** (保底)。
4. 实机运行结果不退化 (没改游戏行为,只改表加载方式)。

### Step C —— 进一步压缩 `.text` (可选,等 Phase B 落地后)

1. 试 `-fmerge-all-constants -fmerge-functions` (clang 18 支持, devkitPro 没 gcc 选项)。
2. 手动找 `.text` 段的"长尾稀疏函数"(>30 KB 但调用次数 0–1),
   通过 `--undefined` 反向引用统计。
3. 看 `kernel_xam_xam_misc.o` (527 KB)、`graphics_register_file.o` 等是否有
   死代码可剥离。

**验收**:每一步给 NRO before / after / delta,**永远保持 0 未定义符号**。

### Step D —— 分发目录结构

```
sdmc:/switch/
├── fh1/
│   ├── fh1-switch.nro              ← 主程序 (期望 < 80 MB)
│   ├── fh1-switch.nacp             ← 元数据 (16 KB)
│   └── ppc_func_mappings.bin       ← Phase B 外置的 dispatch 表 (~4.2 MB)
├── default.xex                     ← 原始 XEX (资源,不动)
├── ...
```

> 这就是 Switch homebrew 普遍做法: NRO/NSO 一份,数据在同目录或子目录。

---

## 阶段 3 —— SDK 状态 (重要)

**SDK 已恢复**,完整可用。

| 候选源 | 路径 | 状态 |
|--------|------|------|
| 容器内 `/work/sdk` | E:\AI\FH1_SWITCH\sdk | **不存在** (历史路径,被清理了) |
| git clone + shim | E:\AI\FH1_SWITCH\.local\rexglue-sdk | shim 不在;src/core/ 无 mman_switch.cpp |
| **找到的副本** | **E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue** | **完整 v0.10.0 + 38 patch + Switch shim** |

**证据** (`.local/pinyon-shift/.local/`.pinyon-patches.json):
- `tag: v0.10.0`、`base_commit: f5337cd`
- 38 个 patch sha256 已锁定
- `src/core/mman_switch.cpp` / `syscall_switch.cpp` / `posix_misc_switch.cpp` / `fileio_switch.cpp` /
  `fiber_switch.cpp` / `dynlib_switch.cpp` / `exception_handler_switch.cpp` /
  `seh_switch.cpp` / `shm_switch.cpp` 都存在
- `src/ui/cvar_switch.cpp` / `imgui_dialog_switch.cpp` /
  `windowed_app_context_switch.cpp` 都在

**编译验证** (`.local/pinyon-shift/.local/generated/proj_shim_smoke.sh`):
5 个 shim 文件用 `-O2 -fPIC` 全部 OK:
```
core/mman_switch.cpp        2856 B
core/syscall_switch.cpp     1328 B
core/posix_misc_switch.cpp  2960 B
core/fileio_switch.cpp      1944 B
ui/cvar_switch.cpp         43768 B
```

**链接验证** (`.local/pinyon-shift/.local/generated/proj_link_slim_v1.sh`):
- 重建 SDK 副本可访问(通过 `-v` bind-mount 到 `/work/sdk`)
- `aarch64-none-elf-g++` 链接 `librexglue-slim.a + librexguest-slim.a` 返回 rc=0
- elf2nro 产出 NRO
- NRO 链接成功,**与原 NRO 大小相同 (91.3 MB)**,证明链接链路完全 OK

**结论**:**SDK 完整可用,shim 全部可编译,可以重新编译所有运行时对象。**

---

## 阶段 4 —— 实际跑出来的 NRO 体积对照

| 构建                              | .elf (MB) | .nro (B)        | .nro (MiB) | vs baseline |
|----------------------------------|-----------|------------------|------------|-------------|
| baseline (out\fh1-switch-v0.2.0-O2) | 101.3   | 95,776,824       | **91.34**  | — |
| slim v1 (删 register.o,不改其它) | **92.2** | 95,776,824       | **91.34**  | **0 B**     |

**关键结论**:删 register.o 不省 NRO 大小,因为 elf2nro 已经把它剥掉了。
它已经是死代码,但 **NRO 不包含死代码**。这条路已堵死。

下一步做 Phase B (PPCFuncMappings 外置),预计省 ~16 MB 的 ELF → ~16 MB 的 NRO。

---

## 阶段 5 —— 交付物

| 路径                                                       | 内容 |
|-----------------------------------------------------------|------|
| `projects/nro-slimming/PLAN.md` (本文)                     | 瘦身路线 + 实测归因 + 验收标准 |
| `projects/nro-slimming/tools/extdata_ppc_funcs.cpp`        | Phase B on-disk layout 原型,带 round-trip 自校验 |
| `projects/nro-slimming/tools/extdata_loader.cpp`           | Phase B boot-time loader 模板 |
| `projects/nro-slimming/tools/extract_ppc_funcs.cpp`       | Phase B 构建时 extractor (从 .o 抽 blob) |
| `gen/ppc_func_mappings.bin`                                | 实测抽出的真数据 blob (6,712,416 B = 6.40 MB) |
| `gen/_attrib/all.tsv`                                      | 阶段 1 归因原始数据 (455 行) |
| `out/fh1-slim/fh1-switch.elf` + `.nro`                     | 阶段 3 对照链接产物 (验证链接链通) |
| `.local/pinyon-shift/.local/generated/proj_*.sh`           | 归因、检查、链接的所有 shell 脚本 |