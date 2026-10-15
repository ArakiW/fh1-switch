
### 10. 缺口的真实形状：两个 ~6 KiB 的**数据表**，不是 383 个散落的函数

第 9 节把两个缺口写成「两个连续的 64 KiB 区段」——**那个说法是错的，是按
64 KiB 对齐的桶统计出来的假象。** 精确范围是：

```
region 0x82A7xxxx  84 targets  实际范围 0x82A7DDD0..0x82A7F6EC  跨度 6428 B (6.28 KiB)
region 0x831Exxxx 299 targets  实际范围 0x831ECE0C..0x831EE5EC  跨度 6112 B (5.97 KiB)
```

**地址间距结构（这是决定性证据）：**

```
0x82A7xxxx   间距全部是 4 的倍数：4 字节 x43、8 字节 x26、16 字节 x4 …
             前 16 个地址完全连续：
               DDD0 DDD4 DDD8 DDDC DDE0 DDE4 DDE8 DDEC
               DDF0 DDF4 DDF8 DDFC DE00 DE04 DE08 DE0C
0x831Exxxx   299 个间隔中 276 个恰好 16 字节，平均间距 20.5 B
             CE0C CE1C CE2C CE3C CE4C CE5C CE6C CE7C CE8C CE9C …
```

**100% 的间隔都是 4 的倍数，且是完美等差数列。**
**这是数据表的形状，不是函数体的形状。**

**⇒ 判决（比第 9 节更精确）**
客机执行的是 `bl 0x82A7DE0C`，而 `0x82A7DDD0..0x82A7DE0C` 是**一张 4 字节步长的
函数指针表**。ReXGlue 扫描到这一段时判定它是 **embedded data**
（SDK 默认 `data_region_threshold = 16`：「连续 16 条非法指令即标记为内嵌数据」，
`max_jump_extension = 65536`），于是**没有为表内的条目生成任何函数体**——
这是正确行为，问题是客机的 `bl` 真的跳进了表里。

**高概率机制（PROBABLE，未证伪）**：这些 `bl` 是**被误解码的间接调用**。
原指令应是 `lwz`（从表里取指针）+ `blr`，ReXGlue 在这些调用点没有套用
跳转表，就把它当成直接 `bl <表项地址>` 发射了出来。`config/rexglue/analysis/main-xex.toml`
里没有任何 `0x82A7` / `0x831E` 的手工覆盖，确认排除项不来自本项目配置。

**修法方向（SDK 文档已给的两条路）**：
1. `[analysis] data_region_threshold` 调大 / `max_jump_extension` 调整，让扫描器
   不要把这 ~6 KiB 判成 data；
2. `[functions]` 段用手工覆盖强制声明边界
   （`0x82A7DDD0 = { size = 0x1A40 }` 之类），README 明确支持
   `name` / `size` / `end` / `parent` 四个字段。

**旁证**：`codegen.log` 里 `Function 0x8241A370 is 2535568 bytes, exceeds
max_file_size_bytes (1048576)` —— 另一个「太大写不出去」的函数，
`0x8241A370` 正好落在之前观测到的 24% 热点簇里。同一类边界问题的另一个面。
另：`Codegen summary: 0 written, 615 unchanged` ⇒ 生成树是旧产物，
补完函数后需要重跑 codegen 才生效。
