---

## 2026-10-07 追记 · 第四轮四续 · 四处格式串缺陷全部修完并经编译器验证

### 用真实工具链验证（不是「我觉得能编」）

`eden-test/syntax-check-one.sh` 需要容器内有 `/work` 和 `aarch64-none-elf-g++`。踩了两次：

1. 常驻容器（`v73b` / `v88_ladder_140805`）**挂的是 csgo-psv 的 `/proj` 和 `/csgo_src`，没有 `/work`**——
   Lane D 的判断正确。
2. `vitasdk` 镜像里**根本没有 `/opt/devkitpro`**；查了常驻容器才发现它只有
   **`arm-vita-eabi-*`（PSVita ARM32 工具链）**，不是 Switch 的 aarch64。

正确镜像是 **`devkitpro/devkita64:latest`**（本机镜像列表里有，2.79 GB）：

```
docker run --rm -v "E:\AI\FH1_SWITCH:/work" -w /work devkitpro/devkita64:latest \
  bash /work/eden-test/syntax-check-one.sh /work/projects/nro-slimming/src/<file>.cpp
```

这是本项目认可的第二条验证路径（「从真实构建脚本取参数」的那个脚本本身），
**几秒钟对一个 TU，不是 45 分钟全量构建**。

### 四处缺陷与验证结果

| # | 位置 | 缺陷 | 修法 |
|---|---|---|---|
| 1 | `fh1_waiter_search.cpp:246` | 格式串 **6 个转换符 vs 5 个参数**，且 `thread=`/`object=` 两个标签在说谎 | 改 5v5，标签改成真正打印的值 |
| 2 | `fh1_switch_main_extdata.cpp:2189` | `say()` 不是 printf 风格，调用却写了 3 个转换符 **0 个参数** ⇒ 错误路径原样打印 `%s`/`%08X` | `say` 改变参 + `format(printf,1,2)`，补齐参数 |
| 3 | `fh1_trace.h:213` | `spdlog::level::to_string_view()` 返回 `{ptr,len}` 结构体传给 `%s` ⇒ **aarch64 变参传结构体与传指针寄存器约定不同，真 UB**，只因首字是指针才碰巧能用 | 加 `.data()` |
| 4 | `fh1_switch_main_extdata.cpp:2373` | `sayf(..., "ERR open(%s) failed: %s", blob)` **两个 `%s` 只给一个参数** | 去掉多余的 `%s` |

验证输出：

```
fh1_waiter_search.cpp       : rc=0  diagnostics=4291 B   error: 0   format warnings: 0
fh1_switch_main_extdata.cpp : rc=0  diagnostics=11949 B  error: 0   format warnings: 0
```

### 为什么第 3、4 条是编译器抓的，不是我的审计抓的

`fmtarg-audit.py` 数的是**个数**；编译器数的是**个数 + 类型**。第 3 条参数个数是对的
（`string_view_t` 顶 `%s`），第 4 条参数个数不对但类型层面表现成「期待 `char*` 却拿不到下一个」。
**两者互补，不能互相替代。**

**阳性对照**：`sayf` 早就带 `format(printf,3,4)`（`:2154-2155`），所以第 4 条在编译期就被抓住了；
给 `say` 补上同名属性后，**其余 18 处 `say(...)` 调用一条告警都没有**——这证明属性机制在这个
文件里确实生效，也证明那 18 处本来就是对的。

⇒ **`-Wformat=` 是这套探针代码的现成、免费、且已经在工作的静态检查。**
把它接进构建当门禁，比任何事后脚本都便宜。

### 当前判决（未变）

| 命题 | 状态 |
|---|---|
| 7 个客机线程永久阻塞 | **CONFIRMED** |
| 4 条在 `sub_82465EC0` 的无限等待上 + 1 条在作业队列事件上 | **CONFIRMED** |
| 临界区无辜、`KeCreateEvent` 设计正确 | **CONFIRMED** |
| 全图唯一 `NtReleaseSemaphore` 调用点 = `sub_82474F98` | **CONFIRMED** |
| **`sub_82A74820` 静态不可达** | **FALSIFIED**——vtable 派发，文本普查看不见 |
| 那四个对象该由谁 signal | **UNKNOWN** |

⇒ **下一步仍然是修判据，不是加探针**：CALL-CENSUS 的 watchpoint 必须覆盖
`sub_82A74820` 的**全部五个入口**（`0x82A74820/A0/AC/D4/E4`）**并覆盖间接派发命中路径**。
在这之前，所有「`hits=0`」都只是在用一把已知不准的尺子量。