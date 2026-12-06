# KVM助手 helper / polkit 预审材料

- 日期：2026-12-06
- 应用：KVM 助手（包名 `kvm-assistant`，版本 `0.5.0-39`）
- 主页：https://github.com/kvmassistant/kvm-assistant
- 许可：GPL-3.0-or-later
- 用途：提交应用商店/系统安全审核的特权边界说明
- 结论摘要：**单一 polkit action、11 个白名单操作（桥接操作一期拒绝）、无 setuid、无常驻特权服务、argv 直传不经 shell、全量 syslog 审计；建议通过。**

## 1. 组件与信任边界

```
用户会话（普通用户）
  └─ kvm-assistant（GUI，永不 root）
       └─ pkexec + polkit 授权
            └─ /usr/lib/kvm-assistant/setup-helper（root，短生命周期）
                 └─ 固定白名单二进制（usermod/gpasswd/systemctl/cat/rm/apt-get）
```

- GUI 进程不以 root 运行，无 setuid 二进制。
- 无特权 D-Bus 常驻服务、无监听端口；helper 单次执行后退出。
- helper 仅接受预定义操作名与受校验参数，未知输入直接拒绝。
- 每次特权调用都经 polkit 授权（`auth_admin_keep`，桌面会话内可缓存）。

## 2. polkit 策略

安装位置：`/usr/share/polkit-1/actions/org.kvmassistant.setup-helper.policy`（root:root 0644）
helper 路径：`/usr/lib/kvm-assistant/setup-helper`（root:root 0755）

| 字段 | 值 |
|---|---|
| action id | `org.kvmassistant.setup-helper.exec` |
| exec.path | `/usr/lib/kvm-assistant/setup-helper`（固定，polkit 据此只允许提权该程序） |
| allow_any | `auth_admin` |
| allow_inactive | `auth_admin` |
| allow_active | `auth_admin_keep` |
| allow_gui | `true`（允许从图形会话调用） |
| vendor | KVM Assistant，`https://github.com/kvmassistant/kvm-assistant` |

说明：项目仅注册 1 个 action（`debian` 包内无其他 policy）；所有特权操作共用该 action，授权粒度为「运行 KVM 助手设置助手」。

## 3. 操作白名单

仅以下 11 个操作被允许；`bridge-ctl` 显式拒绝（一期不做桥接）。

| # | 操作 | 用途 | 入参与校验 | 实际执行 | UI 入口 |
|---|---|---|---|---|---|
| 1 | `add-groups` | 将用户加入 KVM 组 | 用户名 `^[A-Za-z][A-Za-z0-9_.-]{0,31}$`，`getpwnam` 存在且 uid≥1000 | `/usr/sbin/usermod -aG libvirt,kvm <user>` | 环境管家安装/修复 |
| 2 | `remove-groups` | 卸载时移除组 | 用户名同上；组名仅 `libvirt`/`kvm` | `/usr/bin/gpasswd -d <user> <group>` | 卸载 |
| 3 | `service-ctl` | 启停/自启 libvirtd | 动作仅 `start`/`stop`/`enable`/`disable`；服务名固定 | `/usr/bin/systemctl <action> libvirtd` | 安装/修复/卸载 |
| 4 | `read-vm-log` | 读取虚拟机日志 | 域名 `^[A-Za-z0-9_.-]{1,128}$`，拒绝 `.`/`..` 与斜杠 | `/usr/bin/cat /var/log/libvirt/qemu/<domain>.log` | 虚拟机页日志按钮 |
| 5 | `list-libvirt-clients` | 检测 libvirt 消费者（F2） | 可选排除 pid，范围 1..4194304 | 内置扫描 `/proc/*/fd` 指向 `/run/libvirt/libvirt-sock*`，输出整数，不执行外部程序 | 卸载预检 |
| 6 | `purge-libvirt-config` | 彻底删除 libvirt 配置 | 无参数 | `/usr/bin/rm -rf -- /etc/libvirt` | 卸载「彻底删除」二次确认后 |
| 7 | `apt-install` | apt 兜底安装 | 包名必须是 6 个 KVM 组件白名单的子集；空表示全集 | `apt-get -y -o DPkg::Lock::Timeout=120 install -- <pkgs>` | 环境管家安装/修复 |
| 8 | `apt-remove` | apt 兜底卸载 | 同上 | `apt-get -y -o DPkg::Lock::Timeout=120 remove -- <pkgs>` | 卸载 |
| 9 | `apt-upgrade` | 受控升级 | 同上，且仅 `--only-upgrade`（不装新包、不做全系统升级） | `apt-get -y -o DPkg::Lock::Timeout=120 install --only-upgrade -- <pkgs>` | 环境管家「检查升级」 |
| 10 | `set-apt-mirror` | 一键换源 | 镜像 base 必须在 `mirrorlogic` 白名单内 | 备份 `/etc/apt/sources.list.kvm-assistant.bak` → `QSaveFile` 原子重写 crimson 源 → `apt-get update` | 环境管家镜像探测 |
| 11 | `apt-prefetch` | 下载加速（默认关） | 包名白名单，空格分隔列表 | `apt-get -y --print-uris`（只解析）→ `aria2c` 写入 `/var/cache/apt/archives`；失败打印 `skip` 返回 0 | 安装/升级前可选 |
| — | `bridge-ctl` | 桥接（二期） | — | **拒绝**：`isAllowedOperation` 返回 false，`deny` 并返回 2 | 无入口（按钮灰置） |

KVM 组件白名单（6 个）：`qemu-system-x86`、`qemu-utils`、`libvirt-daemon-system`、`libvirt-clients`、`ovmf`、`swtpm`。

## 4. 输入校验与命令执行

- **操作名**：`parseOperation` 枚举匹配 + `isAllowedOperation` 二次白名单，未知/禁用操作一律拒绝（退出码 2）。
- **通用 token**：`^[A-Za-z0-9_.-]+$`，并对用户（≤32）、域名（≤128）、pid（≤7 位且 1..4194304）分别限长。
- **账户**：`getpwnam` 必须存在且 uid≥1000，拒绝 root 与系统账户。
- **组/服务/动作**：组名仅 `libvirt`/`kvm`；服务名固定 `libvirtd`；服务动作四值枚举。
- **包名**：仅 6 个白名单组件，且 `aptArgv` 内再次过滤（双重防御）；不提供任意包安装/卸载能力。
- **镜像**：与 GUI 共用 `mirrorlogic::isAllowedMirrorBase`，避免两处漂移。
- **路径**：日志路径、`/etc/libvirt`、`sources.list` 均由 helper 固定拼接，外部不传路径。
- **执行**：`QProcess::start(program, arguments)` 直传 `execve`，不经 shell，无命令注入面；apt 以 `DEBIAN_FRONTEND=noninteractive` 与 120s 锁超时运行。
- **文件写入**：`sources.list` 通过 `QSaveFile` 先写临时文件再 rename，避免中断留下半截文件。

## 5. 审计与日志

- `openlog("kvm-assistant-helper", LOG_PID | LOG_NDELAY, LOG_AUTH)`，写入系统认证日志。
- 允许：`kvm-assistant-helper ALLOW op=<op> target=<目标> caller_uid=<uid>`（`LOG_INFO`）。
- 拒绝：`kvm-assistant-helper DENY op=<op> reason=<原因> caller_uid=<uid>`（`LOG_WARNING`）。
- 调用者 uid 优先取 `PKEXEC_UID`（pkexec 注入的原始调用者），取不到回退 `getuid()`，保证提权后仍可追溯。
- 失败原因经 stderr 返回 GUI，界面映射为中文提示；原文保留在 tooltip。
- 查看：`journalctl | grep kvm-assistant-helper` 或 `/var/log/auth.log`。

## 6. 退出码与界面映射

| 退出码 | 含义 | 界面行为 |
|---|---|---|
| 0 | 成功 | 继续流程 |
| 2 | 参数/操作被拒绝 | 显示中文错误 |
| 3 | 文件 IO 失败 | 显示中文错误 |
| 4 | 子进程异常终止 | 显示中文错误 |
| 126/127 | pkexec 授权被拒/用户取消 | 中性「已取消」，可重试，不二次弹权 |

## 7. 敏感数据与系统影响面

- 不读取、不存储用户密码；不落盘任何凭证；helper 不接触 SSH/登录凭据。
- 可变更范围：软件包状态（6 个组件）、`/etc/apt/sources.list`（含备份）、`/var/cache/apt/archives`、用户组 `libvirt`/`kvm`、`libvirtd` 服务状态；仅「彻底卸载」路径删除 `/etc/libvirt`。
- 不修改用户虚拟机磁盘镜像与域定义（`/etc/libvirt` 彻底删除需 UI 二次确认）。
- 无入站网络监听；出站仅 apt/aria2 下载与镜像探测。

## 8. 测试与真实授权证据

| 证据 | 内容 |
|---|---|
| `tests/test_helper.cpp` | helper 单测 **108 checks, 0 failures**（操作白名单、参数非法、越权路径、argv 构造） |
| M1-③ 记录 | 进程级越权拒绝（未知操作/非法用户/非法组） |
| T-01 | V1 内真实 polkit 授权完成一键安装，九卡全绿 |
| T-33 | 应用内「修复包系统状态」经 polkit 修复 `iF`→`ii` |
| T-04 / T-05 | 卸载预检（F2 消费者检测）与彻底删除全链路 |
| T-30 | 真实 pkexec 授权读取 VM 日志 |
| T-35 | 有 virt-manager 消费者时保留服务与组 |
| T-16 | dpkg 锁被占用时友好提示，不抢锁 |
| T-38 | 网络接入与 nat 幂等；`bridge-ctl` 被 helper 拒绝 |

## 9. 残余风险与建议（均为低风险）

1. `auth_admin_keep` 在会话内缓存授权，短时间内多次特权操作不会重复弹框（桌面惯例；如需更严可改为 `auth_admin`）。
2. `read-vm-log` 以 `cat` 打开固定路径，若攻击者能在 `/var/log/libvirt/qemu` 放置符号链接，理论上可读 root 可读文件。该目录由 libvirt/root 管理，风险低；后续可用 `O_NOFOLLOW` 或打开后校验属主加固。
3. `purge-libvirt-config` 为破坏性操作，依赖界面二次确认；建议保持现有明确文案。
4. `sources.list` 备份文件为 root 0644（不含凭证），可考虑收紧为 0600。
5. 单一 polkit action 粒度较粗；若商店要求按操作细分授权，可作为二期增强。

## 10. 预审结论

**建议通过。** 特权面收敛为单一短生命周期 helper，无 root GUI、无 setuid、无特权常驻服务；操作与参数双层白名单、固定路径、argv 直传、审计完整，并具备单测与多轮真实 polkit 授权端到端证据。

## 11. 审核核对清单

- [x] policy 中 `exec.path` 与实际安装路径一致
- [x] 仅 1 个 polkit action，默认 `auth_admin` / `auth_admin_keep`
- [x] 操作白名单（11 允许 + 1 拒绝）
- [x] 参数正则、账户 uid 门槛、包/镜像/组/服务白名单
- [x] 无 shell 拼接，argv 直传 `execve`
- [x] 审计含操作、目标、调用者 uid
- [x] 单测 108 checks 与真实授权端到端证据
