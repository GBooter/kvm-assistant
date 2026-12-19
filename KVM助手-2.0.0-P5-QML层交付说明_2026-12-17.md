# KVM 助手 2.0.0 P5（环境管家 + 新建向导）交付说明

日期：2026-12-17 · 阶段：P5（实施计划 310-331 行）· 版本：**保持 1.4.1**（2.0.0 留 P7 切默认时 bump）

## 0. 结论

P5 全部落地并通过离屏验证：新增「环境管家」工具标签（`WorkspaceTabs` 路由 `env`→`EnvManagerView`），九项检测卡片（三态/修复建议/可选自动动作，文案与 `envdetector`/`envmanagerlogic` 一致）、状态汇总徽标、重新检测、一键安装/一键修复/修复软件包/卸载预检与确认、进度/取消/日志、重启/重登横幅；新增 6 步「新建虚拟机向导」模态（配置类型典型/自定义→安装介质→客户机操作系统→名称和位置→硬件→摘要），支持步骤点击回看、校验停留当前步、`osidentity` 自动识别 + UEFI/TPM 提示、默认池回退与文件夹归属、创建进度与 `errorl10n` 错误映射；创建成功后自动选中并打开该 VM 标签。新增 `EnvController`（`EnvCtl`）、`WizardController`（`WizardCtl`）与 14 个 QML 文件；新增 `test_envcontroller`（5 用例）、`test_wizardcontroller`（5 用例），`test_qml_matrix` 增 `test_envManagerPage`/`test_createWizard`（覆盖 §7.3 第 8 项与九卡片）。`src/base`、`src/console`、`src/ui` 未改，widgets 后端零行为变化（仅既有 `libvirtwrite` 基线失败）。

## 1. 边界（未触碰）

- 未改 `src/base` 业务逻辑、`src/console` 7 项未提交改动、`src/ui` 旧 `EnvManagerPage`/`CreateWizard`（保留至 P7）。只读复用 `envdetector`、`envmanagerlogic`、`setuporchestrator`、`setupstate`、`repairplan`、`packagekitservice`、`helperclient`、`wizardlogic`、`xmlbuilder`、`osidentity`、`capabilitytable`、`settingslogic`、`vmorganization`、`errorl10n`。
- 旧 `tests/test_createwizard.cpp`（widgets 冒烟）与 `tests/test_storage_iso_view.cpp` 暂留至 P7 删除旧页时同步移除；其语义已由新控制器测试 + QML 结构断言覆盖。
- 未提交 git；未做真机点验、真实 PackageKit/polkit 授权链路与亮/暗截图基线（见 §6）。

## 2. C++（src/view、src/main_qml.cpp、CMake）

| 文件 | 变更 |
|---|---|
| `src/view/envcontroller.h/.cpp`（新） | context property `EnvCtl`。属性：`cards/cardCount/greenCount/yellowCount/redCount/missingCount/envReady/loaded/summaryText/badgeText/hostText/missingTitles/installListText`、`detecting/busy/canInstall/canRepair/canCancel`、`progressVisible/progressPercent/progressText/stageKey/stageText/statusMessage/noticeText/errorText`、`bannerKind/bannerText/bannerVisible/logs/logText`、`precheckVisible/precheckBlocked/precheckBlockReason/precheckExplain/precheckSummary/precheckCanDeleteData/precheckCanPurgeConfig`、`packageStatus/helperStatus`。检测：`refresh()` 用 `QtConcurrent::run` 跑 `EnvDetector::detectLocal()/hostInfoLocal()`，`libvirtCards` 由 `LibvirtService::snapshotReady/connectionChanged` 推导（libvirtd/default 网络/default 池，含未连接/无快照中间态）；合并九卡按 `Card` 枚举序，`envmanagerlogic::buildViews/summaryText/hostText/passDetail` 统一文案。联动：`updateShell()` 将 `envReady/envMissingCount` 写到 `ShellState`。订阅 `SetupOrchestrator` 全部信号（stage/progress/error/reboot/relogin/completed/setupNotice/state/repair*/uninstall*）、`PackageKitService` 5 信号（progress/package/details/finished/error）、`HelperClient::finished`。Q_INVOKABLE：`refresh/install/repair/repairPackages/cancel/resume/runCardAction/requestUninstall/dismissUninstall/dismissBanner/confirmUninstall`；`errorl10n::translate` 映射错误，取消/授权取消走中性提示；测试/嵌入钩子 `setLocalOverride/clearLocalOverride/applyLibvirtCards`。 |
| `src/view/wizardcontroller.h/.cpp`（新） | context property `WizardCtl`。属性：`step/configType/isoPath/isoLater/isoNeedsImport/isoHint/detectedOsLabel/os/osOptions/osLabel/firmwareLabel/osHint`、`name/folder/folders/pools/poolName/poolFreeGiB/poolHint/diskFormat`、`vcpu/memoryMiB/diskGiB/videoModel/vcpuMin/vcpuMax/memoryMinMiB/memoryMaxMiB/diskMinGiB/hostText/startAfterCreate/summaryText`、`errorText/creating/progressVisible/progressPercent/progressText`。`reset()` 复位并加载 `vmorg` 文件夹与 `snapshotReady` 池列表（`settingslogic::resolveDefaultPool` 默认池回退）；`setIsoPath` 用 `wizardlogic::needsImportForQemu` + `osidentity::detectFromIso` 自动识别并回填 OS；`setOs` 应用 `xmlbuilder::defaultsFor` + `wizardlogic::limitsFor` 上下限；`osHint` 用 `capabilitytable::firmwareSupport` 检查 OVMF/swtpm（Win11 提示 UEFI+TPM）；`validateStep(0..5)` 逐项校验（名称/重复/文件夹存在/池有效/空间/系统约束）；`next/back/goStep/cancel/create`；`create()` 下发 `LibvirtService::createDomain(CreatePlan)`（`importIso/start/volumeName`），`domainCreated` 失败用 `errorl10n` 停留当前步，成功写 `vmorg` 文件夹归属、`ShellState::openVmTab(domain)` 选中并打开 VM 标签、`refresh()`；`importProgress` 驱动进度；测试钩子 `setHostOverride`。 |
| `src/main_qml.cpp` | 创建 `HelperClient`、`PackageKitService`、`SetupOrchestrator`（stateDir=`AppDataLocation`，`mkpath`）；创建注入 `EnvCtl`、`WizardCtl`；加载后 `envController.refresh()`，`config.autoResumeSetup()` 时 `envController.resume()`。 |
| `src/CMakeLists.txt` | `VIEW_SOURCES` 追加 `view/envcontroller.cpp/.h`、`view/wizardcontroller.cpp/.h`。 |

## 3. QML（src/qml）

| 文件 | 变更 |
|---|---|
| `pages/EnvManagerView.qml`（新） | 头部 `envSummaryBadge`/`envRefreshButton`/`envInstallButton`；重启/重登横幅 `envBanner` + `envBannerRecheckButton`/`envBannerDismissButton`；`envSummaryText`/`envHostText`；3×3 `envCardGrid` Repeater `CheckCard`（`envCard_<key>`、动作按钮 `envCardAction_<key>`，九卡文案 QML `qsTr` 映射，中文源与 `envmanagerlogic` 对齐）；`envCardsEmpty`；`InstallPanel`；`CollapsibleHelp`；卸载预检遮罩 `envUninstallOverlay`（`envUninstallSummary`/`envUninstallBlocked`/`envUninstallDeleteData`/`envUninstallPurgeConfig`/`envUninstallCancel`/`envUninstallConfirm`）。 |
| `components/CheckCard.qml`（改） | 升级为三态卡片：`state/stateText/guidance/actionLabel/actionEnabled/actionObjectName` + `actionTriggered` 信号；三态圆点（Tokens.success/warning/danger）、状态徽标、detail/guidance 自动换行、可选动作按钮 `D.Button`；保留 `ok` 兼容。 |
| `components/InstallPanel.qml`（新） | `envInstallPanel`：`envInstallTitle`（六包清单）、`envRepairButton`/`envRepairPackagesButton`/`envUninstallButton`、`envInstallHint`、`envStageText`/`envCancelButton`/`envProgressTrack`/`envProgressFill`/`envProgressText`、`envNoticeText`/`envErrorText`/`envPackageStatus`、`envLogToggle`/`envLogBox`/`envLogText`。 |
| `dialogs/CreateWizard.qml`（新） | `D.DialogWindow` 900×680 `createWizard`：6 步 `wizardStep_0..5`；`Loader` 按 `WizardCtl.step` 切步骤；`wizardError`；`wizardProgressPanel`/`wizardProgressTrack`/`wizardProgressFill`/`wizardProgressText`；`wizardBack`/`wizardCancel`/`wizardNext`（最后一步「完成」、创建中禁用并显示「创建中…」）；`openFor()`；`onClosing` 创建中拦截/关闭回传 `cancel()`；`onCreated` 程序化隐藏；步骤 `Component` 放入隐藏 `compStore`（D.DialogWindow content 列表限制，同 P3）。 |
| `wizard/steps/TypeStep.qml`（新） | `wizardTypeStep`：`wizardTypeTypical`/`wizardTypeCustom` 检查态与说明。 |
| `wizard/steps/MediaStep.qml`（新） | `wizardMediaStep`：`wizardIsoPath`（文本变更同步 `WizardCtl.isoPath`）、`wizardIsoLibrary`（`IsoCtl.entries` 选择）、`wizardLaterIso`（稍后安装）、`wizardIsoHint`、`wizardDetectedOs`。 |
| `wizard/steps/OsStep.qml`（新） | `wizardOsStep`：`wizardFirmwareBadge`、`wizardOsHint`、10 个 OS 按钮 `wizardOs_<id>`（`checked` 当前选项）。 |
| `wizard/steps/LocationStep.qml`（新） | `wizardLocationStep`：`wizardName`、`wizardFolder`（未分类+文件夹）、`wizardPool`（默认池回退）、`wizardDiskFormat`、`wizardPoolHint`。 |
| `wizard/steps/HardwareStep.qml`（新） | `wizardHardwareStep`：`wizardHostText`、`wizardVcpu`/`wizardMemory`/`wizardDisk` SpinBox（范围来自控制器 limits）、`wizardNetworkText`、`wizardVideo`（仅 `configType === "custom"` 显示）。 |
| `wizard/steps/SummaryStep.qml`（新） | `wizardSummaryStep`：`wizardSummary`（12 行配置复核）、`wizardStartNow` 开关。 |
| `WorkspaceTabs.qml`（改） | 新增 `envPageComp`（`EnvManagerView`）；`toolComponent("env")` 路由到环境管家（替换 P1 占位）。 |
| `LibraryPanel.qml`（改） | `libToolEnv` 文案随 `EnvCtl.loaded` 显示 `环境管家 (%1/%2)`（如 `环境管家 (8/9)`）。 |
| `HomeView.qml`（改） | `envStripText` 追加缺失项标题摘要（`EnvCtl.missingTitles`）；`envOpenManagerButton` 先 `EnvCtl.refresh()` 再 `Shell.openToolTab("env")`。 |
| `AppShell.qml`（改） | 挂载 `CreateWizard`（`createWizardHost`）；`Connections` 接 `onWizardRequested`→`createWizard.openFor()`、`onEnvInstallRequested`→`EnvCtl.refresh()+install()`、`onToolTabRequested("env")`→`EnvCtl.refresh()`。 |
| `qml.qrc` / `components/qmldir`（改） | 纳入 `EnvManagerView`、`InstallPanel`、`CreateWizard`、6 个向导步骤；`qmldir` 增 `InstallPanel`。 |

## 4. 测试与翻译

- `tests/test_envcontroller.cpp`（新，`QTEST_GUILESS_MAIN`，`kvm-assistant-test-envcontroller`，测试名 `envcontroller`）：
  1. `test_cardsAndCounts`：九卡合并/顺序/字段/计数（8 绿 1 红）/summary/badge/host/缺失标题/`ShellState` 同步；全绿路径；F1 `/dev/kvm` 缺失无动作按钮与加组文案差异；黄色 Relogin 项修复建议/动作。
  2. `test_libvirtDerivedCards`：未连接三红 → 已连接无快照（黄等待）→ `snapshotReady`（default 网络绿、池未自启黄）→ 断连详情透出。
  3. `test_installRepairSignalsAndLogs`：安装下发/stage S1/进度/`errorl10n` 权限不足/取消中性提示/修复进度与失败 notes/修复软件包/重启+重登横幅/`setupNotice`/`completed` 完成态与日志。
  4. `test_packageHelperAndUninstall`：PackageKit 5 信号 → `packageStatus`/日志；HelperClient 3 结果 → `helperStatus`；卸载预检阻塞（运行中域）与取消；合法预检确认下发 `uninstall` args 与收尾。
  5. `test_rejectionsAndCardActions`：无编排器拒绝、手动项卡片动作拒绝。
- `tests/test_wizardcontroller.cpp`（新，`QTEST_GUILESS_MAIN`，`kvm-assistant-test-wizardcontroller`，测试名 `wizardcontroller`）：
  1. `test_defaultsAndValidation`：默认值/默认池回退/宿主与 osOptions/步骤前进与 ISO 校验停留/稍后安装/Win11 固件与限制/回看/重名与空名/摘要/自定义。
  2. `test_isoDetectAndCreate`：ISO 自动识别 Windows 11 + UEFI + 导入提示；6 步完成下发 `createDomain` 参数（名称/池/卷/ISO/importIso/start/configType/folder）；创建中幂等；`importProgress`；失败 `errorl10n` 权限不足停留重试；成功写 `vmorg` 归属、`ShellState` 打开 VM 标签与 `openVmTab`。
  3. `test_spaceAndFolderValidation`：空间不足/未知文件夹/无效 ISO。
  4. `test_legacyOsLimits`：Win98 BIOS/1 核/1 GiB/磁盘 >128 校验与修正；自定义/典型复位。
  5. `test_resetAndCancel`：取消下发与 reset 清空。
- `tests/test_qml_matrix.cpp`（改）：新增 `test_envManagerPage`（九卡 `envCard_<key>`/状态/文案/动作按钮、头部徽标、库/主页/Shell 联动、阶段进度、重启/重登横幅、修复/日志、卸载遮罩阻塞与取消、全绿恢复）；新增 `test_createWizard`（6 步 stepper 计数与禁用态、典型/自定义切换、空 ISO 校验、Win11 按钮 + UEFI/TPM 提示、空名校验、文件夹/默认池、宿主/硬件/高级项显隐、摘要一致性、创建进度/失败重试/成功关闭并打开 VM 标签与 `vmorg` 归属）；`test_tabsRules` 中工具 `env` 断言由 `toolPlaceholder` 更新为 `envManagerView`；initTestCase 注入 `EnvCtl`/`WizardCtl` 与默认全绿本地覆盖（避免测试触发真实探测）。**Passed**（12 测试槽，含 init/cleanup 14 项）。
- `tests/CMakeLists.txt`（改）：qml 分支 `qml-matrix` 源追加 `envcontroller.cpp`、`wizardcontroller.cpp`；新增 `envcontroller`、`wizardcontroller` 测试目标（`XDG_DATA_HOME/XDG_CONFIG_HOME` 各自临时目录隔离）。
- 翻译：`lupdate -no-obsolete src/qml` 抽取 602 条（+116）；`tests/fill_p1_en.py` 追加 P5 环境管家/卸载/向导/九卡映射词表并幂等填充 → **602 条 / 0 unfinished、占位符 0 不匹配**；`lrelease` 602 finished。

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 构建（-j1） | 成功，`kvm-assistant-qml` / `qml-matrix` / `envcontroller` / `wizardcontroller` 链接通过 |
| `--smoke` 离屏 | `[QML] AppShell loaded, backend=qml`，exit 0 |
| `envcontroller` | **Passed**（5 用例） |
| `wizardcontroller` | **Passed**（5 用例） |
| `qml-matrix` | **Passed**（12 测试槽，新增 `test_envManagerPage`/`test_createWizard`） |
| qml 后端 ctest | 59 项：**58 通过**；仅既有基线 `libvirtwrite` 失败 |
| widgets 后端（build-1.4.1） | 53 项：**52 通过**；仅既有基线 `libvirtwrite` 失败 |
| qmllint | 新增/改动 QML **0 error**（DTK `qmltypes` 缺失仅产生 unresolved-type 警告，与 P3/P4 相同） |
| 禁色值门禁 | `python3 tests/check_no_hardcoded_colors.py src/qml` 通过 |
| en.ts / lrelease | 602 条 / 0 unfinished / 占位符 0 不匹配 / 602 finished |

## 6. 已知风险与待办

- **运行时新坑（已固化）**：`D.DialogWindow` 的 `content` 列表不能放 `Connections`（非 visual item，报 `Cannot assign object to list property "content"`）→ 移入隐藏 `Item`（同 P3 的 Component 约定）；Qt Quick Controls `SpinBox` 无 `suffix` 属性（widgets 才有）→ 单位改旁置 `Text`；QML 调用 Q_PROPERTY WRITE setter（`WizardCtl.setIsoPath(...)`）会报 `is not a function`（仅 `Q_INVOKABLE`/slot 可调）→ 改为属性赋值 `WizardCtl.isoPath = ...`；QML `Text.type`/DTK 未导入等仍需 `--smoke` 才暴露；`EnvController` 的 `errorl10n` 取消判定不能对通用编排消息套用 `PackageKitService::isAuthorizationDenied`（否则 `Permission denied` 被误判为中性取消）。
- **待 P7 英文全量回归**：九卡标题/三态/通过项复述/修复建议/动作标签、卸载遮罩与向导全部步骤文案已进 `en.ts` 并由 QML `qsTr` 承载；`envdetector` 动态 detail（`env.detector` context）与控制器/C++ 中文状态消息（`rejected/notice/stage` 等）仍按 P3/P4 现状未接入 en.ts（需 P7 全量抽取+上下文整合）；本轮未做英文模式布局截图。
- **未做真机/授权链路**：无显示与无 libvirtd/真实 PackageKit/polkit 环境，真实九项全绿路径、PackageKit 安装/授权弹窗与卸载实际系统操作未执行（测试通过信号模拟与空依赖编排器验证逻辑/下发，严禁在测试触发系统写操作）；亮/暗基线图、长文案英文截断检查未做。
- 遗留：旧 widgets `EnvManagerPage`/`CreateWizard` 与 `test_createwizard.cpp`/`test_storage_iso_view.cpp` 保留至 P7；`EnvManagerView` 的安装按钮 UI 点击触发真实编排逻辑未在离屏测试中点击（控制器测试覆盖 `install()` 下发，QML 测试覆盖信号驱动的面板/横幅/卡片展示）。
- 下一步：**P6 控制台 QML 化**（SpiceDisplaySession/SpiceDisplayItem/ConsoleController/ConsoleView/ConsoleToolbar，复用 PowerMenu/MediaPickerPopup，接入 §7.3 控制台与电源断言）。
