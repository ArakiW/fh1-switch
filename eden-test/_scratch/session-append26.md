### 28. 补充：七个体全部是基类 `XObject`，类名区分不了

```
guest=0 的三个：  Added handle:F8000444/044C/0458 for N3rex6system7XObjectE
有客机地址的四个： Added handle:F8000370/03C4/03F8/0404 for N3rex6system7XObjectE
```

**七个都是 `rex::system::XObject` 基类**（`N3rex6system7XObjectE`），
**不是** `XEvent` / `XMutant` / `XTimer`。

⇒ **「客机地址为 0」与「类名」是两个正交维度**：
guest 地址区分得开（0 vs 非 0），类名区分不开。
这排除了「这三个是某类特定内核对象（如 Timer）的宿主替身」这一猜测；
它们是**以基类形态创建的宿主对象**。

⇒ 剩下的问题收得更窄了：**这三个基类 `XObject` 是在哪条代码路径上、
以什么地址被创建并挂进对象表的**（`guest_object_ptr_` 为 0 ⇒
创建时没走 `SetNativePointer` / `InitializeNative`）。
这条线索在 `xobject.cpp` 里 `Added handle:` 那行所在的对象插入点，
判据是「插入前 `guest_object_ptr_` 是否为 0」。