# KVM助手 P0 环境基线与决策记录

- 版本：v1.3（v1.0 首测 @11:13；v1.1 裸机复测；v1.2 记录用户决策拍板；v1.3 M0 实测补充显示缩放与取证像素口径）
- 日期：2026-11-22
- 采集方式：**真实裸机 X11 桌面会话**下的只读命令 + libvirt 只读 API（`virsh -c qemu:///system`）
- 证据文件：`evidence/P0/P0-2_env-recheck_20261122.log`（209 行，含全部命令与原始输出）
- 地位：M0~M4 所有「运行状态类」判断的唯一基线；能力类事实沿用方案 v4.1 附录 A，**但硬件规格以本记录为准**

---

## 0. 结论先行

**环境已发生实质变化：本次复测在真实交付目标机（裸机笔记本）上完成，首测 v1.0 的 5 项「异常/缺失」结论中 4 项已被推翻。P0 前置从 2/7 推进到 3/7，剩余 4 项全部是用户决策，不再有环境类硬阻塞（桥接除外）。**

四条最重要的纠正与发现：

1. **`/dev/kvm` 已存在且当前用户可读写**，`kvm`/`libvirt` 组已在会话生效，`domcapabilities --virttype kvm` 正常返回，且宿主上已有 KVM 域在运行 → **P0 前置 #1（测试环境就绪）可闭环，M2 能力回归不再需要降级为「仅 TCG 受限验证」**。
2. **「池/网 not found」的真正主因是默认 URI，不是 polkit。** `virsh uri` 返回 `qemu:///session`；不显式指定 `-c qemu:///system` 时池/网列表为空。显式指定后 default 池与 default 网络均为**活动 + 自启**（A 级直接证据，首测为 B 级间接推断）。→ **应用必须硬编码 `qemu:///system`；所有后续 virsh 证据必须带 `-c qemu:///system`，否则一律视为无效证据。**
3. **首测判定为「历史实验残留」的 `pool.xml` / `系统镜像.xml` 是用户真实资产，不是垃圾。** 两个池均活动 + 自启，指向 `/media/Another/Date/软件/系统镜像`，内含用户自有 ISO（deepin 25.3 / openEuler / ubuntu 26.04 / uos 20 / win7 / XP）、虚拟机磁盘 `new.qcow2`，以及**目录、zip、txt 等非镜像文件**。→ 直接改变 U1 选池、U2 ISO 库与清理入口、T-05 卸载彻底删除的安全边界（见 §8）。
4. **本机确认无任何有线物理网卡**：`lspci` 只有 Intel Wi-Fi 6 AX201（`00:14.3 Network controller`），无 Ethernet controller；`/sys/class/net` 仅 `lo`/`virbr0`/`vnet4`/`wlp0s20f3`。→ **用户已据此拍板：桥接灰置、一期只交 NAT**，polkit 触点回到 2 个，连带影响见 §5.1。

**P0 七项前置当前状态：6 项已闭环（#1 测试环境、#2 环境基线、#3 依赖与编译、#5 许可证、#6 helper 路线定稿、#7 桥接灰置），仅 #4 appId 待用户提供具体串。用户已授权「决策闭环即进 M0」，appId 到位即可开工。**

---

## 1. 采集限制（证据等级说明）

首测 v1.0 的四项限制中三项已解除：

| 限制 | 首测状态 | 本次状态 | 对结论的影响 |
|---|---|---|---|
| polkit 认证代理失败 | `virsh` 报 `Cannot determine user of subject` | **已解除**：`virsh -c qemu:///system` 全部只读命令正常返回 | 池/网/域/能力结论升为 A 级 |
| 无交互桌面会话 | 无法弹 polkit 授权框 | **已解除**：`DISPLAY=:0`、`XDG_SESSION_TYPE=x11`、`loginctl` 会话 1（uid 1000 / seat0 / tty1 / active） | helper / pkexec / 写操作可在本会话实测；UI 截图取证可行 |
| 非目标交付环境 | 疑为开发容器视图 | **已解除**：`systemd-detect-virt` = `none`，DMI = TIMI A29R 裸机 | 本记录即目标交付环境基线 |
| sudo 不可用 | `no_new_privs` 禁止 | **部分解除**：`sudo` 存在但需密码（`sudo -n true` → 需要密码） | 仍无法直读 `/etc/libvirt/**.xml`（0600）；改用 `virsh pool-dumpxml / net-dumpxml` 取得等价内容，证据力相同 |

证据等级：**A 级＝直接只读证据**；**B 级＝间接证据交叉印证**；**C 级＝待确认**。本次运行状态类结论除标注外均为 A 级。

> 写操作仍未执行：本次复测全程只读，未创建/修改/删除任何 libvirt 对象，未改系统配置，未安装任何包。

---

## 2. 能力类基线

| 项 | 值 | 等级 | 与附录 A 关系 |
|---|---|---|---|
| 系统 / 内核 | Deepin 25（crimson）/ 6.18.56-amd64-desktop-rolling | A | 一致 |
| **机型 / CPU** | **TIMI A29R（板 TM2127，BIOS RMATG5B2P0909）/ 11th Gen Intel i5-11320H @ 3.20GHz，`nproc`=8** | A | **不一致**：附录 A 记 16 核，实为另一台机器 |
| **内存** | **MemTotal 16132140 kB ≈ 15.4 GiB** | A | **不一致**：附录 A 记 31 GiB |
| 虚拟化 | `vmx` 在位；`kvm_intel` + `kvm` 已加载；`nested=Y`；`systemd-detect-virt=none`（裸机） | A | 一致（裸机，非嵌套） |
| libvirt / QEMU | 9.10.0（包 10.7.0+really9.10.0-1deepin21）/ 8.2.0（1:8.2.0+ds-1deepin26） | A | 一致 |
| libvirtd | active，`qemu:///system` 可连 | A | 一致 |
| OVMF / swtpm | ovmf 2024.08-2deepin5（`OVMF_CODE_4M.fd`/`VARS_4M.fd`）/ swtpm 0.7.0~rc2-1 | A | 一致 |
| PackageKit | 1.3.1-1+deb13u1deepin1，含 RepairSystem 接口 | A（包）+ 附录 A（接口） | 一致 |
| polkit / pkexec | polkitd 123-3deepin9、pkexec 123-3deepin9 | A | 一致 |
| virt-viewer / osinfo-db | 11.0-3 / 0.20240701-1 | A | 一致 |
| DTK 控件 | 20 个选型符号存在，**DTreeView 不存在** | 附录 A | 沿用 |
| 网络栈 | NetworkManager active；systemd-networkd inactive | A | 一致 |
| 开发依赖 | cmake 3.31.4 / qt6-base-dev 6.8.0 / qt6-tools-dev 6.8.0 / libdtk6core·gui·widget-dev 6.7.52 / libvirt-dev 9.10 / libosinfo-1.0-dev 1.11 全部 `install ok installed` | A | 首测「全缺」已解除 |
| **显示会话 / 缩放** | X11 `DISPLAY=:0`；物理 3200×2000；**Qt DPR=1.75**，逻辑屏 1829×1143 | A（M0 实测） | **新增** | X11 工具（xdotool/xprop/import）用物理像素、Qt 用逻辑像素，换算 ×1.75；最小 960×640 逻辑＝1680×1120 物理 |
| 打包工具 | dpkg-dev 1.22.6；**debhelper 13.24.2 / lintian 2.122.0 已装**（2026-11-22 用户授权、pkexec/polkit 安装） | A（M0 补验） | 首测未装 → 已补 | deb 构建与 lintian 已闭环：0 E / 0 I，余 2 W（上传惯例不适用 / man 页留 M4）；见 `evidence/M0/deb/` |

> **硬件规格差异的开发后果**：向导默认 vCPU/内存、环境管家「宿主：N 核 · M GiB」展示、U1 空间预检阈值**一律运行时取值，禁止硬编码附录 A 的 16 核 / 31 GiB**。本机 8 线程 / 15.4 GiB 且已有 VM 占用 2 vCPU / 4 GiB，默认推荐值须留宿主余量。

---

## 3. 运行状态类基线（本次固化，取代首测 v1.0 §3）

| # | 项 | 固化值 | 等级 | 首测值 / 差异 | 开发取值 |
|---|---|---|---|---|---|
| 1 | 嵌套虚拟化 | `nested=Y`；本机为裸机，无需嵌套 | A | 一致 | 直接用宿主 KVM |
| 2 | `/dev/kvm` | **存在**：`crw-rw----+ root kvm 10,232`；ACL 含 `user:Another:rw-`；`test -r`/`-w` 均 YES | A | **推翻**「不存在」 | F1 正常路径可验；「节点缺失」分支改为故障注入验证（T-34） |
| 3 | 用户组生效 | `id` 含 `118(libvirt)`、`995(kvm)`、`27(sudo)` | A | **推翻**「nogroup 未生效」 | S3/S4 加组链路仍需在干净环境验，但本机已具备全功能权限 |
| 4 | default 网络 | **活动 + 自启 + 持久**；NAT `virbr0` 52:54:00:d7:53:78，`192.168.122.1/24`，DHCP `.2~.254`，`connections=1` | A | 首测 B 级 → **升 A 级** | L2 首屏预填「活动+自启」；IP 直显走 `virNetworkGetDHCPLeases` |
| 5 | default 存储池 | **活动 + 自启**；dir 型，`/var/lib/libvirt/images`；容量 78.06 GiB / 已用 31.23 GiB / **可用 46.84 GiB** | A | 首测 B 级 → **升 A 级** | `poolDefault=default` 成立；U1 空间预检以实时 `virStoragePoolGetInfo` 为准 |
| 6 | 池目录 owner | **`root:root`，`drwx--x--x`(0711)**；`pool-dumpxml` 内 `<mode>0711</mode><owner>0</owner><group>0</group>` | A | **推翻**「nobody:nogroup」，回到附录 A 值 | 普通用户无读权限（仅 x）→ 池内文件不可直接列举，必须走 libvirt API；印证风险 3 |
| 7 | 自定义池 | **两个均活动 + 自启，是用户真实资产**：`pool` → `/media/Another/Date/软件/系统镜像/虚拟机`（0775 uid1000，可用 103.75 GiB，含 `new.qcow2`）；`系统镜像` → `/media/Another/Date/软件/系统镜像`（0777 uid1000，可用 103.76 GiB，含 7 个 ISO + 目录/zip/txt） | A | **推翻**「疑似残留待清点」 | 见 §8 安全边界；**禁止清理、禁止当测试残留删除** |
| 8 | 现有域 | **`linux2022` 运行中（id 6）**：q35-8.2 / 2 vCPU / 4 GiB / SATA 磁盘 `pool:new.qcow2` / SATA 光驱挂 uos 20 ISO / virtio 网卡接 default（`vnet4`，MAC 52:54:00:1a:c3:d9） | A | 首测「无域」 | **用户生产资产，所有测试禁止操作此域**；测试一律新建独立域 |
| 9 | 桥接物理网卡 | **无线-only**：`lspci` 仅 `Intel Wi-Fi 6 AX201`，无 Ethernet controller；`wlp0s20f3` 已连 `CU_aeb6`；`iw phy` 支持 IBSS/managed/AP/AP-VLAN/monitor/P2P | A | 一致（更精确：硬件层面无线网卡） | **桥接本机 no-go**；AP/VLAN 属 AP 模式能力，**不等于 station 4addr 可桥接**，不得据此判定可行 |
| 10 | **libvirt 默认 URI** | **`virsh uri` = `qemu:///session`**（`LIBVIRT_DEFAULT_URI` 未设置） | A | **新增，首测未发现** | LibvirtService 必须显式 `virConnectOpen("qemu:///system")`；空列表先查 URI 再判存在性 |
| 11 | apt / dpkg 锁 | 无安装事务占用；8 项 dev 包已装齐 | A | 首测「全缺」已解除 | T-16 忙锁需故障注入模拟 |
| 12 | libvirt 写操作 | 本次未执行（只读纪律）；会话已具备 polkit 交互条件 | A（条件） | 首测「不可执行」已解除 | helper / pkexec / 建域可在本会话实测，须单独授权 |
| 13 | 工程基线 | `cmake --build build` 两 target 通过；`ctest` 1/1 Passed；tag `p0-baseline`；HEAD `1e1ab6e` | A | 一致（复验） | M0 可直接在此骨架上增量 |

### 3.1 能力表 L2 首屏预填充（更新）

**default 网络＝活动+自启；default 池＝活动+自启，可用 46.84 GiB，目录 0711 root:root；`/dev/kvm`＝存在且可读写（绿卡）；用户组＝已生效（绿卡）；Win11 就绪＝OVMF/swtpm 在位；桥接＝无有线物理网卡（灰置）；宿主＝8 线程 · 15.4 GiB。** L1 运行时探测仍是权威，本表仅占位。

### 3.2 首测 v1.0 被推翻项留痕

| 首测结论 | 本次结论 | 归因 |
|---|---|---|
| `/dev/kvm` 不存在 | 存在且可读写 | 环境已补设备节点/ACL（首测为容器视图或透传前状态） |
| default 池/网 not found（B 级判为运行中） | 活动+自启（A 级确证） | 首测空列表主因是默认 `qemu:///session`，polkit 报错为次因 |
| 池目录 `nobody:nogroup` | `root:root` 0711 | 环境已修正，与附录 A 一致 |
| 会话组 `nogroup` 未生效 | `libvirt`/`kvm` 已生效 | 已重登或会话重建 |
| `pool.xml`/`系统镜像.xml` 疑似残留 | 用户自建活动池，含真实 ISO 与磁盘 | 首测未取 URI 正确的 API 证据，误判 |
| 开发依赖全缺 | 8 项全部 installed | 用户已在 root 环境安装 |
| 宿主 16 核 / 31 GiB（附录 A） | 8 线程 / 15.4 GiB | 附录 A 实测于另一台机器 |

---

## 4. P0 七项前置状态

| # | 前置项 | 状态 | 依据 / 缺口 |
|---|---|---|---|
| 1 | 测试环境就绪 | **已完成** | `/dev/kvm` 存在 + 当前用户 rw（ACL）+ `kvm`/`libvirt` 组生效 + `domcapabilities --virttype kvm` 正常 + 宿主已有 KVM 域运行；裸机 8 线程 / 15.4 GiB。证据 §1~§3、log §1 |
| 2 | 环境基线固化 | **已完成（A 级）** | 本记录 v1.1 + `evidence/P0/P0-2_env-recheck_20261122.log`；池/网/域/权限/URI 全部直接取证 |
| 3 | 开发依赖安装 | **已完成（编译验证通过）** | 8 项 dev 包 installed；配置/编译/ctest/离屏启动均通过（§4.2）；本次复验仍 1/1 Passed（log §8） |
| 4 | appId 定稿 | **阻塞（唯一剩余决策）** | 用户已选「GPL-3.0-or-later + 我给真实 appId」，但**具体串尚未提供**；已再次询问。方案占位 `io.github.kvmassistant` 作为备选 |
| 5 | 许可证确定 | **已完成** | 用户拍板 **GPL-3.0-or-later**；写入 debian/copyright 与关于页 |
| 6 | 商店预审咨询 | **路线已定稿（外部答复挂 M4）** | 用户拍板 **pkexec 预审 + D-Bus system service Plan B（F5）**。注意：前置完成标准要求的「商店明确答复」尚未取得，属外部等待项，按流程 §8「审核等待单列」处理，M4 前提交预审材料 |
| 7 | 桥接环境实测 | **已完成（灰置降级闭环）** | 本机硬件无线-only 已确证；用户拍板 **桥接灰置、一期只交 NAT**。依方案 §8「宿主无可桥接物理网卡则 U3 桥接降级为灰置说明（不删设计）」闭环；建桥/断网/回滚演练与 T-38 桥接子项移二期 |

**G0 判定：6/7 已闭环，仅 #4 appId 待用户提供具体串。**

| 类别 | 项 | 说明 |
|---|---|---|
| 环境类（全部闭环） | #1 #2 #3 | 裸机 KVM 可用、基线 A 级固化、依赖与编译通过 |
| 决策类（已闭环） | #5 #7 | 许可证 GPL-3.0-or-later；桥接灰置 |
| 决策类（待补串） | #4 | appId 真实串未给 |
| 外部等待（不阻塞门） | #6 | 路线已定，商店答复 M4 前取得；用户「决策闭环即授权 M0」视为接受该例外 |

### 4.1 P0-4 工程基线实施记录（2026-11-22 11:18~11:25，过程留痕）

| 项 | 结果 |
|---|---|
| 授权 | 用户「授权执行」，微循环范围＝安装依赖 / 最小 CMake 工程 / git 基线 |
| 包可用性 | apt 模拟确认 8 项开发包全部可下载，版本与方案 §7.1 一致 |
| 系统安装 | **失败**：uid=1000 无 dpkg 锁写权限；sudo 因 `no_new_privs` 被禁止。未对系统做任何改动 |
| 替代尝试 | 8 个 dev 包下载到 `/tmp/kvm-assistant-devenv/debs`（2.4 MB）；解包到用户目录被安全策略拦截，未绕过 |
| cmake | 经 pip 安装 4.4.5 到 `/tmp/kvm-cmake`，原生二进制可用 |
| 工程骨架 | **完成**：`CMakeLists.txt`、`src/main.cpp`、`src/CMakeLists.txt`、`tests/`、`cmake/`、`.gitignore` |
| git 基线 | **完成**：commit `eca13d3`，tag `p0-baseline` |
| 编译验证 | 当时**未完成**（缺 Qt6 配置文件）；已由 §4.2 关闭 |
| 回退点 | `p0-baseline` tag |

### 4.2 P0-4 编译验证补测结果（2026-11-22 11:30，用户在 root 环境安装后）

| 验证项 | 结果 | 证据 |
|---|---|---|
| 依赖安装 | **通过** | 8 项 dev 包 `install ok installed`；`/usr/bin/cmake`、`/usr/bin/qmake6` 在位 |
| pkg-config 版本 | **通过** | Qt6Core/Widgets 6.8.0、dtk6core/dtk6widget 6.7.52、libvirt 9.10.0、libosinfo-1.0 1.11.0 |
| CMake 配置 | **通过** | `find_package(Qt6/Dtk6)` + `pkg_check_modules(libvirt/libosinfo)` 全部解析成功 |
| 编译链接 | **通过** | 两 target（kvm-assistant、kvm-assistant-unit-stub）Built target |
| 单元测试 | **通过** | `ctest` 1/1 Passed |
| 离屏启动 | **通过** | `QT_QPA_PLATFORM=offscreen timeout 3` → 事件循环驻留，exit 124（预期） |

**P0-4 完成度：3/3，已关单。**

### 4.3 P0-2 复测记录（2026-11-22 12:0x，本次）

| 项 | 结果 |
|---|---|
| 触发 | 用户「请分析该项目并继续」；先只读复核环境是否变化 |
| 范围 | 只读：设备节点/ACL、组、DMI/CPU/内存、会话、libvirt 只读 API（显式 system URI）、池/网/域 dumpxml、网卡与网络栈、包状态、构建复验 |
| 结论 | 首测 6 项结论被推翻（§3.2）；新增 3 项关键事实（默认 URI=session、两个用户自建活动池、运行中域 linux2022）；P0 #1 闭环 |
| 系统改动 | **无**。未安装/卸载包，未改配置，未对 libvirt 做任何写操作，未触碰 `linux2022` |
| 产出 | 本记录 v1.1、`evidence/P0/P0-2_env-recheck_20261122.log` |
| 回退点 | HEAD `1e1ab6e` / tag `p0-baseline`；本记录与 log 可整体还原 |
| 未读文件 | 池内 `可用密钥.txt` 等用户私密文件**仅列名未读内容**；后续 ISO 扫描实现同样不得读取非镜像文件 |

---

## 5. 决策记录（2026-11-22 用户拍板）

| # | 决策项 | 建议 | 用户结论 | 状态 |
|---|---|---|---|---|
| 1 | appId 域名 | 需求方提供，或沿用方案占位 `io.github.kvmassistant` | 选择「我给真实 appId」，**具体串未提供** | **待补串（已再次询问）** |
| 2 | 许可证 | GPL-3.0-or-later | **GPL-3.0-or-later** | 已定稿 |
| 3 | helper 上架路线 | pkexec 预审 + D-Bus Plan B | **pkexec 预审 + D-Bus system service Plan B（F5）** | 已定稿（商店答复 M4 前取得） |
| 4 | 测试环境 | 本机裸机 KVM | 用户授权在本机实施 M0，视为采用本机裸机 KVM 基线 | 已闭环 |
| 5 | 桥接测试机 | 灰置 or 外部测试机 | **桥接灰置，一期只交 NAT** | 已定稿 |
| 6 | 是否立即进入 P0 实施 | P0-4 已执行验收；P0-2 复测已完成 | 已执行；并授权「决策闭环即进 M0」 | 已闭环 |

### 5.1 桥接灰置的连带影响（必须同步到设计与排期）

| 影响面 | 原设计（U3 全量） | 灰置后（一期） |
|---|---|---|
| M3b 范围 | NAT + 桥接建桥/NM 持久化/断网警告/回滚 | **NAT 一键接入 + IP 直显 + 桥接入口灰置与原因说明 + 二期登记** |
| polkit 触点 | 3 个（装包、加组/服务、bridge-ctl） | **回到 2 个**；bridge-ctl 不实现 |
| helper 白名单 | 含 `bridge-ctl`（nmcli 建删桥、网卡白名单、连接备份回滚） | **移除 bridge-ctl**，登记二期；白名单只剩 add/remove-groups、service-ctl、read-vm-log |
| 商店审核风险 | 改宿主网络，风险上升（风险 25） | **显著下降**；预审材料不含桥接改网说明 |
| T-38 | NAT + 桥接同网段 + 断网注入回滚 | **一期只验 NAT 部分**；桥接同网段与断网回滚移二期，一期按「范围调整」记录，不记为通过 |
| 人日 | M3b 5~9；总计 30~62 | **M3b 约 3~6；总计约 28~59**（桥接增量 2~3 人日出账） |
| 设计资产 | — | **不删**：方案 U3 桥接章节保留并标注「二期」，避免二期重新设计 |
| UI 诚实性 | — | 桥接选项须**可见但灰置 + 明示原因**（本机无有线物理网卡），不得静默隐藏（流程 P-8） |

> 决策 #5 依据已从「未见 4 地址证据」升级为「`lspci` 确证无 Ethernet controller」，因此灰置是有硬件依据的结论，不是消极降级。

> **待办（设计文档同步，需单独授权）**：方案 v4.1 的功能矩阵第 41 行仍把桥接标为「一期（U3）」，§4.4 仍写 3 个 polkit 触点含 `bridge-ctl`，§6 T-38 仍含桥接断网回滚。这些与本决策不一致，须走一次设计变更微循环把方案升 v4.2（桥接标二期、触点改 2、T-38 拆一期/二期子项、风险 23~25 降级）。**本次未改方案文档**，避免与 M0 实施混在一个任务里；当前以本记录 §5.1 + 开发计划 M3b + 矩阵 v1.2 为执行权威。

---

## 6. 文档缺口（P0-5）

| 引用文档 | 状态 | 处理 |
|---|---|---|
| `KVM助手-方案审计报告.md`（E1~E14） | 工作区内不存在 | 请用户提供；否则标注「追溯缺失」。**注意：E1~E14 实测于另一台机器（16 核/31 GiB），能力类结论可沿用，涉及硬件规格与运行状态的须按本记录取值** |
| `kvm安装.txt`（需求方原始流程） | 工作区内不存在 | 请用户提供；否则以方案 §1.1 定位描述为准 |
| `KVM助手-验收追溯矩阵.md` | 已建（v1.0） | T-01~T-38 全量映射；本次同步更新受限项预判 |

---

## 7. 回退与下一步

- 本次为只读复测 + 文档更新，未对系统做任何写操作；回退点＝HEAD `1e1ab6e` / tag `p0-baseline`。
- **下一步：仅剩 appId 具体串。用户已授权「决策闭环即进 M0」**，appId 到位即视为 G0 通过，随即实施 M0（v0.1.0）：三页空壳 + 单实例 + DConfig + 翻译骨架 + 关于页 + debian 雏形。
- M0 实施要点（已核验符号）：`DApplication::setSingleInstance(key)`、`DApplication::loadTranslator`、`DGuiApplicationHelper::loadTranslator(fileName, appName, ...)` 加载 `/usr/share/qt6/translations/qtbase_zh_CN.qm`（已确证在位）、`DConfig::create(appId, configId)` + `isValid()` + `value(key, fallback)`、`DAboutDialog`、`DTabBar` + `DStackWidget`。
- **DConfig meta 系统级安装需 root**：M0 不做系统安装，改为验证「meta 不可用 → `isValid()` 假 → 回退代码默认值不阻塞」这条方案 §4.5 要求的路径；`/usr/share/dsg/configs/<appId>/<configId>.json` 的安装与生效留到打包验证。
- 交互会话补测清单（现已具备条件，须单独授权）：`pkexec` helper 授权流程、libvirt 写操作（建测试域/卷）。桥接演练已随灰置决策移出一期。
- **测试安全纪律（强制）**：宿主上 `linux2022` 与 `pool`/`系统镜像` 两个池是用户生产资产。所有 M1~M4 测试必须新建独立测试域与独立测试池/目录；卸载类测试（T-04/T-05/T-35）禁止在宿主直接执行，须在测试 VM 内跑；禁止删除或修改用户既有池定义与卷。

---

## 8. 本次复测对设计的直接影响（取值清单）

| # | 发现 | 影响的设计点 | 落地要求 |
|---|---|---|---|
| 1 | 默认 URI 是 `qemu:///session` | 方案 §4.2 LibvirtService | 显式 `virConnectOpen("qemu:///system")`；连接诊断须区分「URI 错」与「服务不可用」；**任何空列表先复核 URI** |
| 2 | `系统镜像` 池含目录/zip/txt 等非镜像文件，且 0777 | U2 ISO 库、清理入口（风险 26）、T-37 | 扫描按扩展名白名单（`.iso`/`.img`/`.qcow2` 等）；**清理入口只删本应用导入并记账的卷**，绝不按「池内非镜像文件」批量删；不读取非镜像文件内容 |
| 3 | 存在 3 个活动池，可用空间差异大（46.84 / 103.75 / 103.76 GiB） | U1 自动选池、`poolDefault`、空间预检 | 选池策略须可见可改（默认 default，不足时提示可选池）；预检取实时 `virStoragePoolGetInfo`，不硬编码 |
| 4 | 池目录 0711 root:root，普通用户无读权限 | 风险 3、DAC relabel、ISO 静默导入 | 池内枚举一律走 libvirt API；自定义位置（T-08）须验 relabel；不得假设可直接 `QDir` 列举池目录 |
| 5 | 宿主 8 线程 / 15.4 GiB，已有 VM 占 2 vCPU / 4 GiB | 向导默认值、环境管家宿主展示 | 全部运行时取值；默认推荐留宿主余量；线框中「16 核 · 31 GiB」仅为示意 |
| 6 | 无线-only，无 Ethernet controller | U3 桥接、P0 #7、T-38 | 桥接入口按决策灰置或需外部测试机；`iw phy` 的 AP/VLAN **不可**作为 station 4addr 可桥接的依据 |
| 7 | 已有运行中域 `linux2022`（SATA + virtio + NAT） | 测试纪律、T-05/T-35 卸载验证 | 测试资产隔离（§7）；同时它证明 KVM/NAT/virtio 路径在本机真实可用 |
| 8 | 真实 X11 交互会话可用 | T-01/T-03/T-17/T-19/T-35、helper 实测 | polkit 触点与四组合矩阵可在本机取证；Wayland 组合仍需切换会话验证 |
| 9 | **DPR=1.75，X11 与 Qt 像素口径不同** | T-17/T-18 四组合矩阵、全部 GUI 取证、最小尺寸判定 | 截图 / 坐标 / WM_NORMAL_HINTS 一律标注物理或逻辑像素（×1.75 换算）；最小 960×640 逻辑＝1680×1120 物理；**不得把物理提示值当缺陷，也不得用物理坐标直接断言逻辑尺寸**（M0 曾据此误报，见 `evidence/M0/M0-验证记录.md` §4） |
