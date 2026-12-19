# KVM 助手 2.0.0 P4（存储池 + ISO 镜像库 + 公共 ISO 选择弹层）交付说明

日期：2026-12-17 · 阶段：P4（实施计划 288-315 行）· 版本：**保持 1.4.1**（2.0.0 留 P7 切默认时 bump）

## 0. 结论

P4 全部落地并通过离屏验证：新增「存储池」与「ISO 镜像库」两个工具标签（`WorkspaceTabs` 工具页单例路由，库底部/查看菜单/主页入口复用）；存储池页含搜索/排序/★收藏置顶、主从布局、容量条、卷表、默认池设置、新建目录池与删除确认；ISO 库含来源 chips（全部/收藏/最近/Windows/Linux/扫描目录/池内·池）、搜索/排序、详情与 SHA-256 计算、插入虚拟机/弹出、导入到池、未用清理确认；公共 `MediaPickerPopup` 复用 `console::collectIsoCandidates/filterIsoCandidates/canChangeMedia` 提供目标虚拟机门控与 ISO 选择；`IsoImportDialog` 承载导入/下载双模式。新增 `StorageController`（`StorageCtl`）、`IsoController`（`IsoCtl`）+ 4 文件 QML；新增 `test_storagecontroller.cpp`（4 用例）、`test_isocontroller.cpp`（5 用例），`test_qml_matrix.cpp` 增 `test_storageToolPage`/`test_isoToolPage` 覆盖工具标签单例与 `MediaPickerPopup`。`src/base` 业务逻辑未改，`src/console` 7 项未提交改动完好，widgets 后端零行为变化（仅既有 `libvirtwrite` 基线失败）。

## 1. 边界（未触碰）

- 未改 `src/base`、`src/console`、`src/ui` 任何文件；只读复用 `poolpolicy`/`isolibrary`/`importlogic`/`downloadlogic`/`isodownloader`/`mirrorlogic`/`settingslogic`/`errorl10n`/`console::isocontrol` 等价函数。
- 不碰 widgets 后端旧 ISO/存储页（保留至 P7）；旧 `tests/test_storage_iso_view.cpp`（widgets 源码级断言）暂留，待 P7 删除旧页面时一并移除；其语义已由新控制器测试 + QML 结构断言等价覆盖。
- 未提交 git；未做真机点验与亮/暗截图基线（见 §6）。

## 2. C++（src/view、src/main_qml.cpp、CMake）

| 文件 | 变更 |
|---|---|
| `src/view/storagecontroller.h/.cpp`（新） | context property `StorageCtl`。属性：`pools`（name/path/active/autostart/capacityGiB/availableGiB/usedGiB/usagePercent/volumeCount/referencedCount/isDefault/favorite/usageSummary/deleteBlocker）、`poolCount`、`loaded`、`selectedName`(WRITE→`select`)、`selected`、`volumes`、`defaultPool`、`favorites`、`statusMessage`。订阅 `poolsReady/operationFinished/readFailed`；`applyPools` 用 `settingslogic::resolveDefaultPool`（会话内 `setDefaultPool` 优先）；Q_INVOKABLE：`refresh/select/toggleFavorite/createPool/deletePool/deleteBlocker/deleteConfirmText/setDefaultPool`；校验走 `poolpolicy::nameError/pathError/deleteBlocker`；操作成功后在 `onOperationFinished` 写状态并 `requestPools()` 刷新（不回写 `refresh()` 以免覆盖状态文案），失败 `errorl10n::translate` + `actionRejected`；QSettings `storage/favoritePools`；信号 `poolsChanged/selectedChanged/defaultPoolChanged/favoritesChanged/statusMessageChanged/actionDispatched/actionRejected`。 |
| `src/view/isocontroller.h/.cpp`（新） | context property `IsoCtl`。属性：`entries`（全量 view map）、`visibleEntries`、`chips`（all/favorite/recent/windows/linux/dir/`pool:<name>` 带计数）、`entryCount`、`loaded`、`sourceFilter/query/sortBy`（recent/name/size，WRITE 即重算）、`selectedPath`(WRITE→`select`)、`selected`、`targets`（name/stateKey/known/hasCdrom/canChangeMedia/mountedIso）、`pools/poolNames/defaultPool/favorites/statusMessage`、`sha256/sha256State`(idle/working/done/error)、`importing/importPercent`、`downloading/downloadPercent/downloadText`。订阅 `poolsReady/snapshotReady/domainDetailReady/importProgress/isoImported/operationFinished/readFailed`。`scanDirs()` 合并 `isolibrary::defaultScanDirs()` + `appconfig.isoScanDirs()` + QSettings `iso/extraDirs`（`setScanDirsOverride` 供测试/嵌入）；缓存 `m_entriesCache/m_visibleCache/m_chipsCache/m_selectedCache`；详情缓存 `DetailCache` + `m_mounted`。Q_INVOKABLE：`refresh/setSourceFilter/setQuery/setSortBy/select/toggleFavorite/importIso/downloadFromUrl/cancelDownload/computeSha256/refreshTargets/mediaCandidates/insertIso/ejectIso/mountedDomain/cleanupCandidates/deleteIsoVolume`。导入校验空/不存在/池空/池不存在/在导入中/重复；下载校验 `downloadlogic::isSupportedUrl`、64 位十六进制 SHA、`aria2c` 可用性；下载完成 `isoImported` 成功清理临时文件并提示；`console::collectIsoCandidates/filterIsoCandidates/canChangeMedia` 提供弹层候选与门控；SHA-256 用 `QtConcurrent::run` + `QFutureWatcher` + `QCryptographicHash`（过期结果丢弃）；QSettings `iso/favorites`、`iso/recent`（`path\tsecs`）。 |
| `src/main_qml.cpp` | 创建并注入 `StorageCtl`、`IsoCtl` 两个 context property。 |
| `src/CMakeLists.txt` | `VIEW_SOURCES` 追加 `view/storagecontroller.cpp/.h`、`view/isocontroller.cpp/.h`。 |

## 3. QML（src/qml）

| 文件 | 变更 |
|---|---|
| `pages/StorageView.qml`（新） | 主从布局：左列 `poolSearch`/`poolSort`/`poolList`（`poolRow_<name>` 收藏★ + 活动徽标 + 可用容量）；右列详情（`storageEmpty`、`poolDetailName`、`poolUsageText`/`poolUsageTrack`/`poolUsageBar`、`FormGrid` 卷数量/可用空间/新建虚拟机说明、`poolSetDefaultButton`/`poolFavoriteButton`/`poolDeleteButton`、卷表 `poolVolumeRow_<name>` 与 `poolVolumeUsedBy_<name>`、空态）；新建目录池遮罩 `newPoolOverlay`（`newPoolName/newPoolPath/newPoolError/newPoolCancel/newPoolOk`）；`ModalConfirm` 删除确认（`poolDeleteConfirmMask`，先 `deleteBlocker` 有阻止则直接调 `deletePool` 显示原因不开确认）。 |
| `pages/IsoLibraryView.qml`（新） | 来源 chips（`isoChip_<key>`）、`isoSearch`、`isoSort`、`isoEntryList`（`isoEntry_<index>`，含文件名/大小/分类/已挂载/收藏★）；详情（`isoDetailName`、`isoMountedBadge`、`isoCategoryBadge`、`isoDetailPath/Source/LastUsed/Sha`、`isoShaButton`）；动作（`isoInsertButton`→弹层、`isoEjectButton`、`isoFavoriteButton`、`isoImportToPoolButton`、`isoCleanupButton`→`isoCleanupNotice`/`isoCleanupConfirmMask`）；进度条 `isoProgressBanner`（导入/下载共用、`isoCancelDownloadButton`）；内嵌 `MediaPickerPopup`、`IsoImportDialog`。 |
| `dialogs/IsoImportDialog.qml`（新） | `D.DialogWindow` 560×380，`mode: import|download`；`openFor(mode, initialPath)` 设模式/字段/默认池索引；导入表单（`isoImportPath`/`isoImportPool`）；下载表单（`isoDownloadUrl`/`isoDownloadSha`/`isoDownloadName`）；`isoImportError`；`isoImportCancel`/`isoImportOk` 调 `IsoCtl.downloadFromUrl/importIso`，返回问题串留窗显示、空则关闭。 |
| `components/MediaPickerPopup.qml`（新） | 公共 ISO 选择弹层（`visible:false; z:70`）：左侧目标虚拟机 `mediaTarget_<name>` + `mediaTargetReason_<name>`（无光驱/状态不可换介质），右侧 `mediaSearch` + `mediaIsoList`（`mediaIso_<index>`），底部 `mediaPickerCancel`/`mediaInsertButton`；`openFor(path)` 默认选首个 `canChangeMedia` 目标并 `refreshTargets()`；插入调 `IsoCtl.insertIso`，失败 `mediaPickerError` 留窗。 |
| `WorkspaceTabs.qml`（改） | 工具 Loader `sourceComponent: root.toolComponent(root.currentToolId())`：`iso`→`isoPageComp`（IsoLibraryView）、`storage`→`storagePageComp`（StorageView）、其余→`toolPageComp` 占位；保留工具标签单例语义。 |
| `LibraryPanel.qml`（改） | 底部 `libToolIso`/`libToolStorage` 带数量（`ISO 库 (%1)`/`存储池 (%1)`）。 |
| `AppShell.qml`（改） | `Connections` 接 `onToolTabRequested(toolId)`：iso/storage 时调 `IsoCtl.refresh()`/`StorageCtl.refresh()`。 |
| `MenuBar.qml`（改） | 查看菜单增 `viewHome/viewEnv/viewIso/viewStorage/refresh` 项；`dispatch` 接 `openToolTab("iso"/"storage"/"env")`、`activateTab("home")` 与统一步刷新 `Vm/IsoCtl/StorageCtl`。 |
| `qml.qrc`（改） | 纳入 StorageView、IsoLibraryView、MediaPickerPopup、IsoImportDialog。 |

## 4. 测试与翻译

- `tests/test_storagecontroller.cpp`（新，`QTEST_GUILESS_MAIN`，`kvm-assistant-test-storagecontroller`，测试名 `storagecontroller`）：`test_poolsAndSelection`、`test_createAndDeletePool`、`test_defaultAndFavorites`、`test_poolsUpdateSelection`（含池字段/usageSummary/选中回退、poolpolicy 拒绝与 trim、dispatch、删除阻止、默认池、收藏持久化、readFailed 文案）。
- `tests/test_isocontroller.cpp`（新，`QTEST_GUILESS_MAIN`，`kvm-assistant-test-isocontroller`，测试名 `isocontroller`）：`test_scanFilterSortFav`、`test_selectionAndSha`、`test_importAndCleanup`、`test_downloadValidation`、`test_mediaTargetsAndInsertEject`（扫描/筛选/排序/收藏、SHA-256 计算、导入进度与清理、下载校验与 aria2c 缺失、光驱门控/插入/弹出）。
- `tests/test_qml_matrix.cpp`（改）：新增 `test_storageToolPage`（工具标签单例、池列表/详情/容量条/卷表/新建/删除确认）与 `test_isoToolPage`（chips 计数、筛选、收藏、SHA-256、MediaPickerPopup 门控与插入、弹出、导入对话框校验与导入、下载对话框校验），共 12 用例 **Passed**；旧 `test_configDialog/test_snapshotManager` 等保持通过。
- `tests/CMakeLists.txt`（改）：qml 分支新增 `storagecontroller`、`isocontroller` 测试目标（`XDG_DATA_HOME/XDG_CONFIG_HOME` 指向 build 临时目录隔离 QSettings）；`kvm-assistant-qml-matrix` 源追加两个控制器。
- 翻译：`lupdate -no-obsolete` 抽取 486 条（+132），`tests/fill_p1_en.py` 追加 P4 中→英词表并幂等填充 → **486 条 / 0 unfinished、占位符 0 不匹配**；`lrelease` 486 finished。
- 门禁：`tests/check_no_hardcoded_colors.py src/qml` 通过；`qmllint` 8 个新增/改动 QML 0 error。

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 构建（-j1） | 成功，`kvm-assistant-qml` / `qml-matrix` / `test-storagecontroller` / `test-isocontroller` 链接通过 |
| `--smoke` 离屏 | `[QML] AppShell loaded, backend=qml`，exit 0 |
| `storagecontroller` | **Passed**（4 用例） |
| `isocontroller` | **Passed**（5 用例） |
| `qml-matrix` | **Passed**（12 用例，含新增 2 用例） |
| qml 后端 ctest | 57 项：**56 通过**；仅既有基线 `libvirtwrite` 失败 |
| widgets 后端（build-1.4.1） | 53 项：**52 通过**（`isolibrary` 首跑 flaky、单跑通过）；仅既有基线 `libvirtwrite` 失败 |
| qmllint / 禁色值 / en.ts | 0 error / 通过 / 486 条 0 unfinished、lrelease 486 finished |

## 6. 已知风险与待办

- **运行时新坑（已固化）**：QML/JS 无 `String.prototype.trimmed()`，只能用 `.trim()`（`StorageView` 初版误写导致 TypeError 连锁使 `viewPools` 为空）；`Layout.tooltip` 附加属性不存在（qmllint 不报、运行时报 `Cannot assign to non-existent property`），只能靠 `--smoke` 暴露；`FormGrid/FieldRow` 内控件必须显式声明 `id` 才能被同文件函数引用（仅 `objectName` 时 `openFor()`/`openCreate()` 报 `ReferenceError: xxx is not defined`）；`qBound<qint64>` 需显式 `qint64(0)/qint64(100)` 防重载歧义；`operationFinished` 成功刷新不能用 `refresh()` 覆盖状态文案，需 `requestPools()` 单独刷新；`QFile::setFileTime` 在本环境返回 false，测试用 QSettings 预置 `iso/recent` 替代；aria2c 缺失用 `PATH` 指向空目录模拟；`console` 命名空间函数直接为 `console::xxx`（无 `isocontrol` 嵌套）。
- **亮/暗基线截图未做**：容器无显示环境，待有桌面环境用 `qml_theme_probe` 补 ISO/存储池场景。
- 真机点验（新建/删除池落盘、默认池切换、ISO 导入/下载/挂载/弹出）受无 libvirtd/显示环境限制未做。
- 遗留：旧 `tests/test_storage_iso_view.cpp` 保留至 P7；`src/qml/pages/IsoLibraryView.qml` 的 `清理未用` 阈值暂固定 90 天（对应 `IsoCtl.cleanupCandidates(90)`）；菜单「环境管家」仍为占位（待 P5）。
- 下一步：**P5 环境管家 + 新建向导**（按实施计划后续小节推进）。
