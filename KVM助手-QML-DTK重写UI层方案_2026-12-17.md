# KVM 助手 · QML + DTK Declarative 重写 UI 层方案（VMware Workstation Pro 风格）

- 日期：2026-12-17（**v2.2 修订**：在 v2.1 基础上，把工具栏电源控制重构为「**电源下拉**」——主按钮执行默认动作 + ▾ 完整列表，补齐**强制关机 / 强制重启**（危险项二次确认）；v2.1 已补充中/英语言切换与开发依据一致性要求；v2 已把信息架构整体切换为 VMware Workstation Pro 风格）
- 状态：**方案草案，待评审**（本方案只做设计，不改现有代码）
- 目标版本：**2.0.0**（UI 层重写为 QML + DTK Declarative，采用 VMware 风格布局与操作流程，并把 1.5.0 控制台并入同一条交付线）
- 适用范围：`src/ui/`、`src/console/` 的界面承载部分、`main.cpp` 的组合根；`src/base/`（12.5k 行纯逻辑）**不动**
- 配套设计文档（本方案的界面依据）：
  - `KVM助手-VMware风格界面设计图_2026-12-17.html`（10 个场景可交互设计稿：主页/控制台/关机页/设置硬件·选项/快照管理器/新建向导/环境管家/ISO 库/存储池）
  - `KVM助手-VMware风格界面功能分配_2026-12-17.md`（窗口分区、菜单/工具栏/库/标签/状态栏逐项功能分配、原功能保全校验表、评审修订记录）
- 背景文档：`项目状态与UI改造总结_2026-12-14.md`、`design/KVM助手-UI改版设计提案.html`、`design/一体化控制台-界面效果图_2026-12-16.html`、`design/KVM助手-独立SPICE查看器方案设计_2026-12-16.md`、`design/多语言方案.md`

> **给开发者的强制要求：设计依据与一致性**
>
> 1. 本次 UI 改造的**唯一设计依据（single source of truth）**是以下三份**最新修订版**文档，实现必须与它们一致：
>    - `KVM助手-VMware风格界面设计图_2026-12-17.html`（可交互设计稿：10 个场景 + 首选项/语言设置，含亮暗主题与全部评审修订）；
>    - `KVM助手-VMware风格界面功能分配_2026-12-17.md`（窗口分区、菜单/工具栏/库/标签/状态栏功能分配、原功能保全校验表、评审修订记录）；
>    - 本文件（QML + DTK 技术方案与阶段计划）。
> 2. 开发时**必须以我们已确定并更新后的设计稿和方案文档为参考**，确保最终成果与设计方案一致：不得沿用旧版设计稿、旧截图或历史沟通中的过时布局；凡涉及界面结构、文案位置、控件显隐、门控规则，一律以三份文档的最新修订为准。
> 3. 三份文档必须**同步维护**：任何设计调整（评审决定、交互修正、新增功能如语言切换）需先/同时更新 HTML 设计稿、功能分配文档与本方案，并在功能分配文档 §9「评审修订记录」与本文件修订说明中登记，再进入编码；**禁止只改代码不更新设计文档，或只改文档不更新设计稿**。
> 4. 每个阶段（P0~P7）验收时按设计稿逐场景对照（含亮/暗 × 中/英组合），偏差项必须登记并获评审确认；最终 2.0.0 交付成果须与设计方案一致。

---

## 0. 结论先行

1. **技术可行**：本机 deepin 25 已装 `libdtk6declarative 6.7.52`（QML 模块 `org.deepin.dtk`，含 `ApplicationWindow / TitleBar / Button / DialogWindow / Dialog / Label / SearchEdit / ComboBox / Switch / SpinBox / Menu / MenuItem / PopupWindow / FloatingPanel / TabBar / ScrollView / ListView / ItemDelegate / BoxShadow` 等 100+ 类型），Qt 6.8 Quick 模块与 `qmllint/qmltestrunner/lupdate` 可用；构建需 apt 补装 `qt6-declarative-dev` 与 `libdtk6declarative-dev`（见 §3）。
2. **架构是“换皮不换骨”**：`src/base/` 无任何 `QWidget` 依赖（已 grep 证实），`LibvirtService`、各 `*logic`、`xmlbuilder`、`libvirtreader/writer`、`LibvirtWorker` 全部复用。新增 `src/view/`（控制器/模型）+ `src/qml/`（QML 视图与设计系统）+ 抽出 `kvm-assistant-core` 静态库。
3. **界面采用 VMware Workstation Pro 的信息架构与操作手感**（详设见功能分配文档）：
   - 标题栏 + **5 个下拉菜单**（文件 / 编辑 / 查看 / 虚拟机 / 帮助；**已移除「标签页」菜单**）+ 工具栏（从**电源下拉**开始：主按钮随选中 VM 状态执行默认动作 启动/关机/继续，右侧 ▾ 展开完整电源与状态列表——启动、正常关机、**强制关机…**、重启、**强制重启…**、暂停/继续、保存/恢复/放弃状态；**已移除原「库」切换按钮**，库显隐由库标题栏折叠箭头与 `查看 › 显示/隐藏库` 承担）；
   - 左侧 **库（Library）**：本机（qemu:///system）→ 文件夹 → 虚拟机树 + 搜索 + 右键菜单；底部「工具」区固定入口：环境管家 / ISO 镜像库 / 存储池；
   - 右侧 **多标签工作区**：常驻「主页」标签 + 每台虚拟机一个标签（运行中=内嵌 SPICE 画面；已关机=状态摘要卡）+ 工具标签（环境管家/ISO 库/存储池，单例）；
   - 底部 **设备状态栏**（硬盘 / CD-DVD / 网络 / USB / 显示 +「按 Ctrl+Alt 释放鼠标键盘」提示）；
   - **虚拟机设置**（`D.DialogWindow` 模态，「硬件 / 选项」双页签：左侧设备/选项列表 + 右侧表单），完整承载原配置窗口六分节；
   - **快照管理器**（树 + 动作条 + 详情）、**新建虚拟机向导**（6 步，典型/自定义）、**首选项**（原 SettingsDialog）；
   - **主页在环境已就绪时不显示欢迎副标题与就绪提示条**，只留标题 + 快捷操作 + 虚拟机列表；仅环境未就绪时显示黄色警示条（缺失项 + 一键安装）。
4. **对 AI 迭代能力的提升真实存在**：QML 声明式布局接近 HTML/CSS 心智模型；界面（`src/qml/`）与逻辑（`src/view/`、`src/base/`）分离，AI 改 QML 不必碰 C++；配合离屏对象树断言 + 亮/暗截图探针，形成“改 QML → 截图对比 → 自动断言”的短闭环，打掉之前 `QGridLayout` 卡列宽、`QSplitter` 按 sizeHint 分配等落地损耗。
5. **控制台处置不变**：保留 1.5.0 已完成的纯逻辑与 SPICE 内核（`spicegraphics/spiceframe/consolesessions/powercontrol/isocontrol/glibeventbridge`），冻结 QWidget 承载层，控制台并入 2.0.0，用 `SpiceDisplayItem(QQuickPaintedItem)` + QML 标签/工具栏重做（见 §8）。
6. **不推翻、不一次性切换**：全程以 `KVM_UI_BACKEND=widgets|qml` 编译开关并存，分 8 个阶段（P0~P7）逐页交付；已签字 1.4.1 构建零变化，2.0.0 切换默认后删除旧界面层。
7. **中/英语言切换（v2.1 新增）**：首选项 › 常规 › 语言 提供「跟随系统 / 简体中文 / English」三选一，**切换后即时生效、无需重启**；QML 用 `qsTr()` + `engine.retranslate()`，C++ 用 `QTranslator` 装卸 + 重发语言变化信号；默认「跟随系统」；选择持久化到 `AppConfig`/DConfig。详见 §4.5、§3、§7、§9、§10（HTML 设计稿已加入「首选项」场景展示该设置）。

---

## 1. 现状盘点（方案的事实基础）

### 1.1 现有分层与规模

| 层 | 路径 | 规模 | 说明 |
|---|---|---|---|
| 纯逻辑层 | `src/base/` | 约 12.5k 行，60+ 文件 | libvirt 封装/读写/worker、vmstate、xmlbuilder、wizardlogic、vmconfiglogic、envmanagerlogic、settingslogic、snapshotlogic、isolibrary、downloadlogic、aria2、osidentity、errorl10n、uitokens、appconfig（DConfig）、helperclient、setuporchestrator……**无 QWidget 依赖** |
| 界面层 | `src/ui/` | 约 10.4k 行，25+ 文件 | 主窗口、VM 列表页/模型/delegate、配置窗口六分节（`vmdetailpage.cpp` 2879 行最大）、环境管家（1777）、ISO 库（925）、创建向导（774）、存储池（403）、设置对话框（146） |
| 控制台（1.5.0 在飞） | `src/console/` | 约 3.0k 行 | 纯逻辑：`spicegraphics/spiceframe/consolesessions/powercontrol/isocontrol`；桥接：`glibeventbridge`；Widget 承载：`spicedisplay`（515 行）、`consoletabwidget`（228）、`mediacontrolwidget`（187）、`powercontrolbutton`（136） |
| 入口 | `src/main.cpp` | 245 行 | DApplication + 组合根接线 + QSplashScreen + 单实例 |
| 测试 | `tests/` | 54 个源文件 | 49/50 ctest（1 项环境性失败）；`test_ui_matrix.cpp` 200 checks；`theme_probe.cpp` 亮/暗基线；控制台逻辑/UI 测试若干 |
| 打包 | `debian/` | — | debhelper 13，依赖 `libdtk6core/gui/widget-dev`，Qt6 Base 6.8 |

### 1.2 现有 UI 的割裂点（“不统一”的直接来源）

- DTK 只用于外壳 7 个文件：`mainwindow`（`DMainWindow/DTitlebar/DTabBar/DLabel`）、`main.cpp`（`DApplication/DGuiApplicationHelper`）、`settingsdialog/vmconfigdialog/isolibrarypage`（`DDialog`）、`envmanagerpage`、`vmlistpage`、`appconfig`（`DConfig`）。
- 其余为裸 Qt Widgets：`QMessageBox` 6 个页面共 156 处、`QPushButton` 216、`QLabel` 205、`QDialog` 184；`vmrowdelegate`（332）、`statebadgedelegate`（191）、`ConfigGrid` 均为 Qt 布局/自绘。
- 结论：外壳 deepin 风格、页面 Qt 原生 + 自绘 QSS，混排断层是结构性的；QML 重写后统一走 `org.deepin.dtk`，且按 VMware 信息架构重排（不再沿用现有列表页/三页 tab 结构）。

### 1.3 现有界面层与逻辑层的耦合点（迁移前要拆的）

| 旧文件 | 行数 | 问题 | 迁移处理（VMware 风格落点） |
|---|---|---|---|
| `src/ui/vmdetailpage.cpp/.h` | 2879 / 269 | 六分节 + 快照树 + 磁盘表格 + 网络/引导/显示挤在一个 QWidget | 拆为 QML「虚拟机设置」硬件/选项页签各子页 + `ConfigController`；快照独立为「快照管理器」；逻辑复用 `vmconfiglogic/snapshotlogic/domaincopy/isolibrary` |
| `src/ui/envmanagerpage.cpp/.h` | 1777 / 160 | 九项检测、安装/修复编排、进度、日志全在页面 | QML 环境管家工具标签（九卡片 + 安装面板）+ `EnvController`；编排复用 `setuporchestrator/envdetector/packagekitservice/downloadlogic/mirrorlogic` |
| `src/ui/vmlistpage.cpp/.h` | 1637 / 204 | 侧栏文件夹、行内操作、电源菜单、拖拽、导入进度、配置窗打开 | 拆分：左侧「库」树（`LibraryPanel.qml`）+ 主页列表（`HomeView.qml`）+ VM 标签状态卡（`VmTabView.qml`）+ `VmController`；模型复用 `VmListModel`（补角色）；`vmorganization` 复用 |
| `src/ui/isolibrarypage.cpp/.h` | 925 / 110 | 主从布局、搜索、收藏、排序、导入、ISO 对话框 | 工作区「ISO 镜像库」工具标签 + `IsoController`；复用 `isolibrary/importlogic/downloadlogic` |
| `src/ui/wizard/createwizard.cpp/.h` | 774 / 117 | 多步向导，步骤与校验混排 | 「新建虚拟机向导」6 步（典型/自定义）+ `WizardController`；复用 `wizardlogic/xmlbuilder/osidentity/capabilitytable` |
| `src/ui/storagepage.cpp/.h` | 403 / 61 | 池列表/详情/操作 + 确认框 | 「存储池」工具标签 + `StorageController`；复用 `poolpolicy` |
| `src/ui/settingsdialog.cpp/.h` | 146 | 应用设置表单 | 「首选项」(`D.DialogWindow`) + `SettingsController`；复用 `settingslogic/appconfig` |
| `src/ui/configgrid.cpp/.h` | 168 | 六分节栅格规则 | 规则迁移到 QML `FormGrid.qml`/`FieldRow.qml`，供设置窗口各子页共用；C++ 版删除 |
| `src/ui/mainwindow.cpp/.h` | 182 | DMainWindow + 三页 DTabBar + 设置/关于 | 重做为 VMware 风格 `AppShell.qml`（`D.ApplicationWindow` + `D.TitleBar` + 菜单栏 + 工具栏 + 库 + 多标签工作区 + 状态栏）+ `ShellState`/`AppController` |
| `src/ui/vmconfigdialog.cpp/.h` | 79 | 独立配置窗（`DDialog`，780×740） | 改为「虚拟机设置」`D.DialogWindow` 模态（硬件/选项页签）；保持同 VM 单实例复用语义（`reuseOrCreate` → `ConfigController`） |
| `src/ui/viewertabbar.cpp/.h`、`viewersession` | 147 | 外部 virt-viewer 伪标签 | `external` 回退保留；builtin 模式由工作区 VM 标签承载（不再单独标签栏组件） |

### 1.4 1.5.0 控制台在飞状态（可直接复用的资产）

- **原样复用（纯逻辑/无 Widget）**：`console/spicegraphics`（运行态 XML 解析 SPICE 端点）、`spiceframe`（帧格式/脏矩形纯逻辑）、`consolesessions`（多标签会话元数据）、`powercontrol`（六项电源菜单与门控）、`isocontrol`（ISO 候选/过滤/光驱判定）、`glibeventbridge`（GLib 默认主循环非阻塞驱动，4ms 定时可配）。
- **需重做（Widget 承载）**：`spicedisplay`（QWidget + spice-glib + QImage 绘制 + 输入）、`consoletabwidget`（QTabWidget）、`powercontrolbutton`、`mediacontrolwidget`、`ViewerTabBar` 内嵌部分。
- **未提交的改动**（`CMakeLists.txt`、`src/CMakeLists.txt`、`tests/CMakeLists.txt` 的 `KVM_BUILTIN_CONSOLE` 选项与 console 源挂载）：逻辑层/桥接保留，Widget 承载层冻结。

---

## 2. 目标与非目标

### 2.1 目标

1. 界面层全部改为 QML + `org.deepin.dtk`，采用 **VMware Workstation Pro 风格信息架构**：标题栏 + 菜单栏（5 菜单）+ 工具栏 + 左侧库 + 多标签工作区（主页 / VM 标签 / 工具标签）+ 底部状态栏；虚拟机设置（硬件/选项）、快照管理器、新建向导、首选项为 `D.DialogWindow` 模态。
2. 所有控件视觉统一 DTK（`D.ApplicationWindow/D.TitleBar/D.Button/D.DialogWindow/D.Menu/D.Switch/D.LineEdit/D.SearchEdit` 等）；不再出现裸 Qt 弹窗。
3. 完整保留原功能（逐项校验见 `KVM助手-VMware风格界面功能分配_2026-12-17.md` §4），并增加：主页快捷操作、已关机摘要卡、文件夹+工具标签、条件显示的环境警示条。
4. 保留 `src/base/` 逻辑与 45+ 个不依赖界面的测试；`LibvirtService` 线程模型、polkit helper、DConfig、aria2、libosinfo 全部不动。
5. 设计系统沉淀为 QML 组件库 + `uitokens` 单一数据源，亮/暗对比度由 C++ 单测兜底。
6. 控制台一体化（VM 标签内嵌 SPICE、**电源下拉**（主按钮 + ▾：启动/正常关机/强制关机/重启/强制重启/暂停·继续/保存·恢复·放弃状态）、更换 ISO、CAD/缩放/全屏、截图）在 QML 下重做；`external` virt-viewer 回退保留。
7. 全链路可验证：QML 对象树断言 + 亮/暗截图探针 + 真机点验；39 条验收矩阵中 UI 类条目在 QML 版重跑并更新证据。
8. **中/英双语与即时语言切换（v2.1 新增）**：界面文案（QML 与 C++）全量走 `qsTr()`/`translate()`；首选项 › 常规 › 语言 提供「跟随系统 / 简体中文 / English」三选一，切换后**即时生效、无需重启**；英文长文案下按钮/表头/状态栏不截断、不撑破布局。

### 2.2 非目标

- 不改 `src/base/` 业务逻辑与接口（除非为 QML 暴露所需的极薄适配）。
- 不做浏览器化 / WebView。
- **不复制 VMware 的图标、美术资源与商标**；只借鉴窗口分区、控件布局与交互流程，皮肤使用 DTK + `uitokens`。
- 不恢复已评审移除的元素：**不加回「标签页」菜单**、**不加回工具栏「库」按钮**、**环境已就绪时不在主页显示副标题与就绪提示条**。
- 不做 VNC 协议、不做 Wayland 原生顶层嵌入、不做音频/USB 重定向细粒度策略（沿用 1.5.0 边界）。
- 不引入 Qt Quick 之外的 MVU/状态管理框架；模型仍用 C++ QObject/QAbstractListModel。

---

## 3. 环境与依赖（本机 deepin 25 实测）

| 项 | 状态 | 说明 |
|---|---|---|
| `org.deepin.dtk` QML 模块 | 已装（`libdtk6declarative 6.7.52`，`/usr/lib/x86_64-linux-gnu/qt6/qml/org/deepin/dtk`） | 提供 100+ DTK 风格控件（含 `ApplicationWindow/TitleBar/DialogWindow/Menu/Button/Switch/SearchEdit/ListView/ScrollView/FloatingMessage/BoxShadow` 等） |
| Qt Quick 运行时模块 | 已装：`qml6-module-qtquick`、`-qtquick-controls`、`-controls2-styles-chameleon`、`-layouts`、`-window`、`-templates`、`-effects`、`-shapes`、`-dialogs`（Qt 6.8.0 deepin17） | QML 运行基础 |
| `qt6-declarative-dev` | **本机未装，apt 可得**（`6.8.0+dfsg-0deepin17`） | 构建需 `Qt6::Quick / Qt6::Qml` CMake 包；P0 安装验证 |
| `libdtk6declarative-dev` | **本机未装，apt 可得**（`6.7.52`） | 构建需 DTK Declarative 头/CMake 包；目标名以安装后 `Dtk6CMake` 为准（预期 `Dtk6::Declarative`，P0 实测确认） |
| 工具链 | `qmllint / qmltestrunner / qmlscene / lupdate / lrelease`（`/usr/bin`） | QML 静态检查、QML 测试、翻译抽取 |
| 表格/树组件 | 本机 QML 模块中未发现内置 TableView/TreeView | 列表/表格/快照树统一用 `ListView` + 表头行/递归 `TreeRow` 自绘（与设计稿一致），不引额外依赖 |
| 主题联动 | `DGuiApplicationHelper` 驱动 `D.ApplicationWindow` 亮/暗切换 | 探针沿用现有 `setPaletteType()` 真机重绘思路 |
| 文件对话框/菜单 | `D.Menu/D.MenuItem`、QtQuick.Dialogs 可用；原生文件选择由控制器统一封装 | P0 确认 deepin 原生对话框表现 |

### 3.1 新增依赖

- **Build-Depends**（`debian/control`）：`qt6-declarative-dev`、`libdtk6declarative-dev`。
- **Depends（运行时）**：`libdtk6declarative`、`qml6-module-qtquick`、`qml6-module-qtquick-controls`、`qml6-module-qtquick-layouts`、`qml6-module-qtquick-window`、`qml6-module-qtquick-templates`、`qml6-module-qtquick-shapes`、`qml6-module-qtquick-effects`、`qml6-module-qtquick-dialogs`；最小集合由 P0 的 `qmlimportscanner`/`qmllint` 与干净环境试跑确认。
- **包内资源**：QML 通过 Qt 资源（qrc）编入主程序；`translations/*.qm` 沿用现有安装路径。
- 现有 `libspice-client-glib-2.0`（`KVM_BUILTIN_CONSOLE=ON`）依赖保留。

### 3.2 翻译与语言资源（中 / 英）

| 项 | 现状 / 方案 |
|---|---|
| 源语言 | 中文（现有 `design/多语言方案.md` 约定：源文案为中文，界面句子一律 `tr()`/`QCoreApplication::translate()`，变量用 `%1` 不拼接，技术标识不翻） |
| 现有翻译 | `translations/kvm-assistant_zh_CN.ts/.qm`（从 1.3.7 起检测层已可翻译，但界面只有中文） |
| 新增英文 | `translations/kvm-assistant_en.ts` → 生成 `kvm-assistant_en.qm`；把 QML 与 C++ 新增文案工作纳入 `lupdate` 流程，逐条补英文译文 |
| QML 文案 | 全部 `qsTr()`；禁止在 JS 逻辑里拼接已翻译片段（用占位符）；模型/控制器不缓存已翻译字符串（或语言变化时重算） |
| Qt/DTK 内建文案 | 中文会话加载 `qtbase_zh_CN`（沿用 `main.cpp` 现有逻辑）；英文为 Qt 源语言，卸载 Qt 翻译即回落英文；DTK QML 控件内建文案以 P0 实测为准 |
| 打包 | `.qm` 沿用 `translations/` 安装路径；`CMakeLists.txt` 的 `TS_FILES`/`qt6_add_translation` 加入 `en.ts`；无需新增运行时依赖 |
| 约定扩展 | `design/多语言方案.md` 的规则对 QML 同样生效：源中文、`qsTr("中文句子")`、分隔符进模板、包名/路径/域名/版本号等不翻；libvirt 原始错误消息可保留原文或走映射表（列为可选完善项） |

---

## 4. 总体架构

### 4.1 分层

```
┌──────────────────────── QML 视图层（src/qml/，qrc 内嵌）────────────────────────┐
│ AppShell.qml（D.ApplicationWindow + D.TitleBar）                                │
│  ├─ MenuBar.qml（文件/编辑/查看/虚拟机/帮助；下拉 + 二级子菜单）                 │
│  ├─ MainToolBar.qml（启动…全屏 · 环境 chip · 设置；无「库」按钮）               │
│  ├─ LibraryPanel.qml（搜索、树、文件夹、状态点、右键菜单、底部工具区）           │
│  ├─ WorkspaceTabs.qml（主页 + VM 标签 + 工具标签）                               │
│  ├─ pages/HomeView.qml（就绪时无副标题/提示条；未就绪才显示警示条）              │
│  ├─ pages/VmTabView.qml（off/paused/saved 摘要卡）· pages/ConsoleView.qml        │
│  ├─ pages/EnvManagerView.qml · IsoLibraryView.qml · StorageView.qml              │
│  ├─ dialogs/ConfigDialog.qml（硬件/选项）· SnapshotManager.qml · CreateWizard.qml │
│  ├─ dialogs/PreferencesDialog.qml                                                │
│  ├─ components/（Tokens、Card、PageHeader、SectionTitle、FormGrid、FieldRow、     │
│  │              StatusBadge、ConfirmDialog、OperationToast、EmptyState、Banner、  │
│  │              CollapsibleHelp、SearchBox、CheckCard、QuickAction）              │
│  ├─ sections/（Compute/Disk/Network/Boot/Display…）· options/（General/Power/…）   │
│  ├─ wizard/steps/*.qml · console/SpiceDisplayItem.qml                            │
│  └─ StatusBar.qml（设备状态 + Ctrl+Alt 提示）                                     │
└──────────────────────────────▲──────────────────────────────────────────────────┘
                               │ QML 属性/信号/模型角色（无 QWidget）
┌──────────────────────────────┴──────── C++ 适配层（src/view/，新）──────────────┐
│ ShellState（selectedVm / currentTab / libraryVisible / envReady / 门控）          │
│ VmController · ConfigController · SnapshotController · StorageController ·        │
│ IsoController · EnvController · WizardController · SettingsController ·           │
│ ConsoleController(+SpiceDisplaySession) + 各 QAbstractListModel（复用 VmListModel）│
└──────────────────────────────▲──────────────────────────────────────────────────┘
┌──────────────────────────────┴──────── 核心层（src/base/ + src/console/ 纯逻辑）─┐
│ LibvirtService · HelperClient · PackageKitService · AppConfig(DConfig) ·           │
│ SetupOrchestrator · envdetector · isolibrary · libvirtreader/writer · xmlbuilder · │
│ wizardlogic · vmconfiglogic · snapshotlogic · vmstate · vmorganization ·           │
│ uitokens · console/*逻辑与桥接                                                    │
└──────────────────────────────────────────────────────────────────────────────────┘
```
### 4.2 构建目标拆分（关键前置）

现在 `src/CMakeLists.txt` 把 `base/` 直接编进主可执行文件，测试各自挑源文件编译。要并存两种 UI，需先抽核心静态库：

```
add_library(kvm-assistant-core STATIC
    base/*.cpp（现有主语料，无 UI 部分）
    console/spicegraphics.cpp console/spiceframe.cpp console/consolesessions.cpp
    console/powercontrol.cpp console/isocontrol.cpp
    console/glibeventbridge.cpp
)
# 链接：Qt6::Core Gui DBus Xml Concurrent Network + Dtk6::Core + LIBVIRT + LIBOSINFO

# 旧 Widgets 版（过渡期保留，KVM_UI_BACKEND=widgets，2.0.0 前默认不变）
# 新 QML 版（KVM_UI_BACKEND=qml；最终 2.0.0 默认并删除 Widgets 入口）
# 两者都链接 kvm-assistant-core，按 KVM_UI_BACKEND 二选一产出同一可执行名 kvm-assistant
```

- `tests/` 逐步改为链接 `kvm-assistant-core`（减少重复列源文件，按阶段随迁）。
- `KVM_BUILTIN_CONSOLE` 保留，作用域改为控制台模块（逻辑 + QML 项）。
- QML 资源经 qrc 编入（倾向 `qt_add_qml_module`，P0 与 `qt_add_resources` 二选一定案，见 §11）。

### 4.3 启动与注入

- 入口保留 `DApplication app`（DTK 平台集成、主题、字体、单实例 `setSingleInstance` 不变），窗口装配从 `QMainWindow` 换成 `QQmlApplicationEngine`：
  - 根对象：`D.ApplicationWindow`（`AppShell.qml`）；
  - 注入：核心服务/控制器由 `AppController` 持有，`qmlRegisterSingletonInstance` 或 `rootContext()->setContextProperty` 统一注入；C++ 对象显式 `CppOwnership`；
  - `main.cpp` 变薄：创建 base 服务与控制器 → 注册 QML 类型 → `engine.load(qrc:/qml/AppShell.qml)` → `app.exec()`。
- **启动画面去 QWidget 化**：现有 B1 黑闪修复用 `QSplashScreen`（QtWidgets）。QML 版改为 `StartupOverlay`（`D.ApplicationWindow` 内首帧覆盖层，数据就绪/3 秒兜底后淡出）或轻量 `QQuickWindow` 启动窗，保持“3 秒兜底”语义。
- `appConfig`、viewer 集成、helper/orchestrator 接线全部移到控制器；QML 只通过控制器拿数据与发命令。

### 4.4 线程与异步约定

- 沿用：`LibvirtService` 在工作线程连接 `qemu:///system`，信号经队列连接投递到 GUI 线程控制器；控制器更新 `Q_PROPERTY`/模型 `dataChanged/modelReset` → QML 自动刷新。
- **QML 线程红线**：QML 不直接接触 `LibvirtService`/libvirt 类型；控制器只暴露值类型（QString/QVariantList/QAbstractListModel）与 `Q_INVOKABLE` 命令。
- 长时间操作（安装、下载、导入、连接、创建）走控制器 `Busy/Progress` 属性 + 结果信号，对应 `OperationToast`/`Banner`/`ProgressBar`。

### 4.5 主题、令牌与国际化

- **主题**：`D.ApplicationWindow` + `org.deepin.dtk` 自动跟随系统亮/暗；不写死颜色，统一经 `Tokens`。
- **令牌单一来源**：保留 `src/base/uitokens.cpp` 为唯一色值/间距/圆角来源（72 组对比度测试继续跑），新增 QML 单例 `Tokens`（暴露 `roleColor/spacing/radius/textEmphasis` 属性）；`DGuiApplicationHelper::themeType()` 变化时 `Tokens` 发通知，QML 自动重绑。禁止页面 QML 硬编码色值（`qmllint` + 脚本兜底）。
- **国际化（中/英双语 + 即时切换）**：
  - **文案**：QML 全部用中文源文案 + `qsTr()`；`lupdate` 把 `src/qml/**/*.qml`、`src/view`、`src/base` 一并抽取到 `translations/kvm-assistant_zh_CN.ts` 与新增的 `translations/kvm-assistant_en.ts`；`.qm` 生成与安装路径不变（见 §3.2）。
  - **设置项与默认值**：`AppConfig`/DConfig 新增键 `ui/language`（`system` / `zh_CN` / `en_US`，默认 `system`）；入口：首选项 › 常规 › 语言（`PreferencesDialog.qml`，设计稿「首选项」场景已展示）；可选在菜单 编辑 或关于页提供次级入口。
  - **启动加载**：`main.cpp`/`AppController` 在创建任何界面与 `tr()` 取值前解析语言偏好（`system` → `QLocale::system()`，如 `zh_CN` 或 `en_US`）；中文加载 `kvm-assistant_zh_CN.qm` + `qtbase_zh_CN`，英文不装（回落英文源/英文译文）；解析失败或译文缺失回落中文源文案。
  - **运行时切换（无需重启）**：`AppController::setLanguage(mode)` → 保存配置 → 卸载旧 `QTranslator`、按新语言安装（英文装 `kvm-assistant_en.qm`，中文装 `kvm-assistant_zh_CN.qm` 与 `qtbase_zh_CN`） → 调用 `QQmlEngine::retranslate()` 让所有 QML `qsTr()` 绑定重新求值 → 发出 `languageChanged()` 信号，让控制器/模型刷新缓存文案（C++ 侧每次 `tr()` 现取或响应信号重算；模型 `dataChanged`/`modelReset` 刷新角色中的已翻译字段） → 刷新窗口标题、菜单栏、工具栏、库、标签、状态栏、模态窗口与 `Tokens` 文案标签。
  - **快捷键/系统弹窗**：`D.Menu`/`D.DialogWindow`/`D.Button` 等 QML 文案随 `retranslate` 更新；系统文件对话框、polkit 弹窗文案由系统语言决定（不随应用内切换，属预期行为，设计中注明）。
  - **英文布局约束**：设计稿与组件不得依赖固定像素宽度容纳文案（按钮用 `Layout.preferredWidth` + `elide`/Tooltip、表头与状态栏允许省略）；英文模式纳入截图回归（§7.3）。
- **高 DPI/字体**：Qt Quick 原生 devicePixelRatio；沿用 1.75 倍率真机验证口径。

### 4.6 混合边界原则

- 原则上不混排 QWidget 与 QQuickWindow；例外仅允许：
  1. 无法避免的系统/第三方能力（文件选择由控制器统一封装或 `QtQuick.Dialogs.FileDialog`，P0 按 deepin 原生表现二选一）；
  2. 若 SPICE `QQuickPaintedItem` 性能不达标时的降级路径（§8.3），必须封装在 `ConsoleView` 内并记录。
- 菜单、气泡、确认框、设置、快照管理器全部 QML（`D.Menu/D.Popup/D.Dialog/D.DialogWindow/D.FloatingMessage`），不再调用 `QMessageBox`。

### 4.7 窗口外壳状态模型（ShellState，新）

VMware 风格下多个区域互相联动，必须集中到一个 `ShellState`（QObject，注入 QML）：

| 属性 / 命令 | 用途 |
|---|---|
| `selectedDomain` | 库/主页列表当前选中的虚拟机；决定工具栏/菜单「虚拟机」「编辑」项的门控与库右键目标 |
| `currentTab`（`home` / `vm:<domain>` / `tool:<env|iso|storage>`） | 当前工作区标签；标签切换不重复建连接；`openVmTab(domain)`/`openToolTab(tool)`/`closeTab(id)` |
| `libraryVisible` | 左侧库显隐（库标题栏折叠箭头、`查看 › 显示/隐藏库` 共用） |
| `envReady` / `envMissingCount` | 环境就绪态：决定主页警示条是否显示、工具栏 chip 颜色/文案、库底部标签、环境管家头部徽标 |
| `language`（`system`/`zh_CN`/`en_US`） | 当前界面语言模式（来自 `AppConfig`）；设置页修改后触发翻译装卸 + `QQmlEngine::retranslate()`，并通知控制器刷新译文 |
| `vmStates`（或从 `VmListModel` 读取） | 工具栏/菜单电源项门控依据（`vmstate` + 现有可用性规则） |
| `activeVmPowerState` | 当前选中/标签 VM 的电源态（已关机/运行中/已暂停/已保存）：驱动**电源下拉**主按钮默认动作（已关机→启动、运行中→关机、已暂停→继续）与下拉各项可用性、已关机摘要卡 |
| `powerActions` / `powerDefaultAction` | 由 `console::powercontrol` 规则生成的电源动作模型与默认动作（含 `forceOff`/`forceRestart` 危险标记）；主工具栏、控制台工具栏、`虚拟机` 菜单、库右键共用同一数据来源，禁止各入口自行判定可用性 |
| `configRequested(domain)` / `snapshotRequested(domain)` / `wizardRequested()` | 打开对应模态窗口；同 VM 单实例复用；`Esc` 关闭（有未保存修改先确认） |

- 标签打开规则：同一 VM 最多一个标签；关闭标签只断开显示与会话记录，不改 VM 电源；工具页各至多一个标签。
- 主页快捷卡、库右键、菜单项、标签关闭按钮都调用同一组 `ShellState` 命令，避免入口之间行为分叉。

---

## 5. 设计系统（QML 组件库契约）

把现有“ConfigGrid 规则 + uitokens + 页面约定”固化并补齐 VMware 风格所需外壳组件：

| 组件 | 职责 | 对应旧实现/规则 |
|---|---|---|
| `Tokens`（单例） | 语义色、间距、圆角、文字弱化层级 | `src/base/uitokens.*`；亮暗对比度 AA 由 `test_uitokens` 守 |
| `AppShell.qml` | `D.ApplicationWindow` + `D.TitleBar` + 菜单栏 + 工具栏 + 库 + 标签 + 状态栏 + 全局 Toast/确认框宿主 | `ui/mainwindow.cpp` + 新外壳 |
| `MenuBar.qml` | 5 个下拉菜单（文件/编辑/查看/虚拟机/帮助），支持二级子菜单（关闭电源▸、快照▸）、快捷键标注、禁用态 | 新增（VMware 风格） |
| `MainToolBar.qml` + `PowerButton.qml` | 电源下拉（主按钮随状态显示 启动/关机/继续 + ▾ 展开 `powerActions` 完整列表；强制关机/强制重启为危险项 + 「需确认」标记）│ 快照▾/更换 ISO/CAD │ 适应窗口/全屏 … 环境 chip/设置；无「库」按钮 | 新增；主按钮默认动作与下拉项门控全部来自 `ShellState.powerActions/powerDefaultAction`；`PowerButton` 与 `PowerMenu` 同时供控制台工具栏复用；危险项走 `ConfirmDialog` |
| `LibraryPanel.qml` | 库标题（含折叠箭头）、搜索、本机→文件夹→VM 树、状态点、右键菜单、拖拽归类、底部工具区 | `vmlistpage` 侧栏 + `vmorganization` + `viewertabbar` 替代 |
| `WorkspaceTabs.qml` | 主页标签 + VM 标签（状态点/关闭）+ 工具标签（单例） | 新（替代 `DTabBar`/`ViewerTabBar`） |
| `StatusBar.qml` | 硬盘 / CD-DVD（当前 ISO）/ 网络 / USB / 显示 +「按 Ctrl+Alt 释放…」提示 | `SpiceDisplay` 状态信息 + 域详情 |
| `PageHeader.qml` / `Card.qml` | 页标题+副标题+右侧动作；卡片表面/圆角/内边距 | 各页标题区与 QSS 令牌 |
| `SectionTitle.qml` / `CollapsibleHelp.qml` | 分节标题+细分隔线；静态说明折叠为一行 | 配置窗口规则（`design/配置窗口-改版设计.md` 第 5–8 节） |
| `FormGrid.qml` + `FieldRow.qml` | 标签定宽 100px、值列左对齐、控件靠左、说明折叠/常驻状态槽位 | `ui/configgrid.cpp`（含踩坑修复），供设置窗口各子页共用 |
| `StatusBadge.qml` | 状态胶囊（运行/暂停/关机/异常/未就绪） | `ui/statebadgedelegate.cpp` + `vmstate` |
| `ConfirmDialog.qml` | 危险操作二次确认（`D.Dialog`） | 裸 `QMessageBox` 替换 |
| `OperationToast.qml` / `Banner.qml` | 操作结果、连接状态、冷修改/discard 提示、环境警示条 | `showOperationResult`、各页提示条 |
| `EmptyState.qml` / `SearchBox.qml` | 空列表占位；`D.SearchEdit` 搜索框 | 各页空态/搜索框 |
| `CheckCard.qml` / `QuickAction.qml` | 环境九项卡片；主页快捷卡 | 环境管家 + 主页新组件 |

**布局/交互硬规则（从旧坑与评审决定固化，写入组件注释与检查脚本）：**
- 标签列固定宽 + 值列 `Layout.fillWidth: true`；控件 `Layout.preferredWidth` 不压列；每个设置子页独立 `ScrollView`；
- 导航/库/标签用显式宽度分配（不依赖 `ListView` 默认建议宽挤占内容）；
- 静态说明折叠、动态状态常驻；只有底部主按钮为主色，局部动作描边；
- **入口唯一性规则**：同一动作在工具栏/菜单/右键/标签页的可用性与文案由 `ShellState` 同一规则计算，不出现“菜单能用按钮灰”分叉；
- **已验证的简化规则**：无「标签页」菜单；无工具栏「库」按钮；环境已就绪时主页不显示副标题与就绪提示条；仅未就绪显示黄色警示条。

---

## 6. 页面迁移映射表（VMware 风格 + QML）

| 旧文件（行数） | 新 QML（src/qml/） | 新 C++ 控制器/模型（src/view/） | 复用逻辑（不动） | 关键交互/风险点 |
|---|---|---|---|---|
| `mainwindow.cpp`(182) + `main.cpp` | `AppShell.qml`、`MenuBar.qml`、`MainToolBar.qml`、`LibraryPanel.qml`、`WorkspaceTabs.qml`、`StatusBar.qml`、`StartupOverlay.qml` | `AppController`、`ShellState`、`SettingsController` | `appconfig`、`settingslogic`、`versioninfo`、单实例 | 菜单/工具栏/库/标签联动与门控；启动闪屏去 QWidget；首选项 `D.DialogWindow` |
| `vmlistpage.cpp`(1637)、`vmlistmodel.cpp`(333)、`vmrowdelegate.cpp`(332)、`statebadgedelegate.cpp`(191) | `pages/HomeView.qml`、`components/VmTable.qml`、`components/QuickAction.qml`、`LibraryPanel.qml` 的树/右键/拖拽、`pages/VmTabView.qml`（关机/暂停/保存摘要卡） | `VmController`、`VmListModel`（复用+补角色）、`ShellState` | `libvirtservice`、`vmstate`、`vmorganization`、`snapshotlogic`、`importlogic` | 库点击/双击/拖拽/右键；主页就绪时无副标题/提示条、未就绪才警示；工具栏门控；已关机标签摘要（取配置关键值） |
| `vmconfigdialog.cpp`(79)、`vmdetailpage.cpp`(2879)、`configgrid.cpp`(168)、`configtransaction.cpp`(89) | `dialogs/ConfigDialog.qml`（`D.DialogWindow`，页签：硬件/选项）；`sections/ComputeSection.qml`、`DiskSection.qml`、`NetworkSection.qml`、`BootSection.qml`、`DisplaySection.qml`；`options/GeneralOption.qml`、`PowerOption.qml`、`SnapshotOption.qml`、`ShareOption.qml`、`ToolsOption.qml`、`AdvancedOption.qml` | `ConfigController`、`ConfigTransaction` 适配、磁盘/网卡/快照列表模型 | `vmconfiglogic`、`snapshotlogic`、`domaincopy`、`exportlogic`、`sharelogic`、`isolibrary`、`libvirtreader/writer`、`poolpolicy` | 硬件设备列表（内存/处理器/硬盘/CD-DVD/网络/显示/引导）+ 添加/移除；选项页（常规/电源管理/快照/文件互通/客机工具/高级）；冷修改常驻黄色提示；未保存修改确认；桥接灰置；同 VM 单实例复用 |
| `vmdetailpage` 快照分节 | `dialogs/SnapshotManager.qml`、`components/SnapshotTree.qml` | `SnapshotController` | `snapshotlogic`、`domaincopy`（克隆） | 树形节点自绘（无内置 TreeView）；拍摄/转到/克隆/删除；恢复与删除二次确认；UEFI 快照受限口径沿用 |
| `storagepage.cpp`(403) | `pages/StorageView.qml` | `StorageController` | `libvirtservice` 池接口、`poolpolicy` | 工具标签单例；主从布局；容量条；卷表；默认池/删除确认 |
| `isolibrarypage.cpp`(925) | `pages/IsoLibraryView.qml`、`dialogs/IsoImportDialog.qml`、`components/MediaPickerPopup.qml` | `IsoController` | `isolibrary`、`importlogic`、`downloadlogic`、`isodownloader`、`mirrorlogic` | 工具标签；筛选 chips/收藏/排序；详情与插入到虚拟机；与控制台/设置共用 `MediaPickerPopup` |
| `envmanagerpage.cpp`(1777) | `pages/EnvManagerView.qml`、`components/CheckCard.qml`、`components/InstallPanel.qml` | `EnvController` | `envdetector`、`setuporchestrator`、`setupstate`、`repairplan`、`packagekitservice`、`mirrorlogic/downloadlogic`、`helperclient` | 工具标签；九卡片（绿/黄/红+修复建议）；安装进度/日志；polkit 弹窗；状态联动 chip/库标签/主页警示条（仅未就绪） |
| `wizard/createwizard.cpp`(774) | `dialogs/CreateWizard.qml`、`wizard/steps/TypeStep.qml`、`MediaStep.qml`、`OsStep.qml`、`LocationStep.qml`、`HardwareStep.qml`、`SummaryStep.qml` | `WizardController` | `wizardlogic`、`xmlbuilder`、`osidentity`、`capabilitytable`、`isolibrary`、`errorl10n` | 6 步 + 典型/自定义；步骤可点击回看；校验停留当前步；创建成功后选中并打开 VM 标签 |
| `settingsdialog.cpp`(146) | `dialogs/PreferencesDialog.qml` | `SettingsController`（+ `AppController::setLanguage`） | `appconfig`、`settingslogic`、`versioninfo`、`isodownloader/mirrorlogic` | 常规（含**语言：跟随系统/简体中文/English**，即时生效）/显示后端（内置控制台 vs 外部 viewer）/ISO 与下载/存储/关于 |
| `viewertabbar.cpp`(147)、`viewersession`、`viewerlauncher` | `external` 模式保留（外部 virt-viewer 进程）；不再有单独 QML 标签栏组件 | `ViewerController`（薄封装） | `viewerlauncher`、`viewersession` | 2.0.0 默认 builtin；external 仅作设置/菜单回退 |
| `console/*`（见 §8） | `pages/ConsoleView.qml`、`console/SpiceDisplayItem.qml`、`console/ConsoleToolbar.qml`、`components/PowerMenu.qml`（主工具栏与控制台工具栏共用） | `ConsoleController`、`SpiceDisplaySession` | 见 §8.1 | 控制台嵌在 VM 标签内；电源下拉复用主工具栏同一组件；状态栏设备项；输入焦点与 Ctrl+Alt 释放；多标签并发 |

### 6.1 控制器契约示例（约定格式）

```cpp
// src/view/shellstate.h（示意）
class ShellState : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString selectedDomain READ selectedDomain WRITE setSelectedDomain NOTIFY changed)
    Q_PROPERTY(QString currentTab READ currentTab NOTIFY changed)
    Q_PROPERTY(bool libraryVisible READ libraryVisible WRITE setLibraryVisible NOTIFY changed)
    Q_PROPERTY(bool envReady READ envReady NOTIFY envChanged)
    Q_PROPERTY(int envMissingCount READ envMissingCount NOTIFY envChanged)
    Q_PROPERTY(VmPowerState activeVmPowerState READ activeVmPowerState NOTIFY changed)
public:
    Q_INVOKABLE void openVmTab(const QString &domain);
    Q_INVOKABLE void openToolTab(const QString &tool); // env | iso | storage
    Q_INVOKABLE void closeTab(const QString &tabId);
    Q_INVOKABLE void home();                           // 回到主页标签
signals:
    void changed();
    void envChanged();
    void configRequested(const QString &domain);
    void snapshotRequested(const QString &domain);
    void wizardRequested();
};
```

```qml
// 页面只消费 ShellState/控制器与模型，不写业务逻辑
D.ApplicationWindow {
    id: shell
    D.TitleBar { }
    // MenuBar / MainToolBar / LibraryPanel / WorkspaceTabs / StatusBar（由 AppShell 组合）
    // 环境就绪时主页只渲染标题 + 快捷操作 + 虚拟机列表（无副标题/提示条）
}
```
---

## 7. 测试与验收策略

### 7.1 保持不变（继续在 ctest 里跑）

全部不依赖界面的单测：`appconfig`、`vmorganization`、`settingslogic`、`envdetector`、`packagekitservice`、`helper`、`orchestrator`、`xmlbuilder`、`wizardlogic`、`vmconfiglogic`、`snapshotlogic`、`libvirt*`、`clone*`、`net*`、`nat`、`mirrorlogic`、`downloadlogic`、`isolibrary`、`isoimport`、`osidentity`、`poolpolicy`、`repairplan`、`sharelogic`、`uitokens`、`viewerlauncher`、`viewersession`、`errorl10n`、`versioninfo`、`vmstate` 等（约 45+ 项）；控制台纯逻辑 `test_console`/`test_powercontrol`/`test_isocontrol`（其中引用 QWidget 的断言拆出）。

### 7.2 需要重写/替换的界面测试

| 旧测试 | 处置 |
|---|---|
| `test_ui_matrix.cpp`（200 checks，直接查 QWidget 树/布局/文本） | 新增 `test_qml_matrix.cpp`：`QQmlEngine` 离屏加载 `AppShell` 及各页面/模态组件，按 `objectName` 查对象树，断言属性/模型角色/信号接线/文案复用；逐条映射旧 200 条（无富文本菜单、栅格标签列 100px、状态胶囊、配置入口等），并新增外壳断言（见 §7.3） |
| `theme_probe.cpp`（Widget 截图探针） | 新增 `qml_theme_probe`：`QQuickWindow::grabWindow()`（离屏用 `QSG_RHI_BACKEND=software` 或 `QT_QUICK_BACKEND=software`，真机用 `DISPLAY`+xcb）输出亮/暗基线图到 `evidence/2.0.0/theme/`；场景至少覆盖：主页、运行中控制台、虚拟机设置（硬件/选项）、快照管理器、新建向导、环境管家、ISO 库、存储池；采样平均亮度证明真的重绘 |
| `test_vmdetailpage.cpp`、`test_storage_iso_view.cpp`、`test_createwizard.cpp`（依赖 Widget 页面） | 拆成控制器/逻辑层断言 + QML 组件结构断言；旧 Widget 版断言在删除页面时移除 |
| `console_integration.cpp`、`isocontrol_ui.cpp`、`powercontrol_ui.cpp`（绑定 Widget 控件） | 逻辑部分保留纯逻辑单测；UI 绑定改为 `SpiceDisplayItem`/`ConsoleView`/`PowerMenu`/`MediaPickerPopup` 的 QML 断言；真实连接验证保留手动验收 + 可选真机集成用例 |

### 7.3 QML 质量门与外壳断言清单

- `qmllint` 接入构建/CI：`src/qml/**/*.qml` 零 error；禁止硬编码十六进制色值（脚本扫描 `#"` + `Tokens.qml` 白名单）。
- `test_qml_matrix` 必须覆盖外壳与评审决定：
  1. 菜单栏恰为 5 个顶级菜单（文件/编辑/查看/虚拟机/帮助），**不存在「标签页」菜单**；`查看›显示/隐藏库`、`虚拟机›关闭电源▸/快照▸` 子菜单存在；
  2. 工具栏**不存在「库」切换按钮**，首个控件为**电源下拉**；无选中 VM 时整组禁用；选中已关机 VM 时主按钮显示「启动」且下拉仅「启动」可用；选中运行中 VM 时主按钮显示「关机」，下拉中正常关机/强制关机…/重启/强制重启…/暂停/保存状态可用，启动/恢复状态/放弃保存状态禁用；已暂停时主按钮显示「继续」；下拉必须包含**强制关机…**与**强制重启…**两项危险动作（红色 + 需确认），点击后弹出 `ConfirmDialog`（文案含数据丢失提示），取消不执行、确认才调用对应 `LibvirtService` 方法；键盘 `↓`/`Enter`/`Esc` 行为正确；主工具栏、控制台工具栏、`虚拟机` 菜单、库右键四处的动作集合与门控一致；
  3. 库显隐：库标题栏折叠箭头与 `查看›显示/隐藏库` 都能切换 `ShellState.libraryVisible`，且状态同步；
  4. 标签：主页常驻不可关；同 VM 打开标签幂等；关闭 VM 标签不改变 VM 电源（信号/状态断言）；工具标签各至多一个；
  5. 环境状态：`envReady=true` 时主页**不渲染**副标题节点与 `.env-strip`（对象树中不存在或不可见）；`envMissingCount>0` 时显示黄色警示条且文案含缺失项与一键安装入口；工具栏 chip 文案/颜色随状态切换；环境管家徽标同步；
  6. 虚拟机设置：硬件/选项两页签切换、左侧设备列表、`FormGrid` 标签列 100px、每子页有 ScrollView、冷修改常驻提示可见、未保存修改触发确认；
  7. 快照管理器：树根“你在这里”+ 子节点缩进/展开、转到/删除确认；
  8. 向导：6 步、典型/自定义、上一步/下一步禁用态与摘要一致；
  9. **语言切换（中/英）**：设置 `ui/language` 为 `en_US` 后，`QTranslator` 装卸 + `QQmlEngine::retranslate()` 生效且持久化；断言菜单栏/工具栏/标签/库/主页/模态窗口标题在切换后由中文变为英文并可切回；`system` 模式按 `QLocale::system()` 解析；英文译文缺失时回落中文源文案不崩溃；
  10. **英文布局**：英文模式下关键页面（主页、库+列表、状态栏、虚拟机设置、快照管理器、向导、环境管家）无文案溢出/截断导致的布局破坏（宽度断言或截图检查）。
- **截图探针矩阵**：亮/暗 × 中/英 组合至少覆盖主页、运行中控制台、虚拟机设置（硬件/选项）、快照管理器、新建向导、环境管家、ISO 库、存储池、首选项（语言设置）。
- 真机点验清单：亮/暗主题、1.75 缩放、中文与英文文案、键盘焦点/快捷键（Ctrl+Alt 释放、Ctrl+Tab、Ctrl+W、F5）、polkit 授权、移除 virt-viewer 的干净环境、右键菜单与拖拽手感。

### 7.4 验收矩阵

- 39 条验收项中不依赖界面的条目沿用原证据；**UI 交互类条目在 2.0.0 上重跑**并在验收追溯矩阵新增 2.0.0 证据路径（`evidence/2.0.0/P*/`）。
- 1.4.1 的 G5 签字、T-20 回填不受影响（1.4.1 分支/标签冻结）。

---

## 8. 1.5.0 控制台处置方案（重点）

### 8.1 资产处置表

| 现有资产 | 处置 | 理由 |
|---|---|---|
| `console/spicegraphics.*`、`spiceframe.*`、`consolesessions.*`、`powercontrol.*`、`isocontrol.*` | **原样保留**（纯逻辑，单测继续） | 无 UI 依赖，协议/门控规则不重写 |
| `console/glibeventbridge.*` | **原样保留** | GLib 默认主循环非阻塞驱动已实证（4ms 基线、环境变量可调） |
| `console/spicedisplay.*`（515 行 QWidget） | **拆分重做**：spice-glib 会话/通道/帧缓冲/输入逻辑抽为 `SpiceDisplaySession`（QObject，非 Widget）；绘制与输入映射改为 `SpiceDisplayItem`（QQuickPaintedItem） | 只搬“承载壳”，不重写协议 |
| `console/consoletabwidget.*`、`powercontrolbutton.*`、`mediacontrolwidget.*` | **不迁移**，由 QML 重做：VM 标签承载控制台（`ConsoleView.qml` + `WorkspaceTabs.qml`）、`ConsoleToolbar.qml`、`PowerMenu.qml`、`MediaPickerPopup.qml` | VMware 风格下“每个 VM 一个工作区标签”，不再有独立控制台 QTabWidget |
| `ui/viewertabbar.*`（伪标签） | `external` 模式保留；builtin 模式用工作区 VM 标签 | 回退路径不破坏，且不作为默认控制台 |
| `design/一体化控制台-界面效果图_2026-12-16.html` | 作为控制台视觉基线之一；与 VMware 风格外壳统一（工具栏/状态栏按本方案） | 已评审的效果图继续可用 |
| 未提交的 widget 控制台改动 | 纯逻辑/CMake 选项部分保留；Widget 承载层后续投入冻结 | 避免同一功能做两遍 UI |

### 8.2 QML 控制台结构与交互

```
WorkspaceTabs.qml（VM 标签：Windows 11 专业版）
└─ pages/ConsoleView.qml
   ├─ console/SpiceDisplayItem.qml（画面、焦点、键鼠、滚轮、光标、缩放映射）
   ├─ 顶部浮层（可选）：VM 名 · 运行中 · 分辨率 · 输入捕获状态
   └─ StatusBar.qml（AppShell 底部状态栏）：硬盘 / CD-DVD(当前 ISO) / 网络 / USB / 显示 + Ctrl+Alt 提示
```

- **工具栏 / 菜单联动**：当前标签/选中 VM 的电源态决定主工具栏**电源下拉**（主按钮默认动作 + ▾ 完整列表，含强制关机/强制重启）与 `虚拟机` 菜单、库右键、控制台工具栏（复用同一 `PowerButton`/`PowerMenu` + 快照 + 更换 ISO + CAD + 适应窗口/全屏/截图）的可用性；全部调用 `LibvirtService` 现成方法与 `console::powercontrol`/`isocontrol` 门控；**强制关机/强制重启在所有入口都必须走 `ConfirmDialog`**（危险色 + 数据丢失影响说明）。
- **标签交互**：打开/切换/关闭标签由 `ShellState` 管理；关闭标签只 `disconnect()` SPICE、移除显示会话，不触碰 VM 电源；VM 关机不自动删标签（显示已关机/摘要或按现有提示）；切标签自动切换工具栏门控与状态栏设备信息。
- **输入与焦点**：`SpiceDisplayItem` 接收焦点与键鼠事件并转发给 `SpiceDisplaySession`；`Ctrl+Alt` 释放捕获并更新状态栏提示；Tab/快捷键不截获；标签切换时释放捕获、焦点正确转移；全屏 `Esc`/`Ctrl+Alt+Enter` 退出。
- **多标签并发**：非当前标签降频/暂停刷新；同时连接数上限沿用 1.5.0 风险缓解。
- **C++ 侧类**：
  - `SpiceDisplaySession`（QObject）：保留原 `SpiceDisplay` 内部 spice-glib pImpl（头文件不暴露 glib 类型）、glib bridge 引用计数、帧缓冲/脏矩形/远端光标；发 `frameChanged()`、`cursorChanged()`、`connectedChanged(bool,QString)`、`statsChanged(QString)`；提供 `Q_INVOKABLE` 输入接口与 `sendCtrlAltDel()/requestScreenshot()`；密码不进入日志/信号。
  - `ConsoleController`（QObject）：`openConsole(domain)` 从运行态 XML（`VIR_DOMAIN_XML_SECURE`）解析 SPICE 端点（`spicegraphics::parse`）→ 创建/复用 `SpiceDisplaySession`；电源/ISO 动作经 `powercontrol`/`isocontrol` + `LibvirtService`；会话元数据交给 `ConsoleSessionManager`；与 `VmListModel`/`ShellState` 电源态同步。

### 8.3 性能与渲染路线

- **首选**：`QQuickPaintedItem` + `QImage`（脏矩形局部重绘），P0/P6 测 1080p/4K 帧率与 CPU。
- **备选（若不达标）**：`QQuickItem` + `QSGSimpleTextureNode` / `QQuickRhiItem`（Qt 6.8 可用）上传纹理 GPU 合成；或非当前标签降频/暂停刷新。
- **输入与焦点**：在 QML 下重新验证 Tab/快捷键冲突、Ctrl+Alt+Del、输入法状态；相对/绝对指针与剪贴板按 1.5.0 阶段 5 范围。
- **线程**：沿用现有 GLibEventBridge（GUI 线程非阻塞定时驱动，不引入双循环阻塞）；若实测 GUI 线程受刷新影响，再评估把 spice 会话挪工作线程 + 帧信号跨线程投递，作为 P6 内部优化项记录。

### 8.4 与 1.5.0 控制台方案设计文档的差异

| 维度 | 1.5.0 方案（Widgets） | 本方案（QML，2.0.0） |
|---|---|---|
| 显示承载 | `SpiceDisplayWidget(QWidget)` 自绘 | `SpiceDisplayItem(QQuickPaintedItem)`（必要时 QQuickRhiItem） |
| 多标签容器 | `ConsoleTabWidget(QTabWidget)` | `WorkspaceTabs.qml` 中的 VM 标签 + `StackLayout` |
| 工具栏/电源/ISO | `ConsoleToolbar`/`PowerControlButton`/`MediaControlWidget`（QWidget） | `ConsoleToolbar.qml`/`PowerMenu.qml`/`MediaPickerPopup.qml`（DTK QML 控件）+ 主工具栏/`虚拟机`菜单联动 |
| 纯逻辑/桥接 | `spicegraphics/spiceframe/consolesessions/powercontrol/isocontrol/glibeventbridge` | **完全沿用** |
| 回退路径 | `external` virt-viewer | **不变** |

### 8.5 版本与时间线建议

- **推荐（默认）**：不发 1.5.0 Widgets 版控制台；把 1.5.0 已完成的纯逻辑与桥接沉淀为 2.0.0 控制台底座，2.0.0 一次性交付“QML VMware 风格界面 + 一体化控制台”。理由：避免同一控制台 UI 在 Widgets 与 QML 各做一遍，也避免双轨维护。
- **备选**（若业务要求尽快交付无 virt-viewer 能力）：先把 1.5.0 Widgets 控制台按现方案收尾发布，2.0.0 再按本方案迁移；代价是控制台 UI 工作做两遍、两次验收。
- 无论哪条，1.4.1 签字基线、T-20 回填冻结在各自版本口径，不被 2.0.0 覆盖。
---

## 9. 分阶段路线图（每阶段独立交付、独立验证、可回退）

> 不填人天/工期，只给阶段目标、范围与出口标准；证据目录 `evidence/2.0.0/P*/`；全程 `KVM_UI_BACKEND=widgets|qml` 并存，1.4.1 已签构建不受影响。

### P0 · 技术验证 spike（不交付用户功能）

- 安装 `qt6-declarative-dev`、`libdtk6declarative-dev`，实测 CMake 目标名（预期 `Dtk6::Declarative`）与 `Qt6::Quick/Qml` 链接；
- 最小 QML：`D.ApplicationWindow` + `D.TitleBar` + `D.Menu/D.DialogWindow/D.Dialog/D.Button/D.Switch` 跑通；`DGuiApplicationHelper` 亮/暗切换与 `Tokens` 单例联动；
- qrc 打包 QML 的加载路径；`lupdate` 抽取 QML `qsTr`；
- `SpiceDisplayItem` 帧上传 spike（静态/录制帧或接 1.5.0 spice 桥接），测 1080p 连续帧率与 CPU；
- 测试链：离屏 `QQmlEngine` 对象树断言、`QQuickWindow::grabWindow()` 软件后端出图、`qmllint`、`qmltestrunner`；
- **翻译链验证**：`lupdate` 抽取 `.qml` + `translate()` → `kvm-assistant_en.ts` → `lrelease` 生成 `.qm`；最小 QML 上验证 `QTranslator` 装卸 + `QQmlEngine::retranslate()` 能即时切换 `D.Menu/D.DialogWindow/D.Button` 等 DTK QML 控件文案（不重启生效）；
- 文件选择（deepin 原生表现）、单实例、`StartupOverlay`、所需运行时 QML 模块最小集合。
- **出口**：spike 报告（依赖 / 性能 / 测试链三项结论）+ 可运行最小 QML demo；任一项不可行则在此暴露并调整 §8.3 或降级。

### P1 · 核心库拆分、外壳与设计系统

- 抽 `kvm-assistant-core` 静态库；新增 `KVM_UI_BACKEND` 开关与 QML 目标；`AppController` + `ShellState`；
- `AppShell.qml`：`D.ApplicationWindow` + `D.TitleBar` + `MenuBar.qml`（5 个下拉菜单，含二级子菜单、快捷键标注、禁用态；**无「标签页」菜单**）+ `MainToolBar.qml`（从**电源下拉**开始：`PowerButton.qml` 主按钮 + `PowerMenu.qml` 下拉列表；**无「库」按钮**）+ `LibraryPanel.qml` 骨架 + `WorkspaceTabs.qml` 骨架 + `StatusBar.qml` 骨架 + 全局 Toast/确认框宿主；`PowerMenu` 动作模型由 `ShellState.powerActions` 提供（含危险项标记与确认接线）；
- `Tokens` QML 单例（读取 `uitokens.cpp` 值）；核心组件 `FormGrid/FieldRow/Card/PageHeader/SectionTitle/StatusBadge/ConfirmDialog/EmptyState/Banner/CollapsibleHelp/SearchBox/CheckCard/QuickAction`；
- `StartupOverlay.qml`；`PreferencesDialog.qml`（首选项，含**常规 › 语言：跟随系统/简体中文/English**）+ `SettingsController`；`AppController::setLanguage` + `AppConfig` 的 `ui/language` 键 + 运行时切换（`QTranslator` 装卸 + `engine.retranslate()`）；`translations/kvm-assistant_en.ts` 管线接入 CMake/lupdate；About 页；占位页面路由。
- **出口**：`KVM_UI_BACKEND=qml` 可启动、5 菜单可展开/收起/二级子菜单、工具栏**电源下拉**（主按钮默认动作 + ▾ 完整列表，含强制关机/强制重启危险项与确认接线）可用且门控与 `ShellState` 联动、库显隐双入口生效、亮/暗截图基线出图、`qmllint` 0 error、`Tokens` 对比度测试仍绿；**首选项内切换中文/English 即时生效且持久化（退出重开保持）**。

### P2 · 库 + 主页 + 虚拟机标签（关机态）

- `LibraryPanel.qml`：本机→文件夹→VM 树、搜索、状态点、选中/双击、右键菜单（电源/设置/快照/ISO/克隆/重命名/备注/日志/删除）、拖拽归类、底部工具区（环境管家/ISO 库/存储池入口与状态标签）；
- `HomeView.qml`：标题 + 3 张快捷操作卡 + 虚拟机列表（名称/状态/系统/网络/位置/最近修改）；**环境已就绪时无欢迎副标题、无就绪提示条**；未就绪时显示黄色警示条（缺失项 + 一键安装 + 跳转环境管家）；空态/连接异常横幅；
- `VmTabView.qml`：已关机/已暂停/已保存状态卡（首选动作 + 8 项摘要网格）；启动后切到 `ConsoleView` 占位；
- `VmController` + 复用 `VmListModel`（补角色）；`ShellState` 标签管理（主页常驻、同 VM 幂等、关闭不改电源、工具标签单例）；
- **出口**：库/主页/标签/工具栏/菜单同一套门控一致；**电源下拉在真实 VM 状态（已关机/运行中/已暂停/已保存）下主按钮标签、默认动作与下拉门控正确，强制关机/强制重启二次确认并生效**；右键菜单全动作可用；环境就绪态切换测试通过（主页无副标题/提示条）；对象树断言覆盖 §7.3 第 1~5 项；本阶段全部界面文案同步产出英文译文并随语言切换即时刷新；真机点验列表/库/拖拽/右键（中/英各一次）。

### P3 · 虚拟机设置（硬件/选项）+ 快照管理器

- `dialogs/ConfigDialog.qml`（`D.DialogWindow`，硬件/选项页签，同 VM 单实例复用）：硬件左侧设备列表（内存/处理器/硬盘/CD-DVD/网络适配器/显示/引导选项 + 添加/移除）与右侧表单；选项页（常规/电源管理/快照/文件互通/客机工具/高级）；
- 各子页复用 `FormGrid`（标签 100px 基线、值列左对齐、独立 `ScrollView`）；冷修改常驻黄色提示；未保存修改确认（`ConfigTransaction` 适配）；
- `dialogs/SnapshotManager.qml` + `SnapshotController`：快照树（“你在这里”+ 分支）、拍摄/转到/克隆/删除、详情、确认与 UEFI 受限口径；
- **出口**：六分节能力逐项有落点（对应 `KVM助手-VMware风格界面功能分配_2026-12-17.md` §4）；`vmconfiglogic/snapshotlogic` 单测绿；亮/暗基线图（设置硬件/选项、快照管理器）；真机编辑配置与快照操作生效；对象树断言覆盖 §7.3 第 6~7 项；本阶段文案英文译文 + 语言切换刷新生效、英文表单无截断。

### P4 · 存储池 + ISO 镜像库（工具标签）

- `pages/StorageView.qml` + `StorageController`：池列表/容量条/卷表/新建/设为默认池/删除确认；
- `pages/IsoLibraryView.qml` + `IsoController`：导入 ISO…/下载镜像…/刷新、筛选 chips/收藏/搜索/排序、详情与 SHA-256、插入到虚拟机…/弹出光驱；`MediaPickerPopup.qml` 公共弹层（供设置、控制台、ISO 库复用）；
- 工具标签单例与库底部/菜单/主页快捷卡入口联动；
- **出口**：池/ISO 全流程与真机点验；对象树断言覆盖；ISO 库/存储池亮暗基线图；本阶段文案英文译文 + 语言切换刷新生效。

### P5 · 环境管家 + 新建向导

- `pages/EnvManagerView.qml` + `EnvController`：九项检测卡片（名称/三态/修复建议与 `envdetector` 一致）、状态汇总徽标、重新检测、一键安装缺失项（`SetupOrchestrator`，进度/日志/结果，polkit 弹窗）；`envReady/envMissingCount` 同步到工具栏 chip、库底部标签、主页警示条；
- `dialogs/CreateWizard.qml` + `WizardController`：6 步（配置类型典型/自定义→安装介质→客户机操作系统（osidentity 识别 + UEFI/TPM 提示）→名称和位置（默认池回退、文件夹）→硬件→摘要）；步骤回看、校验停留当前步、错误文案 `errorl10n`；完成后打开该 VM 标签；
- **出口**：九项检测全绿路径、PK 安装/授权链路、向导创建 VM 出现在库并打开标签；`envdetector/orchestrator/wizardlogic` 单测绿；对象树断言覆盖 §7.3 第 8 项与环境卡片；亮暗基线图；九卡片/向导英文译文 + 语言切换刷新生效、长文案不截断。

### P6 · 控制台 QML 化（并入 1.5.0 逻辑底座）

- `SpiceDisplaySession`（从 `spicedisplay` 拆出）+ `SpiceDisplayItem` + `ConsoleController` + `ConsoleView.qml`（VM 标签内嵌画面）+ `ConsoleToolbar.qml`/`PowerMenu.qml`/`MediaPickerPopup.qml` 接入主工具栏、`虚拟机`菜单、状态栏设备项与 Ctrl+Alt 提示（控制台工具栏的电源菜单复用主工具栏同一 `PowerButton/PowerMenu` 组件）；
- 电源下拉完整动作（启动、正常关机、强制关机…、重启、强制重启…、暂停/继续、保存/恢复/放弃状态）、更换 ISO、CAD、缩放/适应窗口/全屏、截图；保留 external 回退；`KVM_BUILTIN_CONSOLE` 切到 QML 模块；
- 复测帧率/CPU/焦点/输入法/多标签并发（非当前标签降频）；`Ctrl+Alt` 释放与状态栏提示同步。
- **出口**：多标签（≥2）同时打开、切换流畅、关闭标签不影响 VM 电源；**控制台工具栏/主工具栏/菜单/库右键使用同一电源下拉组件与门控，强制关机/强制重启确认后生效**；电源/ISO 门控与二次确认；亮暗主题一致；无 virt-viewer 的干净环境「打开显示」可用；控制台逻辑单测继续绿；对象树断言与真机点验通过；控制台工具栏/电源菜单/ISO 弹层/状态栏提示（含 Ctrl+Alt 文案）英文译文 + 语言切换刷新生效。

### P7 · 切换默认、清理与 2.0.0 交付

- `KVM_UI_BACKEND` 默认切 qml；删除 `src/ui/` 旧页面/delegate/`configgrid`/旧 `main.cpp` 装配；
- 重写/清理界面测试与 `theme-probe`；更新 `debian/control`、CMake、man、发布说明、验收矩阵与 `evidence/2.0.0/` 证据；
- **英文全量回归**：`en.ts` 覆盖率检查（`lupdate` 后未翻译条目清单清零或有登记豁免）；亮/暗 × 中/英截图矩阵；逐页检查英文长文案不截断/不撑破；`LANG=en_US` 新会话启动与首选项切换两种路径都验证；
- `lintian` 复核 0E/0I/0W；隔离副本 `/tmp/kvmdeb-2.0.0` 打包（沿用两条 override，源工程 `debian/rules` 不碰）；
- **出口**：干净 deepin 25 安装 → 启动 → 全页面点验（中/英各一遍）+ ctest 全绿（环境性项除外）+ lintian 0E/0I/0W；2.0.0 deb 构建并包级验证；旧 UI 删除后无死引用；文档（本方案、功能分配、进度交接）全部同步。

---

## 10. 风险与缓解

| 风险 | 等级 | 缓解 |
|---|---|---|
| DTK Declarative 文档/示例少，行为与预期不符 | 中高 | P0 先跑通要用到的全部 DTK QML 组件（ApplicationWindow/DialogWindow/Menu/Button/Switch/SearchEdit/FloatingMessage/TabBar）；锁定 6.7.52+；必要时原生 QtQuick 控件 + `D.Control`/`Tokens` 兜底 |
| 外壳联动复杂（菜单/工具栏/库/标签/状态栏/主页/环境状态）出现门控分叉 | 中高 | 统一收口到 `ShellState` 单一规则；对象树断言覆盖 §7.3 第 1~5 项；各入口只调同一 `Q_INVOKABLE` |
| QML 无内置 TreeView/TableView，快照树、库树、VM 列表需自建 | 中 | `ListView` + 表头/递归 `TreeRow` 组件；P2/P3 先做最小树/表验证；不引额外依赖 |
| 列表性能（VM/ISO 上千条、磁盘/网卡行） | 中 | `ListView` 复用委托、避免重型绑定；必要时过滤模型/分页；P2/P4 压测 |
| SPICE 帧上传性能不足 | 中高 | P0 spike 先测；不达标走 `QQuickItem` + 纹理节点 / `QQuickRhiItem`；非当前标签降频 |
| QML 键盘焦点/输入法与 SPICE 抢焦点、Ctrl+Alt 释放不生效 | 中 | `SpiceDisplayItem` 明确焦点策略；工具栏/标签不截获按键；输入法关闭态处理；真机手测 |
| 模态窗口（设置/快照/向导/首选项）焦点与 `Esc`/未保存确认行为不一致 | 中 | 统一 `ModalHost` 约定（`D.DialogWindow`/`D.Dialog`）；`Esc` 与关闭按钮走同一确认路径；对象树断言覆盖 |
| 菜单栏在 deepin 上观感与 DTK 原生应用不同 | 低 | 保留传统菜单栏为对齐 VMware；样式走 DTK 令牌；设置中可提供“隐藏菜单栏”（可选） |
| 双轨维护（Widgets + QML 并存期） | 中 | 阶段短、每页切换后立即删旧页；`KVM_UI_BACKEND` 只保留到 2.0.0；共享 `base`/`kvm-assistant-core` 避免分叉 |
| 测试重写量大（ui-matrix 200 checks + 探针） | 中 | 先建 `test_qml_matrix` 通用断言工具（对象树 + 属性 + 模型角色）；旧断言作映射清单不重写语义 |
| 打包新增 QML 运行时依赖缺失（干净环境） | 中 | P0 用 `qmlimportscanner` 确定最小模块集写入 `debian/control`；干净 V1 环境试装验证 |
| 翻译遗漏/重复 | 低 | `lupdate` 同时扫 C++/QML；`.qm` 路径沿用；中文回归检查 |
| 2.0.0 大版本切换导致用户预期/回退 | 低中 | external virt-viewer、设置、配置格式、DConfig 兼容；1.4.1 可回装；发布说明标注 UI 重写与已知差异 |
| DTK QML 主题资源（DCI 图标）引用方式与 Widgets 不同 | 中 | P0 验证 `D.IconLabel`/主题图标名或 DCI；图标资源安装路径保持现状 |
| 英文长文案截断/撑破布局、英文译文遗漏、运行时切换后残留旧语言文案 | 中 | 组件宽度自适应 + `elide`/Tooltip；`lupdate` + en.ts 覆盖率门禁；`QQmlEngine::retranslate()` + `languageChanged()` 刷新缓存文案；亮/暗×中/英截图探针；逐页翻译清单随阶段交付 |
| 运行时切换语言时系统弹窗（polkit/文件对话框）不改语言 | 低 | 属系统行为（跟随系统语言），设计稿首选项注明；应用内所有界面文案即时切换即可 |
| 强制关机/强制重启误触或某入口遗漏二次确认 | 中高 | 动作集合与危险标记统一来自 `console::powercontrol` / `ShellState.powerActions`，主工具栏、控制台工具栏、`虚拟机`菜单、库右键复用同一 `PowerMenu`/确认接线；对象树断言覆盖确认弹窗、取消不执行；危险项红色 + 「需确认」标记 |
| 与 1.5.0 控制台并行冲突 | 中 | 冻结 Widget 承载层（§8.1），逻辑层共享；控制台并线 2.0.0（推荐）或分两次交付（备选） |

---

## 11. 打包与交付要点

- **构建**：`CMakeLists.txt` 增加 `qt6-declarative-dev`/`libdtk6declarative-dev` 检测；QML 资源经 qrc 编入主程序（`qt_add_qml_module` 与 `qt_add_resources` 二选一，P0 定案；倾向 `qt_add_qml_module` 便于 `qmllint` 与类型注册）。
- **安装**：可执行、图标、desktop、man、DConfig 元数据、translations 路径不变；若 QML 走 qrc 无需新增数据目录（若外置则安装到 `share/kvm-assistant/qml` 并同步 CMake/说明）。
- **依赖**：`debian/control` 按 §3.1 增删；`lintian` 维持 0E/0I/0W 口径。
- **版本号四处同步**：`CMakeLists.txt`、`debian/changelog`、man、发布说明（2.0.0-1）。
- **打包坑沿用**：隔离副本 `/tmp/kvmdeb-2.0.0` + 两条 override；不动源 `debian/rules`；`dpkg-deb -c` 实证包内文件。

---

## 12. 待评审/待确认项（附推荐默认）

| 项 | 选项 | 推荐默认 |
|---|---|---|
| 界面风格 | VMware Workstation Pro 风格（本 v2 修订，已按此更新） / 沿用 v1 原 Qt 三页结构 | **VMware 风格**（已定） |
| 菜单栏 | 保留 5 个传统菜单（文件/编辑/查看/虚拟机/帮助），移除「标签页」 | **保留 5 菜单**，设置中可隐藏菜单栏；**不恢复「标签页」菜单** |
| 工具栏「库」按钮 | 移除 / 保留 | **移除**（库标题栏折叠箭头 + `查看›显示/隐藏库`） |
| 主页就绪态 | 就绪时不显示副标题与就绪提示条 / 保留 | **就绪时不显示**；仅未就绪显示黄色警示条 |
| 工具栏电源控制形态 | 4 个独立按钮（启动/关机/暂停/重启）/ **电源下拉（主按钮默认动作 + ▾ 完整列表）** | **电源下拉**：主按钮随状态显示 启动/关机/继续；下拉含正常关机、**强制关机…**、重启、**强制重启…**、暂停/继续、保存/恢复/放弃状态；强制项危险色 + 二次确认 |
| 中/英语言切换 | 首选项 › 常规 › 语言：跟随系统 / 简体中文 / English；即时生效 vs 需重启 | **三档、即时生效（无需重启）、默认跟随系统**；选择持久化到 `AppConfig`/DConfig；英文译文缺失回落中文源文案；系统弹窗由系统语言决定 |
| 配置窗口形态 | «虚拟机设置» `D.DialogWindow`（硬件/选项，VMware 风格）/ 旧六分节独立窗 | **硬件/选项页签**（原六分节字段全部落入，不变的是能力，变的是分组） |
| 工具页承载 | 工作区标签（环境管家/ISO 库/存储池单例）/ 模态/独立页 | **工作区标签** |
| 版本号与 1.5.0 去留 | A 2.0.0 合并控制台一次性发；B 先发 1.5.0 Widgets 控制台再迁 2.0.0 | **A**；若需先交付无 virt-viewer 能力选 B |
| 文件夹拖拽排序 | QML 拖拽完整实现 / 先菜单“移动到…”降级 | 优先完整实现；P2 出口卡住则降级并登记缺口 |
| QML 文件形态 | qrc 内嵌 / 安装到 `/usr/share` | **qrc 内嵌** |
| 过渡期双轨 | 保留 `KVM_UI_BACKEND` 到 2.0.0 / 到 2.1 | **到 2.0.0 切换默认后删除旧 UI** |
| Widgets 版 `KVM_BUILTIN_CONSOLE` | 冻结界面层 / 继续完成 | **冻结界面层**，逻辑层共享（§8.1） |
| 主题/图标在 QML 中引用方式 | `D` 控件默认 / 显式主题名 / DCI | P0 实测后定，统一写入 `Tokens`/组件约定 |

### 12.1 P0 spike 定案（2026-12-17，依据 `spike/2.0.0-p0/report.md`）

| 项 | 定案 | 实证依据 |
|---|---|---|
| Q3 树/表缺失 | **自建 ListView+TreeRow**，不引依赖 | 本机 QtQuick.Controls 裁剪 TreeView/TableView.qml |
| Q4 SPICE 渲染 | **QQuickPaintedItem 起步**，P6 真机多标签复核，不达标转 RhiItem | 1080p blit ≈2400–2551fps/单核（下界充足） |
| Q7 QML 打包 | **qt_add_qml_module** | 类型注册 + qmllint 友好；规避 DTK 插件内资源静态误报 |
| Q8 qmlformat | **不装**，手工格式 + qmllint 门禁 | qmllint 6.8.0 可用，非阻塞 |
| DTK import 版本 | **org.deepin.dtk 1.0**（精确化） | qmldir 实测；原方案未写明版本 |
| DTK 类型数 | **102**，六类关键控件齐全 | qmldir 实测 |

---

## 13. 一句话总结

以 1.4.1 已签基线为冻结面，保留 `base/` 与 1.5.0 控制台纯逻辑/桥接并抽 `kvm-assistant-core`，用 **QML + `org.deepin.dtk`** 按 **VMware Workstation Pro 风格**重建“标题栏 + 5 菜单 + 工具栏（**电源下拉**，含强制关机/强制重启）+ 库 + 多标签工作区（主页 / VM 标签 / 工具标签）+ 状态栏 + 虚拟机设置（硬件/选项）+ 快照管理器 + 新建向导 + 首选项（含**中/英语言切换，即时生效**）+ 环境管家/ISO 库/存储池工具标签 + 内嵌控制台”，按 P0~P7 逐页迁移、亮暗×中英截图与对象树断言守门，2.0.0 一次性切换并删除旧 Widgets 界面层；**开发必须始终以我们最新修订的 HTML 设计稿、功能分配文档与本方案为参考，确保最终成果与设计方案一致**。

---

## 14. P0 spike 验证记录（2026-12-17）

依据实施计划 §8 强制同步要求，登记 P0-S1 实证结论（详见 `spike/2.0.0-p0/report.md`）：

- **实证通过**：DTK QML 六类关键控件齐备（102 类型，import 版本 1.0）；qmllint 语法无 error；翻译链 lupdate 抽 11 条 qsTr→en.ts→lrelease 生成 11 条 qm，source 对齐 11/11；SPICE CPU 下界 1080p ≈2400–2551fps、4K ≈233fps（单核占满）。
- **环境阻塞（如实登记，未绕过）**：dev 包 `qt6-declarative-dev`/`libdtk6declarative-dev` 用户已授权安装，但容器 `no_new_privileges` 内核标志阻止 sudo 提权（`dangerouslyDisableSandbox` 重试仍失败）；全系统无 QtQml/QtQuick 开发头。故 C++ 编译类验证（CMake configure 实测 `Dtk6::Declarative`、`retranslate()` 运行时切换、qmltestrunner/grabWindow 实跑）留待可装 dev 包环境补跑，命令见 report.md §7。
- **定案**：Q3/Q4/Q7/Q8 见 §12.1；D2（TreeView/TableView 本机裁剪）与 D4（qmlformat 缺失）精确化结论同步登记。
- **产物**：`spike/2.0.0-p0/`（独立可删），未改产品源码、未碰 1.4.1 与未提交 console 改动。

---

## 15. P1 QML 层交付记录（2026-12-17）

依据实施计划 §8 强制同步要求，登记 P1 不依赖 C++ 编译部分的交付（详见 `KVM助手-2.0.0-P1-QML层交付说明_2026-12-17.md`）：

- **交付**：25 个 QML（外壳 7 + 设计系统组件 17 + 首选项 1）+ qml.qrc + en.ts（86 条全译）+ 禁色值门禁脚本。均为新增文件，未改产品源码、未碰 1.4.1 与 7 项 console 未提交改动。
- **静态验证**：qmllint 25 文件 0 error；禁色值门禁通过（含负向测试）；lrelease 86 finished/0 unfinished；占位符 `%1` 0 处不一致；qrc 引用/磁盘 100% 对齐。
- **契约预留**：QML 侧按 Shell/I18n/Settings context property 契约预留全部接口（见交付说明 §4），C++ 控制器实现后无需改 QML。
- **环境阻塞延续**：C++ 部分（core 库拆分、`KVM_UI_BACKEND` 双轨、5 控制器、appconfig `ui/language`、powercontrol 3 动作、实际编译/ctest/截图）仍待可装 dev 包环境，接口与命令见交付说明 §4。
- **设计稿**：本阶段为骨架落地，无界面设计决定变更，HTML 设计稿无需修改。

---

## 16. P0 补跑完成记录（2026-12-17 晚，dev 包就绪后）

用户在系统侧装好 Qt6 Declarative dev（6.8.0），初版报告的环境阻塞解除。本轮补跑 P0-S1 四项，**全部实证通过，P0 关闭**（详见 `spike/2.0.0-p0/report.md` 更新版）：

- **① CMake**：configure 实测 `Dtk6::Declarative` target OK，`p0_minimal`/`spice_probe` 编译链接成功（28/28）；`DApplication` 实测属 DWidget 模块。
- **② retranslate**：`p0_minimal --lang=zh_CN/en_US` 均实证 `retranslate() done` + `loaded OK`，运行时即时切换成立。
- **③ 测试链**：`tst_minimal.qml` 经 qmltestrunner **5 passed/0 failed**；对象树断言 + `grabToImage` 离屏截图（`/tmp/p0_grab_software.png`）成功。QML 侧无 `grabWindow()`（C++ API），截图走 `Item.grabToImage` 回调。
- **④ SPICE 性能**：真 `QQuickPaintedItem` + `grabWindow` 同步渲染，1080p **365fps**、720p 2113fps、4K 71fps，单核 → Q4 定案不变（PaintedItem 起步，P6 真机多标签复核）。
- **环境补位（进程级，未改系统）**：`Dtk6Declarative` dev config 用 `-DDtk6Declarative_DIR` 指向 linglong 层；QtTest QML 插件用 `QML2_IMPORT_PATH` 指向 linglong 层。标准 dev 环境装 `libdtk6declarative-dev`+`qml6-module-qttest` 后无需补位。
- **Q3/Q4/Q7/Q8 定案维持**，无界面设计变更，HTML 设计稿不改。

---

## 17. P1 C++ 部分完成记录（2026-12-17，dev 包就绪后）

依据实施计划 §8 强制同步要求，登记 P1 全 7 项完成（详见 `KVM助手-2.0.0-P1-QML层交付说明_2026-12-17.md` §4）：

- **结论**：用户装好 Qt6 Declarative dev 后，P1 C++ 部分全部完成并实证。**P1 保持 1.4.1**（用户确认；2.0.0 留到 P7 切 QML 默认时一次 bump）。
- **C1 双轨**：顶层 `KVM_UI_BACKEND=widgets|qml`（默认 widgets），Declarative 仅 qml 轨查找；widgets 构建零变化。
- **C2/C3 逻辑扩项**：`ui/language` 键 8→9（三档校验）、电源动作 6→9（Q1，前 6 项 index 不变 + save/restore/abort，`hasSavedState` 重载门控）；两单测 Passed。
- **C4 core 库**：新增 `kvm-assistant-core` 静态库（37 base + 5 console 纯逻辑），widgets 后端不链接它。
- **C5/C6 接线**：`main_qml.cpp` + `src/view/` 5 控制器实现 QML 预留契约；9 项电源动作闭环到 LibvirtService；`kvm-assistant-qml` 目标 + en.ts + QML 运行依赖入 debian/control。
- **C7 验证**：qml 可执行文件编译链接成功、`--smoke` 离屏加载 AppShell 成功；widgets 48/48 逻辑 ctest 绿；qmllint 25/0 error；禁色值门禁通过。
- **DTK config 补位（进程级，未改系统）**：`-DDtk6Declarative_DIR` 指向 linglong 层；标准 dev 环境装 `libdtk6declarative-dev` 免补位。
- **设计变更**：本阶段无界面设计决定变更，HTML 设计稿不改。`test_qml_matrix` 归 P2（计划 P2 行 246）。

---

## 18. P2 完成记录（库 + 主页 + VM 标签，2026-12-17）

依据实施计划 §8 同步要求，登记 P2 交付（详见 `KVM助手-2.0.0-P2-QML层交付说明_2026-12-17.md`）：

- **控制器**：新增 `src/view/vmlistmodel.*`（Q2 状态归一 key + 4 个新元数据角色 osName/network/location/lastModified + 文件夹过滤/元数据/保存态标志）与 `src/view/vmcontroller.*`（context property `Vm`，订阅 LibvirtService 信号、Shell 树重建、标签 stateKey 同步、9 项电源操作直连）；`ShellState` 补 VM/工具标签单例规则、home 不可关、关闭不改电源、`connectionError/libraryFilter` 与 `importRequested/envInstallRequested`。
- **QML 页面**：新增 `HomeView`（就绪态隐藏副标题与警示条）、`VmTabView`（关机/暂停摘要卡 8 项 + 占位控制台）、`VmTable`（6 列）；重写 `LibraryPanel`（列表树/搜索/拖拽归类/右键 9 项电源 + 确认）、`WorkspaceTabs`（home/vm/tool 路由）；`QuickAction` 自绘卡片；危险项统一汇入 AppShell `globalConfirm`。
- **对象树矩阵**：新增 `tests/test_qml_matrix.cpp` + `qml-matrix` 测试，覆盖【方案】§7.3 第 1~5 项（5 菜单无标签页、电源下拉四态门控与确认、库显隐双入口、标签规则、环境就绪切换），**Passed**。
- **验证**：qml 后端 ctest 54 项 52 通过（仅既有 `libvirtwrite` 基线失败与 `isolibrary` flaky）；widgets 后端 53 项 52 通过（仅 `libvirtwrite` 基线失败）；`--smoke` 加载成功；qmllint 全量 0 error；禁色值门禁通过；en.ts 139 条 0 unfinished + lrelease 通过。
- **运行时新发现（qmllint 不可见）**：`ConfirmDialog` 缺 `open()`（调用报 TypeError）；`SectionTitle` 引用未定义 `row`（ReferenceError）；`PreferencesDialog` 缺 Controls 导入（ScrollView 未定义）；Qt Test 查找 Repeater/ListView 委托须同时遍历 `QQuickItem::childItems()`；容器内测试二进制需 `LD_LIBRARY_PATH` 指向系统 Qt 规避 linglong 层 Qt6Gui 与系统 Wayland 插件错配。
- **设计稿**：本阶段按【设计图】场景 1/3/电源下拉落地，无新增界面设计决定，HTML 设计稿不改。

## 19. P3 完成记录（虚拟机设置 + 快照管理器，2026-12-17）

依据实施计划 §8 同步要求，登记 P3 交付（详见 `KVM助手-2.0.0-P3-QML层交付说明_2026-12-17.md`）：

- **控制器**：`src/view/configtransaction.*` 从 `src/ui/` 迁移（widgets 原文件保留）；新增 `src/view/configcontroller.*`（`ConfigCtl`：详情/磁盘/网卡/存储池/快照列表、pending 事务与 `applyChanges` 五动作下发、即时动作磁盘/介质/网卡/克隆/导出/共享目录/发送按键、冷修改与快照门控）与 `src/view/snapshotcontroller.*`（`SnapshotCtl`：树构建/选中/创建校验/回滚与删除确认文案/下发）；`main_qml.cpp` 注入两个 context property。
- **QML — 硬件/选项双页签**：新增 `ConfigDialog`（`D.DialogWindow`，13 个子页 + 左导航 + 冷修改黄条 + 未应用预览 + 未保存关闭拦截）；硬件 5 个子页组件（`ComputeSection` 内存/CPU 双模式、`DiskSection` 磁盘/CD-DVD 双模式、`NetworkSection`、`BootSection`、`DisplaySection`）；选项 6 个子页（`GeneralOption`、`PowerOption`、`SnapshotOption`、`ShareOption`、`ToolsOption`、`AdvancedOption`）；修复 `FormGrid` 布局不生效并把 `FieldRow.labelWidth` 定为 100。
- **QML — 快照管理器**：新增 `SnapshotManager`（`D.DialogWindow`：动作条 + 门控横幅 + 新建面板含内存开关仅运行且非 UEFI + 左 `SnapshotTree` 递归树 + 右详情 + 回滚/删除二次确认）；新增 `ModalConfirm` 作为对话框内嵌确认层。
- **对象树矩阵**：`tests/test_qml_matrix.cpp` 增 `test_configDialog`/`test_snapshotManager`，覆盖【方案】§7.3 第 6~7 项，**Passed**；新增 `tests/test_configcontroller.cpp`（4 用例）**Passed**。
- **验证**：qml 后端 ctest 55 项 54 通过、widgets 后端 53 项 52 通过（余均为既有 `libvirtwrite` 基线）；`--smoke` 加载成功；qmllint 全量 0 error；禁色值门禁通过；en.ts 354 条 0 unfinished + lrelease 354 finished。
- **运行时新发现（qmllint 不可见）**：`D.DialogWindow` 默认属性 `content` 不接受 `Window`/`Component` 直接赋值 → 改用内嵌 `ModalConfirm` 并把 13 个子页 `Component` 包进隐藏 `Item`；`ConfigController::detail()` 未加载须返回空 map；`sharelogic::validateFolder` 依赖 `Other` 读写权限位（测试需补临时目录权限）。
- **遗留**：亮/暗截图基线（容器无显示环境）与真机点验未做；`Tokens.dark` 尚无 C++ 主题驱动；快照「克隆」、客机工具安装/检查为占位入口。
- **设计稿**：本阶段按【设计图】场景 4/5/6（设置、快照管理器、快照树）落地，无新增界面设计决定，HTML 设计稿不改。

## 20. P4 完成记录（存储池 + ISO 镜像库，2026-12-17）

依据实施计划 §8 同步要求，登记 P4 交付（详见 `KVM助手-2.0.0-P4-QML层交付说明_2026-12-17.md`）：

- **控制器**：新增 `src/view/storagecontroller.*`（`StorageCtl`：pools/volumes/selected/defaultPool/favorites、poolpolicy 校验、新建/删除阻止与确认文案、默认池、QSettings `storage/favoritePools`、订阅 poolsReady/operationFinished/readFailed）与 `src/view/isocontroller.*`（`IsoCtl`：扫描+池内卷合并、来源 chips/搜索/排序缓存、详情与 SHA-256 异步计算、导入/下载/进度、目标光驱门控 targets、媒体候选与插入/弹出、未用清理与删除卷、QSettings `iso/favorites`/`iso/recent`）；`main_qml.cpp` 注入两项。
- **QML 工具标签**：`WorkspaceTabs` 工具 Loader 按 `currentToolId()` 路由 `iso`→`IsoLibraryView`、`storage`→`StorageView`、其余占位（工具标签单例语义保持）；`StorageView` 主从布局 + 容量条 + 卷表 + 新建遮罩 + 删除 `ModalConfirm`；`IsoLibraryView` chips/搜索/排序 + 详情 SHA-256 + 插入/弹出/导入到池/清理确认 + `MediaPickerPopup` + `IsoImportDialog`；`LibraryPanel` 底部工具入口带数量；`AppShell` 接 `onToolTabRequested` 刷新；`MenuBar` 查看菜单增主页/环境管家/ISO 镜像库/存储池/刷新。
- **对象树矩阵**：`tests/test_qml_matrix.cpp` 增 `test_storageToolPage`/`test_isoToolPage`（工具标签单例、MediaPickerPopup 门控与插入），**Passed**；新增 `tests/test_storagecontroller.cpp`（4 用例）、`tests/test_isocontroller.cpp`（5 用例）均 **Passed**。
- **验证**：qml 后端 ctest 57 项 56 通过、widgets 后端 53 项 52 通过（余仅既有 `libvirtwrite` 基线；`isolibrary` 为首跑 flaky、单跑通过）；`--smoke` 加载成功；qmllint 0 error；禁色值门禁通过；en.ts 486 条 0 unfinished + lrelease 486 finished。
- **运行时新发现（qmllint 不可见）**：QML/JS 无 `trimmed()`（用 `.trim()`）；`Layout.tooltip` 不存在（`--smoke` 才报）；`FormGrid/FieldRow` 内控件需显式 `id` 供同文件函数引用（仅 `objectName` 会 `ReferenceError`）；`qBound<qint64>` 显式字面量防歧义；操作后刷新状态用 `requestPools()` 防覆盖。
- **设计稿**：按【设计图】场景 9（ISO 库）与 10（存储池）落地，无新增界面设计决定，HTML 设计稿不改。
- **遗留**：旧 widgets 页面与 `test_storage_iso_view.cpp` 保留至 P7；亮/暗截图基线与真机点验未做。

## 21. P5 完成记录（环境管家 + 新建向导，2026-12-17）

依据实施计划 §8 同步要求，登记 P5 交付（详见 `KVM助手-2.0.0-P5-QML层交付说明_2026-12-17.md`）：

- **控制器**：新增 `src/view/envcontroller.*`（`EnvCtl`：九卡检测合并/计数/summary/badge/host/缺失标题、`envReady/envMissingCount` 同步 `ShellState`、`refresh/install/repair/repairPackages/cancel/resume/runCardAction/requestUninstall/dismissUninstall/dismissBanner/confirmUninstall`、订阅 `SetupOrchestrator` 全部信号 + `PackageKitService` 5 信号 + `HelperClient::finished`、`errorl10n` 映射与取消中性提示、卸载预检阻塞/选项）；`src/view/wizardcontroller.*`（`WizardCtl`：6 步状态与校验停留、`osidentity` 自动识别、`wizardlogic` 校验与 `limitsFor`、`capabilitytable` Win11 UEFI/TPM 提示、`settingslogic` 默认池回退、`vmorg` 文件夹归属、`createDomain` 下发与失败 `errorl10n`、成功 `ShellState::openVmTab`）；`main_qml.cpp` 建 `HelperClient/PackageKitService/SetupOrchestrator` 并注入 `EnvCtl/WizardCtl`，启动 `refresh()`/按设置 `resume()`。
- **QML 环境管家**：`pages/EnvManagerView.qml`（头部徽标/重新检测/一键安装缺失项、重启/重登横幅、九卡 3×3 `CheckCard`、`InstallPanel` 进度/取消/结果/日志、卸载预检遮罩）；升级 `components/CheckCard.qml` 三态+建议+动作；新增 `components/InstallPanel.qml`；`WorkspaceTabs` 路由 `env`→`EnvManagerView`；`LibraryPanel` 底部入口带 `N/9`；`HomeView` 未就绪条带缺失标题且跳转环境管家；`AppShell` 接 `onEnvInstallRequested/onToolTabRequested("env")` 与 `onWizardRequested`。
- **QML 新建向导**：`dialogs/CreateWizard.qml`（900×680 模态、6 步 stepper 可回看、Loader 步骤、校验错误、创建进度面板、上一步/取消/下一步-完成禁用态、创建中拦截关闭、成功程序化关闭）+ `wizard/steps/{Type,Media,Os,Location,Hardware,Summary}Step.qml`（典型/自定义、ISO 路径+ISO 库+稍后安装、OS 卡片+固件徽标/提示、名称/文件夹/默认池/磁盘格式、CPU/内存/磁盘/网络/显卡、摘要+创建后启动开关）。
- **对象树矩阵**：`tests/test_qml_matrix.cpp` 增 `test_envManagerPage`/`test_createWizard`（覆盖 §7.3 第 8 项与环境卡片、工具标签、对话框对象树），`test_tabsRules` 更新 env 工具断言为 `envManagerView`，注入 `EnvCtl/WizardCtl` 与测试默认全绿覆盖；**Passed**。新增 `tests/test_envcontroller.cpp`（5 用例）、`tests/test_wizardcontroller.cpp`（5 用例）均 **Passed**。
- **验证**：qml 后端 ctest 59 项 58 通过、widgets 后端 53 项 52 通过（余仅既有 `libvirtwrite` 基线失败）；`--smoke` 加载成功；qmllint 0 error；禁色值门禁通过；en.ts 602 条 0 unfinished + lrelease 602 finished。
- **运行时新发现（qmllint/编译不可见）**：`D.DialogWindow` content 列表不可放 `Connections`（移入隐藏 Item）；Qt Quick Controls `SpinBox` 无 `suffix`；QML 调属性 WRITE setter 报 `is not a function`（改属性赋值）；`errorl10n` 取消判定不要给通用编排消息套 `isAuthorizationDenied`。
- **设计稿**：按【设计图】场景 7（新建向导）与场景 8（环境管家）落地，无新增界面设计决定，HTML 设计稿不改。
- **遗留**：旧 widgets 环境管家/向导与 `test_createwizard.cpp`/`test_storage_iso_view.cpp` 保留至 P7；`env.detector` 动态 detail 与 C++ 状态消息英文待 P7 全量回归；真机/PK 授权/亮暗截图未做。

## 22. P6 完成记录（控制台 QML 化，2026-12-17）

依据实施计划 §8 同步要求，登记 P6 交付（详见 `KVM助手-2.0.0-P6-QML层交付说明_2026-12-17.md`）：

- **C++/会话**：新增 `src/view/spicedisplaysession.*`（glib/spice pImpl 藏于 .cpp，帧/光标/输入/截图与 `KVM_HAVE_SPICE_GLIB` 降级；缺包时返回明确中文错误但仍保留对象树）、`src/view/spicedisplayitem.*`（QQuickPaintedItem `SpicePaintItem`，KeepAspectRatio + 脏矩形局部更新 + guest 坐标映射）、`src/view/consolecontroller.*`（`ConsoleCtl`：SECURE XML/`spicegraphics::parse` 端点、多会话并发、非当前降频、只断显示、截图/输入/CAD/外部回退）；`main_qml.cpp` 注册 QML 类型并注入 `ConsoleCtl`；顶层 `KVM_BUILTIN_CONSOLE=ON` 且 SPICE 可选（缺失仅 WARNING，不阻断 QML 骨架）。
- **QML 控制台**：新增 `console/SpiceDisplayItem.qml`、`console/ConsoleToolbar.qml`、`pages/ConsoleView.qml`；四端复用 `PowerButton`/`PowerMenu`（`menuObjectName` 区分对象树），ISO 复用 P4 `MediaPickerPopup`；`VmTabView` 运行/暂停态载入 `ConsoleView`，其余保留占位；`StatusBar` 新增 SPICE peer，`WorkspaceTabs`/`AppShell` 联动当前会话与 Ctrl+Alt+Del 回退。
- **对象树矩阵**：`tests/test_qml_matrix.cpp` 增 `test_consoleView`（工具栏/画面/浮层/弹层/确认/电源同源/危险项/ISO/CAD/断开显示），**Passed**；新增 `tests/test_consolecontroller.cpp`（4 用例）**Passed**；新增 `tests/qml_theme_probe.cpp` 产出 `evidence/2.0.0/theme/console_light.png`（已复核按钮无溢出）。
- **验证**：qml 后端 ctest 61 项 60 通过、widgets 后端 53 项 52 通过（余仅既有 `libvirtwrite` 基线）；`--smoke` 加载成功；qmllint 0 error；禁色值门禁通过；en.ts 619 条 0 unfinished + lrelease 619 finished。
- **运行时新发现**：SPICE 开发包缺失需可选降级；`Popup.objectName` 需经 PowerButton 透传；QML `requestAction` 元对象签名是 `(QVariant,QVariant)`；QQuickWindow 截图探针须先断开 QML item 父子树，否则 teardown 段错误。
- **设计稿**：按【设计图】场景 2 与 `design/一体化控制台-界面效果图_2026-12-16.html` 落地，无新增界面设计决定，HTML 设计稿不改。
- **遗留**：本机无 spice-glib/virt-viewer，真实帧缓冲、多画面并发流畅度、polkit/真机点验与暗色/英文截图矩阵未做；SECURE XML 密码型域需显式传 xml（未改 `src/base` 新增接口）；Widget 控制台承载层冻结保留至 P7。

## 23. P7 完成记录（切默认、清理与 2.0.0 交付，2026-12-18）

依据实施计划 §8 同步要求，登记 P7 交付（详见 `KVM助手-2.0.0-P7-QML层交付说明_2026-12-17.md`）：

- **切默认**：`CMakeLists.txt` 默认 `KVM_UI_BACKEND=qml`、`KVM_BUILTIN_CONSOLE=ON`；`src/CMakeLists.txt` 单一 `kvm-assistant` 目标由 QML 入口产生，desktop `Exec` 契约不变；移除了 `Qt6::Widgets`/`Dtk6::Widget` 依赖。Q12 定案 A 落地：旧 Widgets 层删除。
- **清理**：删除 `src/ui/`、`src/main.cpp`、Widget 控制台承载 4 模块及其 8 个测试；`test_configtransaction`/`test_vmlistmodel`/`test_startup_sequence` 重写到 QML 侧契约；`glibeventbridge.cpp` 保留并补入 QML 目标（SPICE 完整路径）；`test_isolibrary` 消除 mtime flaky。
- **主题**：`ShellState.darkTheme` ← `DGuiApplicationHelper::themeTypeChanged` → `Tokens.dark`，亮/暗单一色值源；`--smoke` 改 `app.exit(0)` 规避 DTK 主题插件下 `quit()` 不退出事件循环。
- **2.0.0 交付**：版本四处 bump；`debian/control` 去 widget 开发依赖；`store/发布说明_2.0.0.md`；亮/暗 × 中/英 36 张截图（`evidence/2.0.0/theme/`）+ 亮度断言；en.ts 619 条 0 unfinished；`evidence/2.0.0/deb/` 包级验证（**dh/lintian 未安装，0E/0I/0W 待目标机补跑**）。
- **验证**：qml 后端 ctest 56 项 55 通过（仅 `libvirtwrite` 基线）；`--smoke` exit 0；`qml-matrix` 13 槽 Passed；qmllint 0 error；禁色值门禁通过。
- **设计稿**：与【设计图】场景 1~10 全部对齐；无新增界面设计决定，HTML 设计稿不改（首选项英文长标签缩短译法、CollapsibleHelp 固定行高属缺陷修正）。
- **遗留**：真实 SPICE/polkit/干净安装端到端未做；DialogWindow 内 JS 数组字面量 qsTr 不随 retranslate 重求值；少量 C++ 动态文案英文化待补。

---

## 24. 2.0.0 界面核对整改与补齐记录（2026-12-19）

依据实施计划 §8 同步要求，登记对 2.0.0 界面与实施计划/功能分配的逐项核对与整改（按“高优先级→中优先级→剩余小项”顺序）：

- **核对发现与修复（高优先级）**：
  1. 标签栏与库树渲染缺陷：`WorkspaceTabs.qml` / `LibraryPanel.qml` delegate 改用 `modelData.*`（原 `model.*` 对 QVariantList 取不到值），标签文字/关闭按钮、库行标签/单击选中/右键/拖拽/双击恢复；新增 `test_tabBarRendering`、`test_libraryTreeRendering` 渲染断言。
  2. 入口无响应接线：`AppShell` 接 `importRequested`/`mediaPickerRequested`/`aboutRequested`/`viewRequested`；新增 `ImportDialog`（`VmController::inspectBackup/importBackup/cancelImport`）与 `AboutDialog`；`MenuBar` 虚拟机菜单接入电源动作并复用 `PowerMenu` 二级下拉；`ConsoleView` 响应“适应窗口”；新增 `test_menuPowerWiring`/`test_entryWiring`。
  3. 语言切换持久化：`I18nController::setLanguage` 写入 `AppConfig::setLanguageMode`（`ui/language`），启动仍按配置恢复；`confirmForceOff` 真正参与危险项确认（PowerMenu/LibraryPanel/VmTabView），首选项文案改为“强制关机、强制重启、放弃保存状态前需二次确认”；新增 `test_languagePersistence`/`test_confirmForceOffSetting`。
- **首选项补全**：`SettingsController` 暴露全部业务设置键；`PreferencesDialog` 重写为 5 分类（常规 / 显示 / ISO 与下载 / 存储 / 关于），移除“后续阶段接入”占位；对齐【分配】§3.11。新增 `test_preferencesSettings`。
- **VM 标签摘要与运行态主按钮**：`VmController` 缓存域详情并暴露 `detailRevision`，`info()` 补充磁盘/显卡/固件/快照数/网卡字段；`VmTabView` 摘要 8 项全部落点（无详情显示 `—`），运行中主按钮改为“关机”、已暂停“继续”、其余“启动”，底部状态文案随电源态变化。新增 `test_vmTabSummary`。
- **中优先级补齐**：快照克隆（`SnapshotController::cloneDomain` + 克隆表单）；库右键完整动作（打开/设置/快照/更换 ISO/克隆/备份导出/重命名/备注/查看日志/删除 + 9 电源项）与 `VmActionDialog`/`VmLogDialog`；全局快捷键（Ctrl+N/O/G、Ctrl+Alt+Return、Ctrl+Tab/Shift+Tab、Ctrl+W、F5、Ctrl+Q、Esc）；状态栏动态值（硬盘/CD-DVD/网络/USB/显示/提示，仅 VM 标签显示）。新增 `test_snapshotClone`/`test_contextMenuActions`/`test_shortcuts`/`test_statusBar`。
- **剩余小项补齐**：
  - 元数据生产写入：`VmController::applyDomainMeta` 从域详情与向导持久化的 `vmMeta/osName/<domain>` 生成 osName/network/location/lastModified，快照刷新/详情到达/重命名/删除时同步；
  - 客机工具：`ConfigController` 检测/挂载缓存工具盘，`ToolsOption` 状态徽标/缓存信息/安装检测/刷新/Linux 命令与复制；`AdvancedOption` 增加“查看日志”入口；
  - 主工具栏“快照 ▾”改为下拉（拍摄快照…/快照管理器…，选中 VM 可用）；环境 chip 可点击打开环境管家；
  - 显示后端：DConfig 新增 `consoleBackend`（默认 builtin）与 `viewerProgram`（默认空），meta 9→11 键；`AppConfig`/`SettingsController`/`ConsoleController`/`ConsoleView`/`SpiceDisplayItem`/首选项“显示”页接入；旧 meta 缺键时 AppConfig 回退本机 `QSettings` 并发出 `changed`。
  - 新增 `test_toolbarSnapshotAndEnvChip`/`test_toolsAndAdvancedOptions`/`test_displayBackendSettings`；`test_appconfig` 同步 11 键断言；`test_qml_matrix` 设置与正式程序一致的 QSettings 身份。
- **验证**：`ctest --test-dir build-rel` **56/56 通过**；`qml-matrix` 30 测试槽（含 init/cleanup 32 项）全部 Passed；`qml-theme-probe` Passed（36 张截图重出）；`--smoke` exit 0；`qmllint` 0 error；禁硬编码色值门禁通过；`translations/kvm-assistant_en.ts` **816 条，0 unfinished / 0 中文残留**，`lrelease` 重出。
- **偏差与遗留**：
  - 首选项分类由 4 类（常规/界面/电源/更新）调整为 5 类（常规/显示/ISO 与下载/存储/关于），以对齐【分配】§3.11；HTML 设计稿场景仍为首选项语言页，不改。
  - 本机系统安装的 DConfig meta 仍为 1.4.1 的 8 键版本；`ui/language`、`consoleBackend`、`viewerProgram` 在开发环境分别走运行时模式/`QSettings` 兜底，安装 2.0.0 新包后由 DConfig 管理。
  - 既有虚拟机的“客户机系统”名无历史数据源，显示 `—`；2.0.0 向导新建的 VM 自动记录。
  - `evidence/2.0.0/deb/kvm-assistant_2.0.0-1_amd64.deb` 为 2026-12-18 构建，本轮修复后尚未重新打包；`dh`/`lintian`、干净 deepin 25 安装与真实 SPICE/polkit 真机点验待目标机补跑。

---

## 25. 2026-12-19 核对整改补充（菜单栏 / 标签右键 / 全屏 / 关闭确认）

按核对报告“建议处理顺序”第 1、2 项继续补齐：

- **菜单栏补全（【分配】§2.1）**：文件（新建虚拟机…/导入虚拟机…/新建文件夹…/导入 ISO…/退出）、编辑（首选项…/虚拟机设置…/重命名…/备注…）、查看（显示/隐藏库/主页/环境管家/ISO 镜像库/存储池/适应窗口/全屏/刷新）、虚拟机（启动/关闭电源▸/重启/暂停·继续/保存/恢复/放弃状态/快照▸/更换 ISO…/发送 Ctrl+Alt+Del/克隆…/备份导出…/打开控制台/外部显示/删除…）、帮助（环境管家/使用文档/关于 KVM 助手）；快捷键标注（Ctrl+N/O/Q/G、Ctrl+Alt+Enter、F5）；需选中 VM 的项无选中时禁用；`快照 ▸` 改为真实二级子菜单（拍摄快照…/快照管理器…）；修复 `AppShell` 信号处理 `id` 未定义导致菜单透传动作无响应的问题。
- **新建文件夹 / 导入 ISO**：`VmController::createFolder`（`vmorg::validateFolderName` 校验 + 持久化）与 `VmActionDialog` “新建文件夹”模式；`ShellState::requestIsoImport` + `IsoLibraryView` 消费 pending，文件›导入 ISO… 切到 ISO 库并打开导入对话框。
- **标签右键菜单（【分配】§2.1/§3.12）**：`WorkspaceTabs` 标签右键弹出 关闭标签 / 关闭其他标签 / 关闭全部标签 / 在库中定位（主页常驻不可关；定位显示库并选中对应 VM）。
- **全屏隐藏 chrome（【分配】§2.4）**：控制台全屏时隐藏菜单栏、工具栏与标签栏（Esc/再次切换恢复）。
- **主窗口关闭确认（【分配】§2.4）**：`VmController::runningVmNames`；关闭主窗口与 Ctrl+Q/文件›退出在仍有运行中/已暂停 VM 时弹出确认（取消不退出、不静默强杀）。
- **验证**：`ctest --test-dir build-rel` **56/56**；`qml-matrix` 30 测试槽（新增 `test_menuCompleteness`/`test_tabContextMenuFullscreenClose`）；`qml-theme-probe` Passed；`--smoke` exit 0；`qmllint` 0 error；禁硬编码色门禁通过；`translations/kvm-assistant_en.ts` **816 条，0 unfinished / 0 中文残留**。
- **遗留**：上一轮核对的中优先级项（`autoOpenViewer`/`tabbedViewerMode`/`isoDirectory` 无消费者、CD/DVD 未复用 `MediaPickerPopup`、客机工具 Windows 工具盘下载/检查更新、主题强制亮暗/启动行为/下载目录/镜像源偏好无后端键）与交付收尾（deb 重打包、lintian、真机、git 提交）仍待处理。

---

## 26. 2026-12-19 中优先级与交付收尾补齐记录

按核对报告“剩余的中优先级与收尾项”继续补齐：

- **设置消费方**：
  - `autoOpenViewer`：`AppController`（开机 `start`）与 `VmController`/`WizardController`（创建成功）在开启时自动打开对应 VM 标签（内嵌控制台）；关闭时只选中不自动开标签；新增 `test_autoOpenViewerConsumer`。
  - `isoDirectory`：`SettingsController::isoStartDir()`（复用 `settingslogic::isoStartDir`）作为 CD/DVD 浏览起始目录；选定 ISO 后回写所在目录记忆。
  - `tabbedViewerMode`：2.0.0 使用工作区标签承载显示，无“外部查看器窗口标签”语义，移除首选项开关（DConfig 键保留兼容，不再展示）。
- **CD/DVD 复用公共 ISO 弹层**：`DiskSection` 接入 `MediaPickerPopup`（新增 `fixedTarget` 锁定当前设置 VM、`inserted` 信号），新增“从 ISO 库选择”与“浏览…”（`QtQuick.Dialogs` 延迟实例化，起始目录按 `isoStartDir`，选定后记忆目录）；设置内移除磁盘确认改用窗口内 `ModalConfirm` 覆盖层（避免子页 Loader 内嵌 DialogWindow 生命周期问题）；`debian/control` 运行时依赖新增 `qml6-module-qtquick-dialogs`、`qml6-module-qt-labs-folderlistmodel`。
- **客机工具 Windows 工具盘**：`ConfigController` 新增 `downloadGuestTools()`/`checkGuestToolsUpdate()`/`cancelGuestTools()` 与 `guestToolsBusy/Percent/Status/UpdateText` 属性；按 1.4.1 官方地址下载 spice-guest-tools 与 spice-webdavd x64/x86，暂存目录后用 genisoimage/mkisofs/xorriso 生成 `spice-guest-tools.iso` 并写 `tools.json`（Last-Modified/ETag/大小），HEAD 对比检查更新；`ToolsOption` 增加下载/重新下载、检查更新、取消、进度条与结果提示；缓存目录可由 `downloadDir` 指定（默认 `AppDataLocation/guest-tools`）。
- **首选项后端键 11→14**：新增 `themeMode`（system/light/dark，`main_qml` 应用并响应配置变化与系统主题变化）、`startupBehavior`（home/restore，记录标签会话并在 restore 模式首次域快照后恢复仍存在的 VM/工具标签）、`downloadDir`（客机工具盘下载/缓存目录）；旧 meta 缺键时走 `QSettings` 兜底；首选项常规页新增主题三档与启动行为、ISO 与下载页新增下载目录；`test_appconfig` 同步 14 键断言；新增 `test_guestToolsDownloadDir`。
- **镜像源偏好降级**：2.0.0 不提供包源镜像偏好（系统包源由 apt/PackageKit 管理，helper 换源白名单与 `mirrorlogic` 保持不变；ISO 下载地址由用户输入）；在【分配】§3.11 登记实现口径。
- **交付收尾**：
  - 2.0.0-1 deb 已按本轮代码重建：`evidence/2.0.0/deb/kvm-assistant_2.0.0-1_amd64.deb`（1,204,312 字节，SHA-256 `49629d902c4216af9c6a6adad1b0f2b30ab27718bb6daff75d948d77d474ddb0`），移除旧包误带入的 `./debian/control`；依赖新增 QtQuick.Dialogs 与 folderlistmodel QML 模块；`dh`/`lintian` 仍缺，目标机补跑。
  - 真机 SPICE/polkit/干净 deepin 25 安装与卸载在容器内不可验证，仍登记为目标机复验项。
- **验证**：`ctest --test-dir build-rel` **56/56**；`qml-matrix` 31 测试槽（33 项含 init/cleanup）；`qml-theme-probe` Passed；`translations/kvm-assistant_en.ts` **863 条，0 unfinished / 0 中文残留**；`qmllint` 0 error；禁硬编码色门禁通过；`--smoke` exit 0。
