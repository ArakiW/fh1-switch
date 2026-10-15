# FH1-Switch 项目状态

> 初始化模板。尚未发生的构建和实测必须保持 NOT_RUN，不能从开发总纲推导完成状态。

## 当前摘要

- 文档基线：FH1_SWITCH_DEVELOPMENT_PLAN.md v1.0，2026-09-15
- 当前主任务：T00 / M0，读取真实仓库并建立基线
- 当前实现状态：NOT_STARTED
- Windows 基线：NOT_RUN
- Switch 工具链：NOT_BUILT
- Switch 实机：NOT_RUN_ON_DEVICE
- 可玩性：UNKNOWN
- 帧率/分辨率/内存实测：UNKNOWN

## 版本指纹

| 字段 | 实际值 | 证据 |
|---|---|---|
| Pinyon commit | UNKNOWN | 实施端读取 git |
| ReXGlue base commit | UNKNOWN | 实施端读取锁定配置 |
| 上游补丁集合哈希 | UNKNOWN | 待审计 |
| Switch 补丁集合哈希 | UNKNOWN | 尚无实现 |
| 输入核验结果 | NOT_RUN | 用户本地输入 |
| Codegen 版本 | UNKNOWN | 待核实 |
| 目标编译器/target triple | UNKNOWN | 待验证 |
| libnx/deko3d/UAM | UNKNOWN | 待记录 |
| 设备/系统/运行模式 | UNKNOWN | 待实机读取 |

## 里程碑

| 里程碑 | 状态 | 验收证据 | 阻塞 |
|---|---|---|---|
| M0 版本、输入、Windows 基线和审计 | NOT_STARTED | 无 | 待执行 |
| M1 Switch 工具链/能力探针 | NOT_STARTED | 无 | M0 审计 |
| M2 CPU、内存、同步 | NOT_STARTED | 无 | M1 |
| M3 关键 GPU/Shader 探针 | NOT_STARTED | 无 | M1 与所需本地样本 |
| M4 游戏菜单整合 | NOT_STARTED | 无 | M2、M3 |
| M5 可驾驶切片 | NOT_STARTED | 无 | M4 |
| M6 赛事与存档闭环 | NOT_STARTED | 无 | M5 |
| M7 30 帧优化/UI | NOT_STARTED | 无 | M6 |
| M8 稳定性/本地交付 | NOT_STARTED | 无 | M7 |
| M9 实验 60 帧 | NOT_STARTED | 无 | 独立正确性与性能门槛 |

## 当前任务卡

```text
任务 ID：T00
目标：读取真实上游规则、检查工作区、记录版本与目录。
允许修改：新建审计文档；不覆盖原文件。
禁止修改：上游版本、游戏输入校验、游戏行为、现有未提交改动。
验收：规则与版本来源明确，目录真实，不虚构构建结果。
```

## 风险 / 阻塞

| ID | 状态 | 事实或未知项 | 下一项验证 |
|---|---|---|---|
| R01 | UNKNOWN | 目标 Clang/C++23 运行库兼容性 | M1 合成程序 |
| R02 | UNKNOWN | guest 地址、别名与异常实现 | M2 |
| R03 | UNKNOWN | 关键 GPU 语义及开销 | M3 |
| R04 | UNKNOWN | 实际驻留和生成代码体积 | 构建/实机测量 |

## 本轮实际执行

尚未执行。不要保留下面的占位描述作为成功证据。

| 命令/操作 | 环境 | 结果 | 日志 |
|---|---|---|---|
| NOT_RUN | UNKNOWN | NOT_RUN | 无 |

## 最新完成报告

```text
实际改动：无
实际测试：无
未执行项：所有构建、游戏和实机验证
当前阻塞：尚未开始读取实际工程
下一项：T00
```

## 历史记录

- 文档初始化；所有实现状态待验证。
