# T-38 扩展验证记录：仅主机网络（Host-Only，VMware VMnet1 等价）

- 日期：2026-12-05
- 验收项：T-38 扩展范围（M3b：Host-Only 网络接入、双网卡 IP 展示、隔离性）
- 验证环境：宿主 deepin 25（X11 `DISPLAY=:0`，DPR=1.75）；测试 VM `m4-test-v1`（BIOS，2 vCPU/6 GiB，原仅有 `default` virtio 网卡）
- 应用：`build/src/kvm-assistant`（0.5.0-37 源码构建）
- 矩阵：v1.57

## 1. 结论

**通过。** libvirt 隔离网络 `hostonly0`（`<forward mode='none'/>`）等价 VMware Host-Only/VMnet1：虚拟机可与宿主互通，但不能访问外网。产品网络页新增「接入仅主机（Host-Only，不能上外网）」入口；双网卡时按 MAC 分别展示 NAT 与仅主机租约 IP。

本轮端到端同时暴露并修复一个真实缺陷：运行中的 q35 域热插第二块网卡时，libvirt 已无空闲 PCIe 插槽且 QEMU 不支持热插 `pcie-root-port`，原实现直接失败。现降级为「只写配置」，界面明确提示「关机重启后生效」，冷启动后网卡正常出现。

## 2. 证据清单

| 证据 | 路径 | 说明 |
|---|---|---|
| 宿主网络状态 | `evidence/M3b/T-38_HostOnly_host-network.log` | `hostonly0` 活动/自启、virbr1=192.168.150.1/24、双网卡、双租约 |
| guest 网络与隔离 | `evidence/M3b/T-38_HostOnly_guest-network.log` | enp5s0 取得 192.168.150.58；可 ping 宿主；经 enp5s0 访问公网 100% 失败 |
| UI：接入前 | `evidence/M3b/ui/T38_HostOnly_before.png` | 仅 NAT，已接入 default；仅主机未接入 |
| UI：点击接入 | `evidence/M3b/ui/T38_HostOnly_attach.png` | 顶部提示「PCI 插槽已用尽：…关机重启后生效」；网卡表出现 hostonly0 |
| UI：冷启动后 | `evidence/M3b/ui/T38_HostOnly_after.png` | 双网卡状态、`IP：default：192.168.122.195；hostonly0：192.168.150.58` |
| 回归 | `evidence/M3b/T-38_HostOnly_ctest.log`、`T-38_HostOnly_unit-checks.log` | ctest 44/44；各测试 checks 合计 1354 |

## 3. 网络定义与租约

宿主：

```
virsh net-info hostonly0   → 活跃=是，持久=是，自动启动=是，桥接=virbr1
virsh net-dumpxml hostonly0→ forward mode='none'；ip 192.168.150.1/24；
                             dhcp range 192.168.150.2–192.168.150.254
virsh domiflist m4-test-v1 → vnet31 default 52:54:00:36:d4:28
                             vnet32 hostonly0 52:54:00:ac:4e:b0
virsh domifaddr --source lease
                           → 192.168.122.195/24（default）
                             192.168.150.58/24（hostonly0）
virsh net-dhcp-leases hostonly0
                           → 192.168.150.58/24，主机名 m4tes-PC
```

guest：

| 检查 | 结果 |
|---|---|
| `ip -4 -br addr` | `enp4s0 192.168.122.195/24`、`enp5s0 192.168.150.58/24` |
| `ip route` | 默认路由仅经 `192.168.122.1`；`192.168.150.0/24 dev enp5s0` 为链路路由 |
| ping `192.168.150.1`（宿主 virbr1） | 2/2 收到，0% 丢包 |
| 宿主 ping `192.168.150.58` | 2/2 收到，0% 丢包 |
| `ping -I enp4s0 223.5.5.5`（NAT） | 2/2 收到，0% 丢包 |
| `ping -I enp5s0 223.5.5.5`（仅主机） | 100% 丢包，`Destination Host Unreachable` |
| `curl --interface enp5s0 http://www.baidu.com/` | 失败，`http=000 exit=7` |

结论：仅主机网段内与宿主双向可达；该网卡无外网通路，符合 Host-Only 语义。

## 4. 应用内步骤

1. 列表页选择 `m4-test-v1` → 「更多」→「配置…」→「网络」。
2. 初始状态：NAT 行「已接入 default NAT 网络（可上外网）」；仅主机行「未接入仅主机网络」；IP 仅显示 `default：192.168.122.195`。
3. 点击「接入仅主机（Host-Only，不能上外网）」：
   - 顶部提示「虚拟机正在运行且 PCI 插槽已用尽：网卡已写入配置，关机重启后生效。」
   - 仅主机状态变为「已接入仅主机网络 hostonly0（与宿主互通，不能上外网）」；
   - 网卡表出现第二行 hostonly0（IP 暂空）。
4. 关机并冷启动后点击「刷新」：两行网卡的 IP 列分别为 `192.168.122.195`、`192.168.150.58`；
   IP 汇总行同时显示两个网络地址。

## 5. 缺陷与修复

| 现象 | 根因 | 修复 |
|---|---|---|
| 运行中接入仅主机失败：「内部错误：没有更多可用 PCI 插槽」 | q35 域启动时按设备数自动生成 4 个 `pcie-root-port`，已被显卡/磁盘/USB/NAT 网卡占满；QEMU 不支持热插 `pcie-root-port` | `attachNicDevice` 在热插因 PCI 插槽不足失败时，改为只写 inactive 配置并返回提示「关机重启后生效」；`connectNat`/`connectHostOnly`/`addNic` 均走该路径 |

## 6. 回归与清理

- 全量 `ctest`：**44/44 通过**；`netlogic` 40 条、`nat` 29 条、`vmdetailpage` 73 条断言。
- 测试结束后已恢复验证开始状态：删除 V1 的 hostonly0 网卡配置、销毁并取消定义 `hostonly0` 网络；`m4-test-v1` 关机且仅保留 `default` 网卡。
- 未触碰 `linux2022`、既有存储池与系统镜像；未安装/卸载宿主组件；未新增 polkit 触点（仍为 PackageKit + `setup-helper` 2 个）。
