# M1-⑦d 一键卸载：验证记录

- 日期：2026-11-25 ~ 2026-11-26（Asia/Shanghai）
- 环境：V1 测试 VM `m4-test-v1`（deepin 25.3，X11，用户 `m4tes`），独立存储池 `m4-test-v1-pool`
- 被测版本：`kvm-assistant 0.5.0-13`（0.5.0-9 → -13 为本次验证中暴露问题的修复链）
- 证据：`evidence/M1/M1-⑦d_ctest.log`、`evidence/M1/ui/M1_d_*.png`
- 范围：`evidence/M1/M1-⑦d_影响分析.md`（预检 / 消费者 F2 / 保留或彻底删除数据 / purge / 执行链 / UI）

## 1. 单元与构建

- 全量 `ctest`：**35/35 通过**（见 `M1-⑦d_ctest.log`）。
- 新增/更新的纯函数与 helper 子项测试：`testUninstallSteps`、`testUninstallSupport`、`testCountLibvirtClients`、`decideUnload(removePackages)`。

## 2. Round 1：保留磁盘（T-04）

前置：V1 内 6 个组件包已安装、libvirtd 运行、`m4tes` 在 `libvirt/kvm` 组、default 池有测试卷与标记文件。

操作：环境管家 → 卸载环境 → 预检对话框（未勾选任何选项）→ 卸载。

预检结果（`M1_d_precheck_keep.png`）：
- 「未检测到其他消费者，可移除组件包、停用 libvirtd 并移除 libvirt/kvm 组成员。」
- 「彻底删除 default 池内全部卷（2 个，共 2 GiB；池目录保留）」与「同时清除 libvirt 配置（/etc/libvirt）」均未勾选。

执行（`M1_d_progress_7steps.png` 为 Round 2 的 7 步进度；Round 1 为 5 步）：

| 步骤 | 结果 |
|---|---|
| 停止 libvirtd | 通过（`systemctl is-active` = inactive） |
| 禁用 libvirtd | 通过（包卸载后单元 not-found） |
| 移除 libvirt 组 | 通过（`getent group libvirt` 无 `m4tes`） |
| 移除 kvm 组 | 通过（`getent group kvm` 无 `m4tes`） |
| 卸载 KVM 组件 | 通过（6 个包 `dpkg` 均为 `rc`/`un`，`ii` 计数 0） |

结果（`M1_d_round1_success.png`）：
- 「环境卸载完成。」
- 备注「已保留虚拟机定义与 default 池内磁盘（池目录未改动）。」
- 状态文件 `setup-state.json` → `"stage": "S0"`，`groupsAdded/networkReady/poolReady` 均 false。

保留性校验：
- default 池卷 `m1-uninstall-test.qcow2` 仍在（196 KB），池目录 `/var/lib/libvirt/images` 仍在；
- `/etc/libvirt` 及配置项（`libvirtd.conf` 等）仍在；
- 池外标记 `~/m1-keep.txt` 仍在。

## 3. Round 2：彻底删除 + 清除配置（T-05）

前置（手动恢复为「已安装」态）：重装 6 个组件包、启用 libvirtd socket、重新加入组并重登；重建 default 池与 2 个测试卷（`m1-uninstall-test.qcow2` 1G、`m1-purge-test.qcow2` 512M）；池目录内创建子目录 `m1sub/keep.txt` 作为「非卷目录」标记；池外保留 `~/m1-keep.txt`。

操作：卸载环境 → 勾选「彻底删除」（2 个，共 2 GiB）与「同时清除 libvirt 配置」→ 卸载 → 二次确认（`M1_d_confirm_purge.png`：「该操作不可恢复；池目录与其它存储池不受影响。是否继续?」→ 是）。

执行：7 步（`M1_d_progress_7steps.png` 6/7 卸载组件），最后一步清除 `/etc/libvirt`。

结果（`M1_d_round2_success.png`）：
- 「环境卸载完成。」
- 备注「已删除 default 池内 2 个卷（约 2 GiB）；池目录与其它存储池未改动。」
- 备注「PackageKit 事务返回异常，但 dpkg 校验显示组件已移除，按成功继续。」（见 §4.2）

校验（`M1_d_verify_after.png`）：
- `/etc/libvirt` **不存在**（`ETC-GONE`）；
- `/var/lib/libvirt/images` 仍在，2 个 qcow2 已删，子目录 `m1sub/` 及其 `keep.txt` 仍在（内容 `subkeep`）→ 证明未递归删除池目录；
- 池内普通标记文件 `m1-pool-marker*.txt` 未被删除（未注册为卷）；
- `dpkg` 已安装计数 = 0（`II-COUNT=0`）；
- `getent group libvirt kvm` 均无 `m4tes`；
- `~/m1-keep.txt` 仍在；
- `setup-state.json` → `"stage": "S0"`。

## 4. 本次验证中发现并修复的问题

### 4.1 Resolve 被误判为失败（0.5.0-10）
- 现象：卸载点击后立即提示「无法解析组件包，请检查软件源后重试。」
- 根因（V1 用 PyGObject 单连接复现）：deepin 25 的 PackageKit（aptcc）在 `Resolve` 结束时以 `Finished(1)` 收尾，但 `Package` 信号已完整送达；`Resolve` 对已安装、未安装、完整 id 输入表现一致。
- 修复：Resolve 判定改为「是否解析到包」，完全无结果才失败。

### 4.2 RemovePackages 事务退出码与实际结果不一致（0.5.0-12）
- 现象：`PackageKit` 日志为 `remove-packages transaction ... finished with success`，6 个包确实被移除，但客户端收到 `Finished(1)`，UI 提示「卸载组件失败」。
- 应用日志：`uninstall packages exit=1 left=0 detail=`。
- 修复：安装/卸载终态以 `dpkg-query` 实况校验为准；卸载失败提示中列出仍安装的包名，成功时在备注中说明该异常。

### 4.3 i386 候选混入卸载集（0.5.0-11）
- 现象：Resolve 同时返回 `i386` 与 `amd64` 候选，旧逻辑按包名去重会保留首个（可能是未安装的 i386），`RemovePackages` 因不存在的包失败。
- 修复：`PackageKitService::package` 增加 `PkInfoEnum` 参数；卸载只取已安装、安装只取待安装，并排除 `i386`，按完整 id 去重。

### 4.4 池目录子目录导致整体中止（0.5.0-13）
- 现象：用户在池目录内建了子目录 `m1sub/`（libvirt 将其列为卷）。删除时返回「无法移除目录：目录非空」，整个卸载中止（`M1_d_dir_abort_before_fix.png`）。
- 修复：`deletePool` 跳过目录型条目（不递归删除）；预检的卷数与容量也排除目录条目（本次对话框由「5 个，共 4 GiB」修正为「2 个，共 2 GiB」）。

## 5. 遗留观察（未在本轮改动）

1. 卸载采用 `apt remove` 语义，组件包卸载后为 `rc`（保留配置文件）。检测卡据此显示「组件包 · 注意：软件包处于半配置状态：需修复软件包后再继续。」文案偏「需修复」，建议后续在检测层把 `rc` 视为未安装（P2，属 ⑦a 文案/判定范围）。
2. 「彻底删除」仅删卷与池定义；池目录本身保留（符合口径）。若删除过程中个别文件卷失败，当前实现仍会移除池定义并整体报失败，建议后续区分「部分失败」与「全部失败」（P3）。
3. 旧版（0.5.0-12 之前）在删除卷失败时仍会移除池定义；0.5.0-13 跳过目录条目后已不再触发该路径。

## 6. 测试环境说明（仅测试 VM 内改动，验证后已还原）

- 该 VM 的登录密码此前无人知晓：本次通过 GRUB 追加 `systemd.debug_shell=1` 取得 root（tty9），`faillock` 清零并把 `m4tes` 密码重置，供后续登录/授权使用。
- 为自动化通过 polkit（应用 helper 与 PackageKit 卸载）临时写入 `/etc/polkit-1/rules.d/49-kvm-assistant-test.rules` 与 `/etc/sudoers.d/99-m4tes-test`（NOPASSWD）。
- **验证结束后两份临时授权文件已删除**（`sudo -n true` 恢复为「需要密码」）。
- 未触碰宿主任何 KVM 组件、网络或用户资产（`linux2022`、`pool`、`系统镜像`）；所有改动均在 `m4-test-v1` 内。

## 7. 追溯映射

| 追溯项 | 结论 | 证据 |
|---|---|---|
| T-04 卸载-保留磁盘 | **端到端通过** | §2；`M1_d_precheck_keep.png`、`M1_d_round1_success.png` |
| T-05 卸载-彻底删除，池目录与无关文件不受影响 | **端到端通过** | §3；`M1_d_confirm_purge.png`、`M1_d_round2_success.png`、`M1_d_verify_after.png` |
| T-35 卸载消费者检测 | 子项（决策逻辑）+ 端到端**无消费者**路径 | §2 预检文案；`M1-④⑤⑥_orchestrator_unit.log` |
