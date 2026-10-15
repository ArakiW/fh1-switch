---

## 2026-10-07 追记 · Lane G 收口：`GetNativeObject` 调用方普查，**否定结论**

`eden-test/_scratch/laneG-getnative.md`。这一路专门去回答一个 yes/no 问题，
答案是**否**，而且是一个**有证据的否定结论**——它把这条线关掉了。

### 问题

**有没有 `GetNativeObject` 的调用方传了「客机地址」而不是「已翻译的宿主指针」？**

### 结论：**没有。16 个存活调用点全部传已翻译的宿主指针。**

普查口径（`project/…/rexglue/`，排除 `*.bak*`/`.pch`/`.obj`/`.lib`/`.def`）：
宽松普查得到 24 行 = **16 个调用** + 1 个定义（`xobject.cpp:656`）+ 2 个声明
（`xobject.h:200/203`）+ 1 个模板体（`:377`）+ 4 处注释/trace 字符串。
分布在两个文件：`xboxkrnl_threading.cpp`（13）、`xboxkrnl_ob.cpp`（3）。

**为什么 16 个都是宿主指针——两条机制覆盖全树：**
- `MappedPtr<T>::operator T*()`（`include/rex/types.h:181`）与 `MappedPtr<void>::operator void*()`（`:247`）
  都返回 `host_ptr_`；`ppc_ptr_t`=`MappedPtr<T>`（`:420`）、`mapped_void`=`MappedPtr<void>`（`:408`）。
  **翻译发生在包装类构造时**，隐式转换交出的就是宿主那一半。
- 显式 `TranslateVirtual`，返回宿主地址（`xmemory.h:399-406`：`virtual_membase_ + guest_address`）。

**永远不会触发的陷阱**：`explicit operator u32()`（`types.h:195/250`）给的是**客机**地址——
**全树没有任何一处 cast 成它**。这是最关键的一条：唯一的「拿到客机地址」的入口没有任何调用者使用。

**最高风险形状（结构体字段）已逐个核实**：`threading.cpp:1209` 从客机内存读 `objects_ptr[n]`
并**确实**做了翻译；`threading.cpp:1565-1568/1587/1620/1659/1672` 用 `&lock_ptr->member`，
而 `lock_ptr` 是 `ppc_ptr_t<X_ERWLOCK>`（`:1559`），`operator->`（`types.h:183`）给出宿主映射。
跨 TU 调用方 `xboxkrnl_rtl.cpp:653` 传 `cs.host_address()`——显式宿主。
`ob.cpp:157,173` 的参数是**裸客机 u32**（正是肇事形状），但在 `ob.cpp:164-165/192-193` 先翻译了。

### Lane G 的阳性对照（它自己差点也交了个假零）

- 同一轮 10,555 文件普查里 `SetNativePointer`=3、`TranslateVirtual`=220 ⇒ 工具确实活着。
- 233 个 `pinyon_shift_recomp.*.cpp`（约 271 MB）**在 rexglue 树之外**，位于
  `.local/pinyon-shift/.local/generated/default/`；对照 `DEFINE_REX_FUNC`=76,502、
  `REX_LOAD_U32`=491,008 证明确实读到了，而 `GetNativeObject`=0（另 6 个内核符号也 0）——
  **CONFIRMED ZERO**（生成层是客机重编译函数，零内核 API 命中属正常）。
- ⚠️ 它**第一次普查给出了一个假零**：把 `A|B` 传给了 `-SimpleMatch`（当字面量搜），自己发现后重跑。
  **又一次「仪器坏了，数字却长得完全合理」——同一个坑今天已经犯到第四次。**

### 这一轮最重要的判决

> **`0x21E0B3BFxx` 是 40 位，不可能是 32 位客机地址（客机 RAM 上界 0x9FFFFFFF）。它是一个宿主地址。**

⇒ 我上一节设想的「坏客机地址静默变野宿主指针」**在这棵树上没有实际发生**。
`xobject.cpp:671` 的不对称是**潜在隐患**（`GetNativeObject` 对参数零来源校验，
唯一的检查是 `assert_not_null` at `:658`），**不是活的 bug**。将来任何新调用方传客机地址都会复现
「永远走首次创建分支、客机结构永不被标记初始化」。

### 搜索空间已收窄到一处

| 路径 | 状态 |
|---|---|
| `XObject` 客机结构头方案 | **排除**（Lane F） |
| `GetNativeObject` 调用方 | **排除**（Lane G，16/16 合规） |
| `CreateNative` / `object_type_ptr` | **排除**（我；`SystemHeapAlloc` 返回 `uint32_t`） |
| 五个探针自身 | **排除**（Lane F） |
| Eden 自身 | **无源码可改**，不在本项目范围（Lane F） |
| **GPU / deko3d / NVDRV 路径** | **← 唯一还没人查过的** |

⇒ 客机手里那个宿主地址（`0x21E0B3BFxx`）**来自 GPU/deko3d 子系统**是当前最强假设：
`fh1_deko3d.log` 里 `device=0x21084036F0`、`fbMemBlock=`、`codeMemBlock=`、`cmdbuf=`
全在同一 ~132 GB 宿主带。已派 Lane H 专查「谁把宿主指针写进客机可读的位置」。

### 方法记要

- 「阴性结论」需要和阳性结论同等严格的证据。Lane G 的 16/16 之所以可信，
  是因为它同时给了**调用方清单 + 两种翻译机制的源码位置 + 阳性对照 + 假零自查**。
- **一个普查给出 0 之前，先证明工具活着**（`SetNativePointer`=3 / `TranslateVirtual`=220）。
- `-SimpleMatch` 传 `A|B` 是**字面量匹配**，不是或——今天第四个「仪器坏了数字却合理」的实例。