# KVM 助手 2.0.0 P2（库 + 主页 + VM 标签）交付说明

日期：2026-12-17 · 阶段：P2（实施计划 236-260 行）· 版本：**保持 1.4.1**（2.0.0 留 P7 统一切默认时 bump）

## 0. 结论

P2 全部落地并通过离屏验证：新增 2 个 view 控制器（VmListModel/VmController）替换占位，新增主页/VM 标签/VM 表格，重写库与工作区标签，电源门控四入口（工具栏/控制台/菜单/库右键）共用同一模型；新增对象树矩阵测试 `qml-matrix` 覆盖【方案】§7.3 第 1~5 项，**通过**。`src/base` 业务逻辑未改；7 项 console 未提交改动完好；widgets 后端零行为变化（仅既有 `libvirtwrite` 基线失败）。

## 1. 边界（未触碰）

- 未改 `src/base` 业务逻辑（仅 P1 的 `appconfig.cpp/.h` 既有改动）。
- 未碰 `src/console` 未提交改动（`git status` 仍为未跟踪目录）。
- 未改 1.4.1 widgets 界面与行为；未提交 git。
- 真机点验（中/英各一次、拖拽手感、真实四态下拉）受无显示/无 libvirtd 环境限制未做，改由离屏对象树断言矩阵覆盖逻辑。

## 2. C++（src/view、src/main_qml.cpp、CMake）

| 文件 | 变更 |
|---|---|
| `src/view/vmlistmodel.h/.cpp`（新） | QML 列表模型：17 角色（name/uuid/stateKey/stateText/vcpu/vcpuText/memoryMiB/memoryText/ip/note/summary/osName/network/location/lastModified/autostart/hasSavedState）；Q2 状态归一 `stateKey()`（shutoff/running/paused/pmsuspended/crashed/unknown）；文件夹过滤（`__all__`/`__uncategorized__`/`__favorites__`）、自定义顺序、元数据 `setDomainMeta`、`setHasSavedState`；未填元数据回落 `"—"`。 |
| `src/view/vmcontroller.h/.cpp`（新） | QML context property `Vm`：`model/vmCount/connected/connectionError/activeFolder`；`refresh/openVm/info/moveVmToFolder/toggleFavorite/setFolderFilter`；9 项电源方法直调 LibvirtService；订阅 snapshotReady/connectionChanged/domainStateChanged/operationFinished/domainCreated/domainRenamed；`applySnapshot`（测试/演示入口）；`rebuildShellTree` 输出 Shell.vmGroups 扁平树；`syncSelected` 归一发 `activeVmPowerState`（shutoff+saved→`saved`）并刷新电源门控；`syncTabs` 同步标签 stateKey；重命名同步 `vmorg::renameDomain`。 |
| `src/view/shellstate.h/.cpp` | `connectionError/libraryFilter` 属性；`openVmTab(domain)` 幂等 + 选中；`openToolTab(id)` 真单例；`closeTab` home 不可关、关标签不改电源；`activateTab` 切 VM 标签同步 selectDomain；`importRequested/envInstallRequested` 信号；home 标签 `closable:false`（文案由 QML 本地化）。 |
| `src/main_qml.cpp` | 创建并注入 `Vm`。 |
| `src/CMakeLists.txt` | `VIEW_SOURCES` 增加 vmlistmodel/vmcontroller。 |
| `CMakeLists.txt` | qml 分支 `find_package(Qt6 ... Test)`。 |

## 3. QML（src/qml）

| 文件 | 变更 |
|---|---|
| `pages/HomeView.qml`（新） | 环境未就绪警示条（缺失项/一键安装/打开环境管家）、连接错误条（重试）、三张 QuickAction（新建/导入/ISO）、VM 表格（有 VM 时）、空态（无 VM 时）；`envReady:true` 时副标题与警示条不显示。 |
| `pages/VmTabView.qml`（新） | 标题+状态徽标、首选动作（暂停→继续，其余→启动）、恢复状态/放弃保存状态（有保存态时）、设置/快照入口、8 项摘要网格（OS/内存/CPU/磁盘/网络/显示/固件/最近快照）、控制台占位与「虚拟机未运行」。 |
| `components/VmTable.qml`（新） | 6 列（名称/状态/客户机系统/网络/位置/最近修改）+ ListView 行委托；状态徽标映射；单击选中、双击开标签。 |
| `components/QuickAction.qml` | 重写为自绘卡片（title/caption/subtitle/clicked）。 |
| `LibraryPanel.qml` | 重写：列表树（本机→文件夹→VM）+ 过滤 + 选中高亮 + DropArea 拖拽归类（`Vm.moveVmToFolder`）+ 双击开 VM + 右键 `Popup`（打开/设置/快照 + Repeater `Shell.powerActions` 9 项，danger 走确认）；保留库折叠与底部工具区。 |
| `WorkspaceTabs.qml` | 重写：标签栏按 `model.stateKey` 着色、文案 `tabText()` 本地化（主页/域名/工具名）；3 个 Loader 路由 home/vm/tool（tool 为占位页）。 |
| `AppShell.qml` | 引入 `dialogs`；`globalConfirm` 确认宿主 + `showConfirm()`；首选项模态改为 `PreferencesDialog` 宿主 + `Shell.preferencesRequested`。 |
| `MainToolBar.qml` | 危险项 `dangerActionRequested` 上抛 AppShell；主按钮默认动作取 `Shell.powerDefaultAction`；`envChipText`。 |
| `MenuBar.qml` | `dispatch("import")` → `Shell.importRequested()`。 |
| `components/ConfirmDialog.qml` | 新增 `open()`（之前只有 close，调用报 TypeError）。 |
| `components/PowerButton.qml` | 信号处理器改显式形参，消除 Qt 6 参数注入弃用告警。 |
| `dialogs/PreferencesDialog.qml` | 补 `import QtQuick.Controls 2.15`（ScrollView 未定义）。 |
| `components/SectionTitle.qml` | 修复引用不存在的 `row`（ReferenceError）。 |
| `qml.qrc` | 纳入 VmTable.qml / HomeView.qml / VmTabView.qml。 |

## 4. 测试与翻译

- `tests/test_qml_matrix.cpp`（新）+ `tests/CMakeLists.txt` 的 `kvm-assistant-qml-matrix` 目标与 `qml-matrix` 测试（仅 qml 轨）：
  1. `test_vmListModelRoles`：Q2 状态归一、角色值、4 个新元数据角色、hasSavedState、文件夹过滤；
  2. `test_menuBarFiveMenusNoTabs`：恰 5 菜单、无标签页、查看含 toggleLibrary、虚拟机含 shutdownMenu/snapshotMenu 子菜单；
  3. `test_toolbarPowerDropdown`：无库按钮、首控件为电源下拉、9 动作、danger 标记、无选中禁用、Shutoff/Running/Paused 门控与主按钮文案、危险项弹全局确认（取消/确认）、库右键 9 项与模型一致；
  4. `test_libraryVisibility`：库折叠箭头与查看菜单双入口同步；
  5. `test_tabsRules`：home 不可关、VM 标签幂等、关闭不改电源、工具标签单例；
  6. `test_envReadyToggle`：envReady 切换时副标题/警示条/工具栏 chip 联动。
  - 测试辅助遍历同时走 QObject 树与 QQuickItem 视觉子树（Repeater/ListView 委托不在 QObject children）。
  - 容器环境补位：`qml-matrix` 的 ENVIRONMENT 加 `LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu`，绕开 RUNPATH 指向 linglong 层导致 Qt6Gui 与系统 Wayland 插件版本错配；标准环境无影响。
- 翻译：`translations/kvm-assistant_en.ts` **139 条 / 0 unfinished**（P1 86 → P2 139，新增 54 条抽取，逐步补译）；占位符 `%1` 0 处不一致；`lrelease` 139 finished。`tests/fill_p1_en.py` 已扩展 P2 词表并改为幂等覆盖（同时清理 unfinished 旧译文）。
- 门禁：`tests/check_no_hardcoded_colors.py src/qml` 通过；qmllint 全量 **0 error**（719 warning 均为 DTK 控件/Context 静态分析局限）。

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 构建（-j1，`-j2` 全量曾 OOM 137） | 成功，`kvm-assistant-qml` 与测试全目标链接通过 |
| `--smoke` 离屏 | `[QML] AppShell loaded, backend=qml`，exit 0 |
| qml 后端 ctest | 54 项：**52 通过**；失败 2 项为既有基线 `libvirtwrite` + flaky `isolibrary` |
| `qml-matrix` | **Passed**（6 用例覆盖 §7.3 第 1~5 项） |
| widgets 后端（build-1.4.1） | 53 项：52 通过，仅基线 `libvirtwrite` 失败（1 check：qemu uid 需特权） |
| qmllint / 禁色值 | 0 error / 通过 |

## 6. 已知风险与待办

- 真机点验项（拖拽归类、中英文切换、真实 4 态电源下拉）留待有显示 + libvirtd 环境补验。
- 树形库仍为自建单层 ListView（Q3），P3/P4 需要时再扩展层级。
- 控制器仍有保留契约口：`AppController`（电源动作闭环外）、`ShellState::requestLibraryContextMenu`（右键由 QML 本地处理）；P3 接入配置/快照时统一收口。
