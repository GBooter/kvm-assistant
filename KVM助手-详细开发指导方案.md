# KVM助手（kvm-assistant）详细开发指导方案

- 版本：v4.3（D-Bus 接口纠偏版；v4.2 决策与实测纠偏；v4.1 常用操作体验优化；配套《KVM助手-方案审计报告.md》v3 + 2026-11-22 独立复核 + v4.1 体验优化 + v4.2 决策/实测同步 + v4.3 D-Bus 接口纠偏）
- 日期：2026-11-22
- 目标平台：deepin 25（社区版 25.3 已验证；一期仅 amd64）
- 技术栈：C++ / Qt 6.8 / DTK6 Widgets（已确认）
- 交付目标：deepin 商店上架（已确认）
- v3 修订摘要：依据审计（实证 E1–E14）修正 8 项技术错误（版本门控 API、快照删除语义、UEFI 快照能力矩阵、扩容-快照门控、UEFI 模板 ACPI、DTreeView、DConfig 路径、删除流程快照清理）；补齐 19 项常用功能缺口（重命名、备注、光驱换盘、发送按键、保存状态、强制重启、IP 展示、模板设备完备、agent 指引、批量操作、VM 日志、ISO 导入、错误本地化、危险操作前快照建议、安装集精简、池引用检查、UEFI 显卡定稿、dpkg 修复、快照风险提示）；修正 12 项一致性问题；补充 7 项合规风险处理。
- **v4 修订摘要（本次，基于独立复核，共 6 项 F1~F6；文内以「F#」标注）**：
  - **F1（高）** §2.1.1 检测项 3、§5 #2：`/dev/kvm` 失败拆为「节点缺失」与「存在但无权限」两态；当前主机实测 `kvm_intel` 已加载但 `/dev/kvm` 不存在，原设计会误判为「加组即可」，须单独引导「嵌套虚拟化未开 / 设备未透传」。
  - **F2（高）** §1.1、§2.1.5 步骤 5：修复「与 virt-manager 共存」与「卸载禁用 libvirtd」的矛盾——禁用前检测其他消费者（virt-manager 等已安装包 / 其他 libvirt 客户端），仅无消费者时才 disable，默认组成员移除同步收敛。
  - **F3（中）** §2.4.4、§9 风险 1：能力表由「静态表随应用发布 + 未来自动放开」改为三层门控（运行时探测为权威 / 静态表仅首屏预填充 / 错误串兜底），消除「静态表无法自动反映 libvirt 升级解锁」的逻辑矛盾。
  - **F4（中）** §2.1.3、§6：RepairSystem「接口存在 ≠ 功能可用」，M1 必须在测试 VM 注入 dpkg 半配置故障实测；不通过则降级为「错误文案 + 手动修复命令指引」，不宣称一键修复；新增测试项 T-33。
  - **F5（中）** §9 风险 21：helper 被商店拒收的 Plan B（D-Bus system service 激活替代 pkexec），上架前做预审咨询。
  - **F6（低）** §8、§9 风险 22、附录 A：工期由 17~28 人日重估为 26~56 人日（1.5~2×）；appId / 许可证列 P0 门硬待办；附录 A 补充「能力类事实吻合、运行状态类结论须在 P0 于目标交付环境重新固化」的复核说明。
- **v4.1 修订摘要（常用操作体验优化，文内以「U#」标注）**：针对「原生 KVM 添加磁盘/挂 ISO/改网络逻辑繁琐、不符合普通用户直觉」的问题，确立「把 libvirt 专业抽象藏到后台、用户只面对意图」的设计原则。**U1 一键添加磁盘**：用户只需给容量，后台自动选默认池→建 qcow2 卷→按 OS 选总线→热挂载→存配置，空间预检前置，高级项折叠。 **U2 ISO 拖拽 + 静默导入（用户决策：静默自动导入）**：拖 ISO 到窗口任意处或点选文件即挂光驱，读不到时后台自动 `virStorageVolUpload` 导入池（用户无感知），配「最近使用」+ 下载目录增量扫描 + 池内 ISO 清理入口。 **U3 场景化网络（用户决策：NAT + 桥接都做，进一期）**：把「选网络」翻译成「选上网方式」——NAT（能上网，推荐）/ 桥接（局域网可见），网卡型号默认「自动」，改完直接显示 guest IP；桥接涉及 helper 扩权、短暂断网、NetworkManager 协作等代价，已在 §2.4.6 如实设计。 **U4 配套**：功能矩阵、向导、ISO 库、错误场景、测试项（T-36~38）、工作量、风险、helper 白名单同步更新。v4 的 F1~F6 全部保留，无冲突。
- **v4.2 修订摘要（决策与实测纠偏，2026-11-22 用户授权同步）**：① **桥接移回二期**（用户拍板「桥接灰置，一期只交 NAT」+ P0 实测宿主无线-only、无 Ethernet controller）：一期桥接入口灰置并明示原因，§2.4.6 桥接技术设计保留为二期依据；② **polkit 触点回到 2 个**，helper 白名单移除 `bridge-ctl`（二期再实现）；③ **T-38 拆分**：一期只验 NAT 子项，桥接子项登记二期；④ **三页容器改 QStackedWidget**（M0 实测：DStackWidget 的 setCurrentIndex 为 protected、popWidget 默认删除 widget，是推进/回退导航栈；DStackWidget 仅用于 M2 向导）；⑤ **主窗口初始尺寸来源明确**：show 前 resize() 被 DMainWindow 覆盖，初始尺寸 DTK 默认，代码只设最小 960×640（逻辑像素）；⑥ **C8 翻译顺序加严**：加载必须先于任何 tr() 取值（含 productName/description），不仅是先于窗口创建；⑦ **取证像素口径**：本机 DPR=1.75，X11 工具用物理像素、Qt 用逻辑像素，GUI 证据须标注口径；⑧ 工作量与风险表同步（M3b NAT-only 3~6 人日，合计 28~59，桥接增量外置二期）。
- **v4.3 修订摘要（D-Bus 接口纠偏，2026-11-22 M1-② 实证同步）**：以本机权威 XML `/usr/share/dbus-1/interfaces/org.freedesktop.PackageKit*.xml` 为准，修正 §4.3 / §2.1.2 / §2.1.4 五处签名：① `ResolvePackages`→`Resolve`；② `RemovePackages` 三参→四参 `(t flags, as ids, b autoremove, b unused)`；③ `RestartRequired` 信号→Transaction `RequireRestart(u,s)` + 主接口 `RestartSchedule()`；④ 明确进度载体为 `PropertyChanged(Percentage)`（-1 indeterminate）；⑤ `ErrorCode(u,s)` 无本机枚举数值头文件，忙/锁按 detail 关键词识别、其余原文折叠展示（B13）。实现已同步（`PackageKitService`），本轮仅同步设计描述；不改变功能与验收口径。历史摘要中 v4.1/v4.2 字样为演进记录，保留。
- 本文档为开发指导，不含实现代码。环境事实与实证结论见附录 A；实施流程见《KVM助手-开发流程.md》。

---

## 1. 产品定位与功能矩阵

### 1.1 定位

把官方 KVM 流程（apt 装包 → 重启 → usermod 加组 → 注销重登 → 起服务 → 起网络 → virt-install 长命令）收敛为图形化一键流程；把 virt-manager 的专业操作翻译为 deepin 风格的中文向导与配置面板，覆盖普通用户日常会用到的全部 KVM 与虚拟机设置（覆盖对照见审计报告 §4）。**v4.1 核心交互原则（U 系列）：把 libvirt 的专业抽象（存储池/卷/总线/格式/网络对象/型号）藏在后台，用户只面对「多大、拖进来、怎么上网」这类意图；默认值必须可用，专业选项折叠到「高级」，错误在发生前就避免。** GUI 全程以普通用户运行，特权操作仅通过 PackageKit 与一个最小化 polkit helper 完成。与 virt-manager 可共存（同一 libvirt，事件互不冲突）。**共存是有条件的（F2）：运行期两者共享同一 libvirt 服务、事件互不干扰；但本应用的「一键卸载」不得无条件停止并禁用 libvirtd——须先检测 virt-manager 等其他消费者，仅在无消费者时才禁用服务、才移除 libvirt/kvm 组成员，避免卸载本应用连带废掉 virt-manager。**

### 1.2 功能矩阵

| 模块 | 功能 | 期次 |
|---|---|---|
| 环境管家 | 九项检测仪表盘、一键安装（重启/注销编排、断点续装）、一键修复（含 dpkg 状态修复）、版本检测与升级、一键卸载（磁盘保留/删除可选） | 一期 |
| 虚拟机管理 | 列表（实时状态、IP 展示）、开机/关机/强制断电/重启/强制重启/暂停/恢复/保存状态/恢复保存 | 一期 |
| 虚拟机管理 | 创建向导（ISO/导入磁盘、OS 识别、资源滑块、存储位置自定义）、克隆/备份导出、重命名、备注、删除（含快照清理、可选连带磁盘）、打开显示、发送按键、批量启停、查看日志 | 一期 |
| 配置中心 | CPU/内存配置（持久化，聚合重启生效） | 一期 |
| 配置中心 | 磁盘扩容（含快照门控）、**一键添加磁盘（U1：只填容量，自动建卷/选总线/挂载）**、移除磁盘、光驱弹出/插入 ISO、**拖拽挂载 ISO（U2：静默导入私有 ISO）**、存储位置迁移、discard 空间回收 | 一期 |
| 配置中心 | 存储池管理（默认池+自定义目录池、引用检查）、卷浏览、**ISO 库（U2：最近使用 + 下载目录增量扫描 + 静默导入 + 清理入口）** | 一期 |
| 配置中心 | 快照（BIOS 全功能；UEFI 关机态全功能、运行态引导关机；树状管理、能力门控） | 一期 |
| 配置中心 | **场景化网络（U3：NAT「能上网」一句话选择、网卡型号自动、IP 直接展示；桥接「局域网可见」二期，一期灰置+原因）**、网卡增删（高级）、引导顺序、开机自启、显示配置（显卡/SPICE/剪贴板与声音指引） | 一期（NAT） |
| 设置 | ISO 目录、扫描目录、显示器行为、确认偏好、默认存储池、自动续装 | 一期 |
| 高级 | CPU/内存热插拔、在线磁盘迁移（blockcopy）、vCPU 拓扑、磁盘缓存模式、USB hostdev 直通、NAT 端口转发、SPICE 密码/TLS、截图、XML 导出/导入、预设模板、定时快照/备份、CPU 绑定、NUMA/hugepages、Secure Boot 开关、外部快照、链接克隆、virtiofs 共享文件夹、内嵌 SPICE 显示器、资源监控、多架构（arm64/loong64） | 二期 |
| 配置中心 | **桥接网络（U3，二期）**：选中物理网卡→helper 建 Linux bridge→VM 接入；含断网警告、NetworkManager 协作、回退。v4.1 曾移入一期，**v4.2 依用户决策与 P0 实测（无线-only）移回二期；一期入口灰置并明示原因** | 二期（U3） |
| 非目标 | 远程主机管理、qemu:///session 模式、GPU 直通（二期后再评估）、非 x86（一期） | 不做 |

---

## 2. 功能详细设计

### 2.1 环境管家

#### 2.1.1 检测项清单（EnvDetector，九项，对应仪表盘 3×3 九卡）

| # | 检测项 | 判定方法 | 失败时引导 |
|---|---|---|---|
| 1 | CPU 虚拟化 | /proc/cpuinfo 含 vmx/svm | BIOS 开启指引（无法软件修复）；无虚拟化时安装可继续但警告 VM 仅 TCG 慢速 |
| 2 | KVM 内核模块 | /proc/modules 含 kvm_intel/kvm_amd | 提示重启或修复安装 |
| 3 | /dev/kvm 可访问 | 节点存在性 + 当前用户可读写（`access()`；节点缺失单独判定） | **两态引导（F1）**：① 节点不存在 → 提示「虚拟化设备未透传 / 嵌套虚拟化未开启」，给 BIOS/宿主机检查指引（**区别于加组**；本机实测即 `kvm_intel` 已加载但无 `/dev/kvm`）；② 节点存在但不可读写 → 加组/重登引导 |
| 4 | 组件包 | dpkg 查询安装集（§2.1.2）状态与版本 | 一键安装补齐 |
| 5 | libvirtd 可连接 | 连接 qemu:///system（socket 激活自动拉起，已实测） | helper 启动服务；仍失败诊断 mask 等 |
| 6 | 用户组生效 | /etc/group 成员 vs getgroups 实际组 | 未加组→helper；已加未生效→引导注销重登 |
| 7 | default 网络 | 存在/活动/自启分别检测 | libvirt API 自动补齐（组权限内免密） |
| 8 | default 存储池 | 存在/活动/自启 | 自动定义/构建/启动/自启 |
| 9 | Win11 就绪度 | OVMF 固件文件 + swtpm 存在 | 补装 ovmf/swtpm |

另展示宿主资源（物理核数、内存总量、各池剩余空间）供向导与配置中心引用。

#### 2.1.2 一键安装编排状态机（SetupOrchestrator）

**安装集（精简后）**：qemu-system-x86、qemu-utils、libvirt-daemon-system、libvirt-clients、ovmf、swtpm。
说明：本应用直接使用 libvirt C API + libosinfo，不需要 virtinst/cpu-checker/virt-manager（审计 B15）；virt-viewer、packagekit、osinfo-db 是应用自身 deb Depends，随应用安装，不属于环境安装/卸载集。qemu-guest-agent 是 guest 侧组件，不装入宿主（B9）。

阶段转移：

```
S0 未安装 → S1 装包中（PackageKit，进度+包名；进度为 -1 时 indeterminate）
S1 完成 → 重启判定（PackageKit Transaction `RequireRestart(u,s)` 信号〔主接口另有 `RestartSchedule()`，v4.3 纠偏，原写 RestartRequired 不存在〕+ /var/run/reboot-required）
   ├─ 需要 → S2r 待重启（说明原因；重启由用户触发或经 logind D-Bus 走 polkit；绝不主动重启）
   └─ 不需要 → S3
S2r 重启后打开应用（或临时 autostart 自动拉起）→ 读状态文件 → S3
S3 加组（helper：usermod -aG libvirt,kvm）→ 组生效检测
   ├─ 已生效 → S5
   └─ 未生效 → S4 待注销重登（文案："权限已配置，注销重新登录后自动继续"）
S4 重登后 → 检测生效 → S5
S5 连接 qemu:///system → default 网络/存储池：缺则定义、停则启动、设自启
S6 完成（仪表盘全绿；清理状态文件与临时 autostart；DNotifySender 通知）
```

要点：幂等（每步先检测现状）；失败停留原地可重试不回滚；状态持久化（§4.5.2）；启动时未完成状态显示"继续安装"横幅；临时 XDG autostart 仅当前用户、S6 自删、设置可关；授权触点全程 ≤2 次（S1 PackageKit、S3 helper auth_admin_keep）。

#### 2.1.3 一键修复

按缺失项复用 S3/S5 子步骤，缺包才装。另设"修复包系统状态"入口：断电/中断安装导致 dpkg 半配置时，调 PackageKit **RepairSystem**（接口已核验存在，审计 E11），失败时给出文案引导（不抢锁、不删锁文件）。**验证要求（F4）**：E11 只核验了 D-Bus 方法存在，不等于对「dpkg 半配置」有真实修复效果；M1 必须在测试 VM 注入半配置故障做实测验证（对应 T-33），验证通过才保留一键入口，否则降级为「错误文案 + `sudo dpkg --configure -a` 手动修复指引」，不得在 UI 宣称一键修复。

#### 2.1.4 版本与升级

已装版本（dpkg）vs 仓库候选（PackageKit GetUpdates/Resolve，v4.3 纠偏，真实方法名无 Packages 后缀）；"升级 KVM 组件"仅更新安装集相关包，不做全系统升级。界面如实标注"版本以 deepin 官方仓库为准"（当前 QEMU 8.2.0 / libvirt 9.10.0），不引第三方源。

#### 2.1.5 一键卸载

1. 预检：列出 VM；运行中要求先关机（提供"全部关机"，ACPI 无响应可强制）。提示：卸载后 VM 定义与磁盘仍在，重装环境后可恢复管理。
2. 确认页列明移除包（=安装集；virt-manager 若存在列为可选）。
3. 数据处理单选：**保留虚拟机与磁盘（默认）** / 彻底删除（DWarningButton 二次确认，逐池列卷与容量；仅删池内卷，绝不递归删池目录本身）。
4. 配置清除勾选：purge（移 /etc/libvirt）或 remove。
5. 执行：PackageKit RemovePackages(t flags, as ids, b autoremove, b unused)〔四参，v4.3 纠偏〕→ helper 停止 libvirtd；**禁用与移除组成员须先做「其他消费者检测」（F2）：查询是否仍安装 virt-manager 等 libvirt 客户端、是否存在其他活跃 libvirt 连接；仅当无其他消费者时才 `disable libvirtd` 并移除 libvirt/kvm 组成员，否则保持服务 enabled、保留组成员，并在结果页说明「检测到 virt-manager 等其他消费者，已保留 libvirtd 服务与组权限」**。→ 清状态文件。
6. 结果页报告移除/保留项；提示重启后内核模块不再加载（不强制）。
7. 应用自身卸载（deb remove）与环境卸载独立；postrm 仅清系统级文件，用户数据按商店策略处理（D3）。

### 2.2 虚拟机列表与生命周期

#### 2.2.1 列表

数据源 virConnectListAllDomains（含 inactive）；每域取名称、UUID、状态、vCPU、内存、自启、OS 图标（osinfo/curated 元数据）、**IP（NAT 租约 virNetworkGetDHCPLeases，免 agent；agent 在位时用 virDomainGetInterfaceAddresses 增强，B7）**、"已保存"态（virDomainHasManagedSaveImage）。刷新：生命周期事件实时 + 5s 兜底轮询。列表项：OS 图标、名称、状态徽标（运行/关机/暂停/已保存/崩溃）、"4 vCPU · 4 GiB · IP"副标题、自启星标。支持搜索（DSearchEdit）与多选批量操作（B10：全部开机/全部关机）。空态引导创建或先配置环境。

#### 2.2.2 操作与确认矩阵

| 操作 | 后端 | 适用状态 | 确认/说明 |
|---|---|---|---|
| 开机 | virDomainCreate | 关机/已保存 | 已保存态开机即恢复内存状态；可选自动打开显示 |
| 关机 | virDomainShutdownFlags（ACPI；agent 在位可选 GUEST_AGENT） | 运行 | app 层 60s 超时监测（libvirt 不代管），超时提示可强制断电 |
| 强制断电 | virDomainDestroyFlags | 运行 | DDialog 确认（可能丢数据） |
| 重启 | virDomainReboot（ACPI） | 运行 | 无 |
| 强制重启 | virDomainReset，失败回退 destroy+create | 运行/无响应 | 确认（B6） |
| 暂停/恢复 | virDomainSuspend / Resume | 运行 | 无 |
| 保存状态 | virDomainManagedSave | 运行 | 说明"内存写入磁盘后关机，开机即恢复"（B5） |
| 放弃保存 | virDomainManagedSaveRemove | 已保存 | 确认（丢弃内存状态，下次冷开机） |
| 发送按键 | virDomainSendKey | 运行 | 预设 Ctrl+Alt+Del / Ctrl+Alt+F2 等（B4，Windows 必需） |
| 打开显示 | virt-viewer 子进程（detached，SPICE） | 运行（关机先开机） | 无 |
| 重命名 | virDomainRename | 关机 | 域名规则校验；**UEFI 域 nvram 文件名含域名，同步性 M2 实测，若 libvirt 不自动同步则一期禁 UEFI 重命名并说明**（B1） |
| 备注 | virDomainSetMetadata(DESCRIPTION) | 任意 | 详情概览内联编辑（B2） |
| 查看日志 | helper read-vm-log | 任意 | /var/log/libvirt/qemu/<name>.log 只读展示（B11，D7） |
| 自启开关 | virDomainSetAutostart | 任意 | 立即生效 |
| 删除 | 先删全部快照 → virDomainUndefineFlags → 可选删卷 | 先关机 | 确认页列出快照数量（**undefine 拒绝含快照域，审计 E10/A8**）；"同时删除磁盘"默认不选，勾选后 DWarningButton 二次确认列容量；UEFI 域默认清 nvram 并明示固件设置将重置 |

破坏性操作一律 DWarningButton + 不可逆后果文案；扩容/迁移/回滚前若支持快照提示"建议先创建快照"（B14）。

### 2.3 创建向导（4 步，审计 C1 重排）

DTK 无 DWizard，用 DDialog + DStackWidget + 自绘步骤条；每步可回退。

**第 1 步：名称与安装介质**
- 名称（DLineEdit）：libvirt 域名规则校验（字母数字与 -_.，无空格/中文，重名检测）。
- 模式 A 安装新系统（**U2 体验优化**）：顶部醒目「拖入 ISO 或点此选择」，**接受拖拽到向导窗口任意位置**（DFileDialog 兜底，记忆最近目录）；选中后**后台静默完成初始化**：① 检测 ISO 对 libvirt-qemu 的可读性，私有权限（如 0600 `~/Downloads`）读不到时**自动 `virStorageVolUpload` 导入存储池，用户无感知**（原 B12 的「询问导入」升级为静默，用户决策）；② 导入有进度提示「正在准备安装镜像…」但无需用户决策；③ **自动 libosinfo 识别系统类型并回填第 2 步**；④ 校验 ISO 完整性（基础：文件存在+可读，可选 sha256 用户自备）。
  - 附带「最近使用」与「从 ISO 库选」快捷入口（§2.4.3），下载目录增量扫描结果直接可用。
  - 静默导入会增加池占用：创建页显示本次导入将占用的空间，并在 ISO 库提供按最近使用时间的清理入口（U2）。
- 模式 B 导入已有磁盘：从池卷列表选或浏览文件（个人目录文件提示先导入池）。
- Windows 附加：可选第二光驱挂 virtio-win 驱动 ISO（用户自备，许可原因不内置不代下载，提供获取指引）。

**第 2 步：系统类型**
- 展示 libosinfo 对第 1 步 ISO 的识别结果（osinfo-db 2024.07 可能无 deepin 25 条目，识别失败正常），可手动改；curated 列表兜底：deepin/UOS、Ubuntu、Debian、Fedora、其他 Linux、Windows 10、Windows 11（E14）。
- Win11 展示最低要求（UEFI+TPM 2.0+4 GiB+2 vCPU+64 GiB），后续自动套模板并校验。

**第 3 步：资源与存储位置**
- CPU：DSlider+DSpinBox，上限宿主核数，默认推荐（核数一半，2~4）。
- 内存：DSlider+DSpinBox，上限宿主物理内存，默认 Linux 2~4 GiB / Win11 ≥4 GiB；>80% 黄色警告。
- 磁盘（**U1 体验优化**）：DSpinBox GiB + 常见预设快捷档（32/64/128/256 GiB，Win11 默认 64），默认 Linux 30 / Win11 64；固定 qcow2（快照/扩容/discard 前提，文案"按需增长"）。**用户只需填容量**：总线按第 2 步 OS 自动决策（Linux virtio / Windows 免驱阶段 SATA，对齐 B17），格式/位置等专业项折叠到「高级」（高级里可改池、总线、缓存模式——缓存模式默认不暴露）。**空间预检前置**：容量输入即校验所选池剩余，不足当场提示并给「换存储位置」入口，不等到创建末步失败。
- **存储位置**：DComboBox 列目录池（名称+路径+剩余），默认 default；末项"＋新建存储位置…"内联：池名唯一校验 → DFileDialog 选目录（已有或新路径）→ libvirt 定义目录池 → Build(NEW)（libvirtd root 建目录）→ 启动 → 自启 → 选中。失败诊断文案；兜底见 §9。
- 卷命名 `<域名>.qcow2`（多盘 `-disk2`），经 virStorageVolCreateXML 由 libvirtd 落盘，绕开默认池 0711 权限墙（E13）。

**第 4 步：摘要与创建**
- 摘要卡 + 高级折叠（DDrawer）：网络选择、显卡型号、"创建后自动开机并打开显示"（默认开）。
- 创建：XmlBuilder 生成域 XML → virDomainDefineXML → 开机 → 按开关调起 virt-viewer。失败保留已创建卷并给清理入口。

#### 2.3.1 域 XML 模板策略（审计 A5/B8/B17 补全）

**所有模板必含**：`<features><acpi/><apic/></features>`（E6：UEFI 缺 ACPI 直接 define 失败）；machine q35；CPU host-passthrough；内存 balloon virtio（**Windows 免驱阶段 model=none 避免未知设备**）；磁盘 **discard=unmap**（qcow2 空间回收）；**intel-hda 声卡 + SPICE 音频**；**USB tablet**（绝对指针）；**virtio-serial 控制器 + spicevmc vdagent 通道**（剪贴板/自动分辨率的宿主侧前提）；**qemu-ga unix 通道**（org.qemu.guest_agent.0）；**virtio-rng**；SPICE listen 127.0.0.1。

| 场景 | 固件 | 磁盘总线 | 网卡 | 显卡 | 其他 |
|---|---|---|---|---|---|
| Linux 默认 | SeaBIOS | virtio | virtio（default NAT） | qxl | 上述通用设备 |
| Windows 10/11 | UEFI（OVMF_CODE_4M.fd/VARS_4M.fd，路径已验证）+ swtpm TPM 2.0（仅 Win11） | SATA（免驱） | e1000e（免驱） | **virtio-vga（VGA 兼容回落）或 vga，M2 实测定稿**；qxl 列可选（社区有 OVMF+qxl 黑屏案例，B17） | Win11 资源下限校验；装完驱动后可切 virtio |
| 导入磁盘 | 按原配置推断，默认 SeaBIOS | 沿用 | virtio | qxl | 不重建磁盘 |

固件路径不硬编码：优先 libvirt 固件描述/domcapabilities loader 枚举，回退已验证 /usr/share/OVMF 路径；nvram 由 libvirt 按模板生成。客户机内剪贴板/声音/分辨率还需 guest 侧 spice-vdagent（Linux）或 virtio-win 客户机工具（Windows），详情页给安装指引（B9）。

### 2.4 配置中心

入口：详情页 DTabBar 六标签：**计算 · 磁盘与存储 · 快照 · 网络 · 引导 · 显示**。统一范式：修改 → 预览摘要 → 应用；运行中冷修改标注"重启后生效"，**多项冷修改聚合为一次"保存并重启"**（C6）；在线生效项标注"立即生效"。"恢复"=放弃未应用修改。

#### 2.4.1 计算
当前值与持久值并列展示；CPU/内存滑块（上限宿主核数/物理内存，Win11 内存下限警告）；virDomainSetVcpusFlags / SetMemoryFlags 带 AFFECT_CONFIG；一期不做热插拔（二期）。

#### 2.4.2 磁盘与存储
磁盘列表：设备名、容量、实际占用、格式、池与路径、总线。光驱设备单列：**弹出/插入 ISO（运行中可换盘，virDomainUpdateDeviceFlags LIVE|CONFIG；系统装完一键弹出安装 ISO，B3）**。

| 操作 | 流程 | 要点 |
|---|---|---|
| 扩容 | 新容量必须大于当前（禁止缩小并说明）→ 在线应用 → guest 侧指引（deepin 磁盘管理器 / Windows 磁盘管理 / growpart+resize2fs/xfs_growfs） | virDomainBlockResize(LIVE\|CONFIG, BYTES)。**门控：域含内部快照或 dirty bitmaps 时禁用扩容，说明"请先删除快照"并给快照页入口（QEMU 硬限制，实测 E5："Can't resize a v2 image which has snapshots"）** |
| 添加磁盘（**U1 重写**） | 详情页醒目「＋ 添加磁盘」→ **用户只做一件事：填/拖容量**（预设档 32/64/128/256 GiB）→ 点「添加」。**后台自动**：选默认池（§2.5 poolDefault）→ 空间预检 → 建 qcow2 卷（discard=unmap）→ 按 OS 自动选总线（Linux virtio-blk / Windows 免驱阶段 SATA）→ 热挂载 LIVE\|CONFIG → 保存持久 XML。高级折叠（可选）：换池/总线/格式/缓存。运行中挂载即时生效并提示；关机态自动写入持久配置 | virStorageVolCreateXML + AttachDeviceFlags(LIVE\|CONFIG)；总线决策复用 XmlBuilder 的 OS→模板映射（B17）；Windows 免驱阶段选 SATA，装驱动后可引导切 virtio |
| 更改存储位置 | 迁移向导：选目标池 → 预检剩余空间 ≥ 实际占用 → VM 须关机（提供"**关机并迁移**"组合动作，C12）→ 流式复制进度 → 校验 → 更新域 XML → 询问删旧卷 | virStorageVolDownload/Upload，经 root libvirtd 中转免额外特权；**字节级复制，qcow2 格式与内部快照完整保留（实测 E3，页面明示 C5）**；中断保留旧卷、新卷可清理、幂等重试；在线迁移（blockcopy）二期 |
| 移除磁盘 | 确认（系统盘警告）→ 热卸载 → 可选删卷（二次确认） | DetachDeviceFlags + virStorageVolDelete |

#### 2.4.3 存储池管理（ISO 与存储页）
池列表（名称/类型/路径/容量/已用/剩余/活动/自启）；新建目录池（§2.3 流程）、启停、自启、删除池（仅移定义不删目录文件，文案明示；可选删池内卷走二次确认）。**删除前引用检查：池内卷被 VM 引用时列出引用 VM 并阻止/二次确认（B16）**。卷浏览（名称/格式/容量/占用/引用 VM 反查），删未引用卷二次确认，不做重命名（libvirt 无原子改名）。

**ISO 库（U2 重做，目标：像选文件一样简单）**：
- **三个来源统一呈现**：① 最近使用（自动记录）；② 下载目录增量扫描（默认 `~/Downloads`、`~/桌面`，异步、限量、可增目录，默认不扫全盘）；③ 池中已导入的 ISO。列表项显示文件名、大小、识别出的 OS、来源。
- **静默导入（用户决策）**：任何 ISO 若当前路径对 libvirt-qemu 不可读，**后台自动 `virStorageVolUpload` 导入池**（B12 升级为无感知），导入后条目来源标记为「已就绪」。用户也可主动「导入到库」。
- **清理入口**：静默导入会占池空间——ISO 库提供「按最近使用时间排序 + 一键清理长期未用导入项」（二次确认，仅删池中 ISO 卷，不碰原始文件），并在导入时显示占用提示。
- **统一挂载**：任一 ISO 条目「用于新建」或「挂到光驱」，配合 §2.4.2 光驱换盘；原始路径 ISO 在启动前校验存在，已导入池者免校验。
- OS 识别复用 libosinfo，识别失败显示「未识别，手动选」。

#### 2.4.4 快照（审计 A2/A3/A4 修正后的权威设计）

**能力矩阵（deepin 25.3 / libvirt 9.10 / QEMU 8.2 实测，E7/E8）**：

| VM 形态 | 关机态磁盘快照 | 运行中含内存快照 | UI 处理 |
|---|---|---|---|
| BIOS + 全 qcow2 | ✓ 创建/回滚/删除 | ✓ | 全功能 |
| UEFI（pflash）+ 全 qcow2 | ✓ 创建/回滚/删除（实测通过） | ✗ 系统禁止（"不支持具有基于 pflash 的固件的虚拟机的内部快照"） | 运行中快照入口禁用 + 文案"UEFI 虚拟机请先关机再创建快照" + 一键关机入口；关机态全功能 |
| 含 raw 磁盘 | ✗ | ✗ | 禁用 + 格式说明 + 克隆备份引导 |
| 含 hostdev 等 | ✗ | ✗ | 禁用 + 说明 |

门控方法论（审计核心修正 + v4 三层门控 F3）：**不做版本号推断**（virConnectGetLibVersion 是客户端版本，daemon 版本用 virConnectGetVersion，E1；且 deepin 包能力与上游版本叙事不一致）。采用**三层门控**（F3，消除 v3「静态表无法自动反映升级解锁」的逻辑矛盾）：

| 层 | 角色 | 机制 |
|---|---|---|
| L1 运行时能力探测（**权威**） | 决定 UI 实际禁用/放开 | 每次进入快照页或 daemon 版本变化时，对当前 VM 用无害探测调用实测「创建/回滚/删除 × 关机/运行」真实能力，结果驱动门控 |
| L2 静态能力表（**首屏预填充**） | 探测完成前的保守默认值、探测失败兜底 | 开发期在目标系统做能力回归形成，随应用发布；**仅作占位，不是最终依据** |
| L3 错误串兜底（**容错**） | 探测结论与运行时实际不符时即时降级 | 命中已知错误串（如 pflash 内部快照限制）立即禁用并提示 |

**因此 libvirt 升级后无需等应用更新——L1 运行时探测自动反映解锁/收紧**（修正 v3「静态表随应用发布、未来自动放开」的自相矛盾表述）。探测结果缓存于 VM 元数据，磁盘格式/固件变更或 daemon 版本变化时失效重探。

**功能与交互**：
- 树状列表（**QTreeView**，DTK6 无 DTreeView，E2/A6）：名称、时间、描述、"当前"标记（virDomainSnapshotCurrent）。
- 创建：名称唯一校验 + 描述；运行中（BIOS）含内存，提示"短暂暂停数秒至数十秒"；agent 在位可选 QUIESCE 一致性快照（B9）；空间预检（含内存快照按内存大小估）。
- 回滚：DWarningButton"丢失当前状态"；**运行中回滚到磁盘快照→自动关机（实测 E9），回滚到含内存快照→恢复运行态**，确认文案写明结果状态。
- 删除：确认；**含子快照时：子快照保留并提升挂接，仅释放被删节点独占数据（实测 E4，非"合并入父"）**；含内存快照删除释放内存状态；当前快照删除后标记回退父级。
- 风险提示（B19）：常驻"快照不是备份"；链深 >3 性能警告；含内存快照在 QEMU 大版本升级后可能回滚失败（重要状态优先磁盘快照或克隆）；cdrom/ISO 不参与快照。
- 危险操作前快照建议（B14）；UEFI 运行态的"备份"需求引导至克隆（§2.4.5）。
- API：virDomainSnapshotCreateXML / ListNames / LookupByName / Revert / Delete / Current。

#### 2.4.5 克隆 / 离线备份
关机前置（运行中提示先关机）；全量克隆：新名称 → 逐盘卷流复制到目标池（默认同源）→ 新域 XML（新 UUID/MAC/磁盘路径/nvram）→ 定义；按盘进度、可取消（清理半成品）。**字节级复制保留内部快照（E3）**。兼作 UEFI 运行态备份替代。备份导出：卷流下载到用户指定目录（免特权）。链接克隆二期。

#### 2.4.6 网络（U3 场景化重做；v4.2：NAT 一期，桥接二期）

**交互原则（U3）**：用户不选「网络对象/型号」，而是选「上网方式」；专业项折叠到高级。IP 直接展示，不让用户进 guest 查。

**主界面——「上网方式」二选一（一句话说明后果）**：

| 方式 | 用户看到的文案 | 后台动作 | 何时用 |
|---|---|---|---|
| NAT（默认，推荐） | 「能上网；外部机器访问不到虚拟机」 | 接入 default 网络（virNetworkLookupByName("default")）；缺则按 §2.1 S5 补齐；网卡型号默认自动（Linux virtio / Windows e1000e） | 绝大多数场景，开箱即用 |
| 桥接（U3，**二期**；一期灰置） | 「虚拟机和主机同网段，局域网其他机器能访问它」 | 选中物理网卡 → 建/复用 Linux bridge → 网卡接入桥接网络（详见下） | 需局域网可见（如虚拟机当服务器） |

**网卡型号默认「自动」**：按 guest OS 选（Linux virtio / Windows 免驱阶段 e1000e），懂行的用户在「高级」里手改 virtio/e1000e/rtl8139；Windows 切 virtio 前给驱动提示（复用 B17/B9）。

**IP 展示**：与 §2.2.1 同源（B7，NAT 租约 `virNetworkGetDHCPLeases`，agent 在位用 `virDomainGetInterfaceAddresses` 增强）；桥接模式下优先显示 guest 自报地址（桥接二期）。default 网络未活动给「一键启动」，不抛英文错。

**高级（折叠）**：增删网卡（LIVE\|CONFIG 热插）、MAC 地址、链路状态、端口转发（仍二期，灰置说明）。

**桥接的技术设计与其代价（如实声明，U3；v4.2 起为二期实施依据）**：桥接比 NAT 复杂得多，以下为二期必须实现/处理的真实工作，不做乐观简化；**一期仅实现第 7 条的灰置与原因说明**：

1. **物理网卡选择与校验**：列出宿主物理网卡（排除 lo/virbr*/vnet*/docker*、无线网卡默认不建议并说明原因），用户选一块；多网卡需用户明确。
2. **建 Linux bridge**：经 helper（§4.4 扩权）用 `nmcli`/NetworkManager 创建桥接接口并把物理网卡从原连接迁移到桥（**这是有特权与断网风险的操作**），或经 libvirt 定义 bridge 网络；两种方式按环境可用性择一（P0 固化时实测决定）。
3. **短暂断网警告**：迁移网卡到桥会瞬断网络（秒级到数十秒），执行前 DWarningButton 明确告知「网络会短暂中断，建议有线连接、勿在远程桌面执行」，并给「取消」。
4. **NetworkManager 协作**：桥接配置须写入 NM 连接配置（持久化、重启有效），避免与 libvirt 默认网络冲突；与 systemd-networkd 环境的差异在 P0 记录。
5. **失败回退**：桥接创建失败或断网未恢复时，helper 提供「回滚到原网卡配置」（保存迁移前连接配置，失败自动/手动还原）；绝不留半配置导致宿主失联。
6. **与 F2 联动**：卸载环境时若存在自定义桥接，二次确认是否清理桥接配置（默认保留，避免断网）。
7. **能力探测**：桥接能力纳入 P0 基线实测（宿主是否有可用物理网卡/无线芯片是否支持 4 地址模式）；不支持时 UI 灰置桥接并说明原因，不隐藏失败。**P0 已实测（基线 v1.3）：宿主仅 Intel AX201 无线、无 Ethernet controller，`iw phy` 的 AP/VLAN 不等于 station 4addr 可桥接 → 一期灰置成立**；灰置文案与二期登记见 M3b。

#### 2.4.7 引导
固件类型只读展示（切换固件会致系统无法启动，禁止 UI 切换，二期评估）；引导顺序设备列表上下移（持久 XML，运行中标注重启生效）；自启 DSwitchButton（virDomainSetAutostart 立即生效）。

#### 2.4.8 显示
显卡型号下拉（qxl/virtio/vga；UEFI 默认见 B17 定稿；修改重启生效）；SPICE 监听 127.0.0.1 与端口展示；剪贴板/自动分辨率/声音依赖 guest 侧 vdagent 或 virtio-win 工具，宿主侧通道已在模板内置（B8），详情页展示 guest 侧安装指引（B9）；"打开显示"调起 virt-viewer；发送按键工具条（B4）。

### 2.5 设置（DSettingsDialog + DConfig）

| 键 | 默认 | 说明 |
|---|---|---|
| isoDirectory | 空（记忆上次） | ISO 浏览起始目录 |
| isoScanDirs | 空 | ISO 库扫描目录 |
| autoOpenViewer | true | 创建/开机后自动打开显示 |
| confirmForceOff | true | 强制断电二次确认 |
| autoResumeSetup | true | 重启/重登后自动续装 |
| poolDefault | default | 新建 VM 默认存储池 |

语言跟随系统（zh_CN/en_US）。

---

## 3. UI/UX 详细设计

### 3.1 主窗口
DMainWindow + DTitlebar：左图标名称，中 DTabBar「环境管家 | 虚拟机 | ISO 与存储」（`setVisibleAddButton(false)`），右设置+菜单（帮助/关于/退出）。**QStackedWidget 三页**（v4.2 纠偏：DStackWidget 是导航栈，setCurrentIndex 为 protected、popWidget 默认删除 widget，仅用于向导）。最小 960×640（**逻辑像素**），初始尺寸 DTK 默认（**show 前 resize() 会被 DMainWindow 覆盖，M0 实测**）；居中标题须清空以免与居中 DTabBar 重叠。高分屏注意 DPR（本机 1.75），X11 取证用物理像素须换算。

### 3.2 页面线框

**环境管家（3×3 九卡，与检测表一一对应，C2）**
```
┌ 继续安装横幅（仅未完成时）────────────────────────────────┐
│ [✓CPU虚拟化][✓内核模块][✓KVM设备]                         │
│ [✓组件版本][✓服务运行][✗用户组→修复]                      │
│ [✓网络    ][✓存储池  ][✓Win11就绪]                       │
│ 版本：QEMU 8.2.0 / libvirt 9.10.0（仓库为准）[检查升级]    │
│ 宿主：16 核 · 31 GiB · 默认池剩余 47 GiB                  │
│ [一键修复][修复包系统状态]                 [卸载环境]      │
└──────────────────────────────────────────────────────────┘
```

**虚拟机页**
```
┌ [＋新建虚拟机]  [搜索]  [批量▾] ┐
│ [OS图标] deepin-25  ●运行中 ★ │
│   4 vCPU·4 GiB·192.168.122.x  │
│   [显示][关机][发送按键▾][⋯]  │
│ [OS图标] win11     ○已关机    │
│   [开机][⋯]                   │
│ 选中→详情：概览(备注/IP/日志) │
│   [配置中心][快照][克隆][重命名]│
└────────────────────────────────┘
```
DStyledItemDelegate 自绘；右键与行内按钮同源；危险项红色文案；"已保存"态徽标。

**快照页**
```
┌ [创建快照]  能力：✓全功能 / ⚠UEFI运行态受限→[关机并快照] ┐
│ QTreeView：名称/时间/描述/当前                          │
│ ├─ 安装完成  11-20  初始系统                            │
│ │  └─ 装软件前 11-21  干净状态 ●                        │
│ └─ 更新前    11-22                                      │
│ [回滚到此快照](DWarningButton) [删除]                   │
│ 提示：快照不是备份；子快照删除后保留提升；链深>3 警告    │
└─────────────────────────────────────────────────────────┘
```

### 3.3 控件映射（符号已核验，E2）

| 场景 | 控件 |
|---|---|
| 入口/单实例/翻译 | DApplication |
| 主窗口/标题栏 | DMainWindow / DTitlebar |
| 页面切换 | DTabBar + QStackedWidget（v4.2 纠偏） |
| 向导 | DDialog + DStackWidget + 自绘步骤条 |
| 列表/委托 | DListView / DStyledItemDelegate |
| 快照树 | **QTreeView**（DTK6 无 DTreeView） |
| 状态卡/分组 | DFrame / DBackgroundGroup / DHeaderLine |
| 主/危险操作 | DSuggestButton / DWarningButton |
| 开关/数值/滑块 | DSwitchButton / DSpinBox / DSlider |
| 下拉/输入/搜索 | DComboBox / DLineEdit / DSearchEdit |
| 文件/确认/输入对话框 | DFileDialog / DDialog / DInputDialog |
| 进度/加载 | DProgressBar / DSpinner |
| 页内横幅/折叠 | DMessageManager / DDrawer |
| 设置/关于 | DSettingsDialog / DAboutDialog |
| 通知 | DNotifySender |

### 3.4 交互规范
- 长任务进度对话框 + 完成通知；可取消任务（克隆/迁移/PackageKit）取消后清理半成品；进度 -1 切 indeterminate（C7）。
- 危险操作三级：DDialog → DWarningButton+后果 → 批量明细+双重确认。
- **错误消息本地化映射层（B13）**：libvirt/PackageKit 常见错误（权限/空间/重名/锁/快照限制/扩容限制等）映射中文文案，未映射原文折叠展示。
- 每页空态/错误态/权限引导必备。
- 主题经 DPalette/DGuiApplicationHelper，禁 QSS 硬编码色；字体经 DFontSizeManager，禁 setPixelSize。
- 图标：DCI 应用图标亮暗双态；OS 图标自绘通用图形避商标；操作图标用内建/主题基础名。
- **翻译**：loadTranslator **先于任何 tr() 取值（含 productName/description）与窗口创建**（C8，v4.2 加严：M0 实测晚加载会把关于页/窗口标题固定成英文），同时加载 qtbase_zh_CN；关于页含"非 deepin 官方应用"声明 + 帮助入口（C9）。
- XML 读-改-写前重新读取最新 XML，缩小与 virt-manager 并发编辑窗口（C11）。

---

## 4. 技术架构详细设计

### 4.1 分层与模块

| 层 | 模块 | 职责 | 线程 |
|---|---|---|---|
| UI | 主窗口/三页/向导/配置中心/对话框 | 展示交互 | 主线程 |
| 模型 | VmListModel / PoolModel / SnapshotTreeModel / IsoModel | QAbstractItemModel | 主线程 |
| 服务 | LibvirtService | 连接/域/池/网/快照/事件 | 专属工作线程 |
| 服务 | PackageKitService | 装/卸/升级/RepairSystem/进度/错误映射 | 主线程（D-Bus 异步） |
| 服务 | SetupOrchestrator | 状态机/状态文件 | 主线程 |
| 服务 | EnvDetector | 九项检测（只读） | 主线程/QtConcurrent |
| 服务 | HelperClient | pkexec 调 helper | 主线程（QProcess 异步） |
| 服务 | ViewerLauncher | virt-viewer 子进程 | 主线程 |
| 基础 | XmlBuilder / ErrorL10n / AppConfig / SetupState / CapabilityTable | XML 生成修改 / 错误中文映射 / DConfig / 状态文件 / 快照能力表 | 随调用方 |

UI → 服务 → 基础单向依赖；服务间信号槽协作；UI 不直调 libvirt。

### 4.2 libvirt 集成
- 单长连接 qemu:///system，断线指数退避重连，状态信号驱动诊断卡；普通用户+libvirt/kvm 组全功能，socket 激活免手动起服务（实测）。
- 专属 QThread 跑 libvirt 默认事件循环（virEventRegisterDefaultImpl + virEventRunDefaultImpl），注册域生命周期事件；调用排队投递、信号回主线程，UI 永不阻塞。
- XML：读 virDomainGetXMLDesc + QDomDocument；修改读-改-写回（写前重读，C11）；生成模板+XmlBuilder；用户输入转义+校验。
- 能力：virConnectGetVersion（**daemon 版本，E1/A1**）/ GetDomainCapabilities（固件枚举/机型）；快照门控以 CapabilityTable（开发期实测回归）为主、运行时错误串兜底（A3）。

**功能 → API 映射总表**

| 功能 | API | 备注 |
|---|---|---|
| 域列表/详情 | virConnectListAllDomains / GetXMLDesc / GetInfo | 含 inactive |
| 开机/关机/断电/重启/暂停/恢复 | Create / ShutdownFlags / DestroyFlags / Reboot / Suspend / Resume | ACPI 优先，agent 可选 |
| 强制重启 | virDomainReset | 失败回退 destroy+create |
| 保存状态 | virDomainManagedSave / HasManagedSaveImage / ManagedSaveRemove | |
| 发送按键 | virDomainSendKey | 预设组合键 |
| 重命名/备注 | virDomainRename / virDomainSetMetadata | 关机重命名；UEFI nvram 待实测 |
| 定义/删除 | virDomainDefineXML / virDomainUndefineFlags | 删除前先清快照（E10） |
| 自启 | virDomainSetAutostart | |
| CPU/内存 | virDomainSetVcpusFlags / SetMemoryFlags | AFFECT_CONFIG |
| 磁盘扩容 | virDomainBlockResize | LIVE\|CONFIG+BYTES；快照门控（E5） |
| 磁盘/光驱热插拔与换盘 | virDomainAttachDeviceFlags / DetachDeviceFlags / **virDomainUpdateDeviceFlags** | LIVE\|CONFIG |
| 磁盘信息 | virDomainGetBlockInfo / virStorageVolGetInfo | |
| 卷创建/删除/复制 | virStorageVolCreateXML / Delete / Download / Upload | 字节级，格式与快照保持（E3） |
| 池管理 | virStoragePoolDefineXML / Build / Create / Destroy / Delete / SetAutostart / GetInfo | Build(NEW) 建目录 |
| 网络 | virNetworkLookupByName / Create / SetAutostart / ListAllNetworks / **virNetworkGetDHCPLeases** | IP 展示 |
| guest 地址（agent） | virDomainGetInterfaceAddresses | agent 在位增强 |
| 快照 | virDomainSnapshotCreateXML / ListNames / LookupByName / Revert / Delete / Current | 能力表门控 |
| 事件 | virConnectDomainEventRegisterAny | 生命周期 |
| 版本/能力 | virConnectGetVersion / GetDomainCapabilities | daemon 版本 |

### 4.3 PackageKit 集成
D-Bus org.freedesktop.PackageKit（1.3.1 在位）；CreateTransaction → InstallPackages / RemovePackages / UpdatePackages / GetUpdates / Resolve / **RepairSystem（E11）**。签名以本机权威 XML `/usr/share/dbus-1/interfaces/org.freedesktop.PackageKit*.xml` 为准（v4.3 纠偏，M1-② 实证）：InstallPackages/UpdatePackages/GetUpdates/Resolve 首参为 `t` flags；RemovePackages 为四参 `(t flags, as ids, b autoremove, b unused)`（autoremove 第 3 位）；RepairSystem 为 `(t flags)`。进度经 Transaction 属性 `PropertyChanged(Percentage)` 推送（-1 切 indeterminate，C7），`Package(u,s,s)` → 包名文案；`Finished(u exit, u runtime)` + `ErrorCode(u code, s detail)` → 分支（错误码数值无本机头文件，忙/锁按 detail 关键词识别、其余原文折叠展示，B13）；重启判定＝Transaction `RequireRestart(u,s)` 信号（主接口另有 `RestartSchedule()`）或 `/var/run/reboot-required` 存在。授权走系统 polkit，不代存密码不 pkexec apt；忙/锁 → "系统正在安装更新，稍后重试"+重试，不抢锁不删锁；取消 → 状态停留可续；包集常量集中管理（复用 EnvDetector::installSet()）。

### 4.4 特权模型（GUI 永不 root；v4.2 回到 2 个 polkit 触点，桥接触点移二期）
1. PackageKit：系统标准授权。
2. kvm-assistant-setup-helper（/usr/lib/kvm-assistant/，pkexec 调用）：
   - 白名单操作：add-groups（usermod -aG libvirt,kvm）、remove-groups（gpasswd -d）、service-ctl（systemctl start/stop/enable/disable libvirtd，服务名固定）、**read-vm-log（只读 cat /var/log/libvirt/qemu/<name>.log，路径白名单+域名校验，B11/D7）**。**bridge-ctl 移二期不实现**（v4.2 桥接灰置决策；二期恢复时按原设计：仅限 nmcli 建/删桥接连接、把指定物理网卡加入/移出桥，物理网卡名白名单校验，禁止任意 iface 参数，迁移前保存原连接配置供回滚）。
   - 安全：argv 直传 execve 不经 shell；用户名 getpwnam 校验 uid≥1000；操作枚举白名单；拒绝路径参数（read-vm-log 仅接受域名，内部拼白名单路径；bridge-ctl 二期恢复时仅接受白名单内的网卡名与固定桥名前缀如 `virbr-assist*`）；pkexec 默认环境净化；syslog 审计（操作/目标/调用者 uid）。
   - polkit policy：org.kvmassistant.setup-helper.exec，auth_admin_keep，annotation exec.path 指向 helper；中英文 description/message；随 deb 安装 /usr/share/polkit-1/actions/。
   - 取消（126/127）→ 状态停留+可重试文案。
   - **桥接触点说明（U3，二期）**：一期不实现桥接，polkit 触点保持 2 个（装包、加组/服务）。二期恢复桥接时为第 3 次授权（用户点「应用桥接」时触发），权限更高（改宿主网络），须在授权对话框显著说明「将临时中断网络」。
   - 商店审核说明材料：最小权限、只读日志、审计日志（D2）；**桥接改网的必要性与回滚保障随桥接移二期准备（v4.2，一期审核风险下降）**。
   - 安全边界声明：libvirt 组成员≈root 信任域（与 virt-manager 一致），应用威胁模型信任该组成员（D5）。

### 4.5 数据与状态
- **DConfig（A7 对齐）**：appId = desktop basename = io.github.kvmassistant（占位待域名定稿）；configId = io.github.kvmassistant.settings；meta 安装 **/usr/share/dsg/configs/io.github.kvmassistant/io.github.kvmassistant.settings.json**；服务不可用回退代码默认值不阻塞；禁 QSettings。
- 状态文件 AppDataLocation/setup-state.json：schemaVersion / stage(S0..S6) / pendingReboot / pendingRelogin / packagesDone / groupsAdded / networkReady / poolReady / lastError / updatedAt / appVersion；S6 或卸载删除；版本不匹配丢弃重建；原子写（临时+rename）。
- VM 元数据缓存 AppDataLocation/vm-meta/<uuid>.json：OS 图标/curated 类型/快照能力缓存；libvirt XML 为唯一权威配置源，缓存可重建。

---

## 5. 错误处理与边缘场景目录

| # | 场景 | 检测 | 用户可见行为 |
|---|---|---|---|
| 1 | CPU 无虚拟化 | cpuinfo | 红卡+BIOS 指引；可装但警告 TCG 慢速 |
| 2a | /dev/kvm 存在但无权限 | access() | 修复入口（加组/重登） |
| 2b | /dev/kvm 节点缺失 | QFileInfo::exists()（先于 access 判定） | **虚拟化未透传 / 嵌套虚拟化指引（F1）**，不误导为加组 |
| 3 | apt 锁占用 | PackageKit 忙 | 稍后重试，不抢锁 |
| 4 | polkit 取消 | 126/127/事务取消 | 停留可重试 |
| 5 | 重登后组未生效 | getgroups | 继续引导注销 |
| 6 | libvirtd 连接失败 | virConnectOpen | 诊断卡+helper 修复 |
| 7 | ISO 中文/空格路径 | 创建前 | XML 转义（T-06 子项） |
| 8 | ISO 被移动/删除 | 开机前 stat | 提示重选介质 |
| 9 | **ISO 私有权限不可读** | 可读性检测 | **静默自动导入池（U2，用户无感知），显示进度与占用提示**；失败才降级为提示 |
| 10 | raw 盘快照 | 格式探测 | 禁用+说明+备份引导 |
| 11 | **UEFI 运行态快照** | 能力表 | 禁用+引导关机再快照（E8） |
| 12 | 快照/克隆空间不足 | 池 available | 警告/阻止 |
| 13 | **含快照扩容** | 快照数/位图探测 | 禁用+引导先删快照（E5） |
| 14 | 磁盘缩小 | 输入校验 | 禁止+说明 |
| 15 | 内存超宿主 | 滑块上限 | >80% 警告 |
| 16 | Win11 资源不达标 | 向导校验 | 阻止+缺项清单 |
| 17 | Windows 无 virtio 驱动 | 模板 SATA/e1000e | 免驱+可选驱动 ISO |
| 18 | 删除运行中 VM | 状态 | 先关机确认链 |
| 19 | **删除含快照 VM** | 快照数 | 确认页列快照，先清后删（E10） |
| 20 | 迁移/克隆中断 | 流错误/取消 | 旧卷保留，新卷清理，幂等重试 |
| 21 | virt-viewer 异常退出 | 退出码 | 提示重开；Depends 保证 |
| 22 | 自定义池目录创建失败 | PoolBuild | 诊断文案；兜底 §9 |
| 23 | **池被 VM 引用时删除** | XML 反查 | 列引用 VM，阻止/二次确认（B16） |
| 24 | 卸载时有运行 VM | 域列表 | 列出+全部关机 |
| 25 | **dpkg 半配置** | PackageKit 错误/修复入口 | RepairSystem（E11），失败文案引导 |
| 26 | DConfig 不可用 | isValid() | 回退默认+日志 |
| 27 | 二次启动 | 单实例 | 激活已有窗口 |
| 28 | 域 XML 被外部改坏 | 解析失败 | 异常卡+原始 XML 查看，不崩溃 |
| 29 | 运行中回滚磁盘快照 | 快照类型 | 自动关机，文案写明（E9） |
| 30 | **UEFI 重命名 nvram 不同步** | M2 实测 | 若不同步一期禁 UEFI 重命名+说明（B1） |
| 31 | **含内存快照跨 QEMU 大版本回滚** | 版本记录 | 风险提示，优先磁盘快照/克隆（B19） |
| 32 | **与 virt-manager 并发改 XML** | 写前重读 | 缩小窗口；冲突时提示重试（C11） |
| 33 | ACPI 关机无响应 | app 层 60s 计时 | 提示强制断电 |
| 34 | 快照链过深 | 链深计数 | >3 性能警告（B19） |
| 35 | **添加磁盘空间不足（U1）** | 容量输入即校验池剩余 | 当场提示+换存储位置入口，不等末步失败 |
| 36 | **拖拽 ISO 静默导入失败（U2）** | vol-upload 错误串 | 提示「导入失败，可重试」，保留原文件不丢；不阻塞改用其他 ISO |
| 37 | **桥接：无可用物理网卡（U3；一期即灰置场景）** | 网卡枚举 | 桥接项灰置+说明「未检测到可桥接网卡」，NAT 仍可用（**一期必验，本机无线-only 命中**） |
| 38 | **桥接：断网未恢复（U3，二期）** | 迁移后连通性探测 | helper 自动回滚到原连接配置；失败给「一键回滚」+断网求助文案 |
| 39 | **桥接：无线网卡不支持（U3；灰置一期、建桥二期）** | 芯片/模式探测（P0 已固化：无线-only） | 默认不建议并说明 4 地址模式限制；不支持则灰置 |

---

## 6. 测试与验收计划

策略：嵌套虚拟化自测（先验证 /sys/module/kvm_intel/parameters/nested，在 deepin 测试 VM 内跑干净环境全流程，不污染宿主）；XmlBuilder/状态机/校验/错误映射单元测试；libvirt 真实 API 集成测试；PackageKit 真实事务。

| # | 场景 | 通过标准 |
|---|---|---|
| T-01 | 干净环境一键安装 | ≤2 次授权；按需重启/注销续装；九卡全绿 |
| T-02 | 中途重启/注销 | 断点续跑幂等 |
| T-03 | 一键修复（停服务/停网络/删组后） | 补齐恢复 |
| T-04 | 卸载-保留磁盘 | 包移服务停镜像在 |
| T-05 | 卸载-彻底删除 | 双重确认；池目录与无关文件不受影响 |
| T-06 | 向导创建 deepin 25（BIOS+virtio） | 进安装界面；**中文/空格 ISO 路径子项** |
| T-07 | 向导创建 Win11（UEFI+TPM+SATA/e1000e） | 固件/TPM 正确进安装；下限校验；**显卡定稿验证（B17）** |
| T-08 | 自定义存储位置（home 新目录） | 池建成功、开机正常（DAC relabel） |
| T-09 | 磁盘扩容 | 在线成功+guest 指引；**含快照时禁用门控** |
| T-10 | 磁盘迁移 | 关机迁移进度、开机正常、旧卷可选删；**快照随迁保留** |
| T-11 | BIOS 快照全流程 | 运行含内存/关机磁盘创建→回滚→删除→分支正确 |
| T-12 | **UEFI 快照能力回归（E7/E8）** | 关机态创建/回滚/删除通过；运行态禁用+引导；错误串兜底 |
| T-13 | 克隆 | 独立运行、UUID/MAC 不冲突、快照保留 |
| T-14 | CPU/内存修改 | 持久化、聚合重启生效 |
| T-15 | 网卡/引导/自启 | 生效 XML 正确 |
| T-16 | apt 忙模拟 | 友好提示不抢锁 |
| T-17 | 亮×暗 × X11×Wayland | 主流程无样式破损 |
| T-18 | 高分屏/字体缩放 | 不溢出不截断 |
| T-19 | 单实例/异常 XML/断线重连 | 符合 §5 |
| T-20 | deb 干净安装 | lintian 清洁、装完即用 |
| T-21 | 重命名（BIOS/UEFI） | BIOS 通过；UEFI nvram 同步验证，不同步则禁用生效 |
| T-22 | 光驱弹出/插入（运行中） | 换盘生效；装完弹出 |
| T-23 | 发送按键 | Ctrl+Alt+Del 送达（Windows 验证） |
| T-24 | 保存状态/恢复/放弃保存 | 内存写盘关机、开机恢复 |
| T-25 | 强制重启、批量启停 | 行为正确 |
| T-26 | IP 展示 | NAT 租约显示；agent 增强 |
| T-27 | 声音/剪贴板/绝对指针 | 模板设备在位；guest 装 vdagent 后剪贴板/分辨率生效 |
| T-28 | discard 空间回收 | guest 删文件+fstrim 后 qcow2 占用下降 |
| T-29 | 私有 ISO 导入池 | 导入后可启动 |
| T-30 | VM 日志查看 | helper 只读展示；越权路径拒绝 |
| T-31 | 池引用删除阻止、错误中文映射、qtbase 翻译 | 符合设计 |
| T-32 | 应用升级状态文件兼容、与 virt-manager 共存、RepairSystem | schema 不匹配重建；共存无冲突；修复入口可用 |
| T-33 | **RepairSystem 真实修复效果（F4）** | 测试 VM 注入 dpkg 半配置状态 → 一键修复后 `dpkg --audit` 为空；不通过则确认 UI 已降级为手动指引文案 |
| T-34 | **/dev/kvm 节点缺失引导（F1）** | 模拟节点缺失 → 显示「虚拟化未透传/嵌套未开」指引，不出现「加组即可」误导 |
| T-35 | **卸载共存消费者检测（F2）** | 装 virt-manager 时卸载 → libvirtd 保持 enabled、组成员保留、结果页说明；无消费者时才禁用移除 |
| T-36 | **一键添加磁盘全流程（U1）** | 只填容量 → 建正确总线/格式的卷并挂载成功；运行中即时生效；空间不足当场拦截；高级项可改总线 |
| T-37 | **拖拽 ISO + 静默导入（U2）** | 拖 `~/Downloads` 下 0600 ISO → 自动导入池且挂载成功、进安装界面；最近使用/扫描条目可用；导入占用提示正确；清理入口只删池卷不删原文件 |
| T-38 | **场景化网络（U3；v4.2 拆分）** | **一期（NAT 子项）**：NAT 一键接入能上网且显示 IP；无网卡/无线不支持时桥接入口正确灰置并明示原因。**二期（桥接子项）**：选中网卡→建桥→VM 与主机同网段、局域网可访问；断网注入测试回滚成功；polkit 第 3 触点文案含断网警告 |

---

## 7. 打包与商店上架

### 7.1 依赖（仓库版本已验证）
Build-Depends：cmake(3.31)、qt6-base-dev(6.8)、qt6-tools-dev(6.8)、libdtk6core-dev/libdtk6gui-dev/libdtk6widget-dev(6.7.52)、libvirt-dev(9.10)、libosinfo-1.0-dev(1.11)、pkg-config、debhelper-compat(=13)。
Depends：${shlibs:Depends} 自动推导 + virt-viewer、packagekit、osinfo-db、polkitd。Recommends：ovmf、swtpm（环境管家亦按需装）。
**Architecture: amd64（一期，D1；arm64/loong64 二期评估）**。

### 7.2 debian 要点
control/rules(cmake)/changelog/copyright（许可证待定）/install/postinst（无特殊脚本）/postrm（仅清系统级文件，D3）。
安装路径：helper /usr/lib/kvm-assistant/setup-helper；policy /usr/share/polkit-1/actions/org.kvmassistant.setup-helper.policy；**DConfig meta /usr/share/dsg/configs/io.github.kvmassistant/io.github.kvmassistant.settings.json（A7）**；翻译 /usr/share/kvm-assistant/translations/。lintian 清洁为 M4 验收。

### 7.3 身份与 i18n
applicationName/可执行名 kvm-assistant；appId=desktop basename=io.github.kvmassistant（占位）；configId=io.github.kvmassistant.settings；源字符串英文+zh_CN/en_US .ts；loadTranslator 先于任何 tr() 取值与窗口创建且含 qtbase_zh_CN（C8，v4.2 加严）；.desktop 中英文 Name/Comment；单实例/DLogManager/DAboutDialog（版本/许可证/非官方声明/帮助链接，C9）。

### 7.4 商店材料
隐私声明：无遥测无收集；网络仅系统包管理；ISO 识别纯本地。DCI 图标亮暗双态；OS 图标避商标。亮暗截图各一套（环境/向导/配置中心/快照）。描述用痛点→方案对照；版本如实（仓库为准）。**helper 审核说明：最小操作白名单+只读日志+polkit auth_admin_keep+syslog 审计（D2）**。

---

## 8. 开发顺序与里程碑（审计 C10 重估）

| 阶段 | 内容 | 验收 | 粗估 |
|---|---|---|---|
| M0 骨架 | 开发依赖；CMake+DApplication+三页空壳+DConfig+翻译骨架+debian 雏形 | 编译运行、亮暗/单实例/关于正常 | 0.5~1 天 |
| M1 环境管家 | EnvDetector(含 /dev/kvm 两态 F1)+PackageKitService(含 RepairSystem 实测 F4)+helper/polkit(含 read-vm-log)+Orchestrator+仪表盘+卸载(含消费者检测 F2) | T-01..05、T-16、T-32..35 | 5~8 天（↑含 F4 故障注入与 F2 检测） |
| M2 虚拟机基础 | LibvirtService(线程+事件)+VmListModel+全生命周期(含保存状态/按键/批量/重命名)+向导(含 U1 磁盘容量式/U2 拖拽 ISO+静默导入)+模板设备完备+ViewerLauncher+能力表回归(含 UEFI 快照/显卡/nvram 实测定稿) | T-06..08、T-12、T-21..27、T-36..37 | 9~13 天（↑依赖嵌套环境+U1/U2） |
| M3a 配置中心（无桥接） | 计算/磁盘(扩容门控/**U1 一键添加**/光驱/迁移)/池(引用检查)/快照全流程(含三层门控 F3)/克隆/引导/显示+ISO 与存储页(U2)+错误本地化 | T-09..15、T-28..31 | 6~9 天 |
| M3b 场景化网络（NAT-only） | NAT 一键接入+IP 直显；**桥接入口灰置+原因+二期登记（v4.2）**；helper 不实现 bridge-ctl | T-38（NAT 子项） | 3~6 天（桥接增量外置二期） |
| M4 上架打磨 | i18n 全量(含 qtbase)、DCI 图标、错误态补全、lintian、商店材料、四组合矩阵、helper 预审材料(F5 + U3 桥接改网说明) | T-17..20、T-32 | 4~6 天 |

**合计 v4.2 约 28~59 人日（与《KVM助手-开发计划.md》§4.1 一致；不含审核等待与 P0 前置闭环；桥接二期增量外置另计）**。U 系列增量构成：U1 一键磁盘约 +1、U2 拖拽 ISO+静默导入+ISO 库重做约 +1.5~2.5、U3 场景化网络（NAT 小、桥接大：建桥/断网警告/回滚/NM 协作/第 3 触点/审核说明）约 +2~3。**P0 已实测宿主无线-only、无可桥接物理网卡，v4.2 依用户决策将 U3 桥接降级为一期灰置说明（设计保留为二期依据）**；桥接仍是二期最大工作量与风险增量。**商店审核等待、P0 前置条件闭环单列，不计入人日**。M1/M2 可部分并行；每阶段在测试 VM 跑对应验收，阶段门细则见《KVM助手-开发流程.md》。二期项另立计划。

---

## 9. 风险与开放问题

| # | 风险/问题 | 对策 |
|---|---|---|
| 1 | UEFI 运行态含内存快照被系统禁止（实测 E8） | 关机态快照全功能+运行态引导关机；**三层门控（F3）：L1 运行时探测自动反映 libvirt 升级后的解锁/收紧，L2 静态表仅首屏占位，L3 错误串兜底** |
| 2 | osinfo-db 无 deepin 25 条目 | curated+文件名启发式兜底（必做） |
| 3 | 自定义池目录权限异常 | M2 专项验证 DAC relabel；兜底 helper ensure-dir（扩白名单需评审） |
| 4 | apt 锁竞争 | PackageKit 排队+友好重试 |
| 5 | 组生效须注销重登（OS 约束） | 状态机+自动续装降为"注销一次" |
| 6 | virtio-win 许可 | 用户自备+指引；Windows 免驱模板 |
| 7 | appId 域名 | 开放：需求方提供或 io.github.<账号> |
| 8 | 许可证 | 开放：建议 GPL-3.0-or-later |
| 9 | UEFI 删除清 nvram | 确认页明示；--keep-nvram 二期评估 |
| 10 | Wayland virt-viewer 兼容 | 四组合矩阵；virt-viewer 11 支持 Wayland |
| 11 | 嵌套测试可行性 | 先验 nested 参数；不可行用备用机 |
| 12 | 仓库 KVM 版本滞后上游 | 如实展示+升级检测 |
| 13 | **UEFI 重命名 nvram 同步性未知** | M2 实测；不同步则一期禁 UEFI 重命名（B1） |
| 14 | **UEFI+qxl 黑屏社区案例** | 默认 virtio-vga/vga，M2 实测定稿（B17） |
| 15 | **含内存快照跨 QEMU 大版本回滚失败** | 风险提示+优先磁盘快照/克隆（B19） |
| 16 | **helper 商店审核** | 最小权限说明材料（D2） |
| 17 | **多架构设备** | 一期 amd64，二期评估（D1） |
| 18 | **libvirt 组信任边界** | 文档明示≈root 信任域（D5） |
| 19 | **/dev/kvm 节点缺失致全流程不可用（F1，本机实测存在此状态）** | 检测项 3 两态引导；P0 须先备好可用嵌套虚拟化/透传的测试环境，否则 M2 能力回归无法进行 |
| 20 | **default 池/网在目标环境可能缺失或 owner 异常（本机复核 not found / nobody:nogroup）** | 环境管家 S5 自动补齐（设计已覆盖）；P0 在非测试 VM 上确认真实状态并固化能力表，DConfig/池路径不硬编码 |
| 21 | **helper 被商店拒收（pkexec 为敏感项，F5）** | 上架前做商店预审咨询；预备 D-Bus system service 激活替代 pkexec 的 Plan B；最小权限说明材料（D2） |
| 22 | **appId 域名 / 许可证未定稿阻塞上架（F6）** | P0 门硬待办：appId 由需求方定稿或 io.github.<账号>；许可证建议 GPL-3.0-or-later；未闭环不得进入 M0 之后的商店提交阶段 |
| 23 | **桥接建桥导致宿主短暂断网甚至失联（U3，高危；二期）** | 执行前 DWarningButton 明确警告「网络会中断、勿远程执行、建议有线」；helper 迁移前保存原连接配置；失败自动/手动回滚；断网注入为二期必测项（T-38 桥接子项） |
| 24 | **桥接与 NetworkManager / systemd-networkd 环境差异（U3；二期）** | P0 固化时实测目标环境用哪种网络栈；桥接配置持久化到 NM 连接；两栈差异记入能力表；不支持则灰置 |
| 25 | **桥接需第 3 个 polkit 触点且权限更高，商店审核风险上升（U3+F5；二期，一期不触发）** | 授权对话框显著说明断网后果；审核说明材料补充桥接必要性与回滚保障；与 F5 的 D-Bus 备选方案一并准备；预审不通过则桥接降级 |
| 26 | **静默导入 ISO 致池空间堆积、用户不知情（U2）** | 导入时显示占用提示；ISO 库提供「最近使用排序 + 一键清理长期未用导入项」（二次确认，只删池卷不删原文件） |
| 27 | **拖拽 ISO/OS 自动识别失败致体验打折（U2）** | 识别失败显示「未识别，手动选」+ curated 列表兜底（E14）；拖拽失败回退到 DFileDialog 选文件，不阻塞 |

---

## 附录 A：环境事实与实证结论（2026-11-22 本机实测）

| 项 | 值 |
|---|---|
| 系统/内核 | deepin 25.3.0 社区版 Build 31338 / 6.18.56-amd64-desktop-rolling |
| 会话 | 当前 X11（Wayland 亦为目标） |
| CPU/组 | vmx 16 核；kvm_intel 加载；当前用户已在 libvirt/kvm 组 |
| libvirt/QEMU | 9.10.0（10.7.0+really9.10.0-1deepin21）/ 8.2.0；socket 激活验证成功 |
| 域/池/网 | 无域；default 池 /var/lib/libvirt/images 0711 root:root 剩余约 47 GiB；default 网络活动+自启 |
| libvirt-qemu | uid 64055 gid kvm |
| OVMF/swtpm | 2024.08：OVMF_CODE_4M.fd/VARS_4M.fd（含 secboot/ms）；swtpm 0.7.0 /usr/bin/swtpm |
| PackageKit | 1.3.1；Transaction 接口含 RepairSystem（E11）；lastore 在位（锁竞争来源） |
| polkit | pkexec + org.libvirt.unix/api.policy 在位 |
| libosinfo | 运行库 1.11；osinfo-db 2024.07 可装；CLI 缺失不影响链接库 |
| 开发依赖候选 | cmake 3.31.4 / qt6 6.8.0 / dtk6-dev 6.7.52 / libvirt-dev 9.10 / libosinfo-dev 1.11（M0 安装） |
| DTK 控件 | 20 个选型控件符号核验存在；**DTreeView 不存在**（E2） |
| 实证 E3 | 卷流往返 qcow2 字节级保持（md5 一致），内部快照随文件保留 |
| 实证 E4 | 删父快照→子快照保留提升，无合并 |
| 实证 E5 | 含快照扩容被 QEMU 拒绝；删快照后在线扩容成功且 thin 保持 |
| 实证 E6 | UEFI 定义必须含 acpi（缺失报错"UEFI 需要 ACPI"） |
| 实证 E7/E8 | UEFI 关机态磁盘快照创建/回滚/删除全通过；运行中含内存快照被禁止 |
| 实证 E9 | 运行中回滚磁盘快照→VM 关机 |
| 实证 E10 | undefine 拒绝含快照域 |
| 实证 E1 | daemon 版本=virConnectGetVersion（"使用的 API"）；QEMU 版本另取 |
| 审计残留 | 全部 audit- 测试对象已清理，list --all 与 vol-list 验证无残留 |

### 附录 A.1：v4 独立复核记录（2026-11-22，同一宿主机当前会话）

对附录 A 关键断言逐项复测，结果分两类，须区别对待：

| 类别 | 复测结论 | 处理 |
|---|---|---|
| **能力类事实（稳定，全部吻合）** | OS/内核（Deepin 25 / 6.18.56）、CPU vmx + kvm_intel、libvirt 9.10/QEMU 8.2（"使用的 API 9.10.0"）、OVMF 4M 固件与 swtpm 在位、libvirt-qemu uid 64055、libvirt/kvm 组已在 `/etc/group` 配置、PackageKit 含 RepairSystem、DTK6 无 DTreeView（DNotifySender 在 core 库存在）、DConfig meta 路径符合 `/usr/share/dsg/configs/{appId}/{configId}.json` 规范 | 直接沿用，作为设计基线 |
| **运行状态类事实（可变，与附录 A 不符）** | ① `/dev/kvm` **不存在**（但 kvm_intel 已加载）；② default 池 / default 网络 **`not found`**；③ `/var/lib/libvirt/images` owner 为 `nobody:nogroup`（非 root:root）；④ 当前会话用户组仍为 nogroup（`/etc/group` 已加组但未重登生效） | **不得视为常态**：判定附录 A 实测于嵌套测试 VM / 特定会话。所有运行状态类结论须在 **P0 门**于目标交付环境重新实测并固化能力表（F1/F6）；开发依赖 apt 包当前均未安装，M0 需先装 |

> 方法论结论：能力类实证可信，方案架构成立；但「能力表随应用发布即一劳永逸」不成立，故 v4 引入三层门控（F3）并将环境固化列为 P0 前置。

## 附录 B：参考资料

- 审计报告（本项目目录）：KVM助手-方案审计报告.md（E1–E14 完整记录）
- libvirt 发布说明：https://libvirt.org/news.html
- qcow2 含快照扩容限制：https://m.blog.csdn.net/weixin_34293246/article/details/92985921
- 快照扩容后回滚尺寸问题与 QEMU 修复：https://zhuanlan.zhihu.com/p/650350230
- DTK 开发指南（本机 skill）：应用配置/控件索引/配置规范/常见陷阱
- 需求方原始流程：kvm安装.txt（本项目目录）