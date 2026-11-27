# M1-⑩ RepairSystem 实测与决策 — 任务清单

> 状态：已完成（2026-11-27）。实测结论：通过，已开放产品入口。

## T1 影响分析与探针准备
- [x] 写 `evidence/M1/M1-⑩_影响分析.md`（现状、V1 步骤、故障注入、判定口径、风险、回退）。
- [x] 宿主构建探针包 `kvm-repair-probe_1.0_all.deb`（postinst 首次失败），放 `/tmp/m1_share`。
- 验收：不影响宿主已装包；`dpkg-deb -I` 可读。

## T2 V1 登录与 PackageKit 前置
- [x] VNC 登录 `m4-test-v1`（用户 `m4tes`），打开终端；后续改用临时 SSH 自动化。
- [x] 记录并必要时 `unmask/start packagekit`；`CreateTransaction` 返回事务路径。
- 验收：能创建 PackageKit 事务；日志 `M1-⑩_pkgkit-prereq.log`。

## T3 故障注入
- [x] 记录基线 `dpkg -l kvm-repair-probe` / `dpkg --audit`。
- [x] 用 `postinst` 首次 `exit 1` 制造稳定 `iF`（`timeout -s KILL` 会留下 journal 被自动重放，已弃用）。
- 验收：`dpkg --audit` 报出探针包且 3 秒后保持；日志 `M1-⑩_inject.log`。

## T4 调用 RepairSystem 并判定
- [x] `pkcon repair --noninteractive`（同 D-Bus `Transaction.RepairSystem`）两次复跑。
- [x] 判定仅看 dpkg 实况：`iF` → `ii`，`dpkg --audit` 清空。
- 验收：**通过**；日志 `M1-⑩_repair-run1.log`、`M1-⑩_repair-run2.log`。

## T5 清理与还原
- [x] `dpkg --purge kvm-repair-probe`；删除 `/var/tmp/kvm-repair-probe-ran`。
- [x] 关闭宿主 HTTP 服务并删除 `/tmp/m1_share`；V1 已恢复关机态（先 shutdown，未响应后 destroy）。
- [x] 临时安装的 `openssh-server` 已卸载。
- 验收：V1 无探针残留；日志 `M1-⑩_cleanup.log`。

## T6A 通过分支：产品接入
- [x] `setuporchestrator.h/.cpp`：`Phase::RepairPackages`、`Pending::RepairVerify`、`beginRepairPackages()`、RepairSystem 调用与实况复核。
- [x] `repairplan.cpp`：`repairSystemText(true)` 文案。
- [x] `envmanagerpage.h/.cpp`：组件包卡片「修复包系统状态」入口与忙碌门控。
- [x] `tests/test_orchestrator.cpp`：两态文案断言。
- 验收：构建成功；全量 ctest 41/41；orchestrator 106 checks / 0 失败。

## T6B 不通过分支：维持降级
- [x] 不适用：T4 实测通过，按 T6A 接入产品；不通过分支未采用。

## T7 归档与提交
- [x] `evidence/M1/M1-⑩_验证记录.md`、日志与 `M1-⑩_ctest.log`、`M1-⑩_orchestrator_unit.log`。
- [x] 计划状态表更新；矩阵 v1.39 注记（T-33/T-32a）；`debian/changelog` 0.5.0-23。
- [x] `ctest` 后还原 `evidence/M1/ui/M1_env_scale*.png`。
- [x] 提交：`feat/test(m1): RepairSystem 实测与决策（M1-⑩）`。
- 验收：受限项明确标注，证据可追溯。
