---

## 2026-10-07 追记 · 找到真正的路径：`Memory::Zero/Fill/Copy` 没有 null 检查

### 这一轮跑了什么

给 `REX_RAW_ADDR` 挂上 `FH1_SWEEP` → 全量重编（rc=0，NRO 132,948,024 B）→ 跑轮 `lwarx-20261007-170423`。

### 先验证现象在不在（这一步上次差点又跳过）

```
Unmapped 行数        = 23,174        现象确实出现
0x21E0B3* 行数       = 0             频带移动了
新频带              = 0x21F5C7Fxxx / 0x21F5C80xxx
偏移集合            = 0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48   与上一轮一字不差
SWEEP-LOW total     = 0             加了探针仍然零 ⇒ REX_RAW_ADDR 不是这条路
```

### 两个硬事实

**（1）频带在两轮之间移动了约 1.4 GB，偏移集合完全不变。**

| | fnwatch 轮 | lwarx 轮 |
|---|---|---|
| `base` | `0x21E0B3BFE0` | `0x21F5C7FFE0` |
| 客机偏移 | `{0x00,0x10,0x18,0x28,0x30,0x38,0x40,0x48}` | **完全相同** |

**⇒ `base` 是每次运行重新分配的（它是 Eden 里为模拟内存做的映射基址）。**
**⇒ 任何把某个具体宿主地址当常量来解读的推论都是无效的。**
（同轮内「deko3d 对象与故障带同在 ~132 GB」那个佐证仍然成立，因为两者是同一进程里的分配。）

**⇒ 但客机行为是确定性的：它每一轮都在读客机空间最前面那 9 个槽位。**

**（2）给 `REX_RAW_ADDR` 挂探针后仍然 `total=0` ⇒ 这些访问不经过任何重编译访存宏。**

### 真正的路径：`Memory::Zero/Fill/Copy`（`xmemory.cpp:535-547`）

```cpp
void Memory::Zero(uint32_t address, uint32_t size) {
  std::memset(TranslateVirtual(address), 0, size);          // 无 null 检查
}
void Memory::Fill(uint32_t address, uint32_t size, uint8_t value) {
  std::memset(TranslateVirtual(address), value, size);      // 无 null 检查
}
void Memory::Copy(uint32_t dest, uint32_t src, uint32_t size) {
  uint8_t* pdest = TranslateVirtual(dest);                  // 无 null 检查
  const uint8_t* psrc = TranslateVirtual(src);
  std::memcpy(pdest, psrc, size);
}
```

`TranslateVirtual(addr) = virtual_membase_ + addr`。**`addr` 为 0 或很小时，
`memset`/`memcpy` 直接落在 `base + 0 .. base + size`——正是观测到的 0x00..0x48 跨度。**

**而 `memset`/`memcpy` 是宿主 libc，不经过 `REX_LOAD_*`/`REX_RAW_ADDR`/`REX_MM_*` 任何一个宏
——这精确解释了「为什么给所有重编译访存宏加探针都看不见」。**

`memset` 解释写故障族；`memcpy` 解释读 + 写宿主指针（把一个宿主结构拷进客机地址 0）。

### 修正我上一节的结论

**「`lwarx`/`REX_RAW_ADDR` 是路径」——错。** 探针加上后 `total=0` 不变，直接否掉。
**探针的改动本身无害**（门限不变、热路径无 I/O、单 TU rc=0），但它没有命中目标；
它是**一次有价值的否定实验**，不是修复。

### 仍未闭合的一步（现在非常具体）

**找出哪个调用方给 `Memory::Zero/Fill/Copy` 传了 0 或一个很小的客机地址。**
候选调用点（都在 `rexglue/src/` 与 `projects/nro-slimming/src/`）：
`XObject::CreateNative:544`（`memory()->Zero(mem, total_size)`）、
`XThread::AllocateStack:417`（`memory()->Fill(stack_alloc_base_, actual_size, 0xBE)`）、
以及 `XEvent::Save` / `XSemaphore::Save` / `XEnumerator` 等。

**可操作的下一步**：在这三个函数入口加一个
「`address < 0x1000` 就打一行」的守卫日志（**不是 abort**），
跑一轮即可点名调用方。成本：一个 TU 的改动 + 一次构建。
⚠️ 仍须遵守：不要在热路径写盘；用已有 ring + heartbeat 落盘。

### 这一节最该记住的

> **跨轮比较宿主地址是无意义的——`base` 每次运行都不同。
> 但跨轮比较「相对 `base` 的偏移」是稳定的，而且那才是客机行为。**

今天我在「具体宿主地址」上花了大量篇幅（`0x21E0B3BFxx`、deko3d 宿主对象、is_host_pointer 门槛），
**其中一部分结论在知道 `base` 会移动之后就不成立了。**
**先确认基址是不是常量，再决定能不能跨轮引用具体地址。**