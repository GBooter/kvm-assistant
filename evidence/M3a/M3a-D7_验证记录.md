# M3a-D7 错误本地化验证记录

- 日期：2026-11-24
- 授权范围：ErrorL10n 错误本地化层 + qtbase 翻译接入复核（T-31 剩余项）
- 方案依据：§3.4 错误消息本地化映射层（B13）、§2.1.2 PackageKit 错误映射
- 设计口径：命中常见错误映射中文；未命中保留原文并在 UI 折叠（tooltip），不吞错

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 纯逻辑 | `src/base/errorl10n.*` | libvirt/PackageKit/文件系统常见错误 → 中文；忙锁识别；保留原文 |
| UI | `vmdetailpage.*`、`vmlistpage.*`、`storagepage.*`、`isolibrarypage.*` | 失败结果显示中文文案，原文放 tooltip |
| 既有 | `src/main.cpp` | qtbase_<locale> 翻译在首个 tr() 前加载（M0 已固化，本轮复核） |

覆盖类别：权限/授权、libvirt 连接、磁盘空间、重名/占用、池/卷/域不存在、未运行、XML 无效、默认网络未启动、取消、pflash 快照、含快照扩容、PackageKit 忙锁。

## 2. 测试结果

- 全量：`ctest` **31/31 通过**，断言合计 **838**（D6 为 813）。
- 新增：`errorl10n` 21 check（纯逻辑）。
- 扩展：`vmdetailpage` 35→39（本地化状态与原文折叠）。
- 证据：
  - `evidence/M3a/M3a-D7_ctest.log`
  - `evidence/M3a/M3a-D7_unit-checks.log`
  - `evidence/M3a/M3a-D7_app-smoke.log`（离屏启动 6 秒正常，124 为超时预期）

## 3. 关键实测

| 输入（节选） | 结果 |
|---|---|
| `Permission denied` | 映射为权限不足，原文保留在 detail |
| `Failed to connect socket: Connection refused` | 映射为无法连接 libvirt |
| `no space left on device` | 映射为磁盘空间不足 |
| `domain already exists` | 映射为名称已存在/占用 |
| `Storage pool not found` / `volume not found` / `Domain not found` | 分别映射 |
| `domain is not running` | 映射为未运行 |
| `XML error: invalid` | 映射为配置无效 |
| `Operation canceled` | 映射为已取消 |
| pflash / `resize ... snapshots` | 复用快照/扩容已有中文兜底 |
| dpkg lock / another process | 映射为“稍后重试，不抢锁”，`isBusyPackageError` 为真 |
| 未知错误 | `mapped=false`，文案与原文一致 |
| 空串 | 回退“操作失败” |

UI 冒烟：详情页失败状态显示“权限不足…”，tooltip 含“原文”；未知错误原样展示。

## 4. 边界与未覆盖

- 关键词映射不是全量词表：未命中的 libvirt/PackageKit 错误仍显示原文（符合 B13 折叠策略）。
- PackageKit 忙锁仅单元层（M1 `packagekitservice` 29 check）；真实 apt 占用注入未在本批执行。
- qtbase 翻译：代码顺序已在 M0 固化并有截图证据（`evidence/M0/M0_qtbase-help-zh.log`）；本批未复跑亮暗/翻译视觉。
- 错误文案未覆盖所有中文前缀组合（部分 writer 错误自带中文前缀 + 原文，映射优先匹配关键词）。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 回归

- 31/31 全绿，既有 30 个目标无回归；应用离屏启动正常。
- 无测试资产残留（本批不涉及 libvirt 写操作）。
