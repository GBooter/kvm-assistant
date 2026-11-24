# M1-⑦c 一键修复：验证记录

- 日期：2026-11-25
- 范围：红/黄卡 → 修复计划 → 串行执行（装包/起服务/加组/补网络/补池）→ 结果汇总；F4 RepairSystem 降级
- 依据：`evidence/M1/M1-⑦c_影响分析.md`；方案 §2.1.3、§4.5
- 结论：**V1 内真实「停服务 / 停网络 / 删组」故障均可由一键修复恢复**；RepairSystem 未实测，UI 恒用手动指引（T-33 记降级分支生效）

## 1. 交付内容

| 文件 | 说明 |
|---|---|
| `src/base/repairplan.h/.cpp` | 新增 `actionTitle()`（中文动作名）与 `orderPlan()`：自动项按 `装包 → 包修复 → 起服务 → 加组 → 补网络 → 补池` 去重排序，手动项置后 |
| `src/base/setuporchestrator.h/.cpp` | 新增 `beginRepair()` 与 `Phase::Repair` 分流：复用 PackageKit/Helper/Libvirt 回调逐项推进；`busy()` 期间互斥安装；新增 `repairStarted/repairProgress/repairFinished` |
| `src/ui/envmanagerpage.h/.cpp` | 「一键修复」可用：计划确认框（自动项/手动项分列）、进度（`n/total`）、结果框（汇总 + 手动指引 + 需重登提示）、完成后自动重新检测 |
| `tests/test_orchestrator.cpp` | 新增 17 check：去重、依赖顺序、手动项置后、`actionTitle` 全覆盖 |

执行模型要点：
- 动作顺序固定，避免「缺包先起服务」；`InstallPackages` 失败即中止并如实报告；
- `RepairPackages` **不调用** `PackageKitService::Method::RepairSystem`，只输出 `repairSystemText(false)` 手动指引（F4）；
- 网络/池写操作在服务线程内自建连接，服务刚启动也能执行；
- 加组成功后仅提示「注销重登」，不自动注销；结果汇总区分「自动完成项」与「需手动处理项」。

## 2. 单元与回归

- `evidence/M1/M1-⑦c_ctest.log`：**35/35 通过**，断言 **1035**
- 新增断言覆盖：`orderPlan` 对组件包+Win11 组件的 `InstallPackages` 去重；`InstallPackages < RepairPackages < StartService < AddGroups < DefineNetwork < DefinePool`；BIOS 手动项排最后；10 个动作均有非空中文名

## 3. V1 真实故障注入与修复（deepin 25.3，libvirt 9.10.0）

环境：`m4-test-v1` 图形会话（X11 `:0`），`m4tes` 为本地活动会话用户，polkit 可交互。

### 3.1 故障注入

```
sudo virsh net-destroy default
sudo virsh pool-destroy default
sudo systemctl stop libvirtd.socket libvirtd-ro.socket libvirtd-admin.socket
sudo systemctl stop libvirtd
sudo gpasswd -d m4tes libvirt; sudo gpasswd -d m4tes kvm
```

检测结果：正常 3 / 注意 1 / 需处理 5（libvirtd、网络、池、用户组变红，CPU/模块/devkvm 为手动项）。

### 3.2 第一轮：删组 + 停网络

- 计划确认框（`M1_c_repair_confirm.png`）：
  - 自动：加入 libvirt/kvm 用户组、补齐 default 虚拟网络
  - 手动：BIOS 虚拟化、按卡片提示、内核透传/嵌套
- 授权：一次 polkit 密码确认（`M1_c_repair_auth.png`）
- 结果：
  - 加组成功：`getent group libvirt kvm` → `libvirt:x:117:vtest,m4tes`、`kvm:x:995:vtest,m4tes`；结果框提示「需注销并重新登录后权限才生效」
  - 补网络失败（V1 环境网段冲突）：结果框与阶段栏如实显示 `启动默认网络失败：内部错误：接口 enp4s0 已在使用网络`（`M1_c_repair_partial_fail.png`），**不挂起、不谎报成功**
- 规避网段冲突（移除 V1 上联 IPv4，仅测试环境）后重跑：计划只剩「补齐 default 虚拟网络」，执行成功，网络卡转绿，结果框「自动修复已完成 1 项，另有需手动处理的项」（`M1_c_repair_network_ok.png`）

### 3.3 第二轮：停服务

- 停止 socket 单元与 `libvirtd` 后：`/run/libvirt/` 无 `libvirt-sock`，三卡变红
- 计划确认框（`M1_c_repair_service_plan.png`）自动项仅「启动 libvirtd 服务」（libvirtd/网络/池三卡动作去重）
- 执行后（`M1_c_repair_all_green.png` / `M1_c_repair_verify_terminal.png`）：
  - `systemctl is-active libvirtd` → active；`/run/libvirt/` 重新出现 `libvirt-sock`、`libvirt-sock-ro`、`libvirt-admin-sock`
  - `virsh net-list` → `default 活动 是 是`；`virsh pool-list --all` → `default 活动 是`
  - 九卡：自动项全绿（正常 6 / 注意 1 / 需处理 2），剩余仅 CPU 虚拟化、内核模块、/dev/kvm 三个需手动项
  - 阶段栏：「修复完成，仍有需手动处理的项」

### 3.4 授权与会话观察

- 应用在 tty1 图形会话内启动时，polkit 弹出密码框，输入本人密码即可（授权一次）
- 从 tty2（非活动会话）启动同一应用再点修复时，pkexec 返回未授权，UI 显示「授权已取消，可重新点击一键修复」——行为正确；这是会话条件而非产品缺陷
- 授权成功后 5 分钟内的后续修复复用 `auth_admin_keep`，不再弹框

## 4. 结论

- T-03：真实「停服务 / 停网络 / 删组」注入后，一键修复分别恢复 libvirtd、default 网络/池与用户组，**V1 内端到端通过**
- T-33：RepairSystem 仍无法在 V1 实测（PackageKit 不可激活），实现上不调用该方法、UI 恒显示 `dpkg --configure -a` 手动指引；unit 断言覆盖两态文案，**降级分支生效**
- T-32a：修复入口随 `busy()` 与阶段门控（安装/修复互斥），未改变与 virt-manager 共存结论
- 遗留：V1 上联与标准 default 网段冲突需环境侧规避（P2 已登记）；PackageKit 不可用仍阻塞 S1 与包系统修复的真实执行
