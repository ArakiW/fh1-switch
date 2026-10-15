
### 26. 判决实验落地：`WAIT in` 加上客机地址

**改动只有一处**（`xobject.cpp:399-406`，宿主 `system_xobject` TU）：

```cpp
- KS_TRACEF("WAIT in  obj=%08X handle=%08X lr=%s ctx=%s timeout_ms=%lld alertable=%u", …);
+ KS_TRACEF("WAIT in  obj=%08X handle=%08X guest=%08X lr=%s ctx=%s timeout_ms=%lld alertable=%u",
+           …, handle(), guest_object(), …);
```

`guest_object()`（`xobject.h:162`，返回 `guest_object_ptr_`）**本来就在对象里**，
探针一直没打它。拿到之后，`WAIT in guest=…` 就能和
`KeSetEvent … hostptr=…`（客机 `X_KEVENT*` 地址）**在同一量纲上取交**
——这正是第 11 节用现有日志做失败的那次比较（当时拿客机 VA 比宿主 `this`）。

**判据：**
- **交非空** ⇒ 唤醒路径坏了：那些对象**确实被 signal 过**，但等待方没被唤醒
  ⇒ 问题在宿主 `event_` 与实际等待机制之间
- **交为空** ⇒ 信号路径**根本没送到**那 6 个对象
  ⇒ 客机漏调，或客机等错了句柄

**两种结果都直接指向修法，不再需要猜。**

---

**这一节顺带记一次方法学失败**：为这一处改动写独立编译检查时，
我**连续三次**用手搓的 include 列表失败——
`command not found` → `fmt/format.h: No such file` → （早前一次）`rex/ppc.h`。
三次全是我的参数重建不对，**不是代码问题**。
`check-guest64.sh` 能通过，是因为它 `sed` 了真实脚本里的 `$INC`；
我在这里没有照做，等于把已经解决过的问题又犯了一遍。

**⇒ 规则（写下来，下次照做）**：
新增/修改一个 TU 后的验证，**要么从真实构建脚本抽 `$INC`**，
**要么直接跑真实构建**。
**中间态（自己拼一份 flag）永远比这两个差**，
而它的失败模式与代码的真实失败模式**不可区分**——
这正是它危险的地方。