# T-24 UEFI 保存状态 / 恢复状态 验证记录

- 日期：2026-12-05
- 环境：V1（deepin 25.3，libvirt 9.10，OVMF 2024.02），`kvm-assistant 0.5.0-30`
- 测试域：`m2-test-uefi`（OVMF pflash + 独立 NVRAM，Ubuntu 24.04 云镜像 overlay，guest 10.0.122.128）
- 证据：`evidence/M2/ui/T24_*.png`

## 1. 测试域构成（UEFI）

- 固件：`/usr/share/OVMF/OVMF_CODE_4M.fd` + NVRAM `/var/lib/libvirt/images/m2-test-uefi_VARS.fd`
- 磁盘：`m2-test-uefi.qcow2`（以 `m2-test-e2-bios.qcow2` 为后备的 overlay）
- guest 内 `efibootmgr` 可见 OVMF 自动创建的启动项（`BootCurrent: 0003`），确认按 UEFI 启动。

截图：`T24_uefi_console.png`（UEFI 启动进入 Ubuntu 24.04.5 tty1）。

## 2. 保存 / 恢复（产品路径）

| 步骤 | 产品操作 | 观测 |
|---|---|---|
| 1 | 列表选中 `m2-test-uefi`（运行中） | 行显示 1 vCPU / 1 GiB / IP 10.0.122.128（`T24_uefi_list.png`） |
| 2 | 更多 → 保存状态 | 横幅「已保存状态：m2-test-uefi」，行变为已关机；`virsh domstate` = 关闭（`T24_save_state.png`） |
| 3 | 更多 → 恢复状态 | 横幅成功，`virsh domstate` = 运行（`T24_restore_state.png`） |

## 3. guest 侧一致性（恢复后）

| 指标 | 保存前 | 恢复后 |
|---|---|---|
| boot_id | `0a1f3d44-8d2e-44c8-8d6f-eccb42c709e4` | `0a1f3d44-8d2e-44c8-8d6f-eccb42c709e4`（不变） |
| `uptime -s` | 2026-12-05 08:36:15 | 2026-12-05 08:36:15（不变） |
| `efibootmgr` BootCurrent / BootOrder | 0003 / 0003,0001,0000,0002 | 完全一致 |

结论：**通过**——保存/恢复保留内存运行态（boot_id、开机时间不变），UEFI NVRAM 启动项在恢复后保持一致。

## 4. 放弃保存（discard）

补充于 2026-12-05（产品 0.5.0-33），使用独立 BIOS 测试域 `m2-test-discard`（256 MiB 空 qcow2，无引导介质）：

| 步骤 | 操作 | 观测 |
|---|---|---|
| 1 | `virsh start m2-test-discard` → `virsh managedsave` | `virsh dominfo`：状态 关闭、管理的保存 **是** |
| 2 | 产品选中该域 → 更多 → 放弃保存 | 横幅「已放弃保存状态: m2-test-discard」 |
| 3 | 复核 | `virsh dominfo`：状态 关闭、管理的保存 **否**；域定义保留 |

- 证据：`evidence/M2/ui/T24_discard_menu.png`、`evidence/M2/ui/T24_discard_done.png`。
- 结论：通过——只删除 managed save 状态，不删除域定义与磁盘。

## 5. TPM 说明（环境限制）

按 `<tpm model='tpm-crb'><backend type='emulator' version='2.0'/></tpm>` 定义时 libvirt 报
「不支持的配置：不支持 TPM 版本 '2.0'」（V1 的 swtpm 为 0.7.0，低于 libvirt 支持 TPM 2.0 所需版本；
换成 1.2 亦报不支持）。因此本次 T-24 覆盖 **UEFI pflash + NVRAM 的保存/恢复**，
TPM 状态保存待测试环境升级 swtpm 后补验。

## 5. 备注

- 该 UEFI guest 的 netplan 原配置按 `enp1s0` 匹配，换到 V1 后网卡名为 `ens3` 而未被 networkd 接管；
  已在 guest 内新增 `/etc/netplan/99-m2test.yaml`（dhcp4）后取得 10.0.122.128。该改动仅存在于测试 guest。
- `放弃保存`（discard）本次未单独取证。
