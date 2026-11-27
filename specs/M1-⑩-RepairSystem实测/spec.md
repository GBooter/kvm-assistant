# M1-⑩ RepairSystem 实测与决策 — 实施规格

- 状态：已批准并实施（2026-11-27，实测通过，已开放产品入口）
- 来源：`KVM助手-一期缺口收尾计划.md` §M1-⑩（T-33）
- 版本基线：kvm-assistant 0.5.0-22，全量 ctest 41/41，矩阵 v1.38
- 目标：在 V1 内制造真实的 dpkg 半配置，直接调用 PackageKit `RepairSystem`，据实况决定是否在产品内开放「修复包系统状态」入口。
- 硬约束：仅改 V1 guest；宿主 KVM 组件、网络、生产域 `linux2022`、既有池一律只读；不自动重启/注销；证据不得把子项当端到端。

## 1. 现状核对（已读代码与证据）

| 位置 | 现状 |
|---|---|
| [repairplan.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/repairplan.cpp#L145-L151) | `repairSystemText(bool)` 已具备两态文案：`verified=true` → 「一键修复包系统状态」；`false` → `sudo dpkg --configure -a` 手动指引 |
| [setuporchestrator.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/setuporchestrator.cpp#L998-L1003) | `Action::RepairPackages` 恒输出 `repairSystemText(false)`，**不调用** `RepairSystem`（F4 降级） |
| [setuporchestrator.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/setuporchestrator.cpp#L300-L320) | 检测复用 `m_detect` + `Pending`（Install/Resume/Repair）；修复入口 `beginRepair()` 先检测再出计划 |
| [setuporchestrator.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/setuporchestrator.cpp#L456-L514) | `onPackageFinished()` 已有「事务退出码≠实况时以 dpkg 为准」的先例（⑦d RemovePackages） |
| [packagekitservice.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/packagekitservice.cpp#L321-L324) | `Method::RepairSystem` 已封装为 `Transaction.RepairSystem(flags)` 异步事务，含看门狗与信号归属判定 |
| [envmanagerpage.h](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/ui/envmanagerpage.h#L99-L105) | 已有「一键修复」按钮 `m_repair`；卡片本身无独立动作按钮 |
| [M1-⑦c_验证记录.md](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/evidence/M1/M1-⑦c_验证记录.md) | T-33 记为「PackageKit 不可激活 → 降级分支生效」 |
| [M1-⑦e_验证记录.md](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/evidence/M1/M1-⑦e_验证记录.md) | ⑦e 为验证 apt 兜底曾 `systemctl mask packagekit`；⑦d 记录表明 RemovePackages 事务在 V1 实际可执行 |

V1 现况（本轮已确认）：
- 域 `m4-test-v1` 原先关机，已 `virsh start` 启动；IP `192.168.122.195`，VNC `127.0.0.1:5900`。
- 登录用户 `m4tes`，口令已在会话中获知，**不写入仓库、日志或本规格**。
- 宿主 `virbr0=192.168.122.1/24`，`default` 网络活动；可经 HTTP 把探针 deb 传入 guest。
- 自动化手段：`virsh screenshot` + `vncdo`（uvx 临时环境）做登录/键入/截图；不依赖 guest 内既有 agent。

## 2. 实测方案（先定结论，再决定是否改代码）

### 2.1 探针包（宿主 `/tmp/m1_share`，不安装到宿主）

构造 `kvm-repair-probe` 1.0（arch all）：

```
DEBIAN/control:
  Package: kvm-repair-probe
  Version: 1.0
  Architecture: all
  Maintainer: kvm-assistant test <test@localhost>
  Description: dpkg half-configured probe for M1-10 (test only)
DEBIAN/postinst:
  #!/bin/sh
  set -e
  if [ ! -f /var/tmp/kvm-repair-probe-ran ]; then
    touch /var/tmp/kvm-repair-probe-ran
    sleep 30
  fi
  exit 0
```

构建：`dpkg-deb --build --root-owner-group` → `kvm-repair-probe_1.0_all.deb`。宿主机只生成文件，不安装任何包。
传输：宿主 `python3 -m http.server 18080 --bind 192.168.122.1`（cwd=`/tmp/m1_share`），guest 内 `curl`/`wget` 下载。

### 2.2 PackageKit 前置（P1）

1. 记录 `systemctl is-enabled/is-active packagekit packagekit.socket`。
2. 若被 mask：`sudo systemctl unmask packagekit packagekit.socket && sudo systemctl start packagekit`。
3. 验证可创建事务（root 调用以避免 polkit 弹窗；后端 aptcc 行为与用户路径一致）：
   `sudo gdbus call --system --dest org.freedesktop.PackageKit --object-path /org/freedesktop/PackageKit --method org.freedesktop.PackageKit.CreateTransaction`
   期望返回 `/org/freedesktop/PackageKit/transactions/tx_...`。

### 2.3 故障注入（F1）

1. 基线：`dpkg -l kvm-repair-probe`、`dpkg --audit`、`grep -A4 '^Package: kvm-repair-probe' /var/lib/dpkg/status`。
2. 注入：`sudo timeout -s KILL 6 dpkg -i /tmp/kvm-repair-probe_1.0_all.deb`（postinst 首次 sleep 30，被 KILL 打断）。
3. 断言：`dpkg -l kvm-repair-probe` 首列 `iF`（若为 `iU` 亦按「半配置/未配置」记录，原因如实写明）；`dpkg --audit` 有该包。
4. 记录注入后 `status` 段落与 `dpkg --audit` 原文到 `evidence/M1/M1-⑩_inject.log`。

### 2.4 调用 RepairSystem（R1）

- 优先：`which pkcon` 存在则 `sudo pkcon repair --noninteractive`（pkcon repair 即 PackageKit `RepairSystem`）。
- 否则：先用 `sudo dbus-monitor --system "type='signal',interface='org.freedesktop.PackageKit.Transaction',member='Finished'"` 后台抓信号，再对 P1 返回的事务路径执行
  `sudo gdbus call --system --dest org.freedesktop.PackageKit --object-path <tx> --method org.freedesktop.PackageKit.Transaction.RepairSystem 0`，
  等待 `Finished u <exit>`，记录 exit 值。
- **判定只看 dpkg 实况**：RepairSystem 之后立即记录 `dpkg -l kvm-repair-probe`、`dpkg --audit`；判定前不得执行任何 `dpkg --configure/-a`、`apt -f install` 等手动修复命令。

### 2.5 判定口径（D1）

| 现象 | 结论 |
|---|---|
| `iF`/`iU` → `ii` 且 `dpkg --audit` 为空（不论事务 exit 是否为 0） | **通过 → 进入第 3 节产品接入** |
| 状态未变或 audit 仍报错 | **不通过 → 维持降级（第 4 节）** |
| 无法创建事务 / RepairSystem 调用即失败 | **环境不可用 → 维持降级（第 4 节）** |

### 2.6 清理与还原（C1）

1. `sudo dpkg --purge kvm-repair-probe`；确认 `dpkg -l` 无残留、`rm -f /var/tmp/kvm-repair-probe-ran`。
2. 关闭宿主 HTTP 服务；删除 `/tmp/m1_share`。
3. `virsh shutdown m4-test-v1` 还原为「关机」原状（不自动重启宿主）。
4. 证据落盘：`M1-⑩_inject.log`、`M1-⑩_repair.log`、`M1-⑩_before-after.log`、UI 截图（登录/终端/事务结果）入 `evidence/M1/ui/`。

## 3. 通过分支：产品接入（精确改动）

### 3.1 `src/base/setuporchestrator.h`

- `Phase` 增加 `RepairPackages`。
- `Pending` 增加 `RepairVerify`。
- 新增成员 `QString m_repairPkgDetail;`。
- 新增公有方法 `void beginRepairPackages();`。

### 3.2 `src/base/setuporchestrator.cpp`

- `beginRepairPackages()`：忙碌/检测中时 `repairFinished(false, "正在检测环境，请稍后再试。", {})`；否则置 `m_repairing=true`，计划仅一项 `{env::Card::Packages, repair::Action::RepairPackages, true}`，`emit repairStarted(1)` 后 `startRepairStep()`。
- `startRepairStep()` 的 `Action::RepairPackages` 分支改为：
  - `m_packageKit` 为空 → note `repairSystemText(false)`，继续下一项；
  - 否则 `m_phase=Phase::RepairPackages`，`m_packageKit->beginTransaction(Method::RepairSystem)`；启动失败 → note「无法启动包系统修复事务（PackageKit 忙）。」，继续。
- `onPackageFinished()` 顶部新增：`m_phase == Phase::RepairPackages` → 记 `m_repairPkgDetail=detail`，`m_phase=Idle`，`startDetect(Pending::RepairVerify)`，返回。
- `onDetectFinished()` 新增 `Pending::RepairVerify` 分支：
  - `fixed = cardState(cards, env::Card::Packages) == env::State::Green`；
  - `fixed` → note `repairSystemText(true)`；
  - 否则 → note 拼接 `m_repairPkgDetail`（空则仅降级文案）；
  - `++m_repairIndex; startRepairStep();`。
- 确认 `busy()` 已覆盖 `m_repairing`，无需新增阶段判断。

### 3.3 `src/base/repairplan.cpp`

- `repairSystemText(true)` 返回 `QStringLiteral("已自动修复包系统状态。")`；`false` 文案不变。

### 3.4 `src/ui/envmanagerpage.h/.cpp`

- 新增 `QPushButton *m_repairPackages = nullptr;`。
- 构造时在按钮行创建「修复包系统状态」（objectName `repairPackages`），默认隐藏；点击 `m_orchestrator->beginRepairPackages()`。
- `applyMerged()`：仅当组件包卡片 `state != Green` 且 `guidance == env::Guidance::RepairPackages` 且非忙碌时显示；其余隐藏。
- `setBusy()` 将 `m_repairPackages` 纳入禁用集合；`repairStarted/Progress/Finished` 复用页面既有处理。

### 3.5 测试

- `tests/test_orchestrator.cpp` 增加断言：`repairSystemText(true)` 不含「未获验证」且含「修复」；`repairSystemText(false)` 含 `dpkg --configure -a`。
- 全量 `ctest` 必须全绿（预期 41/41，不新增测试目标）。

## 4. 不通过分支：维持降级

- **不改任何产品源码**；`setuporchestrator.cpp` 保持 `repairSystemText(false)` 路径。
- 新增 `evidence/M1/M1-⑩_影响分析.md`、`M1-⑩_验证记录.md` 与日志/截图，如实写明失败点（无法创建事务 / RepairSystem 无效 / 事务失败）与复现步骤。
- T-33 保持「降级分支生效」，不宣称一键修复。

## 5. 文件级改动

| 文件 | 变更 |
|---|---|
| `specs/M1-⑩-RepairSystem实测/spec.md`、`tasks.md` | 本规格与任务清单 |
| `evidence/M1/M1-⑩_影响分析.md` | 新增（现状、步骤、判定、风险） |
| `evidence/M1/M1-⑩_验证记录.md` | 新增（实测结果、结论、限制） |
| `evidence/M1/M1-⑩_*.log`、`evidence/M1/ui/M1_10_*.png` | 实测日志与截图 |
| 仅通过分支：`src/base/setuporchestrator.h/.cpp`、`src/base/repairplan.cpp`、`src/ui/envmanagerpage.h/.cpp`、`tests/test_orchestrator.cpp` | 接入 RepairSystem 与入口 |
| `KVM助手-一期缺口收尾计划.md`、`KVM助手-验收追溯矩阵.md`、`debian/changelog` | 状态、v1.39 注记、0.5.0-23 |

## 6. 验证计划

1. 实测阶段按 §2 执行并归档日志/截图；判定写入验证记录。
2. 若通过：`cmake --build build -j$(nproc)` → `ctest --test-dir build --output-on-failure` 全绿；定向运行 `kvm-assistant-test-orchestrator` 并留日志。
3. 代码评审：RepairPackages 阶段与安装/卸载不串扰；`busy()` 门控；失败时不谎报。
4. 回归：`git checkout -- evidence/M1/ui/M1_env_scale1.png evidence/M1/ui/M1_env_scale1.75.png`（ctest 会重写）。
5. 归档与提交：计划状态表、矩阵 v1.39、changelog 0.5.0-23，提交 `feat/test(m1): RepairSystem 实测与决策（M1-⑩）`（不通过时为 `test(m1): RepairSystem 实测（维持降级）（M1-⑩）`）。

## 7. 风险与对策

| 级别 | 风险 | 对策 |
|---|---|---|
| 高 | V1 内 PackageKit 仍不可用 | 按 D1 直接判「环境不可用 → 维持降级」，不强行改产品 |
| 高 | 半配置注入影响 V1 正常使用 | 仅用独立探针包，不碰 KVM 六包；结束 `dpkg --purge` 清理 |
| 中 | `timeout -s KILL` 造成 dpkg 锁残留 | 锁随进程退出释放；异常时 `sudo fuser -k /var/lib/dpkg/lock-frontend` 后重试 |
| 中 | aptcc 事务退出码与实况不一致 | 与 ⑦d 一致，以 `dpkg` 实况判定 |
| 中 | 自动化键入受键盘布局影响 | 优先 `vncdo type`；失败改用 `virsh send-key` 并截图核对 |
| 低 | 截图误含口令 | 登录密码输入后不清屏不截图；所有截图不含密码框内容 |
| 低 | 宿主被误操作 | 所有 `virsh`/`systemctl` 操作均显式 `-c qemu:///system` 或限定 V1；不碰 `linux2022`、`pool`、`系统镜像` |

## 8. 需要批准的事项

请批准按本规格执行 M1-⑩：先在 V1 内完成「半配置注入 → PackageKit `RepairSystem` → 实况比对」，再依据判定结果选择「产品接入」或「维持降级」，并完成证据、计划/矩阵与 changelog 归档与提交。
