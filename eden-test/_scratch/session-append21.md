
### 23. 【答案】「不出帧」= 6 个客机线程全部无限期卡在内核对象等待上，没有一个被 signal

**这条链每一环都有日志行，而且它一直在日志里——只是我从来没去读
`switch_stall_report` 那个探针。**

## 直接证据

`F800044C` 在**整份日志中只出现 3 行**：
```
3118: Added handle:F800044C for N3rex6system7XObjectE            ← 壳被造出来
3120: WAIT in  obj=2949D140 handle=F800044C lr=0x82a74744
              ctx=yes timeout_ms=9223372036854775807 alertable=0  ← INT64_MAX = 无限
3226: stall: guest thread 7 still waiting after 3s on handle F800044C type 2
```

**没有任何 `KeSetEvent` 落在 `F800044C` 上。**
`obj=2949D140` 与句柄普查 `F800044C … host=000000212949D140` **逐位一致**
⇒ 等待方与对象表是同一个东西，不是「壳与壳」问题。

## 不是一个，是六个

```
stall: guest thread 2  still waiting after 3s on handle F8000370 type 2
stall: guest thread 1  still waiting after 3s on handle F80003C4 type 8   ← TimerNotification
stall: guest thread 4  still waiting after 3s on handle F80003F8 type 2
stall: guest thread 3  still waiting after 3s on handle F8000404 type 8   ← TimerNotification
stall: guest thread 7  still waiting after 3s on handle F800044C type 2
stall: guest thread 6  still waiting after 3s on handle F8000458 type 2
```

**6 个客机线程，6 个不同的内核对象，`timeout_ms` 全是 `INT64_MAX`（无限），
6 个都没有等到 signal。其中 2 个卡在 `type 8` = `TimerNotificationObject`
（永不到期的定时器）。**

两个等待点（`lr`）：
- `0x82A74744`（线程 7）——**作业队列区段**，与线程快照
  `F-handle=F8000440 run lr=82A74744 r30=83316594`（`r30` 即队列自旋锁）对上
- `0x82465EF8`（线程 1/2/4/5）——公共等待辅助
- `0x82A7A148` / `0x82A7A8BC`（线程 6）

## 与之前所有观测的关系

- 第 16/18/19 节追的 `0x40100618` **不是**卡住的那个：
  它**被 signal 过**（`lr=0x824713fc thread_seq=2 total=231`），
  `GetNativeObject` 访问它 5 次。**它不是墙。**
- 第 21 节的「`XEvent::Set` 不镜像」已在第 22 节撤回。
- 「客机停止执行重编译函数」（`entries` 冻结在 1,073,520）现在有了解释：
  **6 个线程都阻塞在宿主侧的 `rex::thread::Wait` 里，那里不执行任何重编译代码，
  也不进任何函数入口环。** 入口环看不到它是对的。

## 判决

**客机启动了 6 个工作线程、建好了它们要等的事件/定时器，
然后全部进入无限期等待；而负责 signal 的那条路径从未送达。**

下一刀不再是「哪个函数停了」，而是：
1. **谁本该 signal 这 6 个对象**（`0x82A74744` 那条作业队列路径是首要嫌疑）
2. **两个 `type 8` 定时器为什么永不到期**——`0x82465EF8` 是公共等待辅助，
   定时器不触发通常是宿主 tick 没有接上，而不是客机错

**教训**：`XObject::Wait` 里的 `switch_stall_report` 探针
（`xobject.cpp:399-406`，打印 `WAIT in obj= handle= lr= ctx= timeout_ms=`）
**早就把答案写在脸上了**，只是它默认门控，而我一路在用 PC 环、句柄普查、
XOBJ 探针绕远路。**先列出所有已有探针，再决定要不要新写一个。**