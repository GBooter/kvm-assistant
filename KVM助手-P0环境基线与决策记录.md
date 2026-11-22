# KVM助手 P0 环境基线与决策记录

- 版本：v1.0
- 日期：2026-11-22 11:13 CST
- 采集方式：非交互会话只读命令 + 文件系统间接证据
- 地位：M0~M4 所有「运行状态类」判断的唯一基线；能力类事实沿用方案 v4.1 附录 A

---

## 0. 结论先行

**能力类事实全部吻合，方案架构成立；运行状态类事实已在本机重新固化，其中三项与方案附录 A 不一致，必须在开发中按本记录取值。**

最重要的纠正：**default 网络与 default 存储池实际上都在运行且已自启**。此前「not found」是非交互会话 polkit 认证代理失败导致的假阴性，不能写进能力表。

**P0 七项前置当前状态：2 项已闭环（环境基线、依赖清单确认），5 项阻塞（设备节点、交互验证、桥接环境、三项决策、文档补齐）。G0 尚未满足，不进 M0 业务代码。**

---

## 1. 采集限制（证据等级说明）

| 限制 | 表现 | 对结论的影响 |
|---|---|---|
| polkit 认证代理失败 | `virsh pool-list/net-list` 报 `Cannot determine user of subject`，返回空列表 | **不能据空列表判定对象不存在**；改用运行时目录与接口状态间接取证 |
| sudo 不可用 | `/etc/sudo.conf` owner=65534；会话设置了 `no new privileges` | 无法读取 `/etc/libvirt/**.xml`（权限 600）与 `/var/lib/libvirt/images/` 内容 |
| 无交互桌面会话 | 当前 bash 会话无法弹出 polkit 授权对话框 | helper / pkexec / 真实 libvirt 写操作必须在交互会话补测 |
| 非目标交付环境 | 当前是开发容器视图，可能与用户桌面会话不一致 | 所有运行状态类结论在 M1 首次实测时仍需复核一次 |

因此本记录把结论分为三级：**A 级＝直接只读证据**；**B 级＝间接证据交叉印证**；**C 级＝待交互会话确认**。

---

## 2. 能力类基线（沿用附录 A，可信）

| 项 | 值 | 证据等级 |
|---|---|---|
| 系统 / 内核 | deepin 25.3.0 社区版 / 6.18.56-amd64-desktop-rolling | A |
| libvirt / QEMU | 9.10.0 / 8.2.0（`virsh --version`、`qemu-system-x86_64 --version`） | A |
| libvirtd | active | A |
| OVMF 4M | `/usr/share/OVMF/OVMF_CODE_4M.fd`、`OVMF_VARS_4M.fd` 存在 | A |
| swtpm | `/usr/bin/swtpm` 存在 | A |
| libvirt-qemu | uid 64055 / gid kvm | 附录 A |
| PackageKit | 1.3.1，含 RepairSystem 接口 | 附录 A + 包状态 A |
| pkexec | `/usr/bin/pkexec` 存在 | A |
| 运行时依赖 | `virt-viewer` 11.0、`osinfo-db` 0.20240701 已装 | A |
| DTK 控件 | 20 个选型符号存在，DTreeView 不存在 | 附录 A |
| 网络栈 | NetworkManager 活动；systemd-networkd inactive | A |

---

## 3. 运行状态类基线（本次固化）

| # | 项 | 固化值 | 等级 | 与附录 A 差异 | 开发取值 |
|---|---|---|---|---|---|
| 1 | 嵌套虚拟化 | `nested = Y` | A | 一致 | 嵌套条件具备 |
| 2 | `/dev/kvm` | **不存在**，`kvm_intel` 已加载 | A | **不一致**（附录 A 隐含可用） | F1 命中「节点缺失」引导；M2 前必须解决或降级 |
| 3 | default 网络 | **运行中且自启** | B | **纠正「not found」假阴性** | `virbr0` UP + `192.168.122.1/24`；`/var/run/libvirt/network/` 有 `default.pid`、`default.xml`、`autostarted`、子目录 `default/` |
| 4 | default 存储池 | **定义存在且已自启** | B | **纠正「not found」假阴性** | `/etc/libvirt/storage/default.xml` + `/var/run/libvirt/storage/default.xml` + `autostarted` 标记；池目录权限待交互确认 |
| 5 | 池目录 owner | `nobody:nogroup`，`drwx--x--x` | A | **不一致**（附录 A 为 root:root） | DAC 行为必须按此实测；无法从此目录读取文件（权限墙印证 F3/风险 3） |
| 6 | 用户组生效 | 会话组 `nogroup`，`libvirt/kvm` 未生效 | A | **不一致** | S3/S4 加组与注销重登链路必测 |
| 7 | 开发依赖 | cmake / qmake6 / qt6-base-dev / libdtk6widget-dev / libvirt-dev / libosinfo-1.0-dev 全缺；pkg-config 在位 | A | 一致（附录 A 标注 M0 安装） | M0 前置安装阻塞 |
| 8 | 桥接物理网卡 | **仅 `wlp0s20f3` 无线**；`virbr0`、`vnet3` 为虚拟；无 eth 物理网卡；未见 4 地址模式证据 | A | 新增 | U3 桥接强依赖外部测试机，否则灰置 |
| 9 | 自定义池残留 | `/etc/libvirt/storage/` 另有 `pool.xml`、`系统镜像.xml`；运行时目录同名 xml 均存在 | A | 新增 | 疑似历史实验残留；P0 清点，避免污染基线 |
| 10 | apt 锁 | `fuser /var/lib/dpkg/lock-frontend` 无输出 | A | 新增 | 当前无安装事务占用 |
| 11 | libvirt 写操作 | 非交互会话 polkit 失败，无法执行 | A | 新增 | helper / pkexec / T-xx 写操作须交互会话补测 |

### 3.1 能力表 L2 更新建议

静态能力表首屏预填充应取值：**default 网络＝活动+自启；default 池＝已定义+自启，权限状态未知；/dev/kvm＝缺失（红卡）；用户组＝未生效（引导重登）；桥接＝无可用物理网卡（灰置）；Win11 就绪＝固件/TPM 在位**。L1 运行时探测仍是权威，本表仅占位。

---

## 4. P0 七项前置状态

| # | 前置项 | 状态 | 依据 / 缺口 |
|---|---|---|---|
| 1 | 测试环境就绪 | **阻塞** | nested=Y 但 `/dev/kvm` 缺失；需设备透传、备用机，或签署「仅 TCG 受限验证」例外 |
| 2 | 环境基线固化 | **已完成（受限）** | 本记录；池/网为真阳性但写操作仍待交互确认 |
| 3 | 开发依赖安装 | **阻塞** | 六项开发包全缺；需单独授权安装并编译最小工程 |
| 4 | appId 定稿 | **阻塞** | 待用户拍板 |
| 5 | 许可证确定 | **阻塞** | 待用户拍板（建议 GPL-3.0-or-later） |
| 6 | 商店预审咨询 | **阻塞** | helper 路线未拍板；pkexec / D-Bus Plan B 未定 |
| 7 | 桥接环境实测 | **阻塞** | 无有线物理网卡；需外部测试机或接受桥接灰置 |

**G0 判定：未通过。** 已闭环 1/7（第 2 项），部分闭环 0，阻塞 6。

---

## 5. 决策记录（待用户拍板）

| # | 决策项 | 建议 | 用户结论 | 状态 |
|---|---|---|---|---|
| 1 | appId 域名 | 需求方提供，或 `io.github.<账号>` | 待填 | 未决 |
| 2 | 许可证 | GPL-3.0-or-later | 待填 | 未决 |
| 3 | helper 上架路线 | pkexec 预审 + D-Bus system service 备选；桥接改网说明一并送审 | 待填 | 未决 |
| 4 | 测试环境 | 本机补 `/dev/kvm` 透传，或备用机 | 待填 | 未决 |
| 5 | 桥接测试机 | 需带有线物理网卡的测试机；否则桥接灰置、一期只交 NAT | 待填 | 未决 |
| 6 | 是否立即进入 P0 实施 | P0-4 安装依赖需单独授权 | 待填 | 未决 |

> 决策 #5 是本门最关键分支：它决定 U3 是否保留在一期，直接改变 M3b 的工作量（约 2~3 人日）与商店审核风险。

---

## 6. 文档缺口（P0-5）

| 引用文档 | 状态 | 处理 |
|---|---|---|
| `KVM助手-方案审计报告.md`（E1~E14） | 工作区内不存在 | 请用户提供原始文件；否则 P0 记录中标注「追溯缺失」，并对 E1/E5/E7/E8/E11 等关键结论重新实证 |
| `kvm安装.txt`（需求方原始流程） | 工作区内不存在 | 请用户提供；否则以方案 §1.1 定位描述为准 |
| `KVM助手-验收追溯矩阵.md` | 本次新建 | 见同目录文件，T-01~T-38 全量映射 |

---

## 7. 回退与下一步

- 本记录为新增文档，回退点＝删除本文件；未对系统做任何写操作。
- 下一步授权请求：P0-4（安装 Build-Depends + 最小 CMake 编译 + git 基线），需在用户拍板决策 #1/#2/#6 后单独提交影响分析。
- 交互会话补测清单：`virsh pool-list/net-list --all`、`virsh vol-list default`、读取 `/etc/libvirt/storage/*.xml`、pkexec helper 授权流程、桥接建/删演练。
