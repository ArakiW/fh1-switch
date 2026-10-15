---

## 2026-10-07 追记 · 第四轮三续 · 「静态不可达」是假阴性，以及两个自己探针里的真 bug

### 1. Lane E 的结论，以及我对它的反驳

Lane E 在全图 233 个 TU 上普查后报告：`sub_82A74820`（唯一能给作业队列 drainer 事件
`0x833165A0` 发 `KeSetEvent` 的函数）**五个入口的外部引用全为 0**，因而判定「静态不可达、
作业队列是孤儿子系统」。它自己在报告末尾把「为什么控制流到不了那里」标成了 UNKNOWN——
这个克制是对的。

**但「零引用 ⇒ 不可达」是假阴性，而且反例就写在仓库里。**
`projects/nro-slimming/src/fh1_waiter_search.cpp:117-121` 已经记录：

> 整个 `0x82A7xxx` worker/job 家族是 **vtable 派发**的：`sub_82A746F8`、
> `sub_82A7A280`、`sub_82A74820` **全部零直接调用点**，所以再多静态分析也连不起来。
> 它们的 **vtable 活在 XEX 的压缩数据段里**——这件事因此被判为不可赢，卡了好几个星期。

**为什么文本普查必然看不到**：`.local/pinyon-shift/.local/rexglue/resources/templates/codegen/_indirect_call.inja`
第 19–39 行，`REX_CALL_INDIRECT_FUNC` 是这样分发的：

```c
#define REX_LOOKUP_FUNC(x, y) (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))
// 目标先按 [REX_CODE_BASE, REX_CODE_BASE + REX_CODE_SIZE + REX_THUNK_RESERVE_SIZE) 做边界检查，
// 命中就查模块运行时分发表；槽位为空再退回
// rex::runtime::ResolveIndirectFunction(target) —— 它查的是全局 FunctionDispatcher，
// 也就是 register.cpp 里所有 SetFunction(...) 注册过的地址。
```

**间接调用的目标地址在寄存器里**（`bctr` 的 CTR，或从客机内存的函数指针表装载），
**字面量不出现在任何生成的 `.cpp` 文本里**。`sub_82A74820` 的五个入口
（`0x82A74820/A0/AC/D4/E4`）全部在 `register.cpp:273161-273165` 注册过，
**因此任何 `bctr` 命中它们都能调进去**。

⇒ **Lane E 的阳性对照（`sub_82465EC0` 命中 6 处）只证明了工具能读那些 `.cpp`，
并没有证明它能看见函数指针表里的引用。这是两件事。**

⇒ `hits=0` **仍然不能证明** `sub_82A74820` 没跑。CALL-CENSUS 的 watchpoint 是否覆盖
「间接派发命中入口 0」这件事，**至今未验证**。

### 2. 本项目自己的 vtable 探针，533 次心跳全是垃圾

`fh1_waiter_search.log` 里有 **533** 行 `WORKER-VTABLE`，**每一行完全相同**：

```
WORKER-VTABLE (F8000014) thread=30012018 object=06000000 field0=876A6578 SFCI
```

七个不同线程（`30012018 / 3001C018 / 30032018 / 30041018 / 30057018 / 30065018 / 3006D018`）
报出同一个 `object` 和同一个 `field0`。**真实读数不可能是常量——这就是它哑了的证据。**

根因：`fh1_waiter_search.cpp:246` 的格式串有 **6 个转换符，只传了 5 个参数**：

```
"WORKER-VTABLE %s(%08X) thread=%08X object=%08X field0=%08X %s\n"
             1    2         3          4         5       6
传入: entry_name, thread_id, guest_obj, vt, <三元字符串>   ← 只有 5 个
```

实际错位情况：

| 转换符 | 实际打印 | 真正对应 |
|---|---|---|
| `%s` | `""` | entry_name（空） |
| `(%08X)` | `F8000014` | thread_id |
| `thread=%08X` | `30012018` | **guest_obj** —— 标签在说谎 |
| `object=%08X` | `06000000` | **vt** —— 标签在说谎 |
| `field0=%08X` | `876A6578` | 那个 `const char*` 指针被当十六进制打印 |
| `%s` | `SFCI` | **缺参数**，读的是调用栈上方的垃圾 |

**最讽刺的是：该行正上方的注释写着「Six conversions, six arguments. The previous version
passed five...」——诊断写下来了，代码从来没改，于是下一个读者相信它已经修好了。**

**已修**：改为 5 个转换符 / 5 个参数，并把两个说谎的标签改成它们真正打印的值
（`thread_handle=` / `guest_obj=`）。注释里保留了完整的错位对照表。

### 3. 顺带查出第二个真 bug：`say()` 不是 printf 风格

`fh1_switch_main_extdata.cpp:2189`（修前）：

```cpp
tracef("fh1-extdata: %s bad magic 0x%08X (want 0x%08X)", path, hdr.magic, kMagic);  // 参数齐全
say("ERR %s bad magic 0x%08X (want 0x%08X)");                                       // 一个都没传
```

`say(const char* text)` 的实现是 `std::fputs(text, stdout)` + `trace(text)`，**根本不做格式化**，
所以这条错误路径一直原样打印 `%s` 和 `%08X`。作者写了正确的 `tracef`，抄格式串给 `say` 时忘了带参数。

**已修**：`say` 改为 printf 风格（照抄同文件下方 `tracef` 的写法），并补上三个参数；
同时加 `__attribute__((format(printf, 1, 2)))`，让编译器在**下次**当场报错而不是让日志静默说谎。
其余 19 处 `say(...)` 调用全部只传单个字符串，源码级兼容，不受影响。

### 4. 新增可复用的检查工具

`eden-test/_scratch/fmtarg-audit.py`：**直接读真实源码**（不是抄一份副本——副本正是会漂移的东西），
剥掉注释、正确拼接 C++ 相邻字符串字面量、机械地数转换符与参数。

**这个工具自己先栽了一次**：第一版不认相邻字面量，把 10 处多行消息全误报成不匹配。
一个专门抓 varargs 错误的工具不能自己产假阳性，否则会被忽略，比没有更糟——修好后
**87 个调用点、0 处不匹配、PASS**。

（同样的错误我当场也犯了一次：第一版诊断脚本里有一行 `%-12s -> F800EE748 (%08X)` 只给了一个参数，
运行时直接 `TypeError`。这大概就是它容易发生的原因。）

### 5. 当前判决

**「缺生产者」这个结论方向仍然成立，但它现在挂在一个未验证的支点上。**

| 命题 | 状态 |
|---|---|
| 7 个客机线程永久阻塞 | **CONFIRMED**（`released from`=0 vs `stall:`=6） |
| 4 条在 `sub_82465EC0` 的**无限等待**上 | **CONFIRMED**（`r30=0` 是无限编码，与 `timeout_ms=INT64_MAX` 吻合） |
| 1 条在 `KeWaitForSingleObject(Timeout=0)` 上等 `0x833165A0` | **CONFIRMED** |
| 临界区无辜（`blocked`=0、无 `TRY-FAIL`/`BLOCKED`） | **CONFIRMED** |
| `KeCreateEvent` 写宿主句柄是正确的句柄式设计 | **CONFIRMED**（Lane C FALSIFIED 该旧结论） |
| 全图唯一的 `NtReleaseSemaphore` 调用点是 `sub_82474F98` | **CONFIRMED**（Lane E 全图普查） |
| **`sub_82A74820` 静态不可达 / 作业队列是孤儿** | **FALSIFIED** —— 该族是 vtable 派发，文本普查看不见 |
| `sub_82A74820` 到底有没有跑过 | **UNKNOWN**，且现有 watchpoint 无法判定 |
| 那四个对象该由谁 signal | **UNKNOWN**（句柄是运行时标量，静态连不起来） |

⇒ **下一刀不再是「加信号探针」，而是先修好判据**：让 CALL-CENSUS 的 watchpoint
覆盖**全部五个入口**，并覆盖**间接派发命中**这条路径。否则再多的阴性观测都只是在测一把坏尺子。