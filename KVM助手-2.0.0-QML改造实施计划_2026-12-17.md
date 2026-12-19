# KVM 助手 · 2.0.0 QML 改造实施计划（可执行版）

- 日期：2026-12-17
- 状态：**待评审**（本轮只做调研与计划，除本文件外不修改任何源码/文档，不提交 Git，不安装包，未编码）
- 目标版本：**2.0.0**（QML + DTK Declarative 重写 UI 层，VMware Workstation Pro 风格，并入 1.5.0 控制台）
- 上游三份设计依据（**唯一 single source of truth，实现必须与其最新修订一致**）：
  - 【方案】`KVM助手-QML-DTK重写UI层方案_2026-12-17.md`（v2.2）— 技术方案与 P0~P7 路线
  - 【分配】`KVM助手-VMware风格界面功能分配_2026-12-17.md` — 窗口分区、功能分配、原功能保全校验、评审修订记录
  - 【设计图】`KVM助手-VMware风格界面设计图_2026-12-17.html` — 11 场景可交互设计稿（主页/控制台/关机页/设置硬件/设置选项/快照管理器/新建向导/环境管家/ISO 库/存储池/首选项语言 + 电源下拉演示）
- 引用约定：本文凡引用设计决定，以 `【方案】§X.Y`、`【分配】§X.Y`、`【设计图】场景 N` 标注来源章节。

---

## 0. 结论先行

1. **技术可行，P0 无硬阻塞**：本机 deepin 25（`libdtk6declarative 6.7.52` 已装、`Qt6 6.8.0+dfsg-0deepin42`）实测 QML 模块 `org.deepin.dtk` 含 **102 个类型**，方案要求的关键类型（ApplicationWindow/TitleBar/DialogWindow/Menu/Button/SearchEdit/Dialog/DialogWindow 等）**全部存在**；两个 dev 包 apt 可得但本机未装（与【方案】§3 一致）；`qmllint/qmltestrunner/qmlscene/lupdate/lrelease/qmlimportscanner` 工具链齐全（仅 `qmlformat` 缺失，不阻塞）。
2. **架构"换皮不换骨"可落地**：`src/base/` 实测 **79 文件 / 15,701 行 / 零 QtWidgets 依赖**（唯一提及是 `envmanagerlogic.h:5` 的注释），可整体抽为 `kvm-assistant-core`；1.5.0 控制台纯逻辑 6 模块（909 行）同样无 Widget 依赖，可复用；QWidget 承载层（SPICE 显示等）冻结重做。
3. **发现 1 个必须决策的关键冲突**：电源下拉要求含「保存状态 / 恢复状态 / 放弃保存状态」（【分配】§2.2.1），但现有 `console/powercontrol` 只有 6 项（start/shutdown/reboot/pause/forceoff/forcereboot），缺这 3 项。需在 P1 扩展动作模型并补单测（详见 §3.1 待确认 Q1，推荐默认：ShellState 统一动作模型扩到 9 项）。
4. **两处文档数字口径需同步维护**：`src/base/` 实际 15,701 行（【方案】§1.1 记 12.5k）；本机 `QtQuick.Controls` **确无** `TreeView.qml/TableView.qml` 本体（【方案】§3 结论正确但需精确表述为"本机包裁剪，非 Qt6 上游没有"）。这两项不改变设计决定，按同步维护要求在各阶段更新文档。
5. **全程双轨、逐页交付、可回退**：`KVM_UI_BACKEND=widgets|qml` 并存至 2.0.0，1.4.1 签字基线（`build-1.4.1`）零变化；每阶段独立验证 + 同步更新三份文档；P7 切默认后删除旧 Widgets 界面层。
6. **评审通过后第一步**：执行 **P0-S1**（最小 QML demo + 翻译链 + SPICE 帧率 + 测试链 spike），产出 spike 报告与可运行 demo，一次性暴露 §3.1 中 P0 相关待确认项。

---

## 1. 现状核对结论（调研事实 vs 文档假设）

### 1.1 一致项

| 核对项 | 文档假设 | 调研实测 | 结论 |
|---|---|---|---|
| base 无 QWidget 依赖 | 【方案】§1.1/§0 | 79 文件零 QtWidgets 真实依赖，唯一提及为注释 | ✅ 一致 |
| UI 三大文件行数 | 【方案】§1.3（2879/1777/1637） | vmdetailpage 2879、envmanagerpage 1777、vmlistpage 1637 | ✅ 完全一致 |
| console 纯逻辑可复用 | 【方案】§8.1 | spicegraphics/spiceframe/consolesessions/powercontrol/isocontrol/glibeventbridge 均无 Widget 依赖 | ✅ 一致 |
| widget 承载层需重做 | 【方案】§8.1 | spicedisplay.cpp 515 行、consoletabwidget 228、powercontrolbutton 136、mediacontrolwidget 187 | ✅ 一致 |
| 电源六项 + 危险项 | 【分配】§2.2.1 | powercontrol 六项含 forceoff/forcereboot，danger=true，含确认文案 | ⚠️ 部分一致（缺保存/恢复/放弃 3 项，见 1.2） |
| DTK QML 类型 100+ | 【方案】§0/§3 | 102 个类型，关键类型齐全 | ✅ 一致 |
| dev 包未装、apt 可得 | 【方案】§3 | qt6-declarative-dev 6.8.0、libdtk6declarative-dev 6.7.52 候选可得，未装 | ✅ 一致 |
| AppConfig 无语言键 | 【方案】§4.5 | DConfig meta 8 键，无 `ui/language` | ✅ 一致（需新增） |
| 无 en.ts / QML 无 qrc | 【方案】§3.2 | translations 仅 zh_CN.ts/.qm；全仓无 .qml/.qrc | ✅ 一致 |
| 未提交 console 改动需保留 | 用户指令 | `src/console/`（20 文件未跟踪）、3 个 CMakeLists 改动、6 个 console 测试未跟踪 | ✅ 一致（**禁止覆盖**） |
| 单实例/翻译/B1 黑闪接线 | 【方案】§4.3 | main.cpp setSingleInstance(APP_ID)、loadTranslations 按 QLocale 单次加载、QSplashScreen + 3s 兜底 | ✅ 一致 |

### 1.2 不一致 / 需精确化项（不改变设计决定，按同步维护要求更新文档）

| # | 项 | 文档口径 | 实测 | 处理 |
|---|---|---|---|---|
| D1 | base 规模 | 【方案】§1.1 "约 12.5k 行、60+ 文件" | 79 文件 / 15,701 行（含头文件全量） | P1 起在【方案】§1.1 更新为实测值；不影响拆库方案 |
| D2 | TreeView/TableView | 【方案】§3 "本机未发现内置 TableView/TreeView" | 本机 `QtQuick.Controls` 确无 `TreeView.qml/TableView.qml` 本体，仅有 `TreeViewDelegate`/`HorizontalHeaderView`（deepin 包裁剪）；Qt6 上游有但本机未装 | 结论成立，表述精确化为"本机包裁剪"；按【方案】§10 自建 `ListView`+递归 `TreeRow`，不引入额外包（见 Q3） |
| D3 | 场景数 | 【方案】头部"10 场景 + 首选项"，用户描述 11 场景 | HTML 实为 11 场景（1 主页/2 控制台/3 关机/4·5 设置硬件·选项/6 快照/7 向导/8 环境管家/9 ISO/10 存储池/11 首选项）+ 电源下拉演示 | 以 11 场景为准，P1 起统一三份文档口径 |
| D4 | qmlformat | 【方案】§3 工具链未提及 | 本机无 `qmlformat` | 不阻塞；格式化用 `qmllint` + 手工规范，或 P0 评估 apt 补装（见 Q8） |

### 1.3 发现的额外风险（文档未充分覆盖）

- **R-EX1 电源动作模型缺口**（关键）：现有 `powercontrol`（【方案】§8.1 复用）仅 6 项，缺「保存状态/恢复状态/放弃保存状态」3 项，而这 3 项是【分配】§2.2.1/§4 要求且 1.4.1 已有能力（`vmstate::canSave` 等）。需在 P1 扩展动作模型 + 单测，不能简单复用现有 6 项。
- **R-EX2 电源门控数据源分裂**：`powercontrol` 用 `vmstate::PowerState` 6 态枚举，而 UI 列表用 `libvirtdata::Snapshot.state`（int）。控制器须做状态归一映射，否则门控分叉（【方案】§4.7 强调入口唯一性）。
- **R-EX3 测试源码字符串断言**：`test_ui_matrix.cpp` 有强绑定旧实现的源码文本断言（如读取 `vmdetailpage.cpp` 判 `reuseOrCreate`），QML 重写后必然失效，须重写为行为断言（详见 §7.2）。
- **R-EX4 theme_probe 未入 ctest**：现有 `theme_probe.cpp`（248 行）是独立可执行、未 `add_test`，需新建 `qml_theme_probe` 并纳入证据链。
- **R-EX5 冷修改/确认偏好复用**：`AppConfig.confirmForceOff` 已存在（默认 true），可复用于危险项二次确认；但 DConfig meta 中**无语言键**，需新增 `ui/language` 及 meta 条目（8→9 键），注意 `AppConfig` 与 DConfig meta 两处同步。
- **R-EX6 语言切换时缓存文案**：`main.cpp:77/84` 的 productName/description 在启动期 `tr()` 取值并缓存，`QQmlEngine::retranslate()` 不会刷新 C++ 侧缓存，需 `languageChanged()` 显式重算（【方案】§4.5）。

---

## 2. 关键实现设计

### 2.1 `kvm-assistant-core` 拆分与 `KVM_UI_BACKEND` 开关

**拆分依据**：`src/CMakeLists.txt` 现把 `base/`（:3-79）+ `ui/`（:80-110）+ `main.cpp` 混在单一 `PROJECT_SOURCES`；测试逐目标重复罗列源。抽库消除重复。

```
# 新增：src/core/CMakeLists.txt（或直接在 src/CMakeLists.txt 内定义）
add_library(kvm-assistant-core STATIC ${CORE_SOURCES})   # base/ 79 文件 + console/ 纯逻辑 6 模块
target_link_libraries(kvm-assistant-core PUBLIC
    Qt6::Core Qt6::Xml Qt6::Network Qt6::Concurrent Qt6::DBus
    PkgConfig::LIBVIRT PkgConfig::LIBOSINFO)
set_target_properties(kvm-assistant-core PROPERTIES AUTOMOC ON)  # base 含 Q_OBJECT 类

# 主程序按开关二选一（产出同一可执行名 kvm-assistant）
if(KVM_UI_BACKEND STREQUAL "qml")
    add_executable(kvm-assistant ${QML_MAIN} ${QML_SOURCES})   # src/main_qml.cpp + src/qml/* + src/view/*
    target_link_libraries(kvm-assistant PRIVATE kvm-assistant-core Qt6::Qml Qt6::Quick Dtk6::Declarative)
else()
    add_executable(kvm-assistant ${WIDGETS_MAIN} ${PROJECT_SOURCES_UI})  # 保留现状
    target_link_libraries(kvm-assistant PRIVATE kvm-assistant-core Qt6::Widgets Dtk6::Widget)
endif()
```

- `KVM_BUILTIN_CONSOLE`（当前默认 OFF）作用域改为控制台模块（逻辑 + QML 项）；2.0.0 默认切 ON，SPICE 显示走 `SpiceDisplayItem`。
- 测试逐步改为 `target_link_libraries(... kvm-assistant-core)`，减少重复列源（按阶段随迁）。
- `qml` 资源用 `qt_add_qml_module`（倾向，便于类型注册与 `qmllint`）或 `qt_add_resources`（P0 定案，见 Q7）。

### 2.2 `ShellState` 状态模型（QObject，注入 QML）

统一收口外壳联动，避免"菜单能用按钮灰"分叉（【方案】§4.7、【分配】§6）。

| 属性 / 命令 | 类型 | 用途 |
|---|---|---|
| `selectedDomain` | QString | 库/主页选中 VM；决定工具栏/菜单门控与右键目标 |
| `currentTab` | QString | `home` / `vm:<domain>` / `tool:<env\|iso\|storage>` |
| `libraryVisible` | bool | 库显隐（折叠箭头 + 查看菜单共用） |
| `envReady` / `envMissingCount` | bool / int | 环境就绪：主页警示条、工具栏 chip、库底部、环境管家徽标 |
| `language` | QString | `system`/`zh_CN`/`en_US`（来自 AppConfig `ui/language`） |
| `vmStates` | QVariantMap | 电源门控依据（由 `VmListModel` 归一） |
| `activeVmPowerState` | int | 当前 VM 电源态，驱动电源下拉主按钮默认动作与门控 |
| `powerActions` | QAbstractListModel* | 由 powercontrol 扩展后的 9 项动作模型（含 danger/confirm/separator 角色） |
| `powerDefaultAction` | QString | 主按钮默认动作 id（start/shutdown/resume…） |

`Q_INVOKABLE` 命令：`openVmTab(domain)`、`openToolTab(tool)`、`closeTab(id)`、`home()`、电源动作 `invokePowerAction(actionId, domain)`、模态请求 `configRequested/snapshotRequested/wizardRequested`（signal）。

契约示例见【方案】§6.1；实现时须补充 `powerActions`/`powerDefaultAction`/`invokePowerAction`（原示例未含，为 R-EX1 补齐）。

### 2.3 QML ↔ C++ 控制器契约

- **注入**：`rootContext()->setContextProperty("Shell", shellState)` 等；C++ 对象显式 `CppOwnership`（【方案】§4.3）。
- **红线**：QML 不接触 `LibvirtService`/libvirt 类型；控制器只暴露值类型 + `QAbstractListModel` + `Q_INVOKABLE`（【方案】§4.4）。
- **信号契约**：保留 `LibvirtService` 12 信号（snapshotReady/connectionChanged/domainStateChanged/operationFinished/importProgress/isoImported/domainCreated/domainRenamed/domainDetailReady/snapshotsReady/poolsReady/readFailed）→ 由控制器订阅并更新模型属性/发 QML 信号；`SetupOrchestrator` 19 信号、`PackageKitService` 5 信号、`HelperClient::finished`、`ViewerSessionManager` 2 信号、`AppConfig::changed(key)` 同理（详见第 2 路调研报告 §4）。
- **异步**：长操作走控制器 `busy/progress` 属性 + 结果信号 → QML `OperationToast/Banner`。

### 2.4 设计系统组件（QML 组件库，复用 uitokens）

组件清单与职责见【方案】§5；关键硬规则：
- `Tokens`（QML 单例）读 `uitokens::roleColor/spacingToken/radiusToken/textAlpha`；`DGuiApplicationHelper::themeTypeChanged` 触发重绑；禁页面 QML 硬编码色值。
- `FormGrid/FieldRow`：标签定宽 100px、值列 `Layout.fillWidth`、每设置子页独立 `ScrollView`（【分配】§3.4、旧 `configgrid.cpp` 踩坑）。
- `PowerButton/PowerMenu`：主工具栏、控制台工具栏、`虚拟机`菜单、库右键共用同一 `powerActions` 模型与确认接线（【分配】§2.2.1 实现要求）。
- `ConfirmDialog`：危险项二次确认，文案含数据丢失说明（【分配】§6.1）。

### 2.5 SPICE `SpiceDisplayItem` 拆分与性能备选

拆分依据（第 2 路调研 §4）：
- 抽 `SpiceDisplaySession(QObject)`：保留 `spicedisplay.cpp:113-312` 的 spice-glib 会话/通道/帧缓冲/脏矩形/远端光标/glib 回调（pImpl 藏 glib 类型），映射纯函数 `:29-109`，连接/输入 API `:342-425`；发 `frameUpdated(QImage,QRect)`/`cursorChanged(...)`/`connectedChanged`/`frameSizeChanged`/`statsChanged`。
- 视图层 `SpiceDisplayItem(QQuickPaintedItem)`：只做 `paintEvent` 等价绘制 + 事件转发 + `update()`；依赖 widget 尺寸的 `viewScale/frameDrawRect/widgetToFrame/frameDirtyToWidget`（`:137-178`）改为接收 `QSize` 的纯函数留在视图层。
- **性能备选**（【方案】§8.3）：首选 `QQuickPaintedItem`+`QImage` 脏矩形；不达标走 `QQuickItem`+`QSGSimpleTextureNode`/`QQuickRhiItem`，或非当前标签降频。P0/P6 测 1080p/4K 帧率与 CPU。
- `GLibEventBridge`（单例、4ms、环境变量 `KVM_SPICE_GLIB_INTERVAL_MS`）原样保留，QML 下仍由 GUI 线程非阻塞驱动。

### 2.6 运行时语言切换流程（【方案】§4.5、【分配】§3.13）

1. 启动：`AppController` 在任何 `tr()`/界面前解析 `ui/language`（system → `QLocale::system()`）；中文装 `kvm-assistant_zh_CN.qm`+`qtbase_zh_CN`，英文装 `kvm-assistant_en.qm`。
2. 切换（首选项 › 常规 › 语言，即时生效）：`AppController::setLanguage(mode)` → AppConfig 存 `ui/language` → 卸旧 `QTranslator`、装新 → `QQmlEngine::retranslate()`（所有 QML `qsTr()` 重求值）→ 发 `languageChanged()` → 控制器/模型刷新缓存文案（含 main.cpp productName 等 C++ 缓存，见 R-EX6）→ 刷新标题/菜单/工具栏/库/标签/状态栏/模态/Tokens 标签。
3. 回落：英文译文缺失回落中文源文案；系统弹窗（polkit/文件对话框）随系统语言（设计注明）。
4. Qt/DTK 内建文案：英文不装 Qt 翻译回落英文源；DTK QML 内建文案 P0 实测。

### 2.7 主题探针与对象树断言方案

- **`test_qml_matrix.cpp`**：`QQmlEngine`/`QQuickWindow` 离屏（`QT_QUICK_BACKEND=software`）加载 AppShell 与各页/模态，按 `objectName` 查对象树，断言属性/模型角色/信号接线/文案；逐条映射旧 200 checks（【方案】§7.2/§7.3）。
- **`qml_theme_probe`**：`QQuickWindow::grabWindow()` 软件后端出图（真机用 DISPLAY+xcb），输出亮/暗 × 中/英基线图到 `evidence/2.0.0/theme/`；采样平均亮度证明真重绘（沿用 `theme_probe.cpp:31-45` 思路）。场景覆盖【方案】§7.3 清单 9 类。
- **门禁**：`qmllint` 0 error；脚本扫描禁 QML 硬编码 `#rrggbb`（`Tokens.qml` 白名单）；`en.ts` 未翻译条目清零或登记豁免。

---

## 3. 待确认问题清单（编号 + 推荐默认）

> 这些是调研中发现的冲突/缺口，每项给选项与推荐默认。**推荐默认已写入下列阶段计划**，评审可推翻；推翻后须先/同步更新三份文档再编码（【方案】强制要求 §3）。

| # | 问题 | 选项 | 推荐默认 | 关联阶段 |
|---|---|---|---|---|
| **Q1** | 电源下拉缺「保存/恢复/放弃状态」3 项（R-EX1） | A 扩 powercontrol 到 9 项+单测；B 先 6 项、P6 补 3 项；C 只做 6 项 | **A**：P1 在 ShellState 统一动作模型扩到 9 项，`powercontrol` 同步新增 3 动作与门控+单测，四入口共用 | P1/P2/P6 |
| **Q2** | `vmstate::PowerState` 与 `Snapshot.state`(int) 状态映射（R-EX2） | A 控制器归一映射；B 全量改用 int | **A**：控制器做归一，powerActions 门控只认一种枚举 | P1 |
| **Q3** | TreeView/TableView 本机缺失（D2） | A 自建 ListView+TreeRow；B apt 补装完整 Controls；C 引第三方 | **A**：按【方案】§10 自建，不引依赖 | P2/P3/P4 |
| **Q4** | SPICE 渲染路线 | A QQuickPaintedItem；B QQuickRhiItem/纹理节点 | **A 起步**：P0 spike 实测，不达标转 B（【方案】§8.3） | P0/P6 |
| **Q5** | 发版策略 | A 2.0.0 一次性合并控制台；B 先发 1.5.0 Widgets 版 | **A**（【方案】§8.5、【分配】§7 推荐） | P0/P6/P7 |
| **Q6** | "隐藏菜单栏"可选项 | A P1 预留开关不实现；B 完整实现 | **A**（【方案】§12 标注"可选"） | P1 |
| **Q7** | qml 资源打包方式 | A qt_add_qml_module；B qt_add_resources | **A**（【方案】§11 倾向），P0 定案 | P0/P1 |
| **Q8** | qmlformat 缺失 | A 不装、手工+qmllint；B apt 补装 | **A**，不阻塞（D4）；若评审要求 B 则在 P0 单独授权安装 | P0 |
| **Q9** | 「正常关机」是否二次确认 | A 默认不确认；B 确认 | **A**：`confirmForceOff` 只管强制项（【分配】§2.2.1 注"默认主按钮点击即可"） | P2/P6 |
| **Q10** | 1.4.1 签字基线冻结范围 | A build-1.4.1 与 1.4.1 文档零变化；B 可回填 | **A**：全程不碰 build-1.4.1 / 1.4.1 G5 材料 | 全程 |
| **Q11** | en.ts 翻译策略 | A 全量翻译、缺失回落中文；B 部分 | **A**（【方案】§3.2/【分配】§3.13） | 各阶段随页产出 |
| **Q12** | 双轨删除时机 | A 2.0.0 切默认后删旧 UI；B 延到 2.1 | **A**（【方案】§12） | P7 |
| **Q13** | UI 语言键落点 | A 新增 DConfig `ui/language`（8→9 键）+ AppConfig 封装；B 用现有键复用 | **A**（DConfig meta + appconfig.cpp/h + test_appconfig 同步） | P1 |

---

## 4. 分阶段实施计划（P0~P7）

> 通用约定：每阶段末尾必须执行 **文档同步维护任务**（同步更新【设计图】HTML /【分配】/【方案】及修订记录，登记偏差并获评审确认）——见每阶段「文档同步」条。证据目录 `evidence/2.0.0/P*/`。所有阶段遵守 Q10（1.4.1 零变化）与未提交 console 改动保护。

### P0 · 技术验证 spike（不交付用户功能）

- **目标**：一次性验证 dev 依赖、DTK QML 组件行为、翻译链、SPICE 性能、测试链，暴露 Q3/Q4/Q7/Q8 决策点。
- **范围**：仅 spike 与最小 demo，不改产品源码结构；安装 dev 包需单独授权（本轮未装）。
- **前置条件**：用户授权安装 `qt6-declarative-dev`、`libdtk6declarative-dev`（Q8 若选 B 含 `qmlfmt` 来源包）。
- **逐文件变更清单（新增 spike/2.0.0-p0/，不改产品）**：
  - 新增 `spike/2.0.0-p0/CMakeLists.txt`（find_package Qt6 Qml Quick + Dtk6 Declarative，验证目标名 `Dtk6::Declarative`）
  - 新增 `spike/2.0.0-p0/main.cpp`（DApplication + QQmlApplicationEngine + 最小 translator 装卸）
  - 新增 `spike/2.0.0-p0/Minimal.qml`（D.ApplicationWindow + D.TitleBar + D.Menu + D.DialogWindow + D.Button + D.Switch）
  - 新增 `spike/2.0.0-p0/Tokens.qml`（接 uitokens，亮/暗切换）
  - 新增 `spike/2.0.0-p0/spice_probe.cpp`（静态/录制帧喂 `QQuickPaintedItem`，测帧率/CPU）
  - 新增 `spike/2.0.0-p0/report.md`（三项结论 + demo 说明）
- **关键 API/验证点**：DTK 目标名实测（预期 `Dtk6::Declarative`）；`D.Menu/D.DialogWindow/D.Button` 在 `QQmlEngine::retranslate()` 下文案即时切换；`QQuickWindow::grabWindow()` 软件后端出图；`qmlimportscanner` 出最小运行时模块集；`lupdate` 抽 QML `qsTr` → `en.ts`。
- **验证命令**：
  ```
  sudo apt install qt6-declarative-dev libdtk6declarative-dev      # 需授权
  cmake -S spike/2.0.0-p0 -B build-p0 && cmake --build build-p0
  ./build-p0/spice_probe --frames 300 --size 1920x1080            # 帧率/CPU
  QT_QUICK_BACKEND=software qmltestrunner -input tst_minimal.qml
  qmllint spike/2.0.0-p0/*.qml
  qmlimportscanner -root spike/2.0.0-p0 -importPath /usr/lib/x86_64-linux-gnu/qt6/qml
  ```
- **出口标准**：spike 报告给出「依赖/性能/测试链」三项明确结论；最小 QML demo 可运行、亮/暗可切、翻译即时生效；Q3/Q4/Q7/Q8 有定案；任一不可行在此暴露并调整【方案】§8.3 或降级。
- **回退**：spike 目录独立，删除即净；不触碰产品与 1.4.1。
- **文档同步**：将 D2/D4 精确化结论与 Q3/Q4/Q7/Q8 定案登记到【方案】§3/§12 与【分配】§9。

### P1 · 核心库拆分、外壳与设计系统

- **目标**：抽 `kvm-assistant-core`，建立 `KVM_UI_BACKEND` 双轨；产出 VMware 风格外壳骨架、设计系统、首选项（含语言切换）。
- **范围**：外壳 + 设计系统 + 首选项；页面为占位路由（无业务数据）。
- **逐文件变更清单**：
  - 修改 `CMakeLists.txt`（顶层）：find_package 增 `Qml Quick` + `Dtk6 Declarative`；增 `option(KVM_UI_BACKEND "..." widgets)`、`set_property(CACHE KVM_UI_BACKEND PROPERTY STRINGS widgets qml)`；版本号保持 1.4.1（2.0.0 在 P7 bump）
  - 新增 `src/core/CMakeLists.txt`；修改 `src/CMakeLists.txt`（base 源切入库、条件编译 widgets/qml 目标）
  - 新增 `src/main_qml.cpp`（thin：DApplication → 控制器 → 注册 → `engine.load("qrc:/qml/AppShell.qml")` → app.exec；保留单实例、StartupOverlay 3s 兜底）
  - 新增 `src/view/appcontroller.h/.cpp`（持有 base 服务、translator 装卸、`setLanguage`、`languageChanged()`）
  - 新增 `src/view/shellstate.h/.cpp`（§2.2 全量属性/命令；`powerActions` 9 项模型，含 Q1 补齐）
  - 新增 `src/view/powermodel.h/.cpp`（`QAbstractListModel`，角色 id/label/danger/separator/enabled；由 powercontrol 扩展 9 项）
  - 新增 `src/view/settingscontroller.h/.cpp`（AppConfig + settingslogic + versioninfo）
  - 修改 `src/base/appconfig.h/.cpp` + `resources/config/io.github.kvmassistant.settings.json` + `tests/test_appconfig.cpp`（新增 `ui/language` 键，Q13）
  - 新增 `src/base/powercontrol` 相关改动：`src/console/powercontrol.h/.cpp`（新增 SaveState/RestoreState/AbortState 3 动作 + 门控 + 确认文案），`tests/test_powercontrol.cpp`（补 3 项断言）
  - 新增 `src/qml/AppShell.qml`、`MenuBar.qml`、`MainToolBar.qml`、`LibraryPanel.qml`（骨架）、`WorkspaceTabs.qml`（骨架）、`StatusBar.qml`（骨架）、`StartupOverlay.qml`
  - 新增 `src/qml/components/PowerButton.qml`、`PowerMenu.qml`、`Tokens.qml`、`FormGrid.qml`、`FieldRow.qml`、`Card.qml`、`PageHeader.qml`、`SectionTitle.qml`、`StatusBadge.qml`、`ConfirmDialog.qml`、`EmptyState.qml`、`Banner.qml`、`CollapsibleHelp.qml`、`SearchBox.qml`、`CheckCard.qml`、`QuickAction.qml`、`OperationToast.qml`
  - 新增 `src/qml/dialogs/PreferencesDialog.qml`（含常规›语言三档分段）
  - 新增 `src/qml/qml.qrc`；修改 `src/CMakeLists.txt`（qt_add_qml_module 引用）
  - 新增 `translations/kvm-assistant_en.ts`（空骨架，lupdate 生成）；修改 `src/CMakeLists.txt` TS_FILES 加 en.ts
- **关键 API/信号**：ShellState（§2.2）；PowerModel 角色；AppController::setLanguage/languageChanged/configRequested；SettingsController 读写 `ui/language`。
- **QML 组件结构**：`D.ApplicationWindow { D.TitleBar{}; MenuBar{}; MainToolBar{}; Row{ LibraryPanel{}; WorkspaceTabs{} }; StatusBar{}; StartupOverlay{}; }`（【方案】§4.1）。
- **复用逻辑**：appconfig、settingslogic、versioninfo、uitokens、单实例、powercontrol（扩展后）。
- **前置条件**：P0 出口达成；Q1/Q2/Q6/Q7/Q13 定案。
- **验证命令**：
  ```
  cmake -S . -B build-qml -DKVM_UI_BACKEND=qml && cmake --build build-qml -j
  QT_QUICK_BACKEND=software ./build-qml/src/kvm-assistant --smoke     # 启停不崩
  ctest --test-dir build-qml -R "powercontrol|appconfig|uitokens" --output-on-failure
  qmllint src/qml --recursive
  python3 tests/check_no_hardcoded_colors.py src/qml   # 新增脚本（禁色值门禁）
  ```
- **出口标准**：`KVM_UI_BACKEND=qml` 可启动；5 菜单展开/收起/二级子菜单、无"标签页"菜单；工具栏从**电源下拉**开始、含强制关机/强制重启危险项与确认接线、门控随 ShellState 联动；无"库"按钮；库显隐双入口生效；亮/暗截图基线出图；`qmllint` 0 error；uitokens 对比度测试绿；**首选项切换中/英即时生效且持久化（退出重开保持）**；对象树断言覆盖【方案】§7.3 第 1~3 项。
- **回退**：`KVM_UI_BACKEND=widgets` 原样可编可跑；core 库独立，不改 base 语义。
- **文档同步**：D1/D3 数字口径、Q1/Q13 设计变更登记到三份文档 + 【分配】§9 +【方案】修订说明。

### P2 · 库 + 主页 + 虚拟机标签（关机态）

- **目标**：左侧库树、主页列表、VM 标签（关机/暂停/保存摘要卡），电源下拉四端门控一致。
- **范围**：库/主页/VM 标签视图 + VmController；控制台画面为占位（P6 填）。
- **逐文件变更清单**：
  - 新增 `src/view/vmcontroller.h/.cpp`（列表/连接/操作、订阅 LibvirtService 12 信号）
  - 修改 `src/ui/vmlistmodel.h/.cpp`（**复用并迁至 view**：新增 osName/network/location/lastModified 角色、状态归一映射 Q2）→ 目标路径 `src/view/vmlistmodel.h/.cpp`
  - 新增 `src/qml/pages/HomeView.qml`、`VmTabView.qml`、`components/VmTable.qml`、`components/QuickAction.qml`
  - 修改 `src/qml/LibraryPanel.qml`（树/搜索/状态点/右键/拖拽归类/底部工具区）
  - 修改 `src/qml/WorkspaceTabs.qml`（主页常驻、VM 幂等、关闭不改电源、工具标签占位）
  - 新增 `tests/test_qml_matrix.cpp`（先覆盖【方案】§7.3 第 1~5 项）
  - 新增 `tests/check_no_hardcoded_colors.py`（若 P1 未建）
- **关键 API/信号**：VmController::refresh/start/shutdown/forceOff/…；VmListModel 角色 + `dataChanged/modelReset`；ShellState 标签命令。
- **QML 组件结构**：LibraryPanel 递归 `TreeRow`（Q3 自建）；HomeView 三张 QuickAction + VmTable；VmTabView 摘要卡（8 项网格，【分配】§3.3）。
- **复用逻辑**：libvirtservice、vmstate、vmorganization、snapshotlogic、importlogic（base 不动）。
- **前置条件**：P1 出口；Q2/Q3 定案。
- **验证命令**：
  ```
  ctest --test-dir build-qml -R "qml-matrix|vmorganization|vmstate" --output-on-failure
  QT_QUICK_BACKEND=software ./build-qml/tests/kvm-assistant-qml-matrix
  # 真机点验：库中/英各一次，右键全动作、拖拽归类、四种 VM 状态下电源下拉门控
  ```
- **出口标准**：库/主页/标签/工具栏/菜单同一门控一致；电源下拉在真实四态下主按钮标签与下拉门控正确、强制关机/强制重启二次确认并生效；右键全动作可用；环境就绪切换测试通过（主页无副标题/提示条，未就绪才警示）；对象树断言覆盖【方案】§7.3 第 1~5 项；本阶段文案英文译文产出并可切换；真机点验列表/库/拖拽/右键（中/英各一次）。
- **回退**：widgets 后端不受影响；QML 页可单独回退到占位。
- **文档同步**：主页就绪态表现、电源下拉门控矩阵与【设计图】场景 1/3/电源下拉对齐；登记到【分配】§9。

### P3 · 虚拟机设置（硬件/选项）+ 快照管理器

- **目标**：原配置六分节完整落入"硬件/选项"双页签；快照独立管理器。
- **范围**：模态设置窗口 + 快照管理器 + ConfigController/SnapshotController。
- **逐文件变更清单**：
  - 新增 `src/view/configcontroller.h/.cpp`、`src/view/snapshotcontroller.h/.cpp`
  - 新增 `src/qml/dialogs/ConfigDialog.qml`、`SnapshotManager.qml`、`components/SnapshotTree.qml`
  - 新增 `src/qml/sections/ComputeSection.qml`、`DiskSection.qml`、`NetworkSection.qml`、`BootSection.qml`、`DisplaySection.qml`
  - 新增 `src/qml/options/GeneralOption.qml`、`PowerOption.qml`、`SnapshotOption.qml`、`ShareOption.qml`、`ToolsOption.qml`、`AdvancedOption.qml`
  - 新增/迁移 `src/view/configtransaction.h/.cpp`（原 `src/ui/configtransaction.*` 迁移，纯逻辑不动语义）
  - 修改 `tests/test_vmdetailpage.cpp` → 拆为 `tests/test_configcontroller.cpp` + QML 结构断言（库六分节能力逐项）
  - 修改 `tests/test_qml_matrix.cpp`（加【方案】§7.3 第 6~7 项）
- **关键 API/信号**：ConfigController 订阅 domainDetailReady/snapshotsReady/poolsReady/importProgress/isoImported/operationFinished/readFailed（复用 `vmconfigdialog.cpp:36-49` 六条契约）；hasUnsavedChanges/discardChanges；SnapshotController 拍摄/转到/克隆/删除 + 二次确认。
- **QML 组件结构**：`D.DialogWindow` 左设备/选项列表 + 右 `FormGrid` 表单 + 底部帮助/取消/确定；快照树递归 TreeRow（Q3）；冷修改常驻黄条。
- **复用逻辑**：vmconfiglogic、snapshotlogic、domaincopy、exportlogic、sharelogic、isolibrary、libvirtreader/writer、poolpolicy、capabilitytable。
- **前置条件**：P2 出口；六分节字段与【分配】§3.4/§3.5 对齐。
- **验证命令**：
  ```
  ctest --test-dir build-qml -R "vmconfiglogic|snapshotlogic|configtransaction|qml-matrix" --output-on-failure
  QT_QUICK_BACKEND=software ./build-qml/tests/kvm-assistant-qml-matrix
  # qml_theme_probe：设置硬件/选项、快照管理器 亮/暗基线
  ```
- **出口标准**：六分节能力逐项有落点（对照【分配】§4）；vmconfiglogic/snapshotlogic 单测绿；亮/暗基线图出图（设置硬件/选项、快照管理器）；真机编辑配置与快照操作生效；对象树断言覆盖【方案】§7.3 第 6~7 项；英文译文 + 切换刷新、英文表单无截断。
- **回退**：widgets 后端原设置窗保留至 P7；ConfigController 独立。
- **文档同步**：六分节→双页签映射、快照树能力与【设计图】场景 4/5/6 对齐；登记【分配】§9。

### P4 · 存储池 + ISO 镜像库（工具标签）

- **目标**：两个工具标签（单例）+ 公共 ISO 选择弹层（设置/控制台/ISO 库复用）。
- **范围**：StorageView/IsoLibraryView + StorageController/IsoController + MediaPickerPopup。
- **逐文件变更清单**：
  - 新增 `src/view/storagecontroller.h/.cpp`、`src/view/isocontroller.h/.cpp`
  - 新增 `src/qml/pages/StorageView.qml`、`IsoLibraryView.qml`、`dialogs/IsoImportDialog.qml`、`components/MediaPickerPopup.qml`
  - 修改 `src/qml/WorkspaceTabs.qml`（工具标签单例）、`LibraryPanel.qml`（底部工具入口联动）
  - 修改 `tests/test_storage_iso_view.cpp` → 拆为 `tests/test_storagecontroller.cpp`、`test_isocontroller.cpp` + QML 结构断言
- **关键 API/信号**：StorageController 订阅 poolsReady/readFailed；IsoController 订阅 isoImported/importProgress + IsoDownloader::progress/finished；MediaPickerPopup 复用 `isocontrol::collectIsoCandidates/filterIsoCandidates/canChangeMedia`。
- **QML 组件结构**：主从布局 + 容量条 + 卷表（自建 ListView，Q3）；ISO 筛选 chips/收藏/排序 + 详情 SHA-256。
- **复用逻辑**：poolpolicy、isolibrary、importlogic、downloadlogic、isodownloader、mirrorlogic。
- **前置条件**：P3 出口。
- **验证命令**：
  ```
  ctest --test-dir build-qml -R "poolpolicy|isolibrary|isoimport|downloadlogic|qml-matrix" --output-on-failure
  # 真机：池新建/默认池/删除确认、ISO 导入/下载/收藏/插入到虚拟机
  ```
- **出口标准**：池/ISO 全流程真机点验通过；对象树断言覆盖工具标签单例与 MediaPickerPopup；ISO/存储池亮暗基线图；英文译文 + 切换刷新。
- **回退**：widgets 后端旧 ISO/存储页保留至 P7。
- **文档同步**：工具标签/ISO 弹层与【设计图】场景 9/10 对齐；登记【分配】§9。

### P5 · 环境管家 + 新建向导

- **目标**：九项检测卡与一键安装（工具标签）+ 6 步新建向导（典型/自定义）。
- **范围**：EnvManagerView/CreateWizard + EnvController/WizardController。
- **逐文件变更清单**：
  - 新增 `src/view/envcontroller.h/.cpp`、`src/view/wizardcontroller.h/.cpp`
  - 新增 `src/qml/pages/EnvManagerView.qml`、`components/CheckCard.qml`、`InstallPanel.qml`、`dialogs/CreateWizard.qml`、`wizard/steps/TypeStep.qml`、`MediaStep.qml`、`OsStep.qml`、`LocationStep.qml`、`HardwareStep.qml`、`SummaryStep.qml`
  - 修改 `tests/test_createwizard.cpp` → `tests/test_wizardcontroller.cpp` + QML 结构断言；修改 `tests/test_qml_matrix.cpp`（【方案】§7.3 第 8 项 + 九卡片）
  - 修改 `src/qml/pages/HomeView.qml`（未就绪警示条跳转环境管家）
- **关键 API/信号**：EnvController 订阅 SetupOrchestrator 19 信号 + PackageKitService 5 信号 + HelperClient::finished；`envReady/envMissingCount` 同步 chip/库/主页；WizardController 复用 wizardlogic/xmlbuilder/osidentity/errorl10n，6 步校验停留当前步。
- **QML 组件结构**：九 CheckCard（三态 + 修复建议，文案与 envdetector 一致）；向导 stepper 可点击回看。
- **复用逻辑**：envdetector、setuporchestrator、setupstate、repairplan、packagekitservice、mirrorlogic/downloadlogic、helperclient、wizardlogic、xmlbuilder、osidentity、capabilitytable、errorl10n。
- **前置条件**：P4 出口；九项卡片文案与 `env::CardResult` 逐条对齐。
- **验证命令**：
  ```
  ctest --test-dir build-qml -R "envdetector|orchestrator|wizardlogic|qml-matrix" --output-on-failure
  # 真机：九项全绿路径、PK 安装/授权链路、向导创建 VM 出现在库并打开标签
  ```
- **出口标准**：九项检测全绿路径、PK 安装/授权链路、向导创建 VM 出现在库并打开标签；envdetector/orchestrator/wizardlogic 单测绿；对象树断言覆盖【方案】§7.3 第 8 项；亮暗基线图；九卡片/向导英文译文 + 切换、长文案不截断。
- **回退**：widgets 后端旧环境管家/向导保留至 P7。
- **文档同步**：九卡/向导步骤与【设计图】场景 7/8 对齐；登记【分配】§9。

### P6 · 控制台 QML 化（并入 1.5.0 逻辑底座）

- **目标**：VM 标签内嵌 SPICE 画面 + 电源下拉四端共用 + 更换 ISO/CAD/缩放/全屏/截图；external 回退保留。
- **范围**：SpiceDisplaySession/SpiceDisplayItem/ConsoleController/ConsoleView/Toolbar；KVM_BUILTIN_CONSOLE 切 QML 模块。
- **逐文件变更清单**：
  - 新增 `src/view/spicedisplaysession.h/.cpp`（从 `src/console/spicedisplay.cpp` 拆出会话/回调/映射纯函数，pImpl 藏 glib）
  - 新增 `src/qml/console/SpiceDisplayItem.qml` + `src/view/spicedisplayitem.h/.cpp`（QQuickPaintedItem 或性能备选）
  - 新增 `src/view/consolecontroller.h/.cpp`（openConsole 解析 SECURE XML → spicegraphics::parse → 创建/复用会话）
  - 新增 `src/qml/pages/ConsoleView.qml`、`console/ConsoleToolbar.qml`；修改 `components/PowerMenu.qml`/`MediaPickerPopup.qml`（复用）
  - 修改 `src/qml/StatusBar.qml`（设备项 + Ctrl+Alt 提示）、`WorkspaceTabs.qml`（多标签并发/降频）
  - 修改 `src/CMakeLists.txt`（KVM_BUILTIN_CONSOLE 切到 QML 模块；链接 PkgConfig::SPICE）
  - 修改 `tests/test_qml_matrix.cpp`（控制台电源/ISO/确认断言）；新增 `tests/qml_theme_probe.cpp` 控制台场景
  - 保留（不改）：`src/console/spicegraphics|spiceframe|consolesessions|powercontrol|isocontrol|glibeventbridge.*` 纯逻辑与 3 个纯逻辑单测
- **关键 API/信号**：SpiceDisplaySession frameUpdated/cursorChanged/connectedChanged/frameSizeChanged/statsChanged + Q_INVOKABLE 输入/sendCtrlAltDel/requestScreenshot；ConsoleController::openConsole/closeConsole（只断 SPICE 不碰电源）。
- **QML 组件结构**：`VmTab → ConsoleView { SpiceDisplayItem{}; 顶部浮层; }` + 主工具栏/状态栏联动（【方案】§8.2）。
- **复用逻辑**：spicegraphics/spiceframe/consolesessions/powercontrol（扩展后）/isocontrol/glibeventbridge + 1.5.0 全部纯逻辑与桥接。
- **前置条件**：P0 帧率结论（Q4）；P5 出口；Q1 电源 9 项已落地。
- **验证命令**：
  ```
  cmake -S . -B build-qml -DKVM_UI_BACKEND=qml -DKVM_BUILTIN_CONSOLE=ON && cmake --build build-qml -j
  ctest --test-dir build-qml -R "console|powercontrol|isocontrol|qml-matrix" --output-on-failure
  # 真机：≥2 VM 标签并发、切换流畅、关闭标签不影响电源、无 virt-viewer 环境"打开显示"可用
  ```
- **出口标准**：多标签（≥2）同时打开、切换流畅、关闭标签不影响 VM 电源；控制台/主工具栏/菜单/库右键同一电源下拉组件与门控、强制项确认后生效；电源/ISO 门控与二次确认；亮暗一致；无 virt-viewer 干净环境"打开显示"可用；console 逻辑单测继续绿；对象树断言 + 真机点验通过；控制台文案（含 Ctrl+Alt）英文译文 + 切换生效。
- **回退**：`external` virt-viewer 模式保留（设置/菜单回退）；Widget 控制台承载层冻结不删（P7 统一清）。
- **文档同步**：控制台工具栏/电源下拉/ISO 弹层与【设计图】场景 2 + `design/一体化控制台-界面效果图` 对齐；登记【分配】§9。

### P7 · 切换默认、清理与 2.0.0 交付

- **目标**：`KVM_UI_BACKEND` 默认切 qml；删除旧 Widgets 界面层；2.0.0 打包与全量验收。
- **范围**：清理 + 版本 bump + 打包 + 全量回归 + 文档同步。
- **逐文件变更清单**：
  - 修改 `CMakeLists.txt`（默认 `KVM_UI_BACKEND=qml`；find_package 视情况移除 Widgets/Dtk6::Widget，前提 Q10/依赖核实）
  - 删除 `src/ui/`（旧页面/delegate/configgrid/vmconfigdialog/settingsdialog/mainwindow 等）、`src/main.cpp`（旧装配，保留 main_qml.cpp 为入口）、`src/console/` 的 Widget 承载 4 模块（spicedisplay/consoletabwidget/powercontrolbutton/mediacontrolwidget）及 `src/console` 中仅 Widget 用部分
  - 删除/重写依赖 Widget 的测试：`test_ui_matrix.cpp`、`theme_probe.cpp`、`test_vmdetailpage.cpp`、`test_createwizard.cpp`、`isocontrol_ui.cpp`、`powercontrol_ui.cpp`、`console_integration.cpp`（真机集成可保留为手动程序）
  - 修改 `debian/control`（Build-Depends +qt6-declarative-dev/libdtk6declarative-dev；Depends +libdtk6declarative + qml6-module-* 最小集；视情况 -libdtk6widget-dev/-Widgets）
  - 版本 bump 四处：`CMakeLists.txt`（VERSION 2.0.0）、`resources/man/kvm-assistant.1`、`debian/changelog`（2.0.0-1）、`store/发布说明_2.0.0.md`（新建，保留旧）
  - 新增 `evidence/2.0.0/` 证据目录（P0~P7 截图/矩阵/lintian 日志）
  - 修改 `KVM助手-验收追溯矩阵.md`（新增 2.0.0 UI 项证据路径）
- **关键 API/信号**：无新增；清理后确保无死引用（grep Widgets/Dtk6::Widget/ui/ 残留）。
- **前置条件**：P0~P6 全绿；Q11/Q12 定案。
- **验证命令**：
  ```
  cmake -S . -B build-rel && cmake --build build-rel -j
  ctest --test-dir build-rel --output-on-failure            # 全绿（环境性项除外）
  lupdate -recursive src -ts translations/kvm-assistant_zh_CN.ts translations/kvm-assistant_en.ts
  lrelease translations/kvm-assistant_en.ts                  # 覆盖率门禁
  # 隔离副本打包（沿用两条 override，源 debian/rules 不碰）
  cp -a . /tmp/kvmdeb-2.0.0 && (cd /tmp/kvmdeb-2.0.0 && dpkg-buildpackage -us -uc -b)
  lintian -EVI kvm-assistant_2.0.0-1_amd64.deb              # 目标 0E/0I/0W
  dpkg-deb -c kvm-assistant_2.0.0-1_amd64.deb | grep -E "qml|translations|so"
  ```
- **出口标准**：干净 deepin 25 安装 → 启动 → 全页面点验（中/英各一遍）+ ctest 全绿（环境性项除外）+ lintian 0E/0I/0W；2.0.0 deb 构建并包级验证；旧 UI 删除后无死引用；亮/暗 × 中/英截图矩阵齐；39 条验收矩阵中 UI 交互类条目在 2.0.0 重跑并更新证据路径；三份文档 + 进度交接全部同步。
- **回退**：1.4.1 deb 与 build-1.4.1 保留可回装；发布说明标注 UI 重写与已知差异。
- **文档同步**：三份文档 + 验收矩阵 + 发布说明 + 进度交接全部定稿，闭环【方案】强制要求 §3。

---

## 5. 测试与验收总安排

### 5.1 45+ 纯逻辑 ctest 保持绿
- 全部不依赖界面的单测（appconfig/vmorganization/settingslogic/envdetector/packagekitservice/helper/orchestrator/xmlbuilder/wizardlogic/vmconfiglogic/snapshotlogic/libvirt*/clone*/net*/nat/mirrorlogic/downloadlogic/isolibrary/isoimport/osidentity/poolpolicy/repairplan/sharelogic/uitokens/viewerlauncher/viewersession/errorl10n/versioninfo/vmstate 等，约 45+）继续在 ctest 跑；因 base 无 Widget 依赖，抽库后直接链接 `kvm-assistant-core`，语义不变。
- 控制台纯逻辑 `test_console/test_powercontrol/test_isocontrol` 保留（powercontrol 因 Q1 扩 3 项需补断言）。

### 5.2 test_ui_matrix 200 checks → test_qml_matrix 映射
- 旧 200 checks 实为静态 164 处 check 调用 + 循环/hidpi 双轮运行时累计（第 1 路调研 §7.2）。按主题映射：主窗口/标签栏→外壳断言；布局/响应式→QML 布局属性断言；文件夹/收藏/空态→库模型断言；hitTest→电源/右键动作模型断言；配置栅格→FormGrid 属性断言；**源码字符串断言（旧 :285-330）改为行为断言**；ISO/环境/主题→对应视图 + 令牌断言。
- `test_qml_matrix` 必须覆盖【方案】§7.3 十项（5 菜单无标签页、电源下拉含强制项与确认、库显隐双入口、标签幂等/不改电源、环境警示条条件显示、设置双页签、快照树、向导 6 步、语言切换、英文布局）。

### 5.3 qml_theme_probe（亮/暗 × 中/英）
- 新建 `tests/qml_theme_probe.cpp`，`QQuickWindow::grabWindow()` 软件后端出图；采样平均亮度证明真重绘；场景覆盖主页/运行控制台/设置硬件·选项/快照/向导/环境管家/ISO/存储池/首选项（语言）；输出 `evidence/2.0.0/theme/`。

### 5.4 39 条验收矩阵 UI 项重跑
- 矩阵共 39 行（T-01~T-38，T-32 拆 a/b，见 `KVM助手-验收追溯矩阵.md` §合计）。不依赖 UI 的条目沿用原证据；UI 交互类条目（列表/库/配置/快照/向导/环境/ISO/存储/设置/主题/电源/控制台等）在 2.0.0 重跑，新增 `evidence/2.0.0/P*/` 证据路径并更新矩阵文档。

### 5.5 质量门禁
- `qmllint` 0 error（接构建/CI）；脚本扫描禁 QML 硬编码 `#rrggbb`（`Tokens.qml` 白名单）。
- `lupdate` 覆盖 QML/C++/base；`en.ts` 未翻译条目清零或登记豁免；翻译覆盖率检查。
- 打包：隔离副本 `/tmp/kvmdeb-2.0.0` + 两条 override，源 `debian/rules` 不碰；`dpkg-deb -c` 实证；`lintian` 0E/0I/0W。

---

## 6. 风险与应对表

| 风险 | 等级 | 应对 | 来源 |
|---|---|---|---|
| dev 依赖/目标名与预期不符 | 中高 | P0 先装包实测 `Dtk6::Declarative`；不符则调整 CMake | 【方案】§10 |
| 电源动作模型缺口（保存/恢复/放弃） | 中高 | Q1 扩 9 项 + 单测，四端共用 | R-EX1 |
| 门控数据源分裂 | 中高 | Q2 控制器归一映射；入口唯一性断言 | R-EX2 |
| 外壳联动复杂致门控分叉 | 中高 | ShellState 单一规则 + 对象树断言 §7.3 1~5 | 【方案】§10 |
| 无内置 TreeView/TableView | 中 | Q3 自建 ListView+TreeRow，不引依赖 | 【方案】§10/D2 |
| 列表性能（千条 VM/ISO） | 中 | ListView 复用委托、过滤/分页；P2/P4 压测 | 【方案】§10 |
| SPICE 帧上传性能不足 | 中高 | Q4 P0 spike；不达标转 QQuickRhiItem/纹理节点 + 非当前标签降频 | 【方案】§8.3 |
| QML 焦点/输入法抢 SPICE | 中 | SpiceDisplayItem 焦点策略 + 真机测 Ctrl+Alt/CAD | 【方案】§10 |
| 测试重写量大 | 中 | 先建 test_qml_matrix 通用断言工具；源码字符串断言改行为断言 | R-EX3/【方案】§10 |
| 语言切换残留旧文案 | 中 | retranslate + languageChanged 刷新 C++ 缓存 + 亮暗×中英截图 | R-EX6/【方案】§10 |
| 英文长文案截断 | 中 | 组件宽度自适应 + elide/Tooltip；布局断言/截图 | 【分配】§3.13 |
| 危险项某入口漏确认 | 中高 | 动作/危险标记统一来自 powercontrol + 确认接线；对象树断言 | 【方案】§10 |
| 打包新增 QML 运行时依赖缺失 | 中 | P0 qmlimportscanner 定最小集；干净 V1 试装 | 【方案】§10 |
| 1.4.1 签字基线被污染 | 低 | Q10 冻结 build-1.4.1 与 G5 材料；全程不碰 | 用户指令 |
| 未提交 console 改动被覆盖 | 高 | 只读调研；实施前 git diff 存档；不 checkout/stash/clean | 用户指令 |

---

## 7. 评审通过后立即执行的第一步

**执行 P0-S1**：在获得"安装 dev 包"的单独授权后，安装 `qt6-declarative-dev`、`libdtk6declarative-dev`，建立 `spike/2.0.0-p0/` 最小 QML demo，一次性跑通并验证四件事：
1. CMake 目标名与 `D.ApplicationWindow/D.TitleBar/D.Menu/D.DialogWindow/D.Button/D.Switch` 可运行（定 Q7）；
2. `lupdate` 抽 QML `qsTr` → `en.ts` + `QTranslator` 装卸 + `QQmlEngine::retranslate()` 即时切换（验 §2.6）；
3. `QQuickWindow::grabWindow()` 软件后端出图 + `qmltestrunner` 对象树断言（验 §2.7）；
4. SPICE 静态帧喂 `QQuickPaintedItem` 的 1080p 帧率/CPU（定 Q4）。

产出 `spike/2.0.0-p0/report.md`，把 Q3/Q4/Q7/Q8 结论写死，再进入 P1。**在此之前不改任何产品源码、不碰 1.4.1、不覆盖未提交 console 改动。**

---

## 8. 同步维护要求（贯穿全程，强制）

依据【方案】顶部"给开发者的强制要求"与【分配】开发依据提醒：
1. 三份文档（本设计图 HTML / 功能分配 / QML 方案）是唯一设计依据，**任何设计调整须先/同时更新三份文档**。
2. 每阶段验收按设计稿逐场景对照（含亮/暗 × 中/英），偏差登记并获评审确认。
3. 每个阶段计划中已列「文档同步」条，须在【分配】§9 评审修订记录与【方案】修订说明登记后方可进入下一阶段编码。
4. 最终 2.0.0 交付成果须与三份设计方案一致；禁止只改代码不更新文档，或只改文档不更新设计稿。

---

## 9. 2026-12-19 界面核对整改登记

按本计划与【分配】逐项核对 2.0.0 界面后，完成以下整改并同步文档：

- 高优先级：标签栏/库树 delegate 渲染与交互修复；导入/ISO 弹层/关于/全屏/适应窗口/虚拟机菜单电源接线；语言切换持久化 `ui/language` 与 `confirmForceOff` 生效。
- 中优先级：首选项 5 分类补全（对齐【分配】§3.11）；VM 标签摘要 8 项与运行态主按钮；快照克隆、库右键完整动作、全局快捷键（§3.12）、状态栏动态值（§2.4）。
- 剩余小项：元数据生产写入（客户机系统/网络/位置/最近修改）；客机工具缓存检测/挂载与 Linux 命令复制；高级页日志入口；工具栏“快照 ▾”下拉；环境 chip 可点击；显示后端 `consoleBackend`/`viewerProgram` DConfig 键（9→11）与首选项入口。
- 验证：`ctest --test-dir build-rel` 56/56；`qml-matrix` 30 测试槽；`qml-theme-probe` Passed；`en.ts` 816 条 0 unfinished / 0 中文残留；`qmllint` 0 error；禁硬编码色门禁通过；`--smoke` exit 0。
- 补充整改（2026-12-19，核对报告第 1、2 项）：菜单栏补全（五菜单全部条目 + 快捷键标注 + 快照▸ 子菜单 + 打开虚拟机/透传动作修复）、新建文件夹与导入 ISO 入口、标签右键菜单（关闭/关闭其他/关闭全部/在库中定位）、全屏隐藏菜单栏/工具栏/标签栏、关闭主窗口与退出时运行中 VM 确认；详见 QML 方案 §25。
- 遗留：2.0.0-1 deb 需按本轮代码重新打包并补 lintian/干净 deepin 25 装/卸；真实 SPICE/polkit 真机点验待补；本机 DConfig meta 仍为旧 8 键；既有 VM 的“客户机系统”显示 `—`。
- 中优先级与收尾补齐（2026-12-19 补充）：`autoOpenViewer`/`isoDirectory` 接线，`tabbedViewerMode` 移除首选项开关；CD/DVD 复用 `MediaPickerPopup` + 浏览（`isoStartDir`）；客机工具 Windows 工具盘下载/检查更新/生成 ISO；DConfig 新增 `themeMode`/`startupBehavior`/`downloadDir`（11→14 键）与首选项入口；镜像源偏好登记为 2.0.0 不提供；2.0.0-1 deb 已重建（SHA-256 `49629d90…`）；详见 QML 方案 §26。

详细记录见 `KVM助手-QML-DTK重写UI层方案_2026-12-17.md` §24/§25/§26、`KVM助手-验收追溯矩阵.md` §6.2/§6.3、`KVM助手-VMware风格界面功能分配_2026-12-17.md` §9、`store/发布说明_2.0.0.md`。
