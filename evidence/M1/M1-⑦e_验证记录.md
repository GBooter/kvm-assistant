# M1-⑦e 验证记录：卸载后包状态文案 / PackageKit 不可用 apt 兜底 / S5 网段冲突与备用网段

- 日期：2026-11-26
- 版本：kvm-assistant 0.5.0-15（amd64）
- 环境：V1 测试虚拟机（deepin 25.3，1280×800→1024×640 逻辑屏），宿主机不改网络、不装卸 KVM 组件
- 关联：`evidence/M1/M1-⑦e_影响分析.md`；追溯项 T-01（兜底子项）、T-04/T-05（回归）、T-16（不变）

## 0. 结论

| # | 验证点 | 结果 |
|---|---|---|
| 1 | 卸载后组件包为 `deinstall ok config-files`（rc）时，环境管家显示红色「缺少 KVM 组件包：可用一键安装补齐」，不再出现「软件包处于半配置状态」 | **通过** |
| 2 | PackageKit 不可用时一键安装 / 一键卸载均走 apt 兜底，dpkg 实况校验，并在结果中明确标注 | **通过** |
| 3 | default 网络定义时检测主机网段冲突：已存在则给出重建提示；缺失时按备用网段 `10.0.122.0/24` 创建并给出说明 | **通过** |

单元/构建层：`ctest` **36/36 通过**（新增 `netlogic` 27 断言；`helper` 增至 91 断言，含 apt 白名单/argv/注入拒绝；`envdetector` 37 断言含 rc 用例）。日志：`evidence/M1/M1-⑦e_ctest.log`。

## 1. 卸载后 rc 文案（T-04/T-05 回归）

- 修复前（0.5.0-13）：`组件包` 卡片为黄色「注意」，文案「软件包处于半配置状态：需修复包系统后再继续。」，明细列出 `deinstall ok config-files`。证据：`ui/M1_e_01_before_rc_halfconfigured.png`。
- 修复后（0.5.0-15）：`dpkg` 状态 `deinstall ok config-files` / `deinstall ok not-installed` / `unknown ok not-installed` 统一按「未安装」归类，卡片转为红色「需处理」+「缺少 KVM 组件包：可用一键安装补齐。」。证据：`ui/M1_e_02_after_rc_missing_red.png`、`ui/M1_e_09_after_uninstall_rc_red.png`。
- 卸载后 `dpkg-query` 实况（agent 采集）：`libvirt-clients config-files`、`libvirt-daemon-system config-files`、`qemu-system-x86 config-files`、`qemu-utils not-installed`、`ovmf not-installed`、`swtpm not-installed`。证据：`M1-⑦e_dpkg_after_uninstall.log`。

## 2. PackageKit 不可用 → apt 兜底

模拟方式：`systemctl stop packagekit && systemctl mask packagekit`（D-Bus 服务文件含 `SystemdService=packagekit.service`，遮罩后 `CreateTransaction` 返回 `org.freedesktop.systemd1.UnitMasked`，真实复现服务不可用）。

### 2.1 一键安装（方向：apt install）
- 点击「一键安装」→ 确认框 → 阶段文案「正在安装 KVM 组件…（PackageKit 不可用，改用 apt 兜底）」，弹出 polkit 授权框；输入密码后 helper 执行 `apt-get -y -o DPkg::Lock::Timeout=120 install -- <固定安装集>`。证据：`ui/M1_e_03_apt_fallback_progress.png`。
- 安装完成 → 组件包绿 → helper 加组（pkexec 授权缓存命中）→ 状态写入 S4，提示「权限已写入：请注销并重新登录…」。证据：`ui/M1_e_04_apt_fallback_relogin.png`。
- 注销并重新登录后重启应用，自动续跑 S4→S5→S6（组件包/用户组权限均「正常」）。

### 2.2 一键卸载（方向：apt remove）
- 预检无消费者；保持「彻底删除卷」「清除 /etc/libvirt」均不勾选。证据：`ui/M1_e_07_uninstall_precheck.png`。
- 结果：「环境卸载完成。已保留虚拟机定义与 default 池内磁盘（池目录未改动）。**PackageKit 不可用，组件已通过 apt 卸载。**」证据：`ui/M1_e_08_apt_uninstall_note.png`。
- 卸载后刷新检测：组件包红卡「缺少 KVM 组件包」（见 §1），未出现半配置状态。

> 说明：`apt remove` 会保留配置文件（rc），正是 §1 要覆盖的真实场景；终态以 `dpkg-query` 实况判定，不依赖 PackageKit 事务退出码。

## 3. S5 default 网络网段冲突与备用网段

V1 自身管理网卡 `enp4s0 = 192.168.122.195/24`，与 libvirt 标准 NAT `192.168.122.0/24` 冲突（天然构造，无需改宿主）。

### 3.1 已存在且冲突（不擅自改动，只提示）
- S5 完成后阶段文案：「环境已就绪。default 网络使用 192.168.122.0/24，与主机网段冲突：虚拟机可能无法联网；可删除并按备用网段重建 default 网络。」证据：`ui/M1_e_05_conflict_note_existing.png`。

### 3.2 缺失时按备用网段创建
- 删除 default 网络后「重新检测」→ 红卡「default 网络缺失或未激活：可自动定义、启动并设为自启」→「一键修复」。
- 修复结果：「检测到 192.168.122.0/24 与主机网段冲突，default 网络已改用备用网段 10.0.122.0/24。」default 网络卡片转绿。证据：`ui/M1_e_06_subnet_note_repair.png`。
- 实况（agent 采集）：
  - `virsh net-dumpxml default`：`<ip address='10.0.122.1' netmask='255.255.255.0'>`，DHCP `10.0.122.2 - 10.0.122.254`；
  - `ip addr`：`enp4s0 192.168.122.195/24`（冲突源）、`virbr0 10.0.122.1/24`；
  - 网络状态：`default 活动 是 持久 是`。证据：`M1-⑦e_netlogic_net.log`。

## 4. 代码改动摘要

- `src/base/envdetector.cpp`：`isRemoved()` 将 rc / not-installed 状态归入 missing。
- `src/base/setuporchestrator.*`：新增 `Phase::AptPackages`、`tryAptFallback()`、`setupNotice()`；PackageKit 服务不可用（D-Bus/CreateTransaction，`code==0`）在 Resolve 阶段自动转 apt；安装/卸载终态用 dpkg 实况校验；配置阶段的网段说明经 `setupNotice` 展示；错误路径释放 busy，避免卡死。
- `src/base/netlogic.h`（新）：CIDR 解析/重叠、备用网段候选与选择、NAT 网络 XML 生成（纯逻辑，头文件内联）。
- `src/base/libvirtwriter.*`：`ensureDefaultNetwork(error, note)` 增加主机网段探测与备用网段定义，冲突/改段写入 note。
- `src/base/libvirtworker.cpp`：透传 note 为操作结果文案。
- `src/ui/envmanagerpage.cpp`：`setupNotice` →「环境已就绪。{note}」。
- `src/helper/helperguard.*`、`src/helper/setup_helper.cpp`、`src/base/helperclient.*`：新增 `apt-install` / `apt-remove` 白名单操作（仅固定 6 包安装集，argv 直传，非白名单包拒绝）。
- 测试：`tests/test_netlogic.cpp`（新，27 断言）、`tests/test_helper.cpp`（apt 18 断言）、`tests/test_envdetector.cpp`（rc 用例）。

## 5. 限制与未覆盖

- PackageKit「完全未安装」用 systemd 遮罩模拟；`PackageKitService` 对象仍存在，覆盖的是 D-Bus/CreateTransaction 失败路径（生产等价）。
- 事务执行中途（Install 阶段）PackageKit 崩溃不自动转 apt，按失败收尾并释放 busy（避免半装状态叠加）。
- 修复模式的 `RepairSystem` 仍保持降级指引，不在本期 apt 兜底范围。
- V1 无嵌套虚拟化（无 `/dev/kvm`、`kvm_intel/amd` 未加载），九卡无法全绿，T-01 仍不记端到端；本轮只关闭其「PackageKit 不可用」阻塞子项。
- V1 中 apt 安装耗时受软件源与缓存影响；本轮在既有 apt 缓存下约 1 分钟内完成。
- 验证使用 V1 内 agent（HTTP 轮询）与 QMP 键鼠注入；宿主机仅新增临时 `/tmp/hostshare` 文件，未改动宿主网络与 KVM 组件。
