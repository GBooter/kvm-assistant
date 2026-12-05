# KVM助手 一期功能缺口收尾计划

- 版本：v1.6（v1.2 补记 Track V 的 T-33/T-35/T-02 已在 V1 端到端通过；v1.3 补记 V3 创建链路跑通与两处缺陷修复：进度框空指针崩溃、列表空态不刷新；v1.4 补记 E1/T-06 与 M2-⑧ 在 V1 端到端通过；v1.5 补记 E2/E3/E4 收口：T-08/T-22/T-23/T-24/T-25/T-26/T-36/T-37、T-32a/T-34 在 V1 端到端通过，T-27 部分通过；修复刷新清空选中、向导新目录空间误判、ISO 清理候选缺 mtime 三处缺陷；v1.6 G3 前补 T-24「放弃保存」与 T-21 UEFI 重命名预置灰，进入 G3 门评审）
- 依据：《KVM助手-详细开发指导方案.md》v4.3（§2.1.4、§2.2.2、§2.4.5、§2.4.8、§2.5、§3.1）、《KVM助手-验收追溯矩阵.md》v1.51
- 范围：一期已声明但**尚未落地或仅部分落地**的功能项；二期内容（桥接、端口转发、固件切换等）不在本计划内；**链接克隆经用户决策以 M3a-⑫ 纳入本期收尾**。
- 工作方式沿用现有微循环：**提案 → 影响分析 → 审计确认 → 明确授权 → 实施 → 全量 ctest → V1 证据 → 矩阵/计划更新 → git 提交**。
- 硬约束不变：不在宿主安装/卸载 KVM 组件；不触碰宿主生产域 `linux2022` 与既有池；不改宿主网络；子项证据不记为端到端通过；仅测试环境（V1）内改 guest。

---

## 1. 缺口 → 批次映射

| # | 缺口 | 方案条目 | 现状 | 批次 | 主要验收 |
|---|---|---|---|---|---|
| 1 | 设置模块未接线（AppConfig 有类无实例）、标题栏无设置/帮助/关于/退出 | §2.5、§3.1 | AppConfig 6 键无调用方；mainwindow 仅三页签 | **M1-⑧** | 无直接 T；回归 T-03/T-04/T-17/T-18 |
| 2 | 已有虚拟机无「打开显示」入口；`autoOpenViewer` 未生效 | §2.2.2、§2.4.8 | ViewerLauncher 仅创建向导调用一次 | **M2-⑧** | T-06/T-07 自动打开子项；T-27 仍受 guest 限制 |
| 3 | 配置中心不能拖拽挂载 ISO（U2 仅在向导） | §2.3 第 1 步、§2.4.3 | 详情页换盘只有文件对话框 | **M3a-⑨** | T-37 收口、T-22 |
| 4 | 无备份导出（卷流下载到用户目录） | §2.4.5 | 只有克隆与池间迁移 | **M3a-⑩** | 方案条目（无 T 编号） |
| 5 | 备份无法直接恢复（仅有导出，需手工 virsh define） | §M3a-⑩ | 导出目录需手工改路径/注册 | **M3a-⑪** | 方案条目（无 T 编号） |
| 6 | 克隆仅有全量复制，无链接克隆（快速、共享基础盘） | §2.4.5 / 二期 | 仅 `cloneDomain` 字节级复制 | **M3a-⑫**（二期项纳入） | 方案条目（无 T 编号） |
| 7 | 无版本检测与「升级 KVM 组件」 | §2.1.4 | PackageKit 有 GetUpdates 枚举但无 UI/事务；真实升级未执行 | **M1-⑨**（检测/入口）；**M1-⑪**（真实升级）；**M1-⑫**（应用内升级与缺陷修复）；**M1-⑬**（锁/授权异常分支） | 方案条目；T-32a 相邻 |
| 8 | RepairSystem 包系统修复维持降级，未做真实修复实测 | §2.1.3、F4 | `repairSystemText(false)` 恒输出手动指引 | **M1-⑩** | T-33、T-32a |
| 9 | 35 项验收未端到端闭环 | 矩阵 §0 | 4 项通过、35 项仅子项证据 | **Track V** | T-01~T-38 剩余项 |
| 10 | 仓库边缘节点异常时无法确认/切换可用镜像；apt 忙态被误报为失败 | §2.1 安装链路 | 仅有 apt 兜底，无镜像探测 | **M1-⑭**（已完成） | V1 端到端（2026-11-28） |
| 11 | ISO 只能从本地文件导入，无 URL 下载与断点续传 | §2.4.3 / M3a-D6 | 仅文件对话框导入 | **M1-⑮**（已完成，含 addUri 缺陷修复） | V1 端到端（2026-11-28） |
| 12 | 安装/升级前无下载加速，慢源耗时 | §2.1.4 / M1-⑨ | PackageKit 事务直连 | **M1-⑯**（已完成，默认关闭） | V1 端到端（2026-11-28） |

> 说明：第 1/4/5 项在 T-01~T-38 中无独立编号，完成后在矩阵 §0 增补「方案一期功能条目覆盖」注记，**不新增 T 编号、不改变 39 行统计口径**。第 10~12 项同为方案功能条目，已并入矩阵 v1.45「方案条目覆盖」注记；其中 M1-⑯ 引入**第 7 个 DConfig 键 `downloadAccelerate`**（默认关闭），与 M1-⑧「设置六键」口径存在偏差，**机器可读口径以此处为准**，M1-⑧ 记录中「六键」指其批内实现的六项行为开关。

---

## 2. 批次明细

### M1-⑧ 应用外壳与设置（优先）

**目标**：落地 §3.1 标题栏右侧「设置 + 菜单（帮助/关于/退出）」与 §2.5 六个 DConfig 键，并让每个键都有真实行为。

**改动点**
- `src/main.cpp`：实例化 `AppConfig`，注入 `MainWindow`、`VmListPage`、`CreateWizard`、`IsoLibraryPage`、`EnvManagerPage`，转发配置变更。
- `src/ui/mainwindow.{h,cpp}`：`DTitlebar` 右侧设置按钮（打开设置对话框）+ 菜单：帮助（打开帮助手册/项目文档）、关于（`DAboutDialog`：版本、GPL-3.0、主页、非官方声明）、退出。
- 新增 `src/ui/settingsdialog.{h,cpp}`：`DSettings` + `DSettingsDConfigBackend` + `DSettingsWidgetFactory` 生成 6 项（ISO 浏览目录、扫描目录列表、自动打开显示、强制断电确认、自动续装、默认存储池）。
- 接线：
  - `confirmForceOff=false` → 强制断电不再弹确认；
  - `isoDirectory` → 向导/换盘文件对话框起始目录；`isoScanDirs` → ISO 库默认扫描目录；
  - `poolDefault` → 向导默认池（缺省回退 `default`）；
  - `autoResumeSetup=false` → 启动不自动 `orchestrator->resume()`，改为显示「继续安装」横幅供手动触发；
  - `autoOpenViewer` 由 M2-⑧ 消费。
- `resources/config/io.github.kvmassistant.settings.json` 保持既有键与默认值，不新增键。

**测试**
- 扩展 `tests/test_appconfig.cpp`（默认值、类型、回退）。
- 新增设置纯逻辑测试：扫描目录规范化/去重、默认池回退、`autoResume` 决策。
- 离屏构造冒烟：设置对话框可创建、6 项齐全。

**V1 验证**：改设置 → 重启应用仍生效；关闭强制断电确认后无弹框；新增扫描目录后 ISO 库可见；关闭自动续装后需手动点「继续安装」。

**风险**：R1 —— DTK6 的 `DSettingsDialog`/`DSettingsDConfigBackend` 实际接口需先做 30 行级探针；不匹配则降级为自绘 `DDialog` + `AppConfig` 直读写（行为不变，仅样式差异），并在证据中记录。

---

### M2-⑧ 打开显示入口与自动打开

**目标**：任何已存在虚拟机都能打开显示；`autoOpenViewer` 真正控制创建/开机后的自动打开。

**改动点**
- `src/ui/vmlistpage.{h,cpp}`：更多菜单新增「打开显示」；双击行为按 D1 结论（**运行中双击=打开显示，关机态双击=配置**）；关机态经菜单点击则提示先开机。
- `src/ui/vmdetailpage.{h,cpp}`：概览/显示区新增「打开显示」按钮（§2.4.8）。
- `src/main.cpp`：开机成功信号 + `autoOpenViewer` → `viewer::launch`；创建向导的「创建后自动开机并打开显示」默认值改读设置，不再硬编码勾选。
- 新增纯函数：`canOpenViewer(state)` / `shouldAutoOpen(config, trigger)`，便于单测。

**测试**：`tests/test_viewerlauncher.cpp` 扩展参数构造（`-c qemu:///system`、`--connect`、域名校验）；新增判定纯函数测试；离屏冒烟菜单项启用态。

**V1 验证**：运行域双击/菜单可拉起 virt-viewer（V1 若未装 virt-viewer，则验证「未找到 virt-viewer」提示与不崩溃）；关闭设置后开机不再自动打开。**guest 内实际画面属 T-27，仍单独受限。**

**实施偏差（2026-11-26）**：自动打开接在列表页「启动」动作内（`vmlistpage.cpp` 启动 lambda），未改 `main.cpp`；未单独抽出 `shouldAutoOpen`（本批只有这一个消费点，`canOpenDisplay` 已按纯函数单测）。当时 V1 无 KVM 组件/无域，只取得单元层与离屏截图子项证据，详见 `evidence/M2/M2-⑧_验证记录.md`。

**E1 复验（2026-11-29）**：V1 具备嵌套 KVM 后，T-06 创建真实 deepin 25.3 BIOS+virtio 域，ISO 导入 default 池并自动开机，virt-viewer 自动打开进入安装器；关闭显示后，运行态双击可重新打开。M2-⑧ 的真实拉起、双击与自动打开子项已端到端通过，证据 `evidence/M2/E1_T-06_V1验证记录.md`、`evidence/M2/ui/E1_*.png`。T-07 仍缺合法 Win11 ISO。

---

### M3a-⑨ 配置中心拖拽挂载 ISO（U2 收口）

**目标**：详情页光驱区接受拖入单个 ISO；私有权限 ISO 静默导入池后直接挂载，失败保留原文件。

**改动点**
- `src/ui/vmdetailpage.{h,cpp}`：光驱卡 `setAcceptDrops(true)`，`dragEnterEvent/dropEvent` 仅接受单个 `*.iso`；按 `wizardlogic::needsImportForQemu()` 判断是否先 `importIsoToPool()`（复用现有流上传），再 `changeMedia()`；导入期显示「正在准备安装镜像…」，失败提示可重试且不删源文件。
- `src/ui/isolibrarypage.{h,cpp}`：ISO 库列表接受拖拽导入（同一路径，便于用户先入库）。
- 非 ISO、多文件、目录一律拒绝并给出原因（不静默忽略）。

**测试**：拖拽路径过滤纯函数（扩展名、单文件、目录）；`needsImport` 与既有用例复用；导入失败回滚不影响原光驱。

**V1 验证**：`~/Downloads` 下 0600 的 deepin ISO 拖入 → 池内出现卷、光驱 XML 指向池卷、安装器可引导（T-37 收口）；清理入口只删池卷、原文件保留（M3a-D6 已验，复跑确认）。

**实施偏差（2026-11-27）**：导入完成后由新增 `LibvirtService::isoImported(ok, sourcePath, volumePath)` 回传池内卷路径再 `changeMedia`（worker 原先丢弃 `importedPath`）；详情页新增 `setAppConfig` 仅用于默认池选择。拖拽手势无法离屏合成（Qt 拖放专用 notify 路径），本批以 `dropIsoError` 单测 + 拖放开关断言归档，端到端标注受限，详见 `evidence/M3a/M3a-⑨_验证记录.md`。

---

### M3a-⑩ 备份导出

**目标**：把指定虚拟机的全部磁盘卷流下载到用户目录，附 `domain.xml` 与恢复说明；支持进度与取消。

**改动点**
- `src/base/libvirtwriter.{h,cpp}`：新增 `exportDomainDisks(name, destDir, progress, cancelled, &error)`：关机前置；逐盘 `virStorageVolDownload` → `<域>-<盘序>.qcow2`（重名自动后缀）；写 `domain.xml`（`virDomainGetXMLDesc`）与 `README.txt`（恢复步骤、固件/nvram 说明）；取消/失败清理半成品。
- 空间预检：目标目录剩余空间 < 卷 allocation 之和时拒绝并提示。
- `src/base/libvirtworker.{h,cpp}`：`WriteRequest::ExportDisks` + `importProgress` 复用 + 结果消息。
- `src/base/libvirtservice.{h,cpp}`：对外 API 与信号。
- `src/ui/vmdetailpage.{h,cpp}`：「备份导出…」按钮 → `QFileDialog::getExistingDirectory` → 进度对话框（可取消）。

**测试**：新增 `tests/test_exportlogic.cpp`（磁盘枚举顺序、文件名与重名、空间预检、取消清理决策）；V1 集成：小容量测试域导出后比对文件大小与 `qcow2` 头，二次导出重名后缀正确。

**说明**：导出为「目录 + 原始 qcow2 + XML」，不打包 tar（可取消、避免双倍临时占用）；链接克隆仍归二期。

---

### M3a-⑪ 导入恢复（M3a-⑩ 备份）

**目标**：把 M3a-⑩ 导出的备份目录恢复为新建虚拟机；入口在虚拟机列表页。

**改动点**
- 新增 `src/base/importlogic.h`：备份目录校验（必须存在可解析的 `domain.xml` 与全部磁盘文件；按 XML 顺序映射 `<域名>-<序号>.qcow2`，缺失回退原文件名）、默认恢复名 `<原名>-restored`、池内卷名 `<新名>-disk<序号>.qcow2`、空间预检、qcow2 头虚拟容量。
- `src/base/libvirtwriter.{h,cpp}`：`importDomainBackup(backupDir, newName, targetPool, progress, cancelled, &error)`：名称冲突检查 → 池空间预检 → 逐盘建卷并流式上传 → `domaincopy::rewriteForClone` 重写名称/UUID/MAC/nvram/磁盘路径 → `virDomainDefineXML`（不启动）；取消/失败删除本次创建卷。
- `src/base/libvirtworker.{h,cpp}`：`WriteRequest::ImportBackup`，复用 `m_cancelCopy` 与 `importProgress`。
- `src/base/libvirtservice.{h,cpp}`：对外 `importDomainBackup`。
- `src/ui/vmlistpage.{h,cpp}`：「新建」旁新增「导入…」→ 选择备份目录 → 名称/目标池对话框 → 进度/取消；`src/main.cpp` 注入 `poolsReady`/`importProgress`。

**测试**：新增 `tests/test_importlogic.cpp`（备份目录校验与缺失、磁盘映射与回退、默认名/卷名冲突、空间预检、qcow2 头）；V1 集成受无域限制，不记端到端。

**说明**：不覆盖同名虚拟机（冲突可改新名称）；不打包 tar、不做增量恢复、不自动启动。

---

### M3a-⑫ 链接克隆（二期项，经用户决策纳入）

**目标**：保留现有全量克隆，另提供 qcow2 叠加盘链接克隆；新虚拟机与源虚拟机共享基础盘，创建快、不复制数据。

**改动点**
- 新增 `src/base/clonelogic.h`：基础盘格式校验（qcow2/raw）、qcow2 叠加卷 XML（`backingStore` 指向源卷）、依赖提示。
- `src/base/libvirtwriter.{h,cpp}`：新增 `cloneDomainLinked(sourceName, newName, targetPool, progress, cancelled, &error)`：关机前置 → 逐盘 `virStorageVolCreateXML`（qcow2 + backingStore，不复制数据）→ `domaincopy::rewriteForClone` 重写名称/UUID/MAC/nvram/磁盘路径 → define；取消/失败删除已创建叠加卷。
- `src/base/libvirtworker.{h,cpp}`：`WriteRequest::CloneLinked`，复用 `m_cancelCopy` 与 `importProgress`。
- `src/base/libvirtservice.{h,cpp}`：对外 `cloneDomainLinked`。
- `src/ui/vmdetailpage.{h,cpp}`：克隆对话框新增「链接克隆（快速，不复制磁盘）」勾选项，动态提示依赖源磁盘、不可删除源域；选中时走链接克隆。

**测试**：新增 `tests/test_clonelogic.cpp`（格式校验、叠加卷 XML 与转义、依赖提示）；V1 无域，真实链接克隆与依赖启动不记端到端。

**说明**：链接克隆依赖源磁盘，删除源虚拟机会破坏克隆；不自动删除/搬迁基础盘，不做反向合并（blockcommit）。

---

### M1-⑨ 版本检测与升级

**目标**：环境管家显示已装版本与仓库候选，提供受控的「升级 KVM 组件」；不做全系统升级、不自动升级。

**改动点**
- 新增 `src/base/versioninfo.{h,cpp}`（或并入 envdetector）：从 dpkg 数据库读取安装集 6 包版本；经 PackageKit `GetUpdates` 过滤出安装集候选（白名单与卸载一致）。
- `src/base/packagekitservice.{h,cpp}`：补 `GetUpdates` 结果建模与 `UpdatePackages` 事务（仅白名单包），复用现有进度/错误映射与超时。
- `src/helper/`：新增 `apt-upgrade`（`apt-get install --only-upgrade -- <白名单>`，`DPkg::Lock::Timeout=120`），仅 PackageKit 不可用时兜底；非白名单拒绝。
- `src/ui/envmanagerpage.{h,cpp}`：版本行「QEMU x / libvirt y（以 deepin 官方仓库为准）」+「检查升级」；结果对话框列出包名/当前→候选/大小，确认后执行并展示进度；无更新、无仓库、PackageKit 不可用三类文案分开。

**测试**：白名单过滤、版本展示、升级可用性判定纯函数；helper argv 注入拒绝；PackageKit 事务状态机扩展。

**V1 验证**：只读「检查升级」展示真实仓库结果；若需执行升级，仅在 V1 内对 6 包执行并可回滚，宿主一律只读。风险：升级可能改变 V1 内 libvirt 版本，需先做 V1 快照/留证。

**实施偏差（2026-11-27）**：新增 `versioninfo` 纯逻辑与 `simulateAptUpgrade()` 只读兜底（`apt-get -s`），使 PackageKit 不可用时仍能展示真实仓库候选；`Details` 信号用于大小，缺失显示「未知」；`UpdatePackages` 在 `beginTransaction` 入口二次白名单过滤。真实升级未执行（需 V1 快照/回滚），本批只读检查在宿主验证通过，详见 `evidence/M1/M1-⑨_验证记录.md`。

---

### M1-⑩ RepairSystem 实测与决策（T-33）

**目标**：用真实故障判定 RepairSystem 能否修复 dpkg 半配置，据此决定保留/继续降级。

**步骤**
1. 在 V1 内制造半配置（截断一次组件包安装或 `dpkg` 中断），记录 `dpkg -l` 状态。
2. 启用 PackageKit（此前 ⑦e 已 mask，需在 V1 内 unmask 并确认可创建事务）。
3. 调用 RepairSystem，比对修复前后 `dpkg` 状态与包可用性。
4. 通过 → `repairSystemText(true)` 并在环境管家开放「修复包系统状态」入口；不通过/环境不可用 → 维持 `dpkg --configure -a` 降级，并把「实测不可行」写入证据。
5. 更新 `evidence/M1/M1-⑩_*` 与矩阵 T-33/T-32a。

**风险**：若 V1 的 PackageKit 仍无法创建事务（历史已遇），本批结论即为「维持降级」，不改产品行为，仅补证据。

**实施结果（2026-11-27）**：V1 内 PackageKit 可创建事务；用 `postinst` 首次失败制造稳定 `iF`，`pkcon repair`（同 D-Bus `Transaction.RepairSystem`）两次复跑均转为 `ii`、`dpkg --audit` 清空 → **实测通过**。据此 `RepairPackages` 改为实际调用 RepairSystem，并在事务结束后重新检测、以 Packages 卡转绿判定成功；环境管家新增「修复包系统状态」入口。全量 ctest 41/41、断言 1294。注意：`timeout -s KILL` 打断 dpkg 会留下 journal 并被后续 dpkg 调用自动重放，不可作为稳定注入方式。应用内按钮未在 V1 点击，T-33 仍按子项证据计。详见 `evidence/M1/M1-⑩_验证记录.md`。

---

### M1-⑪ 版本真实升级（M1-⑨ 后续，非代码批次）

**目标**：在 V1 内用真实仓库包完成一次 PackageKit `Transaction.UpdatePackages` 升级，补齐 M1-⑨ 未执行的真实升级证据。

**前置**：V1 处于 S0（6 包未安装），但仓库同时提供 `qemu-utils` 的 deepin15 / deepin26 两个真实版本。升级前创建 V1 内部快照 `pre-m1-11` 作为回滚点（测试完成后已删除）。

**步骤**
1. `apt-get install -y --allow-downgrades qemu-utils=1:8.2.0+ds-1deepin15` 制造可升级基线。
2. `pkcon get-updates` 确认 deepin26 候选。
3. `pkcon update --noninteractive 'qemu-utils;1:8.2.0+ds-1deepin26;amd64;'`（同 D-Bus `Transaction.UpdatePackages`）。
4. 以 apt history、`dpkg-query` 版本回读、`dpkg --audit`、`qemu-img` 功能与其余 5 包版本不变判定。

**结果（2026-11-27）**：**通过**。apt history 记录 `packagekit role='update-packages'`，`qemu-utils` deepin15 → deepin26；`qemu-img 8.2.0` 可创建/查询 qcow2；`dpkg --audit` 为空；其余白名单包未变。收尾已卸载 `qemu-utils` 与临时 `openssh-server`，V1 恢复关机态。详见 `evidence/M1/M1-⑪_验证记录.md`。

**限制**：仅升级 `qemu-utils` 一个白名单真实包（避免 `libvirt-*`/`qemu-system-x86` 依赖与守护进程影响）；未在应用 UI 点击，使用同一 D-Bus 方法；`pkcon` 结束时提示「无可用更新」属 aptcc 退出码不可靠，判定以 dpkg 实况为准。

---

### M1-⑫ 应用内真实升级（M1-⑨/⑪ 后续，含缺陷修复）

**目标**：在 V1 内从环境管家 UI 完成「检查升级 → 升级组件」，并修复实测暴露的两处产品缺陷（交互式事务、`PkExitEnum` 错位）。

**步骤**
1. 安装含修复的 0.5.0-25；`apt-get install -y --allow-downgrades qemu-utils=1:8.2.0+ds-1deepin15` 制造基线。
2. 桌面终端启动应用，点击「检查升级」→「升级组件」→ polkit 密码框授权。
3. 以界面结果、apt history、`dpkg-query` 版本回读判定。

**结果（2026-11-28）**：**通过**。对话框列出 `qemu-utils` deepin15 → deepin26；polkit 密码框正常弹出；事务结束后界面显示「KVM 组件升级完成。」（修复前同路径显示「升级失败」）；apt history 记录 `packagekit role='update-packages'`，版本回读 deepin26。全量 ctest 41/41、断言 1295。详见 `evidence/M1/M1-⑫_验证记录.md`。

**修复**：`onCreateFinished()` 增加 `Transaction.SetHints(["interactive=true"])`；`PK_EXIT_*` 常量按真实 `PkExitEnum`（success=1/failed=2/cancelled=3/need-reboot=6）修正，未知码仍按失败。

**限制**：只升级 `qemu-utils` 单包（V1 其余 5 包未安装）；polkit 依赖图形会话代理，纯 SSH 会话无法弹窗；未添加持久 polkit 规则。

---

### M1-⑬ 升级异常分支（M1-⑫ 后续）

**目标**：在 V1 环境管家 UI 内补齐升级失败路径——dpkg 锁占用时给出 T-16 友好提示且不抢锁；polkit 授权取消/拒绝时中性收尾，不误报成功/失败，也不回退 apt 二次授权。

**步骤**
1. 安装 0.5.0-26；`qemu-utils` 回退 deepin15 制造基线。
2. 场景 B：检查升级 → 升级组件 → polkit 点「取消」→ 判定「升级已取消。」、无错误框、apt history 无新增事务。
3. 场景 A：临时包 `postinst` 内 `sleep 600` 真实占住 dpkg 前后端锁 → 检查升级 → 升级组件 → 授权 → 判定 T-16 提示、锁持有进程存活、版本未变。

**结果（2026-11-28）**：**通过**。场景 B 显示中性「升级已取消。」，无二次授权；场景 A 弹框「系统正在安装更新，稍后重试」，`apt-get.real`/`dpkg.real` 仍持锁、`qemu-utils` 仍 deepin15。全量 ctest 41/41、断言 1300。详见 `evidence/M1/M1-⑬_验证记录.md`。

**修复**：新增 `PackageKitService::isAuthorizationDenied(detail)`；升级事务在 `Exit::Cancelled` 或授权拒绝时走中性收尾，`errorOccurred` 授权拒绝不再回退 apt；helper 取消分支同样中性收尾。

**限制**：锁占用为临时包持锁的等价注入，未在系统真实更新窗口内复测；授权识别基于 detail 关键词而非错误码数值。

---

### M1-⑭ / M1-⑮ / M1-⑯ 镜像源、ISO URL 下载与预取加速（补充批次）

**目标**：安装链路的可用性（镜像探测/一键换源、apt 忙判定不误报）、ISO 库的远程获取（aria2c、断点续传、进度/取消、校验），以及安装/升级前的可选下载加速。

**结果（2026-11-28，V1 端到端）**
1. **M1-⑭**：镜像对话框探测 4 源（3 可用），经 polkit 授权切到中科大，提示「已切换到 中科大，软件包索引已更新。」。
2. **M1-⑮**：首次实测即暴露缺陷——aria2 1.37 拒绝 `addUri` 的裸字符串 `uris`（「The parameter at 0 has wrong type.」）。抽出 `downloadlogic::addUriParams` 固定为 `[[url], {out}]` 并补 5 条断言；0.5.0-28 复验进度（43% · 2.0 MiB/s）、取消（临时目录清空、池内无残留卷、应用不退出）、完成入库（ISO 库出现条目）。
3. **M1-⑯**：开态升级出现「正在预取安装包…」并多一次 pkexec 授权，journal 记录 `ALLOW op=apt-prefetch ... packages=22 items=22`，缓存 deb 当次写入；关态无预取状态、仅一次授权，journal 无 `apt-prefetch`。

**偏差与说明**
- M1-⑯ 新增第 7 个 DConfig 键 `downloadAccelerate`（默认关），与 M1-⑧「设置六键」口径不同，以本计划 §1 说明为准。
- 预取仅刷新状态栏文字，不展示百分比/速度；「检查升级」中候选包大小可能显示「未知」。
- 实测使用 `qemu-utils` 单包升级（仓库已不提供 deepin15，改用本地缓存包降级制造基线）。
- ISO 库对 20 MB 文件显示「1.00 GiB」为既有容量取整展示，非本批引入。

**证据**：`evidence/M1/M1-⑭⑮⑯_V1端到端验证记录.md`、`evidence/M1/ui/M1_1[456]_*.png`。

---

### Track V 验收闭环（非代码批次，按环境排期）

| 依赖 | 待闭环项 |
|---|---|
| 干净宿主整机 | T-01（一键安装九卡全绿，已完成）、T-02（重启/注销往返，已完成） |
| Win11 ISO | T-07（UEFI+TPM 创建） |
| UEFI 测试域 | T-12、T-21（nvram 重命名）、T-24（UEFI 保存状态） |
| guest 内配合 | T-22/T-23/T-26/T-27/T-28/T-36/T-37/T-38 |
| 故障注入 | T-16（apt 忙，已完成于 M1-⑬）、T-19（断线重连）、T-33（已完成）、T-34、T-35（有消费者，已完成） |
| 四组合视觉 | T-17、T-18（X11×Wayland × 亮×暗） |

Track V 不承诺在功能批次内完成；每完成一项即补证据、更新矩阵、单独提交。

---

## 3. 顺序与依赖

```
M1-⑧ 设置与外壳
   ├─→ M2-⑧ 打开显示（消费 autoOpenViewer）
   ├─→ M3a-⑨ 拖拽 ISO（消费 isoDirectory/isoScanDirs）
   └─→ M3a-⑩ 备份导出（独立）
M1-⑨ 版本升级（依赖 M1-⑧ 的设置页承载偏好，可与 M3a-⑩ 并行）
M1-⑩ RepairSystem 实测（独立，可随时插入；无代码前置）
Track V 验收（环境就绪即做，可与上述并行）
```

建议执行顺序：**M1-⑧ → M2-⑧ → M3a-⑨ → M3a-⑩ → M1-⑨ → M1-⑩**，Track V 见缝插针。

---

## 4. 待决策项（影响实现细节，可在对应批次提案时确认）

| ID | 事项 | 建议默认 |
|---|---|---|
| D1 | 虚拟机列表双击行为 | **已定**：双击=「打开显示」（运行中）；关机态双击=配置。更多菜单保留「配置…」 |
| D2 | 备份导出形态 | 目录内：每盘 `.qcow2` + `domain.xml` + `README.txt`；不打包、不压缩 |
| D3 | 版本升级交互 | 只读检查 + 显式「升级 KVM 组件」按钮；仅 6 包；不自动升级 |
| D4 | 关闭自动续装后的续装入口 | 环境管家顶部「继续安装」横幅（保留手动触发） |

---

## 5. 完成定义（每批）

1. 代码合并后 `ctest` 全量通过（当前 36 项，新增测试同步注册）；
2. 对应单测/集成/V1 证据归档到 `evidence/<门>/<批次>_*`，UI 截图入 `evidence/<门>/ui/`；
3. 追溯矩阵补注记（不新增 T 编号），计划文件更新批次状态；
4. `git commit` 一条，消息含批次编号与一句话范围；
5. 未验证部分明确写「受限/未验」，不以子项证据冒充端到端。

---

## 6. 批次状态

| 批次 | 状态 | 证据 |
|---|---|---|
| M1-⑧ 设置与外壳 | 已完成（3 个行为子项受 V1 环境限制未端到端） | `evidence/M1/M1-⑧_影响分析.md`、`M1-⑧_验证记录.md`、`ui/M1_8_*.png` |
| E1 / T-06 创建链路 | **已完成（V1 端到端通过：deepin 25.3 BIOS+virtio、中文/空格路径、自动/手动打开显示；测试资产已清理）** | `evidence/M2/E1_T-06_V1验证记录.md`、`evidence/M2/E1_path_xml_verification.txt`、`evidence/M2/E1_ctest.log`、`ui/E1_*.png` |
| M2-⑧ 打开显示 | **已完成（E1 端到端通过：创建后自动打开、运行态双击重新打开；T-07 仍受 ISO 阻塞）** | `evidence/M2/M2-⑧_影响分析.md`、`M2-⑧_验证记录.md`、`M2-⑧_ctest.log`、`ui/M2_8_*.png`；**E1 `evidence/M2/E1_T-06_V1验证记录.md`、`ui/E1_*.png`** |
| M3a-⑨ 拖拽 ISO | 已完成（单元+离屏开关子项；拖拽手势与真实导入挂载受环境限制未端到端） | `evidence/M3a/M3a-⑨_影响分析.md`、`M3a-⑨_验证记录.md`、`M3a-⑨_ctest.log` |
| M3a-⑩ 备份导出 | 已完成（单元+构建+代码评审子项；真实域导出/取消受环境限制未端到端） | `evidence/M3a/M3a-⑩_影响分析.md`、`M3a-⑩_验证记录.md`、`M3a-⑩_ctest.log` |
| M3a-⑪ 导入恢复 | 已完成（单元+构建+代码评审子项；真实备份恢复受环境限制未端到端） | `evidence/M3a/M3a-⑪_影响分析.md`、`M3a-⑪_验证记录.md`、`M3a-⑪_ctest.log` |
| M3a-⑫ 链接克隆 | 已完成（单元+构建+代码评审子项；真实叠加盘克隆受环境限制未端到端） | `evidence/M3a/M3a-⑫_影响分析.md`、`M3a-⑫_验证记录.md`、`M3a-⑫_ctest.log` |
| M1-⑨ 版本升级 | 已完成（单元+真实只读检查；真实升级受 V1 快照/回滚前置限制未执行） | `evidence/M1/M1-⑨_影响分析.md`、`M1-⑨_验证记录.md`、`M1-⑨_ctest.log`、`M1-⑨_readonly-check.log`、`ui/M1_9_env_scale1*.png` |
| M1-⑩ RepairSystem 实测 | 已完成（V1 能力层实测通过并接入产品；应用内按钮未在 V1 点击） | `evidence/M1/M1-⑩_影响分析.md`、`M1-⑩_验证记录.md`、`M1-⑩_*.log` |
| M1-⑪ 版本真实升级 | 已完成（V1 内 `qemu-utils` deepin15→deepin26 真实升级通过；仅单包，未走应用 UI） | `evidence/M1/M1-⑪_影响分析.md`、`M1-⑪_验证记录.md`、`M1-⑪_*.log` |
| M1-⑫ 应用内真实升级 | 已完成（UI 全链路通过：检查升级→polkit 授权→升级完成；修复 interactive 与 PkExitEnum 两处缺陷） | `evidence/M1/M1-⑫_影响分析.md`、`M1-⑫_验证记录.md`、`M1-⑫_*.log`、`ui/M1_12_*.png` |
| M1-⑬ 升级异常分支 | 已完成（V1 UI 内复现：锁占用 T-16 提示且不抢锁；polkit 取消中性收尾且无二次授权） | `evidence/M1/M1-⑬_影响分析.md`、`M1-⑬_验证记录.md`、`M1-⑬_*.log`、`ui/M1_13_*.png` |
| M1-⑭⑮⑯ 镜像/URL 下载/预取 | 已完成（V1 端到端：换源成功；URL 下载修 addUri 缺陷后进度/取消/入库全通；预取开/关两态日志与授权符合预期） | `evidence/M1/M1-⑭⑮⑯_V1端到端验证记录.md`、`ui/M1_1[456]_*.png` |
| Track V：T-33/T-35/T-02 | 已完成（V1 端到端：iU 应用内修复为 ii；装 virt-viewer 后卸载预检保留；重新登录门中断后重启自动续跑 S5→S6 且不重复装包） | `evidence/M1/T-33_T-35_V1验证记录.md`、`ui/T-33_*.png`、`ui/T-35_consumer_precheck.png`；`evidence/M1/T-02_V1验证记录.md`、`ui/T-02_*.png` |
| V3：创建链路与两处缺陷 | 已完成（V1 内向导创建 Windows10/UEFI 测试域并运行成功；修复 ISO 导入 100% 时进度框空指针崩溃、列表空态占位页不刷新） | `evidence/M2/V3_创建与列表缺陷修复_V1验证记录.md`、`evidence/M2/ui/V3_*.png` |
| Track V 验收闭环 | 按环境推进（剩余 M2/M3a/V3 系列） | — |
| E2：T-22/T-23/T-24/T-25/T-26 | **已完成（V1 端到端：换盘 guest 识别、CAD 触发重启、UEFI managed save 恢复保内存与 NVRAM、批量启停/强制断电/重启、真实 DHCP 租约 IP）** | `evidence/M2/E2_T-22_23_25_V1验证记录.md`、`evidence/M2/T-24_UEFI保存恢复_V1验证记录.md`、`evidence/M2/T-26_V1验证记录.md`、`ui/E2_*.png`、`ui/T24_*.png`、`ui/T26_ip_list.png` |
| E2：T-27 设备模板 | 部分完成（设备与 guest vdagent 在位；客机无桌面，剪贴板/绝对指针桌面级联动受限） | `evidence/M2/T-27_V1验证记录.md`、`evidence/M2/T-27_device_xml.txt` |
| E3：T-36/T-08/T-37 | **已完成（V1 端到端：向导加盘 guest 见 vdb；自定义目录池建卷运行；0600 ISO 拖拽导入换盘且清理只删池卷）** | `evidence/M2/ui/T36_*.png`、`evidence/M2/T-08_V1验证记录.md`、`evidence/M2/T-37_V1验证记录.md`、`ui/T08_*.png`、`ui/T37_*.png` |
| E4：T-32a/T-34 | **已完成（V1 端到端：virt-manager 共存双向操作；/dev/kvm 缺失故障注入文案与恢复）** | `evidence/M1/T-32a_V1验证记录.md`、`evidence/M1/T-34_V1验证记录.md`、`ui/T32a_*.png`、`ui/T34_kvm_*.png` |
| 收尾缺陷修复 | 已完成（0.5.0-30 刷新保选中；0.5.0-31 新目录空间判定；0.5.0-32 ISO 清理候选 mtime；ctest 44/44） | `debian/changelog`、`src/ui/vmlistpage.cpp`、`src/ui/wizard/createwizard.cpp`、`src/ui/isolibrarypage.cpp` |
| G3 前补验 | **已完成（T-24 放弃保存 at managed save；T-21 UEFI 重命名预置灰，0.5.0-33）** | `evidence/M2/ui/T24_discard_*.png`、`evidence/M2/ui/T21_*_rename_*.png` |
