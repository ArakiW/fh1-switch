
### 6. 发现第三个「仪表失灵」：整族 kernel import trace 被 cvar 挡死

**现象**：`runs/ptrfix-...` 的全部日志里 `REXKRNL` **一次都没出现**；
用 `-LogFilter '*:Debug'` 重跑（`kfilter-20261006-20261006-135550`，
日志 35.5 KB → 910.5 KB，过滤器确实生效），
`ExCreateThread` / `KeSetEvent` / `KeWaitForSingleObject` / `NtResumeThread`
**仍全是 0 次**。

**根因链**（逐层查到）：

```
REXKRNL_IMPORT_TRACE(name,...)   kernel_state.h:56
  -> REXKRNL_NOISY_TRACE          macros.h:125
  -> REXLOG_CAT_NOISY_TRACE       macros.h:45
  -> REX_LOG_NOISY_IMPL          macros.h:25
       if (!REXCVAR_GET(log_noisy)) break;      <-- 门在这里
REXCVAR_DEFINE_BOOL(log_noisy, false, "Log", ...)   logging.cpp:45
```

**默认 `false`，而且本项目从未打开过。** ⇒ 凡是走 `*_NOISY_*` 的宏
（`REXKRNL_IMPORT_TRACE` / `REXKRNL_IMPORT_RESULT` / `REXKRNL_IMPORT_WARN`、
`REXSYS_NOISY_*`、`REXGPU_NOISY_*`、`REXFS_NOISY_*`）**一条都不会落盘**。

⇒ **「客机调了哪个 kernel import、传了什么参数、返回了什么」这一整类问题，
在本项目里从来不可观测。** 之前所有关于 kernel 层调用链的推断都是在没有这层
证据的情况下做的。

**能不能免费打开？不能。** cvar 三个来源（`cvar.h:144-150`）：
`kDefault` / `kConfig`(TOML) / `kEnvironment`(`REX_*`) / `kCommandLine` / `kRuntime`。
- `LoadConfig()` **生产代码从不调用**，只在 `tests/unit/core/cvar_test.cpp` 里出现；
- `ApplyEnvironment()` 只在 `src/ui/windowed_app_main_sdl.cpp:41`
  和 `src/rexglue/main.cpp:79` 调用——
  **Switch NRO 这条路（`projects/nro-slimming/src/`）一个都没调**。

⇒ 打开 `log_noisy` **必须改代码 + 重建**。

**这是今天发现的第三个「仪器自己坏掉」类缺陷**：
1. `build-verify.sh` 的 nm 只出 1 行（长期 `CHECKER BROKEN`，已修）
2. `syntax-check-one.sh` 漏传 `FH1_CALL_CENSUS` ⇒ `#if` 内 1150 行从未被编译（已修）
3. **`log_noisy` cvar 默认关 ⇒ 整族 kernel import trace 从未落盘（本条）**

三个的共同形状：**不是「没测」，是「以为测了」。**

**下一刀（一行诊断构建）**：强制 `log_noisy = true`，一次性解锁
`ExCreateThread` / `KeWaitForSingleObject` / `KeSetEvent` 的真实调用与返回值，
直接判定 `F8000378` 到底是 guest 调 `ExCreateThread` 建的、还是走了别的路径
（当前证据倾向于后者——`ExCreateThread` 在 import 表里只被引用 1 次，
而句柄表里 Thread(12) 有 3 个，其中 `F8000374` 与 `F8000378`
共用同一个宿主指针 `00000021273FE360`）。
