# KVM助手 验收追溯矩阵

- 版本：v1.52（v1.0 全量映射；v1.1 按 P0 基线复测更新 §4；v1.2 按用户决策调整 T-38 一期范围；v1.3 记录 M0 验证结果与证据命名口径；v1.4 记录 M1-① EnvDetector 单元层子项通过；v1.5 记录 M1-② PackageKitService 单元层子项通过；v1.6 记录 M1-③ helper 单元层+越权拒绝进程级子项通过；v1.7 记录 M1-④⑤⑥ 状态机/修复计划/F2 消费者检测单元层子项通过；v1.8 按源码与测试实测修正 §0 状态统计；v1.9 记录 M2-A 纯逻辑地基子项通过；v1.10 记录 M2-B 只读 libvirt 连接/枚举与 IP 展示层子项；v1.11 记录 M2-C1~C5 生命周期写操作真实集成子项；v1.12 记录 M2-C6~C12 创建编排/导入/向导构造子项；v1.13 记录 T-08 自定义目录池与 DAC 所有权子项；v1.14 记录 D 批能力回归：T-12/T-21 实测、T-06 安装器进入、T-07 无 Win11 介质；v1.15 记录 M3a-D1/D2 配置中心壳、快照全流程与 F3 门控子项；v1.16 记录 M3a-D3 扩容门控与 discard 在位子项；v1.17 记录 M3a-D4 迁移/克隆与快照元数据重建子项；v1.18 记录 M3a-D5 计算持久化与网卡/引导/自启子项；v1.19 记录 M3a-D6 ISO 库导入/清理与日志展示侧子项；v1.20 记录 M3a-D7 错误本地化与原文折叠子项；v1.21 记录 G4a 内部子门评审为“有条件通过”；v1.22 记录 D8 关闭 3 项 P1，G4a 复评通过；v1.23 记录 M3b NAT 一键接入与 IP 直显子项；v1.24 记录 M4-A 打包/状态兼容/异常 XML/离屏矩阵/i18n 子项；v1.25 记录 G0~G5 阶段门汇总评审；v1.26 记录 V1 测试 VM 内 deb 安装/启动/卸载，T-20 端到端通过，T-04/T-05 仅到包级子项；v1.27 记录 M1-⑦a 环境管家只读九卡落地与真实无 KVM 环境降级验证；v1.28 记录 M1-⑦b 一键安装编排：worker `virConnectClose` 自锁修复，V1 内 S3→S6 端到端（S1 受 PackageKit 不可用阻塞）；v1.29 记录 M1-⑦c 一键修复：计划去重排序与串行执行，V1 内停服务/停网络/删组真实修复通过，RepairSystem 保持降级；v1.30 记录 M1-⑦d 一键卸载：预检/消费者 F2/保留与彻底删除/purge 全链路，V1 内 T-04、T-05 端到端通过，并修复 V1 暴露的 Resolve 空结果误判、i386 候选混入与池目录子目录中止问题；**v1.31 记录 M1-⑦e：卸载后 rc 状态按未安装显示红卡，PackageKit 不可用（D-Bus/CreateTransaction 失败）时安装/卸载走 apt 兜底，S5 default 网络冲突提示与备用网段 10.0.122.0/24 创建，V1 端到端复验通过**；**v1.32 记录 M1-⑧ 应用外壳与设置：标题栏设置入口与菜单（设置/帮助，主题/关于/退出由 DTK 提供）、六项设置对话框与 DConfig 持久化、强制断电确认/ISO 起始目录/扫描目录/默认池/自动续装接线、未完成安装「继续安装」横幅；V1 内保存与跨重启持久化、S5 横幅显示与点击后隐藏、关于页版本 0.5.0 通过，设置项“行为”受 V1 无嵌套虚拟化/目录为空限制，未做端到端**；**v1.33 记录 M2-⑧ 打开显示入口与自动打开：`vmstate::canOpenDisplay` 单测、列表「打开显示」菜单项与双击 D1 分流、详情页显示标签按钮、启动后按 `autoOpenViewer` 自动打开（`--wait`）、创建向导默认值读配置；离屏 ui-matrix 新增显示标签断言与截图通过，真实 virt-viewer 拉起/双击运行态/自动打开因 V1 无 KVM 域、宿主离屏无 WM 无法注入输入而标注受限，不计端到端**；**v1.34 记录 M3a-⑨ 拖拽挂载 ISO：磁盘页拖放开关与表格不拦截断言、`wizardlogic::dropIsoError` 七类入口校验单测、私有 ISO 导入后经新增 `isoImported` 回传卷路径再挂载、ISO 库页拖拽导入；真实拖拽手势与导入挂载因 V1 无域、Qt 合成 Drop 被 notify 拦截而未端到端**；**v1.35 记录 M3a-⑩ 备份导出：新增 `exportlogic` 纯逻辑（磁盘枚举/命名重名/空间预检/清理决策，20 条断言）、`exportDomainDisks` 关机态逐盘流下载并写 `domain.xml`+`README.txt`、worker/service/详情页入口与关机门控；全量 ctest 38/38；真实域导出与取消因 V1 无 KVM 域未端到端**；**v1.36 记录 M3a-⑪ 导入恢复：新增 `importlogic` 纯逻辑（备份目录校验与磁盘映射/默认名/卷名/空间/qcow2 头，29 条断言）、`importDomainBackup` 逐盘复制到目标池并重写 UUID/MAC/nvram/路径后 define、列表页「导入…」入口与进度取消；全量 ctest 39/39；真实备份恢复因 V1 无 KVM 域未端到端**；**v1.37 记录 M3a-⑫ 链接克隆（二期项经用户决策纳入）：新增 `clonelogic` 纯逻辑（格式校验/叠加卷 XML/依赖提示，15 条断言）、`cloneDomainLinked` 逐盘创建 qcow2 backingStore 卷并重写 UUID/MAC/nvram/路径后 define、详情页克隆对话框勾选项；全量 ctest 40/40；真实叠加盘克隆与源盘依赖因 V1 无 KVM 域未端到端**；**v1.38 记录 M1-⑨ 版本检测与升级：新增 `versioninfo` 纯逻辑（dpkg 版本解析/候选过滤/大小/四类文案/仓库判定/apt 只读模拟，45 条断言）、`PackageKitService` 白名单过滤与 `Details` 大小信号、`UpdatePackages` 入口强制白名单、helper `apt-upgrade`（`--only-upgrade`，108 条 helper 断言中新增 40）、环境管家版本行与「检查升级」/结果对话框/升级进度；宿主真实只读检查 6 包版本与仓库可用、0 候选通过；全量 ctest 41/41、断言 1293；真实升级因需 V1 快照/回滚前置未执行**；**v1.39 记录 M1-⑩ RepairSystem 实测：V1 内用 `postinst` 首次失败制造稳定 `iF`，`pkcon repair`（同 D-Bus `Transaction.RepairSystem`）两次复跑均转为 `ii`、`dpkg --audit` 清空；产品接入后 `RepairPackages` 实际调用 RepairSystem 并按重新检测实况复核，环境管家新增「修复包系统状态」入口；全量 ctest 41/41、断言 1294；应用内按钮未在 V1 点击，T-33 仍按子项证据计**；**v1.40 记录 M1-⑪ 真实版本升级：V1 内先将 qemu-utils 降级到 deepin15，再经 `pkcon update`（同 D-Bus `Transaction.UpdatePackages`）升级到 deepin26；apt history 记录 `packagekit role='update-packages'`，`qemu-img 8.2.0` 功能正常、`dpkg --audit` 为空，其余白名单包未变；仅单包、未走应用 UI；无代码变更，ctest 仍 41/41、断言 1294**；**v1.41 记录 M1-⑫ 应用内真实升级：修复 PackageKit 事务未声明 `interactive=true` 与 `PkExitEnum` 常量错位（success=1/failed=2/cancelled=3/need-reboot=6）两处缺陷；V1 从环境管家 UI 完成「检查升级→升级组件→polkit 授权→升级完成」，`qemu-utils` deepin15→deepin26，apt history 记录 `packagekit role='update-packages'`，界面显示「KVM 组件升级完成」；全量 ctest 41/41、断言 1295**；**v1.42 记录 M1-⑬ 升级异常分支：V1 环境管家 UI 内补齐失败路径——临时包 postinst 真实占住 dpkg 前后端锁后点击升级，界面提示「系统正在安装更新，稍后重试」（T-16）且锁持有进程存活、包版本未变；polkit 授权框取消后走中性「升级已取消。」，不弹错误框、不回退 apt 二次授权；新增 `PackageKitService::isAuthorizationDenied`（5 条断言）；全量 ctest 41/41、断言 1300**；**v1.43 记录 T-01 端到端通过（V1 内真实一键安装后九卡全绿）、M1-⑭ apt 忙判定误报修复与镜像探测/一键换源、M1-⑮ aria2c sidecar 的 ISO URL 下载（断点续传/多连接/SHA-256 校验/进度取消）；全量 ctest 43/43、断言 1388**；**v1.44 记录 M1-⑯ 预取加速：安装/升级前经 setup-helper `apt-prefetch`（`apt-get --print-uris` 取真实 URI → aria2c 写入 `/var/cache/apt/archives`）预取 .deb，随后仍走原 PackageKit 事务与其哈希校验；新增第 7 个设置键 `downloadAccelerate`（默认关，开启才多一次授权）；全量 ctest 44/44、断言 1431**；**v1.45 记录 M1-⑭⑮⑯ V1 端到端通过：镜像探测 3/4 可用并经 polkit 切到中科大；ISO URL 下载修掉 aria2 1.37 的 `addUri` 参数形态缺陷（`uris` 必须为字符串数组，新增 `downloadlogic::addUriParams` 与 5 条断言，断言 1431→1436），复验进度/取消清理/完成入库；预取开关开态见「正在预取安装包…」与 `op=apt-prefetch packages=22` 日志、缓存 deb 当次写入，关态无预取状态与日志且仅一次授权；证据 `evidence/M1/M1-⑭⑮⑯_V1端到端验证记录.md`、`evidence/M1/ui/M1_1[456]_*.png`**；**v1.46 记录 T-35/T-33 V1 端到端通过：装 virt-viewer 后卸载预检保留组件/服务/组且删除项禁用；`dpkg --unpack` 制造 `iU` 后应用内「修复包系统状态」经 polkit 修复为 `ii`、audit 清空、九卡全绿（证据 `evidence/M1/T-33_T-35_V1验证记录.md`、`ui/T-33_*.png`、`ui/T-35_consumer_precheck.png`）；M1 端到端 6/10，总 7/39**；**v1.47 记录 T-02 V1 端到端通过：重新登录门处关闭应用并重启整机，重新登录后自动续跑 S5→S6、九卡全绿，apt history 仅 12:51:13 一次 `install-packages`；M1 端到端 7/10，总 8/39**；**v1.48 记录 V3 创建链路在 V1 跑通并修复两处真实缺陷：ISO 导入到 100% 时 domainCreated 重入导致进度框空指针崩溃（QPointer 二次校验 + 创建结束断开 importProgress）、列表「暂无虚拟机」占位页不随模型刷新（modelReset/rowsInserted/rowsRemoved 同步 updateEmptyState）；证据 `evidence/M2/V3_创建与列表缺陷修复_V1验证记录.md`、`evidence/M2/ui/V3_*.png`**；**v1.49 记录 E1/T-06 在 V1 端到端通过：真实 deepin 25.3 ISO 经 Linux 模板创建 BIOS+virtio 域，ISO 导入 default 池，自动开机与 virt-viewer 自动打开进入安装器，运行态双击可重新打开显示；中文/空格 ISO 路径补充复验通过，测试域与卷已清理；证据 `evidence/M2/E1_T-06_V1验证记录.md`、`evidence/M2/ui/E1_*.png`**；**v1.50 记录 M2 收口：T-08/T-22/T-23/T-24/T-25/T-26/T-36/T-37 在 V1 端到端通过，T-27 部分通过（设备与 guest vdagent 在位，桌面级剪贴板/指针受限）；M1 的 T-32a（virt-manager 5.0 真实共存、双向暂停/恢复）与 T-34（V1 内改名 /dev/kvm 故障注入，UI「需处理 + 非加组」文案）端到端通过；期间修复刷新清空选中、向导新建目录空间误判、ISO 清理条目缺 mtime 三处缺陷（0.5.0-30~32）；证据 `evidence/M2/T-*_V1验证记录.md`、`evidence/M1/T-32a_V1验证记录.md`、`evidence/M1/T-34_V1验证记录.md`；测试域/池/卷/ISO 已清理，ctest 44/44**；**v1.51 补记 G3 前收尾：T-24「放弃保存」在真实 managed save 上验证（`managed save 是→否`，域定义保留）；T-21 增加列表页 UEFI 重命名预置灰（真实 UEFI 域实机对比 BIOS 域，0.5.0-33）；M2 端到端 10/13（T-07 缺 Win11 ISO、T-12 仅能力层、T-27 受限）；G3 已于 2026-12-05 签字（受限项见 `evidence/阶段门汇总评审_G3_2026-12-05.md`）**；**v1.52 记录 M3a-A 六项 V1 端到端通过：T-09 在线 4→6 GiB 后 guest growpart/resize2fs、T-28 fstrim 后宿主占用回落约 839 MB、T-14 修复「保存并重启」不重载冷配置（0.5.0-34）后 2 vCPU/2 GiB 在 guest 可见、T-15 网卡增删+自启+实际引导、T-11 GUI 快照分支/回滚/删除、T-10 关机态迁移保留快照并删旧卷；同时修复详情页状态滞后导致创建快照误带内存标志；M3a 端到端 6/10、总 27/39；证据 `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`、`evidence/M3a/ui/T*.png`**；**v1.53 记录 M3a-B 四项 V1 端到端通过：T-13 UEFI 域克隆（独立 nvram 文件、UUID/MAC 不同、快照保留、克隆可引导）、T-29 openEuler ISO 经 ISO 库导入 default 池并经产品「更换 ISO」挂到测试域进入 GRUB 引导界面、T-30 真实 pkexec/polkit 授权后读取 VM 日志、T-31 缺盘启动真实错误中文映射（原文保留于状态栏 tooltip）；期间修复 UEFI 详情解析（固件误显示 BIOS、引导顺序为空）、ISO 导入 100% 崩溃、启动失败仍拉起 virt-viewer 三处缺陷（0.5.0-35）；M3a 端到端 10/10、总 31/39；证据 `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md`、`evidence/M3a/ui/T13_*`、`evidence/M3a/ui/T29_*`、`evidence/M3a/ui/T30_*`、`evidence/M3a/ui/T31_*`**）
- 日期：2026-12-05
- 来源：《KVM助手-详细开发指导方案.md》v4.3 §6（T-01~T-38）、《KVM助手-开发流程.md》v1.1 §3.1（v4.3 仅 D-Bus 签名纠偏，验收项口径未变）
- 用途：把每条验收项绑定到阶段门、任务、验证层次与证据路径；任务归档时必须填入实际证据路径

---

## 0. 结论先行

**38 条验收项已全量映射到 P0~M4，无孤儿项。** 其中 T-32 按职责拆为 T-32a / T-32b 两个子项（分别归 M1 与 M4），T-36 / T-37 在 M2 主验、M3a 复验配置中心侧，T-38 单列 M3b 作为桥接风险闸门。

**当前状态（2026-12-05 实测核对）**：**31 项端到端「通过」**：M1 的 T-01、T-02、T-03、T-04、T-05、T-16、T-32a、T-33、T-34、T-35；M2 的 T-06、T-08、T-21、T-22、T-23、T-24、T-25、T-26、T-36、T-37；M3a 的 T-09、T-10、T-11、T-13、T-14、T-15、T-28、T-29、T-30、T-31；M4 的 T-20。**T-27 为部分通过/受限**（模板设备与 guest vdagent 在位，客机无桌面会话，剪贴板/绝对指针桌面级联动未验，不计端到端）；**T-12（UEFI 快照）仅能力层**；**T-07 缺 Win11 ISO 阻塞**。其余 8 项有单元/进程/构建级或包级子项证据，仍不得记为端到端通过。M1-⑦d/⑦e 的卸载与 apt 兜底、T-33 的 RepairSystem 应用内修复等既有结论保持不变。

| 门 | 未开始 | 有子项证据 | 端到端通过 | 合计 |
|---|---|---|---|---|
| M1 | 0 | 0 | 10（T-01、T-02、T-03、T-04、T-05、T-16、T-32a、T-33、T-34、T-35） | 10 |
| M2 | 0 | 3（T-07、T-12、T-27） | 10（T-06、T-08、T-21、T-22、T-23、T-24、T-25、T-26、T-36、T-37） | 13 |
| M3a | 0 | 0 | 10（T-09、T-10、T-11、T-13、T-14、T-15、T-28、T-29、T-30、T-31） | 10 |
| M3b | 0 | 1（T-38） | 0 | 1 |
| M4 | 0 | 4（T-17、T-18、T-19、T-32b） | 1（T-20） | 5 |
| 合计 | 0 | 8 | 31 | 39 |

> 统计口径：`未开始` = 该行无任何已归档证据；`有子项证据` = 仅子项（单元/进程/构建级）通过，原项端到端仍未开始，不得记为「通过」。当前 ctest 44/44、断言 1438。

> 方案条目覆盖（非 T 编号）：M1-⑧ 已覆盖 §2.5 设置六键与 §3.1 标题栏入口，证据 `evidence/M1/M1-⑧_验证记录.md`、`evidence/M1/ui/M1_8_*.png`；M1-⑨ 已覆盖 §2.1.4 版本检测与受控升级，证据 `evidence/M1/M1-⑨_验证记录.md`、`evidence/M1/ui/M1_9_env_scale1*.png`；M1-⑪ 已在 V1 内完成 `qemu-utils` deepin15→deepin26 的真实 PackageKit 升级，证据 `evidence/M1/M1-⑪_验证记录.md`；M1-⑫ 已在 V1 内经应用 UI 完成同一升级并修复 interactive/PkExitEnum 缺陷，证据 `evidence/M1/M1-⑫_验证记录.md`、`evidence/M1/ui/M1_12_*.png`；M1-⑭（镜像探测/一键换源 + apt 忙判定误报修复）、M1-⑮（aria2c sidecar 的 ISO URL 下载）与 M1-⑯（安装/升级 aria2 预取，默认关闭）属方案功能条目，**已在 V1 端到端验证通过**（证据 `evidence/M1/M1-⑭⑮⑯_V1端到端验证记录.md`、`evidence/M1/ui/M1_1[456]_*.png`；单元层 mirrorlogic 20、downloadlogic 70、prefetchlogic 39 断言）。**注意：M1-⑯ 新增第 7 个 DConfig 键 `downloadAccelerate`，与 M1-⑧「设置六键」口径不同，收尾计划已同步该偏差**；均不改变 T-01~T-38 的统计口径。

> G4a 内部子门（2026-11-24）：初评有条件通过；**D8 已关闭 3 项 P1**（显示标签可编辑、详情页磁盘增删与光驱换盘、L1 探测入口），复评**通过**，可进入 M3b。guest 级端到端仍留 M4，详见 `evidence/M3a/G4a_门评审记录.md`、`evidence/M3a/M3a-D8_验证记录.md`。

> 阶段门汇总（2026-11-24）：G0、G1 通过（G1 待用户签字）；G2~G5 **工程子项完成、端到端未闭环**，当前不具备发布条件。详见 `evidence/阶段门汇总评审_2026-11-24.md`。

---

## 1. 证据目录约定

```
evidence/
  P0/    环境基线截图、策略输出、决策记录
  M0/    编译日志、运行截图、lint 输出
  M1/    T-xx_*.log / *.png / *.json
  M2/
  M3a/
  M3b/
  M4/
```

- 每条证据文件名以 `T-xx_` 开头，便于审计时定位。
- 单元层证据＝断言测试输出；集成层＝真实 API 调用日志；能力层＝能力矩阵回归表；系统层＝截图/录屏；故障层＝故障注入记录。
- 每条失败都要有断言或截图证据，禁止文字描述代替。

---

## 2. 全量映射表

状态列：`未开始` / `进行中` / `通过` / `失败` / `受限通过`。

| ID | 验收项 | 门 | 关联任务 | 层次 | 证据路径（待填） | 状态 |
|---|---|---|---|---|---|---|
| T-01 | 干净环境一键安装，≤2 次授权，九卡全绿 | M1 | M1-①_envdetector、M1-④_orchestrator | 集成 | `evidence/M1/T-01_*`；单元层子项 `evidence/M1/M1-①_envdetector_unit.log`；九卡 UI `evidence/M1/M1-⑦a_验证记录.md`；**编排子项 `evidence/M1/M1-⑦b_验证记录.md`**；**apt 兜底子项 `evidence/M1/M1-⑦e_验证记录.md` §2.1** | 单元层通过（36 check/0 fail，含 F1 两态真实对照）；九卡仪表盘子项通过（宿主全绿；V1 无 KVM 环境如实 1 黄 8 红且 F1 不误判为加组）；**编排子项 V1 通过：helper 加组（`groupsAdded=true`，`id` 见 libvirt/kvm）→ 重登门 → S5 默认网络/池由应用补齐 → S6；关键阻塞 worker `virConnectClose` 自锁已修复**；**PackageKit 不可用时 apt 兜底子项 V1 通过（遮罩 packagekit 后 S1 经 helper apt 完成，重登后续跑 S5→S6）**；**端到端通过（2026-11-28 V1）：嵌套 KVM 暴露后从干净环境（3 绿 6 红）一键安装 → PackageKit 装 5 包 → 加组 → 重登 → 自动续装 → 配置 default 网络/存储池 → 九卡全绿；证据 `evidence/M4/v1/T-01_01`~`T-01_08`；偏差：当日 apt 边缘节点 404，切换 USTC 镜像规避（M1-⑭）；整链 3 次授权（超「≤2 次」口径，记为缺陷）** |
| T-02 | 中途重启 / 注销断点续装幂等 | M1 | M1-④_orchestrator | 集成 | `evidence/M1/T-02_V1验证记录.md`；`evidence/M1/ui/T-02_*.png`；子项已验 `evidence/M1/M1-④⑤⑥_orchestrator_unit.log`、`evidence/M4/watchdog-and-statefile.log`、`evidence/M1/M1-⑦b_验证记录.md` | 状态机转移+状态文件 schema 兼容/原子读写子项通过（orchestrator 69 check，含 QSaveFile 磁盘往返与截断丢弃）；V1 内状态回退 S5 后多次续跑幂等；**V1 端到端通过（2026-11-28）：安装停在重新登录门时关闭应用并重启整机，重新登录后启动应用即自动续跑（跳过已完成阶段 S1~S4）→ S5 配置 default 网络/存储池 → S6，九卡全绿；apt history 仅 12:51:13 一次 `packagekit role='install-packages'`，未重复装包**；限制：中断点为重新登录门，未覆盖后台事务执行中的强制重启 |
| T-03 | 一键修复（停服务/停网络/删组） | M1 | M1-⑤_repair | 集成 | `evidence/M1/T-03_*`；**端到端 `evidence/M1/M1-⑦c_验证记录.md`**；子项 `evidence/M1/M1-④⑤⑥_orchestrator_unit.log`、`evidence/M4/watchdog-and-statefile.log` | **V1 端到端通过**：注入停 libvirtd(+socket)/销毁 default 网络/移除 libvirt+kvm 组后，一键修复恢复（服务 active、socket 重建、net/pool 活动+自启、组写入 `/etc/group`），需手动项如实列出；单元层 17 check（计划去重/依赖排序/手动项置后）通过；V1 网段冲突下如实报错不挂起 |
| T-04 | 卸载-保留磁盘 | M1 | M1-⑥_uninstall | 集成 | `evidence/M1/M1-⑦d_验证记录.md` §2；`evidence/M1/ui/M1_d_round1_success.png`、`M1_d_precheck_keep.png`；**⑦e 复验 `evidence/M1/M1-⑦e_验证记录.md` §1/§2.2、`ui/M1_e_08_apt_uninstall_note.png`** | **端到端通过（V1 2026-11-26）**：应用内一键卸载（默认保留磁盘）→ 停用 libvirtd、移除 libvirt/kvm 组、卸载 6 个组件包（`dpkg` 0 个 `ii`）、状态回 S0；default 池内卷、池目录、`/etc/libvirt` 与 `~/m1-keep.txt` 全部保留；**⑦e 以 apt 兜底再次复验：卸载后 rc 状态显示「缺少 KVM 组件包」红卡而非半配置，磁盘仍保留** |
| T-05 | 卸载-彻底删除，池目录与无关文件不受影响 | M1 | M1-⑥_uninstall | 故障 | `evidence/M1/M1-⑦d_验证记录.md` §3；`evidence/M1/ui/M1_d_confirm_purge.png`、`M1_d_round2_success.png`、`M1_d_verify_after.png` | **端到端通过（V1 2026-11-26）**：勾选「彻底删除 + 清除 /etc/libvirt」并二次确认 → 删除 default 池内 2 个文件卷、池定义移除、`/etc/libvirt` 不存在；池目录仍在，`m1sub/keep.txt`、池外 `~/m1-keep.txt` 与状态 S0 均符合预期（目录型条目跳过、不递归删池目录） |
| T-06 | 向导创建 deepin 25（BIOS+virtio），含中文/空格 ISO 路径 | M2 | M2-①_libvirt、M2-④_wizard | 系统 | `evidence/M2/T-06_*`；子项已验 `evidence/M2/M2-A_pure-logic.log`、`evidence/M2/M2-C_wizard-import.log`、`evidence/M2/M2-D_capability-regression.log`；**E1 端到端 `evidence/M2/E1_T-06_V1验证记录.md`、`evidence/M2/ui/E1_*.png`、`evidence/M2/E1_path_xml_verification.txt`**；V3 创建链路 `evidence/M2/V3_创建与列表缺陷修复_V1验证记录.md`、`evidence/M2/ui/V3_*.png` | **端到端通过（V1 2026-11-29）**：真实 deepin 25.3 ISO 经 Linux 模板创建 BIOS + virtio 域，ISO 导入 default 池 → 定义域 → 自动开机；virt-viewer 自动打开并进入 deepin 图形安装器，运行态双击可重新打开显示；XML 确认 BIOS、virtio 磁盘与 virtio 网卡。补充域 `m2-test-e1-path` 使用 `/home/m4tes/Download/中文 空格/deepin.iso` 复验通过。测试域、池卷与源 ISO 已清理。异常：文件选择器直接粘贴含空格路径会截断（改用路径补全后通过）；应用日志出现非致命「无法写入数据：断开的管道」，功能未受影响 |
| T-07 | 向导创建 Win11（UEFI+TPM+SATA/e1000e），显卡定稿 | M2 | M2-④_wizard、M2-⑦_capability | 系统 | `evidence/M2/T-07_*`；子项已验 `evidence/M2/M2-A_pure-logic.log`、`evidence/M2/M2-C_wizard-import.log` | 无 Win11 ISO（仅 Win7/XP 与 tiny11builder 工具 zip），端到端阻塞；UEFI/TPM/第二光驱仅 XML 生成子项 |
| T-08 | 自定义存储位置（home 新目录），DAC relabel | M2 | M2-④_wizard | 集成 | `evidence/M2/T-08_V1验证记录.md`、`evidence/M2/ui/T08_*.png`；子项已验 `evidence/M2/M2-C_custom-storage.log` | **V1 端到端通过（2026-12-05）**：向导「新建存储位置」指向 `/var/tmp/m2-test-t08` → 建池 `m2-test-t08pool` → 建卷（owner `libvirt-qemu` 0600）→ 域自动开机运行，qemu 可访问；home 0750 被向导以「qemu 无法穿越（缺少 other-execute）」拒绝并按设计引导到 /tmp 类目录；同时修复新目录尚未创建时被误判「空间不足」的缺陷（0.5.0-31） |
| T-09 | 磁盘扩容在线成功 + 含快照禁用门控 | M3a | M3a-②_disk | 能力 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D3_ctest.log`、`evidence/M3a/M3a-D3_验证记录.md` | 真实 libvirt 集成子项通过（关机态 1→2/3 GiB、在线 3→4 GiB、缩小与持平拒绝、含快照拒绝；`resize` 21 check；UI 预禁用+原因）；**端到端通过（2026-12-05 V1）：在线 4→6 GiB 后 guest `growpart`+`resize2fs`，vda1 5G、根文件系统 4.8G；证据 `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md` §1、`ui/T09_*.png`** |
| T-10 | 磁盘迁移，快照随迁保留，旧卷可选删 | M3a | M3a-②_disk | 集成 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D4_ctest.log`、`evidence/M3a/M3a-D4_验证记录.md` | 真实 libvirt 集成子项通过（A→B 迁移、XML 路径更新、name/UUID/MAC 不变、内部快照保留、旧卷删除；`clone-migrate` 39 check）；**端到端通过（2026-12-05 V1）：关机态 default→m3-test-pool 并勾选删旧卷，XML 路径更新、旧卷消失，`pre-mig` 快照仍为当前，guest 正常引导且标记未变；证据同批记录 §6、`ui/T10_*.png`** |
| T-11 | BIOS 快照创建→回滚→删除，分支正确 | M3a | M3a-④_snapshot | 能力 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D1D2_ctest.log`、`evidence/M3a/M3a-D1D2_验证记录.md` | 真实 libvirt 集成子项通过（`m3-test-snap` 关机态：创建 s1/s2、父子链与描述/当前标记、回滚 s1、删除 s2/s1 全成功；`snapshotwrite` 30 check）；**端到端通过（2026-12-05 V1）：GUI 创建 s1 → 分支 s2 → 回滚 s1 后 guest 标记恢复 before-snap → 删除 s2/s1 清空；期间修复详情页状态滞后导致建快照误带内存标志；证据同批记录 §5、`ui/T11_*.png`** |
| T-12 | UEFI 快照能力回归：关机态全通过，运行态禁用+引导 | M2 | M2-⑦_capability | 能力 | `evidence/M2/T-12_*`；子项已验 `evidence/M2/M2-A_pure-logic.log`、`evidence/M2/M2-D_capability-regression.log`、`evidence/M3a/M3a-D1D2_验证记录.md` | 能力层通过（UEFI 关机态快照创建/回滚/删除全成功；运行态被 libvirt 以 pflash 拒绝，错误串与 CapabilityTable 一致）；M3a UI 门控冒烟通过（运行态禁用+“先关机”横幅，关机态放开；`vmdetailpage` 12 check） |
| T-13 | 克隆独立运行，UUID/MAC 不冲突，快照保留 | M3a | M3a-⑤_clone | 集成 | `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md` §1、`evidence/M3a/ui/T13_*`；子项 `evidence/M3a/M3a-D4_ctest.log`、`evidence/M3a/M3a-D4_验证记录.md` | **端到端通过（2026-12-05，V1）**：OVMF（CODE_4M+VARS 模板）q35 Ubuntu 24.04 基域关机快照 s1 → 产品「克隆…」生成 `m3-test-uefi-clone`；UUID `18b54ab8…`→`6b44b136…`、MAC `52:54:00:1e:ca:d8`→`52:54:00:b2:c9:94`、磁盘路径独立、nvram 为独立文件（`m3-test-uefi_VARS.fd` 与 `m3-test-uefi-clone_VARS.fd`）、快照 s1 重建为当前、克隆启动到登录提示；期间修复 UEFI 详情解析缺陷（固件误显示 BIOS、引导顺序为空） |
| T-14 | CPU/内存修改持久化，聚合重启生效 | M3a | M3a-①_compute | 集成 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D5_ctest.log`、`evidence/M3a/M3a-D5_验证记录.md` | 真实 libvirt 集成子项通过（关机态 1→2 vCPU/512→1024 MiB 持久化；运行中冷配置 3/1536 生效；`compute-network` 30 check；UI 事务与“保存并重启”）；**端到端通过（2026-12-05 V1）：修复「保存并重启」仅做 guest 内 reboot、不重载冷配置的缺陷（0.5.0-34 改为 ACPI 关机后再开机），复测域 2 vCPU/2 GiB、guest `nproc=2`、1967 MiB、uptime 0；证据同批记录 §3、`ui/T14_*.png`** |
| T-15 | 网卡增删/引导/自启生效，XML 正确 | M3a | M3a-⑥_network_basic | 集成 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D5_ctest.log`、`evidence/M3a/M3a-D5_验证记录.md` | 真实 libvirt 集成子项通过（关机态添加 e1000e/移除；运行中 virtio 热插拔；引导顺序 network,hd 持久化；自启开关持久化）；**端到端通过（2026-12-05 V1）：运行中加 virtio 网卡 guest 见 `enp5s0`、移除后消失；自启置「是」；完整重启后从 vda 正常引导；证据同批记录 §4、`ui/T15_*.png`**，桥接归 M3b |
| T-16 | apt 忙模拟，友好提示不抢锁 | M1 | M1-②_packagekit | 故障 | `evidence/M1/T-16_*`；单元层子项已验 `evidence/M1/M1-②_packagekitservice_unit.log`；端到端 `evidence/M1/M1-⑬_验证记录.md`、`M1-⑬_异常分支.log`、`ui/M1_13_lock_*.png` | 端到端通过（M1-⑬：V1 内真实持锁，提示「系统正在安装更新，稍后重试」，锁持有进程存活、版本未变） |
| T-17 | 亮×暗 × X11×Wayland 四组合无样式破损 | M4 | M4-①_i18n、M4-④_matrix | 系统 | `evidence/M4/T-17_*`；子项已验 `evidence/M4/M4-A_ctest.log`、`evidence/M4/ui/`、`evidence/M4/M4-A_验证记录.md` | 离屏亮/暗调用与 1x 截图冒烟通过（不重绘主题）；X11/Wayland 四组合真机视觉未验，Wayland 无合成器 |
| T-18 | 高分屏/字体缩放不溢出不截断 | M4 | M4-④_matrix | 系统 | `evidence/M4/T-18_*`；子项已验 `evidence/M4/M4-A_ctest.log`、`evidence/M4/ui/` | 1.75x 缩放构造通过（1680×1120 / 1575×1085，DPR=1.75，截图留存）；真实高分屏溢出/截断人眼验收未做 |
| T-19 | 单实例/异常 XML/断线重连 | M4（M0 基础） | M0-②_single、M4-③_errorstate | 故障 | `evidence/M4/T-19_*`；单实例子项 `evidence/M0/M0_single-instance.log`；只读连接子项 `evidence/M2/M2-B_readonly-libvirt.log`；异常 XML `evidence/M4/M4-A_ctest.log` | 单实例+只读枚举子项通过；非法 XML 重写拒绝子项通过（6 check）；真实 libvirtd 断线重连未注入（宿主禁止重启服务） |
| T-20 | deb 干净安装，lintian 清洁，装完即用 | M4 | M4-⑤_package | 系统 | `evidence/M4/v1/V1_验证记录.md`；子项已验 `evidence/M4/deb/` | **端到端通过（2026-11-24，测试 VM）**：deepin 25.3 干净系统 apt 安装 0.4.0-1（依赖 libvirt0/libosinfo 由官方源补齐）→ 启动即用、中文完整、关于 0.4.0、单实例成立 → `apt purge` 后二进制/desktop/polkit/DConfig/helper 全无残留；lintian 0E/0I/1W（仅 man page） |
| T-21 | 重命名 BIOS/UEFI，nvram 同步性验证 | M2 | M2-③_lifecycle | 能力 | `evidence/M2/ui/T21_uefi_rename_disabled.png`、`evidence/M2/ui/T21_bios_rename_enabled.png`；子项已验 `evidence/M2/M2-C_lifecycle-write.log`、`evidence/M2/M2-D_capability-regression.log` | **端到端通过（2026-12-05，策略层）**：真实 UEFI 域（pflash+OVMF NVRAM）在列表页「更多」中「重命名」已预先置灰并提示原因（0.5.0-33），同屏 BIOS 域「重命名」保持可用；UEFI 实际改名不同步 NVRAM 的旧结论与禁用策略一致，不再执行破坏性改名 |
| T-22 | 光驱弹出/插入运行中换盘 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/E2_T-22_23_25_V1验证记录.md`、`evidence/M2/ui/E2_T22_*.png`；子项已验 `evidence/M2/M2-C_lifecycle-write.log` | **V1 端到端通过（2026-12-05）**：运行中经「更多 → 更换 ISO」选 `/var/tmp/m2-test-data.iso`，产品提示更换成功，域 XML `source` 已更新；guest `blkid /dev/sr0` 显示 `LABEL=M2TESTDATA`，挂载后读取 marker.txt 内容一致 |
| T-23 | 发送按键 Ctrl+Alt+Del 送达 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/E2_T-22_23_25_V1验证记录.md`、`evidence/M2/ui/E2_T*.png`；子项已验 `evidence/M2/M2-C_lifecycle-write.log` | **V1 端到端通过（2026-12-05）**：运行中经「更多 → 发送 Ctrl+Alt+Del」发送后，guest `boot_id` 由 `0acd3e0b…` 变为 `946a09e9…`、uptime 重置，证明按键送达并触发重启 |
| T-24 | 保存状态/恢复/放弃保存 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/T-24_UEFI保存恢复_V1验证记录.md`、`evidence/M2/ui/T24_*.png`；子项已验 `evidence/M2/M2-C_lifecycle-write.log` | **V1 端到端通过（2026-12-05，UEFI + discard）**：产品保存状态 → 域关闭 → 恢复 → 域运行；guest `boot_id`、uptime 与 `efibootmgr BootCurrent/BootOrder` 完全不变；补充「放弃保存」：真实 managed save 上 `管理的保存 是→否`、域定义保留；**TPM 因 V1 libvirt 不支持 2.0 未覆盖** |
| T-25 | 强制重启、批量启停 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/E2_T-22_23_25_V1验证记录.md`、`evidence/M2/ui/E2_T25_*.png`；子项已验 `evidence/M2/M2-C_lifecycle-write.log` | **V1 端到端通过（2026-12-05）**：批量启动「已启动 2 台」、批量关机「已发送关机 2 台」；强制断电二次确认后域关闭；重启后 guest `boot_id` `42d5dec7…`→`0acd3e0b…` |
| T-26 | IP 展示（NAT 租约 + agent 增强） | M2 | M2-②_vmlist | 集成 | `evidence/M2/T-26_V1验证记录.md`、`evidence/M2/ui/T26_ip_list.png`；子项已验 `evidence/M2/M2-B_readonly-libvirt.log` | **V1 端到端通过（2026-12-05）**：列表显示 m2-test-e2-bios `10.0.122.229`、m2-test-uefi `10.0.122.128`，与 `virsh net-dhcp-leases default` 的真实租约（MAC `52:54:00:f9:d5:db` 等）逐条一致；读取走 NAT 租约，不阻塞刷新 |
| T-27 | 声音/剪贴板/绝对指针模板设备在位 + guest vdagent | M2 | M2-⑤_xmltemplate | 集成 | `evidence/M2/T-27_V1验证记录.md`、`evidence/M2/T-27_device_xml.txt`；子项已验 `evidence/M2/M2-A_pure-logic.log` | **部分通过/受限（V1 2026-12-05）**：ich9+SPICE 音频、usb-tablet、qxl、spicevmc(vdagent) 通道、qemu-ga 通道在域 XML 与 qemu 进程参数中全部在位；guest 内 `spice-vdagent` 0.22.1 安装、`spice-vdagentd` 可启动、`/dev/virtio-ports/com.redhat.spice.0` 存在；因客机为服务器版无图形会话，剪贴板双向与绝对指针桌面级联动未验，**不计端到端** |
| T-28 | discard 空间回收，fstrim 后 qcow2 占用下降 | M3a | M3a-②_disk | 集成 | `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`；子项已验 `evidence/M3a/M3a-D3_ctest.log`、`evidence/M3a/M3a-D3_验证记录.md` | discard=unmap 在位子项通过（读取解析、集成域 XML、UI 展示与指引）；**端到端通过（2026-12-05 V1）：guest 写 800 MiB 后 qcow2 分配块 1318944→2957600，删除+fstrim 后回落 1319584（×512B）；证据同批记录 §2、`ui/T28_discard_enabled_disk_tab.png`** |
| T-29 | 私有 ISO 导入池后可启动 | M3a（M2 主验） | M2-④_wizard、M3a-⑦_isolibrary | 集成 | `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md` §2、`evidence/M3a/ui/T29_*`；子项 `evidence/M3a/M3a-D6_ctest.log`、`evidence/M3a/M3a-D6_验证记录.md`；E1 旁证 `evidence/M2/E1_T-06_V1验证记录.md` | **端到端通过（2026-12-05，V1）**：openEuler 24.03 SP3 DVD（4.7 GiB）置于扫描目录 → ISO 库刷新可见 →「导入到池」default（进度 100%）→ 新建仅光驱测试域 → 产品「更换 ISO…」挂载池内卷 → 启动进入 openEuler GRUB 引导菜单；期间修复导入 100% 时进度框销毁导致的崩溃（0.5.0-35） |
| T-30 | VM 日志查看，helper 只读，越权路径拒绝 | M3a（M1 基础） | M1-③_helper、M3a-⑦_isolibrary | 故障 | `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md` §3、`evidence/M3a/ui/T30_*`；子项 `evidence/M1/M1-③_helper_unit.log`、`evidence/M3a/M3a-D6_验证记录.md` | **端到端通过（2026-12-05，V1）**：应用在图形会话内启动，列表「更多→查看日志」触发系统 polkit 授权（输入密码）→ 日志对话框显示 `read-vm-log` 返回的 QEMU/libvirt 日志内容；helper 单元层 56/0 与越权拒绝进程级结论保持 |
| T-31 | 池引用删除阻止、错误中文映射、qtbase 翻译 | M3a（M4 复验翻译） | M3a-⑧_errorl10n、M3a-③_pool | 单元 | `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md` §4、`evidence/M3a/ui/T31_*`；子项 `evidence/M3a/M3a-D1D2_ctest.log`、`evidence/M3a/M3a-D7_ctest.log`、`evidence/M3a/M3a-D7_验证记录.md` | **端到端通过（2026-12-05，V1）**：缺盘域启动触发真实 libvirt 错误，状态栏显示中文映射「虚拟机磁盘文件不存在或无法访问…」，原文完整保留于 tooltip；新增中英文缺盘映射与 2 条 `errorl10n` 断言（1436→1438）；同时修复启动失败仍拉起 virt-viewer 的缺陷；池引用检查（13 check）与 qtbase 翻译既有证据保持；V1 桌面未启用工具提示，tooltip 无法截图，以单测与代码路径为证 |
| T-32a | 与 virt-manager 共存、RepairSystem 入口可用 | M1 | M1-⑤_repair、M1-⑥_uninstall | 集成 | `evidence/M1/T-32a_V1验证记录.md`、`evidence/M1/ui/T32a_*.png`、`evidence/M2/ui/T32a_*.png`；子项已验 `evidence/M1/M1-④⑤⑥_orchestrator_unit.log`、`evidence/M1/M1-②_packagekitservice_unit.log`、`evidence/M1/M1-⑦c_验证记录.md` | **V1 端到端通过（2026-12-05）**：V1 内安装 virt-manager 5.0.0-3，与产品同时连接 `qemu:///system`，双方列出同一组 4 台域；virt-manager 暂停 m2-test-t08 后产品 3 秒内显示「已暂停」，产品「恢复」后 virt-manager 同步显示运行中，双向操作无连接冲突；RepairSystem 入口与 `busy()` 互斥沿用 ⑦c 的 V1 实测 |
| T-32b | 应用升级状态文件兼容（schema 不匹配重建） | M4 | M4-③_errorstate | 故障 | `evidence/M4/T-32b_*`；子项已验 `evidence/M1/M1-④⑤⑥_orchestrator_unit.log`、`evidence/M4/M4-A_验证记录.md` | schema 不匹配、非法 stage、bool 类型冒充、截断 JSON 均丢弃重建（orchestrator 51 check）；真实跨版本升级安装路径未验 |
| T-33 | RepairSystem 真实修复效果；不通过则 UI 已降级 | M1 | M1-⑤_repair | 故障 | `evidence/M1/M1-⑩_验证记录.md`、`M1-⑩_inject.log`、`M1-⑩_repair-run1.log`、`M1-⑩_repair-run2.log`；**应用内 `evidence/M1/T-33_T-35_V1验证记录.md` §2、`ui/T-33_*.png`** | **V1 端到端通过（2026-11-28）**：`dpkg --unpack` 制造 `iU` → 组件包卡转黄并出现「修复包系统状态」→ 确认框 → polkit 授权 → PackageKit RepairSystem 修复 → 提示已自动修复；`dpkg -l` 转 `ii`、`dpkg --audit` 空，重新检测九卡全绿。能力层此前已由 `pkcon repair` 两次复跑验证。遗留体验：成功提示仍带「另有需手动处理的项」，且卡片需手动「重新检测」才转绿 |
| T-34 | /dev/kvm 节点缺失引导，不误导为「加组即可」 | M1 | M1-①_envdetector | 故障 | `evidence/M1/T-34_V1验证记录.md`、`evidence/M1/ui/T34_kvm_*.png`；子项已验 `evidence/M1/M1-①_envdetector_unit.log`、`evidence/M1/M1-①_F1-node-missing.log` | **V1 端到端通过（2026-12-05，客户机内故障注入）**：临时改名 V1 的 `/dev/kvm` 后「重新检测」→ 汇总「正常 8 · 需处理 1」，卡片显示「/dev/kvm missing」并提示透传/嵌套虚拟化、明确不是用户组权限问题；改回节点后九卡全绿。未触碰宿主 `/dev/kvm` |
| T-35 | 卸载消费者检测：有 virt-manager 时保留服务与组 | M1 | M1-⑥_uninstall | 故障 | `evidence/M1/M1-④⑤⑥_orchestrator_unit.log`；`evidence/M1/M1-⑦d_验证记录.md` §2；**有消费者 `evidence/M1/T-33_T-35_V1验证记录.md` §1、`ui/T-35_consumer_precheck.png`** | **V1 端到端通过（2026-11-28）**：V1 安装 `virt-viewer` 后「卸载环境」，预检提示「检测到 virt-manager 等其他消费者或活跃连接，已保留 libvirt/qemu 组件、libvirtd 服务与组权限」，彻底删除/清除配置均禁用；取消后组件、服务、组均未变。无消费者路径此前已由 ⑦d 端到端覆盖 |
| T-36 | 一键添加磁盘全流程：只填容量→建卷挂载，空间不足拦截 | M2（M3a 复验配置中心侧） | M2-④_wizard、M3a-②_disk | 集成 | `evidence/M2/ui/T36_add_disk_*.png`、`evidence/M2/E2_T-22_23_25_V1验证记录.md`；子项已验 `evidence/M2/M2-A_pure-logic.log`、`evidence/M2/M2-C_wizard-import.log` | **V1 端到端通过（2026-12-05）**：BIOS 域详情页「添加磁盘…」只填容量 1 GiB → 新建 `m2-test-e2-bios-disk1.qcow2` 并以 vdb 挂载；启动后 guest `lsblk` 见 `vdb 1G disk` |
| T-37 | 拖拽 ISO + 静默导入，清理入口只删池卷不删原文件 | M2（M3a 复验 ISO 库侧） | M2-④_wizard、M3a-⑦_isolibrary | 系统 | `evidence/M2/T-37_V1验证记录.md`、`evidence/M2/ui/T37_*.png`；子项已验 `evidence/M2/M2-C_wizard-import.log`、`evidence/M3a/M3a-D6_验证记录.md` | **V1 端到端通过（2026-12-05）**：把 0600 的 `m2-test-drop.iso` 从文件管理器拖到详情页磁盘标签 → 提示「已更换安装介质」→ 自动复制到 default 池并挂到 sda，guest `blkid /dev/sr0` 见 `LABEL=M2TESTDATA`；「ISO 库 → 清理未用」删除池内副本，`/home/m4tes/m2img` 原文件保留；修复池内 ISO 无 mtime 时清理候选恒为空（0.5.0-32） |
| T-38 | **一期范围调整为：NAT 一键上网 + IP 直显**；桥接同网段与断网注入回滚随灰置决策移二期 | M3b | M3b-①_nat | 集成 | `evidence/M3b/T-38_*`；子项已验 `evidence/M3b/M3b_ctest.log`、`evidence/M3b/M3b_验证记录.md` | NAT 子项通过（default 网络确保活动+自启；无网卡自动挂 virtio；幂等；运行中可接入；`nat` 17 check；IP 读取路径与 UI 展示）；真实 guest 上网/DHCP 租约未验；桥接入口灰置并说明，二期实现 |

---

## 3. 门与验收项对照

| 门 | 验收项 | 数量 |
|---|---|---|
| P0 | 无 T-xx，以 7 项前置为准（见《KVM助手-P0环境基线与决策记录.md》§4） | — |
| M0 | 无 T-xx，以编译/亮暗/单实例/关于/DConfig 为准；证据 `evidence/M0/M0-验证记录.md`（2026-11-22 全过，G1 待用户确认） | — |
| M1 | T-01、T-02、T-03、T-04、T-05、T-16、T-32a、T-33、T-34、T-35 | 10 |
| M2 | T-06、T-07、T-08、T-12、T-21、T-22、T-23、T-24、T-25、T-26、T-27、T-36、T-37 | 13 |
| M3a | T-09、T-10、T-11、T-13、T-14、T-15、T-28、T-29、T-30、T-31 | 10 |
| M3b | T-38 | 1 |
| M4 | T-17、T-18、T-19、T-20、T-32b | 5 |

> 计数说明：原 38 项中 T-32 拆为 a/b 两个子项，故映射表共 39 行；T-29/T-30/T-31/T-36/T-37 存在跨门主验/复验，计数只归主验门。

---

## 4. 当前受限项（P0 预判，已按基线 v1.1 复测更新）

| 验收项 | 预判风险 | 前置条件 | 复测后状态 |
|---|---|---|---|
| T-34 | 「节点缺失」分支本机已不再自然命中（`/dev/kvm` 存在且可读写） | 正常路径可直接验；缺失分支须故障注入（**禁止删除宿主 `/dev/kvm`**） | **已解除受限**：V1 客户机内改名 `/dev/kvm` 完成故障注入，UI 文案与恢复均实测通过；见 `evidence/M1/T-34_V1验证记录.md` |
| T-33 | RepairSystem 真实修复效果未验证 | 测试 VM 注入 dpkg 半配置 | **已解除受限**：V1 内 `dpkg --unpack` 制造 `iU` 后，应用内「修复包系统状态」完成修复（`ii`、audit 空）；见 `evidence/M1/T-33_T-35_V1验证记录.md` §2 |
| T-38 | 桥接子项已移出一期（用户拍板灰置，本机确证无 Ethernet controller） | 一期只验 NAT 一键接入 + IP 直显；桥接入口须可见但灰置并明示原因 | **范围调整已定稿**：NAT 子项可在本机验（virbr0 + 运行中域已证可用）；桥接子项登记二期，一期不记为通过 |
| T-21 / T-07 | UEFI nvram 同步性、显卡型号需实测定稿 | 依赖 `/dev/kvm` 可用 | **前置已满足**，可在本机实测 |
| T-01 / T-03 / T-35 | 涉及 pkexec 与消费者检测 | 交互桌面会话 | **会话条件已满足**（X11 `DISPLAY=:0`，polkit 可交互）；但卸载类测试仍须在测试 VM 内跑，禁止在宿主执行 |
| T-01 / T-02 / T-03 / T-04 / T-05 | 需可回滚的测试 VM（宿主禁止安装/卸载 KVM 组件） | V1 已建 `m4-test-v1`（deepin 25.3，独立池 `m4-test-v1-pool`） | **前置已满足**；⑦b~⑦d 可直接在 VM 内验证 |
| T-01（S1 装包） | deepin 25.3 guest 的 PackageKit 服务不可激活（`Failed to activate service org.freedesktop.PackageKit`） | 需用户决策：helper apt 兜底 / 明确依赖并指引 / 维持现状标注受限 | **阻塞中**，S3→S6 已完成，S1 待决策（见 `evidence/M1/M1-⑦b_验证记录.md` §5） |
| T-01（S5 默认网络） | 宿主 LAN 已占用 `192.168.122.0/24` 时 libvirt 拒绝启动同名网段网络（`Network is already in use by interface <nic>`） | V1 内临时移除上联 IP 规避；产品侧建议 P2：错误文案可操作化或备用网段 | **测试环境已规避**，产品改进待排期 |
| T-05 / T-04 | 宿主存在用户生产资产：运行中域 `linux2022`、自建池 `pool`/`系统镜像`（含用户 ISO 与磁盘） | 测试必须新建独立域与独立池/目录 | **新增硬约束**：禁止对既有域/池/卷做删除或修改 |
| T-06 / T-29 | 需真实 ISO 与可启动验证 | 宿主 `系统镜像` 池已有 deepin 25.3 / openEuler / ubuntu 26.04 等 ISO | **T-06 已闭环**：E1 将真实 deepin 25.3 ISO 复制到 V1 测试池并启动到安装器；T-29 的私有权限 ISO 库路径仍未验。宿主原 ISO 全程只读，未改动 |
| T-06 / T-07（自动打开子项） | 「启动后自动打开显示」需运行域 + virt-viewer + 可注入输入 | V1 已具备嵌套 KVM、virt-viewer 与可启动测试域 | **T-06 子项已闭环**：E1 验证创建后自动打开 virt-viewer、进入安装器、运行态双击重新打开显示（`evidence/M2/E1_T-06_V1验证记录.md`）；T-07 仍缺合法 Win11 ISO |
| T-17 / T-18 | 四组合矩阵（亮暗 × X11/Wayland） | 当前会话为 X11 | X11 组合可验；Wayland 组合需切换会话 |

---

## 5. 维护规则

1. 每个任务归档时，把对应 T-xx 的状态改为「通过 / 失败 / 受限通过」，并填入实际证据路径。
2. 门评审前按 §3 对照表逐项核对；有未通过项则门不开放。
3. 「受限通过」必须写明受限原因与补偿验证，且需用户签字确认；不得直接记为「通过」。
4. 本矩阵随方案/流程版本变更同步更新版本号，但不改变发布版本号。
5. **范围调整须留痕**：验收项因决策缩小范围时（如 T-38 桥接子项移二期），在验收项列写明一期范围与移出原因，移出的子项登记二期清单，**不得把缩小后的范围直接记为原项「通过」**。当前已发生 1 项：T-38（2026-11-22 用户拍板桥接灰置）。
6. **M0 证据命名与像素口径**：M0 无 T-xx 编号，证据文件统一 `M0_` 前缀，**不得借用其他门的 T-xx**（T-18 是 M4 缩放溢出、T-27 是 M2 设备模板，均与 M0 无关）；GUI 证据须标注物理/逻辑像素（本机 DPR=1.75），子项提前验证（如 T-19 单实例）只记子项状态，不记原项通过。
