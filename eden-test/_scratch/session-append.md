

---

## 追加：工作区清理 + 一条「已确证」结论被探针自身推翻

### 1. 工作区清理

盘点并清除了被复制进来的**外项目残留**，以及历次实验的过期产物。
全部进回收站（可恢复），**磁盘空间需清空回收站才真正释放**。

工作区 **49.8 GB → 40.6 GB，净释放 9.2 GB**。

| 类别 | 内容 | 体积 |
|---|---|---|
| 外项目运行时数据 | `sdmc/switch/aniswitch/` + `.nro` + `.nacp`（ani-switch 番剧流，含 OAuth 凭据与 929 MB 视频缓存） | **1.09 GB** |
| 外项目源码树 | `eden-test/_refs/` 五个完整 clone：`reVC_nx`(GTA VC) / `re3_nx`(GTA III) / `project8-sw`(Tony Hawk) / `simpsons-nx` / `gtalcs_nx_upstream`，mtime 全落在 2026-10-03 20:31–20:38 | 149.3 MB |
| 外项目产物 | `ac_switch_v23.nro`、`rr3-native-rehost.guest-view.log`、2 份 `m3-acswitch.nro`、`shot-5-ac_switch_v23.png` | 2.2 MB |
| 过期构建快照 | `out/fh1-trace.control-*` ×5、`out/obj-aarch64.backup-*` ×3 | 1338 MB |
| 临时文件 | 顶层 206 个 `.tmp_*`、`reb_*`/`sc_*` 6 目录、`eden-test/run2-8`、`__pycache__`、`run-eden*.ps1` 8 个无引用迭代版 | ~0.2 MB |
| 按用户拍板 | SD 卡 `.keep-*` 备份删 22 份（23 份哈希去重后 22 份内容各不相同，保留最近 3 份）、`llvm-18.1.8.tar.xz`、`eden-test/runs` 225 份、`out/` 除 `fh1-trace` 外 13 个老目录、逐字节相同（SHA-256 已验）的重复 `default.xex` | ~9.0 GB |

**保留集已单独验活**：`eden-test/runs` 16 份（文档引用 7 + `hotglobal` 9）、
`out/fh1-trace`（活构建）、`sdmc/switch/fh1`（活部署 10.2 GB）、
3 份 NRO 备份、`.local`、`.local/generated/obj-aarch64`（233 个 recomp 对象）。

**删除 `_refs` 前的依赖确认**：构建链 24 个 include 全部枚举过，零指向 `_refs`；
唯一 4 处「引用」是假阳性（`h264_refs.c`、PowerShell 的 `$refs` 变量、JSON 的 `updb_refs` 键名）。

**前提校正**：本项目 **FH1 = Forza Horizon 1**（Turn 10），不是 Codemasters 的 F1 2011。
证据：`STATUS.md:1`「Forza Horizon 1 → Switch」、title_id `4D5309C9`、
`tools/fh1_eu_iso/` 的欧洲版 ISO、`.local/game/base2/media/tracks/` 唯一赛道 `colorado`、
`default.xex` 20,856,832 B 与 `STATUS.md:110` 记录一致。
由此排除一个误判：`.local/game/base2` 的 "base2" 看着像 GTA 逆向社区代号，
实际就是 FH1 原始 XEX 数据本体，7.2 GB 必须保留。

### 2. 推翻：「客机把未提交地址交给解析器」是探针自己的 bug

**这条曾被记为「已确证·三轮一致」，12 条 lane 建立在此之上。全部作废。**

`fh1_str_probe` 的签名是 `const std::uint32_t* p`，客机侧
`pinyon_shift_recomp.15.cpp:27656` 传的是

```cpp
fh1_str_probe(reinterpret_cast<const std::uint32_t*>(ctx.r3.u32), 48u, ...);
```

即 **r3，一个真实的客机字符串指针**。但宿主侧探针写的是

```cpp
s.addr = *p;                                              // ← 字符串头 4 字节
s.at_call_mapped = mem->TranslateVirtual(*p) ? 1u : 0u;   // ← 问字符串内容
if (auto* heap = mem->LookupHeap(*p)) { ... QueryRegionInfo(*p, &info) ... }
```

⇒ 后面每一行 `LookupHeap` / `QueryRegionInfo` / `region=` 都在问
**一个从来不是地址的 32 位数**。

**它伪造出的证据长这样**（当时看着极硬）：

```
STR[242] 97A5038D: 8D 03 A5 97 60 C2 40 B9 len=26 site=82C06AF8  IN-HEAP UNCOMMITTED NOT-READABLE
```

- `8D 03 A5 97` = LE(`0x97A5038D`) ⇒ **首 4 字节恒等于 `s.addr`**。
  这是**恒等式**：`s.addr` 刚由 `*p` 赋值，紧接着读的就是 `sp[0..3]`。
  当时差点把「自指」当成「客机在写自指针结构」的重大线索。
- 全量统计：186 个 distinct 值，散布在 `0x0B000020`..`0xF9408002`，
  **0 个**落进 9 个 `view[]`（`0x100000000` 起）或 29 个 `place[]`。
  看着像「客机在够一块从没分配的内存」。实际是字符串内容——
  字符串没有理由聚簇，所以必然「散布」。

**已修**（`fh1_switch_main_extdata.cpp`）：

1. `s.addr` 改为 `reinterpret_cast<std::uint32_t>(p)`（真指针）
2. 新增独立字段 `head_dword` 存字符串头 4 字节——两者含义不同，不能互相顶替
3. AT-CALL 块内 `TranslateVirtual` / `LookupHeap` / `QueryRegionInfo` 三处同样改问 `s.addr`
4. 日志打 `ptr=%08X d0=%08X` 两个带标字段，使两者不可能再被读成一个

单 TU 语法检查 `exit=0`，对象 541,184 B，仅既存 `-Wunused-variable` 警告。
全量构建完成后重测；**在此之前，「未提交地址由谁算出」不可回答**。

### 3. 教训

- **打印成 `ADDR:` 的字段，先回去看赋值语句有没有 `*`。** 有 `*` 就不是指针。
- **「读回来的字节等于读地址本身」默认是自指，不是线索。** 先证它是恒等式。
- **「三轮一致」不是证据强度。** 三轮跑的是同一个错字段，一致性只说明错得很稳定。
