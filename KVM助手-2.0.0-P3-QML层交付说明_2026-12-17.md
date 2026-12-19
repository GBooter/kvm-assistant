# KVM 助手 2.0.0 P3（虚拟机设置 硬件/选项 + 快照管理器）交付说明

日期：2026-12-17 · 阶段：P3（实施计划 261-290 行）· 版本：**保持 1.4.1**（2.0.0 留 P7 切默认时 bump）

## 0. 结论

P3 全部落地并通过离屏验证：原配置窗六分节语义完整落入「硬件 / 选项」双页签（13 个子页）；快照管理器独立成窗，含递归快照树、创建/回滚/删除（带二次确认）与快照门控；新增 2 个控制器（`ConfigController`、`SnapshotController`）+ 事务层迁移到 `src/view/`；新增对象树断言覆盖【方案】§7.3 第 6~7 项，`qml-matrix` **Passed**、`configcontroller` 全部用例 **Passed**。`src/base` 业务逻辑未改，`src/console` 7 项未提交改动完好，widgets 后端零行为变化（仅既有 `libvirtwrite` 基线失败）。

## 1. 边界（未触碰）

- 未改 `src/base` 业务逻辑（仅 P1 既有 `appconfig.cpp/.h`）；只读复用 `vmconfiglogic`/`snapshotlogic`/`sharelogic`/`domaincopy`/`capabilitytable`。
- 未碰 `src/console` 未提交改动；未改 `src/ui`（widgets 1.4.1 原设置窗与 `configtransaction` 原样保留，回退路径完整；`ConfigController` 独立）。
- 未提交 git；未做真机点验与亮/暗截图基线（见 §6）。

## 2. C++（src/view、src/main_qml.cpp、CMake）

| 文件 | 变更 |
|---|---|
| `src/view/configtransaction.h/.cpp`（新） | 从 `src/ui/configtransaction.*` 迁移的副本（含头注释标注 P3 来源），语义不变：`setApplied/setPending/revert/markApplied/isDirty/dirtyKeys/previewText/pendingValue/appliedValue/hasKey`；`previewText()` 格式 `label：applied → pending`，无修改返回「无未应用修改」。 |
| `src/view/configcontroller.h/.cpp`（新） | context property `ConfigCtl`。属性：`domain/loaded/stateKey/stateText/isShutoff/coldBlocked/detail/disks/nics/pools/snapshots/bootDevices/videoModels/nicModels/hostCores/hostMemoryMiB`（未 loaded 时 `detail` 返回空 map）；事务属性 `dirty/previewText/pendingVcpu/pendingMemory/pendingVideo/pendingNote/pendingAutostart/pendingBootOrder`；快照门控 `snapshotAllowed/snapshotGateReason/snapshotCount`；共享 `spiceFolder/smbFolder/smbUrl/cloneRequiredGiB/statusMessage`。 |
| 同上（行为） | `openConfig(domain)` 清状态并请求 detail/snapshots/pools；`closeConfig/reload`；`setPending*` + `moveBootDevice(index, delta)`；`applyChanges()` 校验（`vmconfiglogic::computeError/bootOrderError/videoModelError`）后按序下发 `applyComputeConfig/setVideoModel/setBootOrder/setNote/setAutostart` 并 `markApplied`，失败 emit `applyRejected(problem)` 保持 dirty；`discardChanges()`；即时动作 `addDisk/removeDisk/resizeDisk`（`capabilitytable::resizeRule` 门控，字节下发）/`migrateDisks/insertMedia/ejectMedia/addNic`（`nicError` + 网络非空）/`removeNic/connectNat/connectHostOnly/probeSnapshot/cloneDomain`（`domaincopy::requiredGiB`，空池自动选池）/`exportDisks/sendCad`；共享文件夹 `setSpiceFolder/setSmbFolder/validateFolder`；`setProbeOverride`（测试/演示）。订阅 `domainDetailReady/snapshotsReady/poolsReady/operationFinished/readFailed`。 |
| `src/view/snapshotcontroller.h/.cpp`（新） | context property `SnapshotCtl`。属性：`domain/loaded/tree/count/selectedName/selected/stateKey/active/gateAllowed/gateReason/canIncludeMemory/statusMessage`；`openSnapshots/closeSnapshots/refresh/select/createSnapshot/revertWarning/deleteWarning/revertSnapshot/deleteSnapshot/probeSnapshot`；`onSnapshotsReady` 用 `snapshotlogic::buildTree` 建树并默认选中 current；创建前 `nameError` + 门控校验，失败 emit `createRejected`；订阅与 `ConfigController` 同契约。 |
| `src/main_qml.cpp` | 创建并注入 `ConfigCtl`、`SnapshotCtl` 两个 context property。 |
| `src/CMakeLists.txt` | `VIEW_SOURCES` 追加 configtransaction / configcontroller / snapshotcontroller 六文件。 |

## 3. QML（src/qml）

| 文件 | 变更 |
|---|---|
| `components/FormGrid.qml`（改） | 修复 `ColumnLayout` 内包 `Item { default property alias fields }` 导致布局不生效：改为 `ColumnLayout` 直接承载子项（`objectName:"formGrid"`、`rowGap`、`spacing`）。 |
| `components/FieldRow.qml`（改） | 新增 `labelWidth:100`，标签 `Layout.preferredWidth: root.labelWidth`；值槽改 `ColumnLayout` 自适应宽。 |
| `components/ModalConfirm.qml`（新） | 对话框内嵌确认遮罩（`visible:false; z:50`），`namePrefix` 派生固定 objectName（`<prefix>`/`Title`/`Message`/`Cancel`/`Ok`），`titleText/message/confirmText/danger/open()/close()`，信号 `accepted/rejected`。替代 `ConfirmDialog`（见 §5 坑）。 |
| `components/SnapshotTree.qml`（新） | 递归树扁平行（Q3 自建）：根「你在这里（当前状态）」+ 节点 `snapshotNode_<name>`（缩进 depth×18、展开箭头 `snapshotToggle_<name>`、当前标记、时间）；`nodes/selectedName/expanded/rows`、信号 `selected(name)`、`toggle/rebuild`。 |
| `sections/ComputeSection.qml`（新） | 内存/CPU 双模式（`mode:"memory"|"cpu"`）：SpinBox `memorySpin`（256..hostMemoryMiB 步进 256）或 `vcpuSpin`（1..hostCores），写 `pendingMemory/pendingVcpu`；摘要 `computeSummary` + 状态徽标 `badgeState()`。 |
| `sections/DiskSection.qml`（新） | 硬盘/CD-DVD 双模式：`diskList`/`cdromList`（`configDiskRow_<target>`）、空态 `diskEmptyText`、加盘（池选择 + 容量）、扩容 +8GiB、迁移、删除（先确认）、CD/DVD 插入/弹出/打开 ISO 库；`diskSectionStatus`。 |
| `sections/NetworkSection.qml`（新） | `connectNatButton/connectHostOnlyButton/bridgeButton(禁用)`、网卡表 `configNicRow_<mac>`、新增（型号 `nicModelCombo` + 网络 + MAC）/移除、`networkStatus`。 |
| `sections/BootSection.qml`（新） | 引导顺序列表 `bootDevice_<index>` + 上移/下移 `bootUp_/bootDown_`（`moveBootDevice`），设备名本地化（硬盘/CD-DVD/网络 (PXE)/软驱）、固件信息、顺序摘要。 |
| `sections/DisplaySection.qml`（新） | 显卡型号 `videoModelCombo`（`videoModels`）+ SPICE 监听端口文本 + 缩放说明。 |
| `options/GeneralOption.qml`（新） | 名称/备注（`pendingNote`）/存储池、克隆（`cloneNameField` + `cloneLinkedSwitch` + `cloneButton` 仅关机可用）、导出磁盘（`exportButton`）。 |
| `options/PowerOption.qml`（新） | 关机/强制关机按钮（走 `Shell.invokePowerAction`）+ 开机自启开关 `autostartSwitch`（绑定 `pendingAutostart`，防循环）。 |
| `options/SnapshotOption.qml`（新） | 门控横幅 `snapshotGateBanner`、最近 5 个快照 `snapshotOption_<name>`/空态、`openSnapshotManager`（→`Shell.snapshotRequested`）、`probeSnapshotOption`。 |
| `options/ShareOption.qml`（新） | SPICE 共享目录 / SMB 共享目录输入 + 保存（先 `validateFolder` 校验）+ SMB 地址展示 + `shareStatus`。 |
| `options/ToolsOption.qml`（新） | 客机工具状态徽标（未安装）、版本、安装/检查按钮、提示文案（占位）。 |
| `options/AdvancedOption.qml`（新） | 发送 Ctrl+Alt+Del（`sendCad`）、打开控制台、探测快照。 |
| `dialogs/ConfigDialog.qml`（新） | `D.DialogWindow` 900×700：标题「虚拟机设置 - %1」；顶部 `configTabHardware`/`configTabOptions` 双页签 + 域名；`coldModifyBanner`（运行中冷修改提示）；左导航（硬件 7 项 `configNav_*`：内存/处理器/硬盘/CD-DVD/网络适配器/显示/引导选项；选项 6 项：常规/电源管理/快照/文件互通/客机工具/高级）；右 `Loader` 按 key 切 13 个 `Component`；底部帮助（`CollapsibleHelp`）、未应用预览 `configPreviewText`、`configHelp/configDiscard/configCancel/configOk`（运行中冷修改时文案「保存并重启」）；`tryClose()` 拦截关闭并走 `ModalConfirm`（`configDiscardConfirm`）；`onClosing` 同样拦截。 |
| `dialogs/SnapshotManager.qml`（新） | `D.DialogWindow` 880×600：标题「快照管理器 - %1」；动作条（新建/回滚/克隆(占位)/删除/刷新/关闭）；`snapshotGateBanner`；新建面板（名称默认 `snapshot-<时间戳>`、描述、含内存开关仅运行且非 UEFI 可用、`snapshotCreateError`）；左 `SnapshotTree` + 右详情（名称/时间/虚拟机/含内存徽标/描述）；回滚与删除各用 `ModalConfirm`（`snapshotRevertConfirm`/`snapshotDeleteConfirm`），删除确认文案带 `deleteWarning`。 |
| `AppShell.qml`（改） | 挂载 `ConfigDialog`（`configDialogHost`）/`SnapshotManager`（`snapshotManagerHost`）宿主，`Connections` 接 `Shell.onConfigRequested/onSnapshotRequested`。 |
| `qml.qrc`（改） | 纳入 ModalConfirm、SnapshotTree、ConfigDialog、SnapshotManager、5 个 Section、6 个 Option。 |

## 4. 测试与翻译

- `tests/test_configcontroller.cpp`（新，`QTEST_GUILESS_MAIN`，`kvm-assistant-test-configcontroller`，`configcontroller` 测试项）：
  1. `test_configTransaction`：事务设置/预览/回滚/应用语义与 `previewText` 格式；
  2. `test_configDetailAndTransaction`：详情字段映射、disks/nics、pending 初值、快照门控（UEFI/运行中）、applyChanges 五动作下发与校验拒绝、discard、引导顺序交换、`coldBlocked`；
  3. `test_configImmediateActions`：磁盘/介质/网卡/克隆/导出/共享目录全周期（含运行中拒绝、关机、`resizeRule` 门控、路径权限校验、门控覆盖）；
  4. `test_snapshotController`：树构建（含孤儿提升）、默认选中、命名校验、确认文案、创建/回滚/删除/探测下发、门控。
- `tests/test_qml_matrix.cpp`（改）：新增 `test_configDialog`（双页签 13 子页逐项可见 + 关键探针 objectName、`FieldRow.labelWidth==100`、冷修改黄条可见性随状态、`previewText` 文案、未保存拦截关闭与放弃、`configOk` 应用关闭并下发动作）与 `test_snapshotManager`（树节点可见与折叠、默认/切换选中与详情、回滚/删除二次确认（取消不动作/确认下发）、创建校验失败与成功下发收起、关闭），覆盖【方案】§7.3 第 6~7 项。
- 翻译：`translations/kvm-assistant_en.ts` lupdate 抽取 → **354 条 / 0 unfinished**（+215），`tests/fill_p1_en.py` 追加 P3 词表幂等填充，占位符 0 不匹配，`lrelease` 354 finished。
- 门禁：`qmllint` 全量 0 error；`tests/check_no_hardcoded_colors.py src/qml` 通过；`--smoke` exit 0。

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 构建（-j1） | 成功，`kvm-assistant-qml` / `qml-matrix` / `test-configcontroller` 全部链接通过 |
| `--smoke` 离屏 | `[QML] AppShell loaded, backend=qml`，exit 0 |
| `configcontroller` | **Passed**（4 用例） |
| `qml-matrix` | **Passed**（新增 2 用例，累计 8 用例） |
| qml 后端 ctest | 55 项：**54 通过**；仅既有基线 `libvirtwrite` 失败 |
| widgets 后端（build-1.4.1） | 53 项：**52 通过**；仅 `libvirtwrite` 基线失败 |
| qmllint / 禁色值 / en.ts | 0 error / 通过 / 354 条 0 unfinished、lrelease 通过 |

## 6. 已知风险与待办

- **运行时新坑（已固化）**：`D.DialogWindow` 默认属性是 `content` 列表，不能直接嵌 `Window`（`ConfirmDialog`）或 `Component`，否则启动报 `Cannot assign object to list property "content"` → 确认层改用内嵌 `ModalConfirm`，13 个子页 `Component` 包进隐藏 `Item`；`ConfigController::detail()` 未 loaded 需返回空 map；`sharelogic::validateFolder` 依赖 `QFileDevice::ReadOther/WriteOther` 权限位，测试需对临时目录补全权限；测试查委托仍需双树遍历。
- **亮/暗基线截图未做**：容器无显示环境，`qml_theme_probe` 截图待有桌面环境补；`Tokens.dark` 目前无 C++ 驱动（`themeType` 未接入），暗色仅调色板层面就绪。
- **占位入口**：快照管理器「克隆」按钮、客机工具安装/检查按钮为占位（P5/P6 接真逻辑）；`DiskSection` 内删除确认仍用 `ConfirmDialog` 嵌套（可用，后续统一换 `ModalConfirm`）。
- 真机点验（真实域设置读写、快照回滚/删除落盘、共享目录生效）受无 libvirtd 环境限制未做。
- 下一步：**P4 存储池 + ISO 镜像库**（实施计划 291-315 行：`StorageController/IsoController`、`StorageView/IsoLibraryView`、`IsoImportDialog`、`MediaPickerPopup`，工具标签单例）。
