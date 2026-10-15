### 31. 【根因闭合】`KeCreateEvent` 往 out-param 里写的是宿主句柄，不是客机 KEVENT 地址

`xboxkrnl_threading.cpp:747-757`：

```cpp
auto ev = object_ref<XEvent>(new XEvent(REX_KERNEL_STATE()));
ev->Initialize(!event_type, !!initial_state);        // 宿主版 Initialize，不是 InitializeNative
if (obj_attributes_ptr) { ev->SetAttributes(…); }
if (handle_ptr) { *handle_ptr = ev->handle(); }      // ← 写的是宿主句柄 F8000xxx
```

**`SetNativePointer` 全项目只有一个调用点**（`xobject.cpp:545`，在
`GetNativeObject` 的客机分派路径里）。而 `XEvent` 有四处构造：

| 位置 | 形态 | 是否赋客机地址 |
|---|---|---|
| `xobject.cpp:708` | `GetNativeObject<T>` 客机分派 | ✅ |
| `xevent.cpp:121` | `new XEvent(nullptr)`（Restore） | ❌ |
| **`xboxkrnl_threading.cpp:747`** | **`KeCreateEvent`** | ❌ |
| `xam_net.cpp:380` | 网络路径 | ❌ |

**⇒ `KeCreateEvent` 造出的每一个事件，`guest_object_ptr_` 都是 0。**
**⇒ 它们照样进了对象表、照样拿到 `F8000xxx` 句柄，
但客机没有任何地址可以指向它们。**

## 正确的 Xbox 360 语义

真机上 `KeCreateEvent(&out, …)` 往 out-param 里写的是
**客机内存中那个 `KEVENT` 的指针**（客机随后拿它去做
`KeInitializeEvent` / `KeSetEvent` / `KeWaitForSingleObject`）。

**这里写的是宿主句柄。客机把它当地址用，宿主再按句柄解析回来，
得到一个 `guest_object_ptr_ == 0` 的宿主对象。**

## 完整因果链（每一环都有代码或日志）

```
客机调 KeCreateEvent(&out, …)
  → xboxkrnl_threading.cpp:756  *handle_ptr = ev->handle()   ← 回填宿主句柄，不是客机地址
  → 客机拿这个 F8000xxx 去 KeWaitForSingleObject
  → 宿主按句柄解析 ⇒ 得到 guest_object_ptr_==0 的宿主 XEvent
  → 不存在任何用客机地址 signal 它的途径
  → 线程永久阻塞（stall 探针：still waiting after 3s，timeout=INT64_MAX）
  → 客机不再执行重编译代码（entries 冻结在 1,073,520，两轮一致）
  → 永不出帧
```

**为什么有 4 个对象是有客机地址的**：那 4 个不是 `KeCreateEvent` 造的，
是客机自己已经有地址、宿主走 `GetNativeObject` 首次触达时包的壳。
**⇒ 分界不是「对象特殊」，是「创建路径不同」**，
与 seq 分界（220/241/268/271 vs 309/311/314）完全吻合。

## 修法（一处，但要先写判据）

`KeCreateEvent` 必须在客机内存里分配一个 `X_KEVENT`、
写好 header、`SetNativePointer(客机地址)`，再把**客机地址**回填给客机；
宿主侧的 `ev` 只作为该客机对象的背面实现（`XObject` 的
`GetNativeObject` 已经支持按客机地址反查，可复用）。

**验收判据（改之前写死）**：
1. `WAIT in … guest=` 对**所有**被等的对象都非 0
2. `stall:` 行数归 0（没有线程再无限等待）
3. `CP-SAMPLE entries` 不再冻结在 1,073,520
4. `GFX-BAND` 那四个函数出现 `hits>0`

**⇒ 四条同时满足才算修好；只满足 1 不算**
（因为「有客机地址」与「能被 signal」是两件事，
第 22 节已经栽过一次「客机可见字段不镜像是既定设计」的坑）。