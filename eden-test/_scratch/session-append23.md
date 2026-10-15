
### 25. 【再撤回】「客机被 `bctr` 送进内核等待」不成立

第 24 节把 `0x82A74744` 读成「`bctr` 间接跳转的落点」，并推出
「`Count()` 对非 `0x82A7` 目标直接 return，所以那 70,403 次全是段内的、
客机跳出去的 import 一次没被计」。**两条都不成立。**

## 反证

`pinyon_shift_pch.h:482-492`：
```cpp
#define REX_CALL_INDIRECT_FUNC(x)                            \
  uint32_t rex_indirect_target_ = (uint32_t)(x);             \
  fh1_watch::Count(rex_indirect_target_);   /* ← 无条件计数 */  \
  if ((uint32_t)(rex_indirect_target_ - REX_CODE_BASE) <      \
      REX_CODE_SIZE + REX_THUNK_RESERVE_SIZE) [[likely]] {   \
    rex_indirect_func_ = REX_LOOKUP_FUNC(base, …);           \
  } else { rex_indirect_func_ = nullptr; }
```

**每个 `bctr` 目标都无条件过 `Count()`。** 「只数 `0x82A7` 段」是错的。

而普查的实际读数更强：
```
CALL-CENSUS all_indirect=70403
OOR-IMAGE indirect targets: total=0   image=82000000-83620000
GFX-BAND  inband=0
```
**⇒ 70,403 次间接跳转全部落在 XEX 映像内：没有一次跳到 import thunk，
没有一次跳到映像外（垃圾），也没有一次进 GFX 带。**

**⇒ 「客机是从 `bctr` 跳进内核等待的」作废。**
`WAIT in … lr=0x82a74744` 里的 `lr` 是**一次直接 `bl` 的返回地址**
（`REX_CALL_INDIRECT_FUNC` 在派发前也会设 `ctx.lr`，两者都会产生这种形态），
它只说明「等待是从 0x82A74744 之后的代码返回的」，
**不能区分那次调用是 `bl` 还是 `bctrl`。**

## 目前真正站得住的（全部有日志行）

1. **6 个客机线程无限期卡在内核对象等待上**，`timeout_ms = INT64_MAX`，
   无一被 signal（`switch_stall_report` 的 stall 行直接点名了 6 个线程/句柄）。
2. **两个 `type 8`（TimerNotificationObject）永不到期**，且这是**后果**：
   `xtimer.cpp:66-77` 的回调只投 `EnqueueApc` 给请求线程，
   而那个线程自己卡着 ⇒ APC 永不被 `RundownAPCs()` 消费。
3. `0x40100618` **被 signal 过**（`lr=0x824713fc thread_seq=2`），**不是墙**。
4. `XEvent::Set` 不镜像客机 `signal_state` 是**既定设计**（第 22 节）。
5. 70,403 次间接跳转**全部落在 XEX 映像内**，既没跳 import 也没跳垃圾。
6. 客机停止执行重编译函数（`entries` 冻结在 1,073,520，两轮一致）：
   6 个线程都阻塞在**宿主侧** `rex::thread::Wait` 里，
   那里既不执行重编译代码、也不进函数入口环 —— **入口环看不到它是对的。**

## 还没回答的（不要在这一条上继续推）

**谁本该 signal 那 6 个对象。** 现有证据不足以区分：
- (a) 客机按设计在某处 signal，但那条 import 从未被调（需要 import 调用者栈）
- (b) 宿主侧的 `event_` 与客机看到的句柄不是同一个（需要句柄↔wait_handle 映射）
- (c) 客机确实漏调（那就是客机语义问题，不是移植 bug）

**⇒ 判决实验应该是「在 `XObject::Wait` 里记录 guest 地址 ↔ host wait_handle ↔
object 指针 ↔ 句柄」四元组，并同时记录 `XEvent::Set` 的同一组**，
一次跑完就能区分 (a)/(b)/(c)。不要再用只带一个键的探针。