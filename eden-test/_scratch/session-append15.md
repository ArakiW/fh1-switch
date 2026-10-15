### 17. 换仪器：`sub_82CBCC58` 寄存器级探针已就位

函数入口级探针在这个问题上**已经用尽**（它在循环体内看不见任何东西）。
改成函数内/寄存器级——只改**两个 TU**：

**guest 侧（`pinyon_shift_recomp.64.cpp`，1 个 TU）**，在 `bl 0x82A7DE0C` 的
**前后各插一次**：

```cpp
#if FH1_CALL_CENSUS
extern "C" void fh1_cbcc58_probe(std::uint32_t stage, std::uint32_t r1,
                                 std::uint32_t r3, std::uint32_t r4,
                                 std::uint32_t r6, std::uint32_t r7,
                                 std::uint32_t r8, std::uint32_t r11,
                                 std::uint32_t lr);
    // stage 0 = 调用前
    // stage 1 = loc_82CBCC60（返回后第一条访存之前）
#endif
```

**宿主侧（`fh1_switch_main_extdata.cpp`）**：`fh1_cbcc58_probe` + 32 槽环形 +
心跳打印 `CBCC58 seq= stage= r1= r3= r4= r6= r7= r8= r11= lr=`。
门控照旧把热路径成本压成一次比较：**前 32 次全记，之后每 4096 次记一次**
（客机若卡在这个函数的紧循环里，32 条已经够看了）。

**`r6` 是首要嫌疑**：返回后第一条就是 `lhz r11,4(r6)`，而整个函数
（`lhz` 读 u16 字段 / `mulli r8,r8,40` / `sth` 写回 `r6` / 末尾 `divwu`）
是一次 **40 字节步长的结构体遍历**。

---

**验证过程里我自己栽了三次，值得记：**

1. **负控的 sed 是空操作。** 我按「调用点」的文本去破坏，而
   `fh1_cbcc58_probe(0u, ctx.r1.u32, …` 在 **guest** 文件里，host 文件里没有。
   副本与原文件相同 → 编译通过 → 我的脚本正确地判成
   `NEGATIVE CONTROL INVALID` 并退 22。
   **⇒ 脚本现在先 `cmp -s` 断言 sed 真的改了东西**，否则直接判负控无效。
   *（这也是为什么「负控失败」和「负控无效」必须分开报。）*
2. **手搓 guest 的 `-I` 列表连栽两次**：`rc=127`（PATH 里没编译器）、
   `rc=1`（缺 `fmt/format.h`）。改成从真实脚本里抽 `INC` 后仍然缺 `rex/ppc.h`。
   **⇒ 停止重造，直接跑 `build-all-aarch64.sh`。** 真实构建脚本**就是**
   guest 侧的检查；重造它的 flag 永远比跑它差。验证脚本已砍回只做宿主负控。
3. **宿主侧最终验证通过**：负控在 `nc-cbcc58-tmp.cpp:641:38:
   error: expected primary-expression before ')' token` **正确失败**，
   正控 `HOST REAL rc=0`。

---

**这一跑要回答的问题**：`CBCC58` 环里 `stage=0`（调用前）与 `stage=1`（返回后）
的 `r1` / `r6` / `lr` 是什么值，以及两次调用之间发生了什么。
拿到它才知道「客机为什么停在这里」——前面六轮都停在这一步之前，
因为量错了东西或者量错了层级。