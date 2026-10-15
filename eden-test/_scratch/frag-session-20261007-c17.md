---

## 2026-10-07 追记 · 找到真凶：客机可控的 TLS 默认值 NULL 拷贝（已修）

### 静态普查把范围缩到三个候选

全树普查 `Memory::Zero/Fill/Copy` 的调用点（`rexglue/src/` + `projects/nro-slimming/src/`，排除 `.bak`）：
其余 20 处全是 `X_DISPATCH_HEADER::Zero()`（无参重载）或 `std::array::fill`，**不是内存访问**。
真正把客机地址交给内存层的只有三处：

```
xboxkrnl_memory.cpp:225   REX_KERNEL_MEMORY()->Zero(address, adjusted_size)   address 直接来自客机
xthread.cpp:492           Fill(tls_static_address_, tls_total_size_, 0)         分配成功才走
xthread.cpp:496           Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size)
```

### 命中：`xthread.cpp:496`

```cpp
if (tls_extended_size) {                     // = tls_header->data_size，客机给的值
  // If game has extended data, copy in the default values.
  assert_not_zero(tls_header->raw_data_address);        // ← release 构建里是空操作
  memory()->Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size);
}
```

**TLS 头是客机提供的**，`data_size` 与 `raw_data_address` 都是客机值。
**客机若给 `data_size != 0` 而 `raw_data_address == 0`，这就是一次客机可控的 NULL 读取。**

`Memory::Copy`（`xmemory.cpp:543-547`）是
`memcpy(TranslateVirtual(dest), TranslateVirtual(src), size)`，
**`src == 0` ⇒ `psrc = base + 0`，memcpy 从客机地址 0 一路读 `size` 字节。**

**与实测吻合**：两轮日志里的故障地址全部落在 `base + {0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}`
——**从客机地址 0 起、跨度约 0x50 字节的一次顺序拷贝**，正是 `raw_data_size ≈ 0x50` 的 memcpy 形状。

**这也解释了整个调查为什么卡住**：给 `REX_LOAD_*` / `REX_RAW_ADDR` / `REX_MM_*` 全族挂探针都看不见它，
因为 **`memcpy` 是宿主 libc，绕开所有重编译访存宏**。

### 已修

```cpp
if (tls_header->raw_data_address == 0) {
  REXSYS_WARN("TLS extended data claimed (%u bytes) but raw_data_address is 0; "
              "skipping the default-value copy", ...);
} else {
  memory()->Copy(tls_static_address_, tls_header->raw_data_address, tls_header->raw_data_size);
}
```

- 从地址 0 拷贝永远没有意义，所以按「客机没提供默认值」处理：**槽位上面已经清零了**，
  客机可以自己初始化它的 TLS。不是错误，也不需要 abort。
- ⚠️ **不要动 `tls_extended_size`**：`tls_total_size_` 与 `tls_dynamic_address_`
  已在 `:483-485` 由它推导，清零会让三者脱节。我第一版写了 `tls_extended_size = 0;`，
  立刻撤掉——**只跳过拷贝。**
- ⚠️ `tls_header->raw_data_size` 是 `rex::endian_store<unsigned, big>`，
  直接传给 `REXSYS_WARN` 会让 fmt 报 `incomplete type`（编译器当场抓到），
  必须 `static_cast<unsigned>`。

验证：`xthread.cpp` 单 TU **rc=0、error=0**。

### 这一节最该记住的

> **`memset`/`memcpy` 这类 libc 调用绕开全部重编译访存宏。
> 想看「谁在碰 `base + 客机地址`」，给宏挂探针是错的入口——
> 要挂在 `Memory::Zero/Fill/Copy` 这类把地址交给 libc 的地方。**

以及老话：**客机可控的字段（TLS 头、尺寸、指针）后面那唯一的 `assert_not_zero`，
在 release 构建里等于没有。**

### 待验证

全量重编 → 跑轮。**验收判据**：
1. Eden 的 `Unmapped` 行数应从 23k–31k 掉到接近 0；
2. `base + {0x00..0x48}` 那一族消失；
3. `PC-SAMPLE entries` 应显著超过上一轮的 10,737（如果客机之前是被这堆 fault 拖住的）。