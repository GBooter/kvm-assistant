# M1-⑦c 一键修复：影响分析

- 日期：2026-11-25
- 触发：⑦a/⑦b 已交付（九卡仪表盘 + 安装编排），修复入口仍为禁用态；T-03/T-33 端到端不可达
- 对应方案：§2.1.3 一键修复、F4（RepairSystem 接口存在 ≠ 可用）、§4.5
- 前置已交付：`repairplan`（`planForCard/buildPlan/decideUnload/repairSystemText`）、`helperclient`（add-groups/remove-groups/service-ctl）、`PackageKitService`（Resolve/InstallPackages/RepairSystem）、`libvirtwriter::ensureDefaultNetwork/ensureDefaultPool`、`SetupOrchestrator`（S1~S6）

## 1. 缺口盘点

| 层 | 已有 | 缺 |
|---|---|---|
| 判定 | 红/黄卡 → 修复动作映射；F2 卸载消费者判定 | 动作去重与依赖排序（网络/池必须在服务之后，装包最先） |
| 编排 | 安装链路 S1~S6 | **无修复执行链**：从九卡生成计划后，无法串行执行装包/起服务/加组/补网络/补池并汇总结果 |
| UI | 九卡 + 安装进度条 | 修复入口禁用；无修复计划确认、执行进度、结果与手动指引展示 |
| 包系统 | `PackageKitService::Method::RepairSystem` 封装 | **F4 未实测**：V1 的 PackageKit 不可激活，无法验证 RepairSystem 对 dpkg 半配置的真实效果 |

## 2. 范围与决策

- 修复动作 = 缺什么补什么，复用安装链路子步骤：装包（PackageKit）、起服务（helper）、加组（helper）、补默认网络/池（libvirt 服务线程）。
- **不自动重启/注销**：加组成功后仅提示注销重登（与 ⑦b 口径一致）。
- **F4 降级**：RepairSystem 在 V1 无法实测，本轮**不调用、不宣称一键修复**；遇到 `RepairPackages` 卡片时输出 `repairSystemText(false)` 的手动指引（`sudo dpkg --configure -a`），并在结果页列为「需手动处理」。
- 修复不写 `setup-state.json`（S0~S6 描述安装进度；修复是独立操作），仅复用其编排器生命周期与忙碌判定。
- 修复与安装/卸载互斥：任一方 `busy()` 时入口禁用。

## 3. 执行顺序（纯函数，可单测）

`repair::orderPlan(buildPlan(cards))`：

1. 去重：同一动作只保留一次（如「组件包」与「Win11 组件」都映射 `InstallPackages`）。
2. 依赖排序：`InstallPackages → RepairPackages → StartService → AddGroups → DefineNetwork → DefinePool`。
3. 不可自动项（BIOS/透传/ReloadModule/Relogin/ManualOnly）保持原相对顺序，排在自动项之后，作为指引展示。

## 4. 文件级影响

新增：
- `tests/test_orchestrator.cpp` 增加排序/去重/文案断言（并入现有用例集）

修改：
- `src/base/repairplan.h/.cpp`：新增 `actionTitle(Action)`（中文动作名）与 `orderPlan()`
- `src/base/setuporchestrator.h/.cpp`：新增 `beginRepair()`、修复阶段（`Phase::Repair`）、逐动作推进，复用 PackageKit/Helper/Libvirt 回调；新增信号 `repairStarted/repairProgress/repairFinished`；修复模式下 `busy()` 为真
- `src/ui/envmanagerpage.h/.cpp`：`m_repair` 可用；点击后展示计划确认 → 执行 → 进度 → 结果（自动完成项、需手动项、需重登提示）→ 自动重新检测
- `translations/kvm-assistant_zh_CN.ts`：新增文案
- `evidence/M1/M1-⑦c_验证记录.md`、矩阵 v1.29

不改：`envdetector`、`setupstate`、`helperguard`（沿用现有白名单，无新增特权面）、`libvirtwriter`。

## 5. 风险与对策

| 级别 | 点 | 对策 |
|---|---|---|
| 高 | 修复与安装共用 Phase，易互相踩状态 | 引入 `m_repairMode`，仅在修复分支改变回调走向；安装路径回归 ctest + V1 复跑 |
| 高 | 缺包时先起服务必然失败 | 顺序固定「装包 → 服务 → 网络/池」；装包失败即中止并报告 |
| 中 | 加组后会话未生效，用户误以为修复失败 | 结果页显式「需注销重登」，不重复调用 helper |
| 中 | RepairSystem 未验证却展示一键按钮 | 恒用 `repairSystemText(false)` 降级文案，T-33 记为「降级分支生效」 |
| 中 | 修复期间用户点安装/卸载 | 统一 `busy()` 门控，按钮禁用 |
| 低 | V1 的 PackageKit 不可用导致「装包」项无法修复 | 如实报告失败原因，不静默跳过 |

## 6. 验证计划

- 单元：`buildPlan/orderPlan/actionTitle/repairSystemText`（去重、顺序、F1 不误判、降级文案）
- 全量回归：ctest 全绿
- V1（真实副作用、可回滚）：
  1. 注入故障：`virsh net-destroy default`、`virsh pool-destroy default`、`systemctl stop libvirtd`、`gpasswd -d m4tes libvirt/kvm`
  2. 应用内点击「一键修复」，记录确认页、进度、结果页
  3. 断言：libvirtd 运行、default 网络/池活动且自启、`/etc/group` 重新包含 m4tes；组生效提示要求重登
  4. 若 GUI 会话不可用，退回 TTY + 环境页截图（应用仍在图形会话外启动时不可点按，则先恢复会话）

## 7. 验收映射

| 验收项 | 本轮覆盖 |
|---|---|
| T-03 | 真实停服务/停网络/删组后，一键修复恢复（V1） |
| T-33 | RepairSystem 无法实测 → 降级分支生效，UI 不宣称一键修复 |
| T-32a | 修复入口可用性随阶段门控（不改变共存结论） |
