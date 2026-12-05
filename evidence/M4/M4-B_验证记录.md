# M4-B 端到端验证记录（T-20 / T-19 / T-32b）

- 日期：2026-12-05
- 范围：M4 首批三项端到端——T-20 deb 干净安装/装完即用/卸载、T-19 真实 libvirtd 断线重连、T-32b 跨版本升级状态文件兼容
- 载体：测试 VM `m4-test-v1`（deepin 25.3，X11 `:0`，1280×800，DPR 1.0）
- 被测包：`evidence/M4/deb/kvm-assistant_0.5.0-37_amd64.deb`（同目录 `M4B_deb-build.log`、`M4B_lintian.log` 0E/0I/1W）
- 约束：未在宿主安装包、未重启宿主 libvirtd、未触碰 `linux2022`/`pool`/`系统镜像`

## 1. T-20 干净安装 / 装完即用 / 卸载

| 步骤 | 结果 | 证据 |
|---|---|---|
| 卸载 V1 内旧包 0.5.0-33 | `dpkg -P` 成功；`dpkg -l` 查无此包；`/usr/bin/kvm-assistant`、helper、desktop、polkit、DConfig 全部消失 | `T20_purge-old.log` |
| 安装 0.5.0-37 | `dpkg -i` 成功，`Status: install ok installed`、`Version: 0.5.0-37`；依赖 `polkitd, pkexec, aria2` 等全部满足 | `T20_install-new.log` |
| 包内容 | `/usr/bin/kvm-assistant`、`/usr/lib/kvm-assistant/setup-helper`、`io.github.kvmassistant.desktop`、DConfig JSON、polkit `org.kvmassistant.setup-helper.policy`、`zh_CN.qm` 齐全 | 同上（`dpkg -L`） |
| 装完即用 | 图形会话启动即九卡全绿「九项检测全部正常」，default 网络/存储池、libvirtd、`/dev/kvm` 均正常，无需额外配置 | `ui/T20_installed_app.png`、`T20_launch.log` |
| 卸载 | `dpkg -P` 成功；`dpkg -l` 查无此包；二进制、helper、desktop、DConfig、polkit policy、翻译目录全部无残留 | `T20_uninstall.log` |

结论：**T-20 端到端通过**（本轮为 0.5.0-37 复验；0.4.0-1 的 apt 安装/卸载结论继续有效）。

## 2. T-19 真实 libvirtd 断线重连

1. 应用打开在「虚拟机」页后，先 `systemctl stop libvirtd`：因 socket 激活（`libvirtd.socket`/`ro`/`admin`），服务立即被拉起，`virsh` 仍可用——**普通 stop 不足以制造断线**（`T19_stop-attempt-socketactivated.log`）。
2. 同时停止四个单元（3 个 socket + service）后 `systemctl is-active libvirtd` = `inactive`，`virsh list` 报「无法连接到 hypervisor」。
3. 断线期间 UI：
   - 环境管家自动转为「正常 6 · 需处理 3」，libvirtd/default 网络/default 存储池三卡显示「将插槽连接到 '/var/run/libvirt/libvirt-sock' 失败：没有那个文件或目录」——`ui/T19_disconnected.png`
   - 虚拟机页右上角红色同款错误，新建/导入/启动/关机/删除按钮禁用，空态提示「若刚启动 libvirtd，请点击「刷新」」——`ui/T19_vm_disconnected.png`
4. 仅启动 libvirtd 与 socket（不做任何 UI 操作），等待约 20 秒后右上角自动恢复「已连接 qemu:///system」，红色错误消失，按钮恢复可用；进程始终存活、日志无错误——`ui/T19_reconnected.png`、`T19_libvirtd-start-reconnect.log`。

结论：**T-19 端到端通过**（真实断线 + 自动重连，宿主服务未被触碰）。

## 3. T-32b 跨版本升级状态文件兼容

已有状态文件（V1，`~/.local/share/kvmassistant/kvm-assistant/setup-state.json`）：

```json
{ "appVersion": "0.5.0", "schemaVersion": 1, "stage": "S6",
  "pendingReboot": false, "pendingRelogin": false,
  "packagesDone": true, "groupsAdded": true,
  "networkReady": true, "poolReady": true,
  "lastError": "", "updatedAt": "2026-11-28T04:56:05Z" }
```

| 场景 | 结果 | 证据 |
|---|---|---|
| 降级到 0.4.0-1 | `dpkg -i` 接受降级（警告后安装）；0.4.0-1 启动正常（环境管家显示占位文案），无崩溃 | `T32b_downgrade-040.log`、`T32b_launch-040.log`、`ui/T32b_before_upgrade_040.png` |
| 升级回 0.5.0-37 | 读取旧状态正常，九卡全绿、环境已就绪；状态文件内容与升级前逐字节一致（未被改写） | `T32b_upgrade-050.log`、`ui/T32b_after_upgrade.png` |
| 注入 `schemaVersion=999` | 启动不崩溃；按「丢弃重建」处理（不出现「继续安装」横幅，UI 正常）；状态文件保留原样，待下次真实保存时覆盖 | `T32b_schema-mismatch.log`、`ui/T32b_schema_mismatch.png` |
| 截断 JSON（前 120 字节） | 启动不崩溃，同样丢弃重建 | `T32b_corrupt-json.log`、`ui/T32b_corrupt_json.png` |

说明：状态文件只在安装/修复/卸载等真实动作中写回，因此「丢弃重建」在内存生效、文件保持原样，与 `setupstate.cpp` 的 `ok=false` 语义一致；orchestrator 单元层 51 check 继续覆盖非法 stage / bool 类型冒充等路径。

结论：**T-32b 端到端通过**。

## 4. 观察与遗留

- 断线自动重连成功，但断线时的空态文案仍为「若刚启动 libvirtd，请点击「刷新」」，未随自动重连机制更新；属文案级小问题，记录待 M4 收尾时评估。
- V1 桌面工具提示未启用，按钮禁用原因只能从红色状态文本读取（不影响判定）。
- 应用日志仅出现 DTK DConfig AM 的无害告警 `Identify from AM failed: can't find application:session-*`。

## 5. 回归

- 全量 `ctest` **44/44 通过**（本轮无源码改动）；证据 `evidence/M4/M4-B_ctest.log`。
- 说明：在受限沙箱内首次运行 orchestrator 因临时文件操作被拦截失败，取消沙箱后复跑通过；非产品缺陷。

## 6. 清理

- V1 内 `dpkg -P kvm-assistant` 已卸载；删除 `/tmp` 下两个 deb、截图、日志、单实例 socket 残留。
- 状态文件与 `~/.config/kvmassistant/kvm-assistant.conf` 恢复/保留为验证前内容（状态文件为 11-28 的 S6 快照）。
- V1 保持运行，未改动任何域/池/网络；宿主无安装、无服务重启。

## 7. 证据索引

- 日志：`T20_purge-old.log`、`T20_install-new.log`、`T20_launch.log`、`T20_uninstall.log`、`T20_cleanup.log`、`T19_stop-attempt-socketactivated.log`、`T19_libvirtd-stop.log`、`T19_probe-window.log`、`T19_vm-page-disconnected.log`、`T19_libvirtd-start-reconnect.log`、`T32b_*.log`、`M4-B_ctest.log`
- 截图：`ui/T20_installed_app.png`、`ui/T19_disconnected.png`、`ui/T19_vm_disconnected.png`、`ui/T19_reconnected.png`、`ui/T32b_before_upgrade_040.png`、`ui/T32b_after_upgrade.png`、`ui/T32b_schema_mismatch.png`、`ui/T32b_corrupt_json.png`
