
### 22. 【撤回第 21 节】「XEvent::Set 不镜像」不是根因，是既定设计

第 21 节把「`XEvent::Set` 只写宿主侧 `event_`、不写客机可见的
`header->signal_state`」判成根因。**该判断作废**，理由是代码库自己写明了相反的设计。

## 反证（同一文件里）

`xevent.cpp:64-69`（`XEvent::Query`）：
```cpp
// Query the live host event, not the stale guest header
auto result = rex::thread::Wait(event_.get(), false, std::chrono::milliseconds(0));
if (result == rex::thread::WaitResult::kSuccess) { *out_state = 1; … event_->Set(); }
```

**维护者明确知道客机头会陈旧（「the stale guest header」），并刻意读宿主侧。**
所以「不回写」是**既定设计**，不是漏掉。

`xthread.cpp:713-721` 确实两边都写（`header.signal_state = 1` **且** `exit_event_->Set()`），
但那段注释同时说明了为什么要两边：
> "Setting the guest-visible header.signal_state above **does NOT wake a host-side wait** —
>  they are different objects, and only this one is what Wait() actually blocks on."

**⇒ 两套状态本来就分开；`XThread::Exit` 写两遍是为了让客机也能看见退出状态，
不是因为「必须写两遍才能唤醒」。**

## 于是真正的分水岭是一个可以判决的问题

**重编译客机到底是「直接读客机内存里的 signal 字段」，
还是「一律走内核 API（KeWaitForSingleEvent / Query）」？**

- 若**直接读字段** ⇒ 第 21 节的修法成立（`XEvent::Set` 也要镜像）
- 若**一律走 API** ⇒ 宿主侧的 `event_` 就是唯一真相，**问题在别处**：
  为什么 `event_->Set()`（line 1941，total=231）没有唤醒那个等待方

**现有证据偏向后者**：`0x40100618` 在日志里被 `GetNativeObject` 访问了 5 次
（line 1936/2301/2781/3309/3311）——**那是 API 路径，不是字段轮询**。
若走 API，宿主侧等待本该被 `event_->Set()` 唤醒，而它没有。

## 下一步：判决实验（不猜）

1. **在 `XEvent::Wait` 上加一条 trace**，记录进入/返回与
   `rex::thread::Wait` 的结果。判据：
   - 进入过且从未返回 ⇒ 等待方在这，`Set` 没唤醒它 ⇒ 查 `event_` 的类型/自动复位语义
   - 进入并返回了 ⇒ 等待已成功，问题在**之后**的代码，不是这里
2. 同时记录 `0x40100618` 的 `manual_reset_`（type=1 ⇒ 自动复位）
   与同一时刻的 `event_` 状态，核对 `KeSetEvent` 与消费是否配对。

**⇒ 在拿到第 1 步的读数之前，不要改 `xevent.cpp`。**
第 21 节那句「修法（一处）」同样作废。