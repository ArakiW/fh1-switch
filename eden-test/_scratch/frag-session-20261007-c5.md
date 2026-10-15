---

## 2026-10-07 追记 · 第四轮六续 · 新计数器自身的名字校验，以及旧 watch 清单的覆盖率实测

### 为什么必须先校验名字

本项目的记忆里有一条硬教训：`sub_<addr>` **经常不是真名**（`0x82A7DE0C` 实为 `__savegprlr_29`）。
今天已经栽了四次「探针看起来在工作、实际是哑的」：`fh1_str_probe` 存 `*p`、
`log_noisy` 默认 false、`WORKER-VTABLE` 格式串 6v5、`Count()` 只盯入口 0。

**如果 `kFnWatch` 里的名字对不上真实符号，我刚加的 FN-WATCH 就会是第五个哑探针，
而且照样输出 0。** 所以在跑构建之前先机械校验，不靠「应该没问题」。

工具：`eden-test/_scratch/fnwatch-name-check.py`，直读
`.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp`（20.9 MB）。

### 校验结果

解析 **419,524** 条 `SetFunction(...)` 注册、**76,885** 个不同符号名。

对照：
- 阳性（必须找到）：`__savegprlr_29` ✓、`__restgprlr_27` ✓、`__imp__RtlEnterCriticalSection` ✓
- 阴性（必须缺席）：`sub_DEADBEEF` ✓ 缺席、`sub_00000000` ✓ 缺席

**14 个 watch 名字全部为真：`VERDICT: PASS`。**

### 但入口计数把旧 watch 清单的问题量化得非常刺眼

| 函数 | 注册入口数 | 旧 `kTargets[]` 盯了几个 |
|---|---|---|
| `sub_82A6C940` | **30** | 1 |
| `sub_82DCEC28` | **30** | 1 |
| `sub_829FD808` | **28** | 1 |
| `sub_82A7A280` | **25** | 1 |
| `sub_82AED388` | 19 | 1 |
| `sub_829EE7B8` | 18 | 1 |
| `sub_82A6C940` 系列 / `sub_82C204B8` | 8 | 1 |
| `sub_82A746F8` | **10** | 1 |
| `sub_82A75328` | 6 | 1 |
| `sub_829FD1D8` | 6 | 1 |
| `sub_82A73840` | 4 | 1 |
| `sub_82A65D38` | 2 | 1 |
| `sub_82A74820` | **5** | 1 |
| `sub_82465EC0` | 5（含 `0x82465EF8` ✓） | 1 |

**旧清单对 `sub_82A6C940` 只覆盖了 30 个可能到达地址中的 1 个，对 `sub_82A7A280`
只覆盖 25 个中的 1 个。** 加上 `Count()` 只挂在 `REX_CALL_INDIRECT_FUNC` 上（直接调用不可见），
那些 `hits=0` 基本上**没有在测量任何东西**。

⇒ 文档里所有形如「`82A7xxxx hits=0` ⇒ 客机没走到作业队列 / 图形初始化」的句子，
**在 FN-WATCH 读数出来之前一律降级为「未知」。**

### 一个顺带的确认

`sub_82465EC0` 的 5 个入口是 `0x82465EC0 / EC8 / EDC / **EF8** / F18`——
`0x82465EF8` 正是那 4 个冻结线程的 `lr` 所在，**在列表内**。
所以「4 条线程阻塞在这个函数里」这个结论不受 watch 缺陷影响，是稳的。
被 watch 缺陷污染的是「哪些函数**没**被走到」这一类否定命题。

### 下一步

全量构建已在容器里跑起来（`link-trace.sh`，`devkitpro/devkita64`，日志
`.local/logs/link-trace-20261007.log`）。构建完成后部署并跑一轮，读 `FN-WATCH` 块。