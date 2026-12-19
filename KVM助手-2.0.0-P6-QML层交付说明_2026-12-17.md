# KVM 助手 2.0.0 P6（控制台 QML 化）交付说明

日期：2026-12-17 · 阶段：P6（实施计划 332-358 行）· 版本：**保持 1.4.1**（2.0.0 留 P7 切默认时 bump）

## 0. 结论

P6 全部落地并通过离屏验证：VM 标签内嵌 `ConsoleView`（SPICE 画面 + 控制台工具栏 + 状态浮层 + 公共 ISO 弹层 + 电源二次确认），新增 `SpiceDisplaySession`/`ConsoleController`/`SpiceDisplayItem`（QQuickPaintedItem）与 3 个 QML 文件；电源下拉四端共用 `PowerButton`/`PowerMenu`，ISO 复用 P4 `MediaPickerPopup`。`ConsoleController` 支持 ≥2 会话并发、非当前标签降频、关闭只断 SPICE 不碰电源、SECURE XML 端点解析（`spicegraphics::parse`）、`DomainDetail` 回退、截图与输入意图。`KVM_BUILTIN_CONSOLE=ON` 已启用；本机缺少 `spice-client-glib-2.0` 开发包，会话层按设计降级为明确错误提示，QML 控制台对象树/门控/截图仍可离屏验证。新增 `test_consolecontroller`（4 用例）、`tests/qml_theme_probe.cpp`（控制台亮色截图），`test_qml_matrix` 增 `test_consoleView`。`src/base`、`src/console`、`src/ui` 未改，widgets 后端零行为变化（仅既有 `libvirtwrite` 基线失败）。

## 1. 边界（未触碰）

- 未改 `src/base` 业务逻辑（仅 P1 既有 `appconfig`）、`src/console` 7 项未提交改动、`src/ui` 旧 `consoletabwidget`/`spicedisplay`/电源按钮/ISO 组件（保留至 P7）。复用 `spicegraphics`/`spiceframe`/`consolesessions`/`powercontrol`/`isocontrol`/`glibeventbridge` 纯逻辑与 `viewerlauncher`/`sharelogic`。
- 未引入 SECURE XML 的新 libvirt 读接口（避免改 `src/base`）：`openConsole(domain, secureXml)` 显式接收 SECURE XML；未提供时由 `DomainDetail.spiceListen/spicePort` 构造等价 XML 并复用同一解析口径（密码需调用方传 SECURE XML，不进日志/属性）。
- 未提交 git；真实 SPICE 画面、多标签真机并发、virt-viewer 回退真机点验未做（见 §6）。

## 2. C++（src/view、src/main_qml.cpp、CMake）

| 文件 | 变更 |
|---|---|
| `src/view/spicedisplaysession.h/.cpp`（新） | 非 Widget 单会话：glib/spice 类型藏 pImpl（`KVM_HAVE_SPICE_GLIB` 宏控制）；`connectTo` 返回中文问题串（空=成功）；`frameUpdated(QRect)` / `cursorChanged(QRect)` / `frameSizeChanged` / `connectedChanged` / `statsChanged` / `activeChanged`；`sendKey/sendMouse/sendCtrlAltDel/requestScreenshot`；非当前会话 `setActive(false)` 跳过帧拷贝、重激活发全量更新；测试钩子 `applyFrameForTest/setConnectedForTest`。无 spice-glib 时 `connectTo` 返回「SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示」，QML 骨架仍可验证。 |
| `src/view/spicedisplayitem.h/.cpp`（新） | `QQuickPaintedItem`：`SpicePaintItem`（QML 注册 `KVM.Console 1.0`）；`session/QObject*`、`zoom`、`fitToView`、`frameRect` 属性；`paint()` 绘制 QImage + 远端光标（KeepAspectRatio + 居中），`mapToFrame` 视图→guest 坐标，`sendMouseAt/sendKey/sendCtrlAltDel/screenshot` 转发；脏矩形映射 `update(QRect)`。 |
| `src/view/consolecontroller.h/.cpp`（新） | context property `ConsoleCtl`。属性：`domain/currentDomain/connected/peer/frameSize/stats/lastError/backend/spiceAvailable/sessions/sessionCount/screenshotPath/screenshotStatus`。`openConsole(domain, secureXml)` 幂等、复用 `console::ConsoleSessionManager`；`closeConsole(domain)`/`closeAll()` 只断 SPICE（无电源调用）；`displayFor(domain)` 懒建会话；`setActiveDomain` 四端联动与降频；`sendCtrlAltDel/sendKey/requestScreenshot/openExternal/endpointFor`；订阅 `domainDetailReady/domainStateChanged`（关机时只关显示）；动作 `actionDispatched/actionRejected`。 |
| `src/main_qml.cpp` | 注册 `SpicePaintItem` QML 类型；创建并注入 `ConsoleCtl`；`AppShell.handleAction("ctrlAltdel")` 优先走 builtin 控制台会话，external 回退 Shell 电源动作。 |
| `CMakeLists.txt` | `KVM_BUILTIN_CONSOLE=ON` 时不再强制 `pkg_check_modules(SPICE REQUIRED)`：找到包定义 `KVM_HAVE_SPICE_GLIB` 并链接，缺失则 WARNING + QML 降级骨架（保证本环境可构建/可测）。 |
| `src/CMakeLists.txt` | qml 后端 `VIEW_SOURCES` 追加三控制器六文件，`SPICE_FOUND` 时链接 `PkgConfig::SPICE`；widgets 目标 SPICE 链接同样由 `SPICE_FOUND` 守卫。 |

## 3. QML（src/qml）

| 文件 | 变更 |
|---|---|
| `console/SpiceDisplayItem.qml`（新） | `spiceDisplayItem` 包装 `SpicePaintItem`；`domain/zoom/fitToView/session` 绑定 `ConsoleCtl.displayFor(domain)`；鼠标按下/移动/释放转发 guest 坐标、滚轮缩放、点击获取键盘焦点；`spicePlaceholder` 显示未连接/错误/正在连接。 |
| `console/ConsoleToolbar.qml`（新） | `consoleToolbar`：`consolePowerButton`（`menuObjectName: consolePowerMenu`，共享 `Shell.powerActions`）、`consoleIsoButton`/`consoleCadButton`/`consoleFitButton`/`consoleFullButton`/`consoleScreenshotButton`/`consoleExternalButton`/`consoleDisconnectButton`；按钮宽度显式约束避免 900px 下溢出（截图复核）。 |
| `pages/ConsoleView.qml`（新） | `consoleView`：顶部工具栏 + `consoleDisplayHost` 内嵌 SPICE 画面 + `consoleTopOverlay`/`consoleOverlayText` + `consoleHint`；`consoleMediaPicker`（复用 P4 `MediaPickerPopup`，目标默认当前 VM）、`consolePowerConfirm`（危险项二次确认）；fit/full/screenshot/external/disconnect/CAD 意图；`Component.onCompleted/onDomainChanged` 打开/切换会话，`onTabCloseRequested` 与 `Component.onDestruction` 只断显示。 |
| `components/PowerMenu.qml` / `components/PowerButton.qml`（改） | 新增 `menuObjectName` 属性（默认仍是 `powerMenu`），控制台注入 `consolePowerMenu`，四端复用同一组件/门控且对象树可区分。 |
| `pages/VmTabView.qml`（改） | 占位替换为 `vmConsoleLoader`：`consoleActive = running|paused` 时加载 `ConsoleView`，其余状态保留 `vmTabConsolePlaceholder`。 |
| `StatusBar.qml` / `WorkspaceTabs.qml` / `AppShell.qml`（改） | 状态栏新增 `statusConsole`（SPICE peer）；工作区切换时 `ConsoleCtl.setActiveDomain` 实现非当前标签降频；Ctrl+Alt+Del 优先 builtin 控制台会话、external 回退 Shell。 |
| `qml.qrc`（改） | 纳入 `console/SpiceDisplayItem.qml`、`console/ConsoleToolbar.qml`、`pages/ConsoleView.qml`。 |

## 4. 测试与翻译

- `tests/test_consolecontroller.cpp`（新，`QTEST_GUILESS_MAIN`，测试名 `consolecontroller`）：SECURE XML 端点解析（host 归一/端口/是否含密码）、多会话并发与降频、关闭只断显示（Shell 电源信号 0 次）、`DomainDetail` 回退与关机自动断显示、截图保存/输入意图/外部回退。
- `tests/test_qml_matrix.cpp`（改）：新增 `test_consoleView`（对象树 14 个探针、电源模型四端同源、危险项确认取消/确认、ISO 弹层复用且目标为当前 VM、CAD builtin/external 分支、断开显示不改电源/标签、关闭标签清理会话）；注入 `ConsoleCtl` 并注册 `SpicePaintItem`。
- `tests/qml_theme_probe.cpp`（新，`qml-theme-probe`）：离屏 software 后端加载 `qrc:/qml/pages/ConsoleView.qml`，`QQuickWindow::grabWindow()` 输出 `evidence/2.0.0/theme/console_light.png`（900×560，已人工复核工具栏按钮全部可见、占位文案居中、底部提示完整）。
- `tests/CMakeLists.txt`（改）：qml-matrix 源追加三控制器；新增 `consolecontroller`、`qml-theme-probe` 目标（独立 XDG 临时目录）；SPICE-only 集成程序改由 `SPICE_FOUND` 守卫。
- 翻译：`lupdate -no-obsolete src/qml` 抽取 619 条（+17）；`tests/fill_p1_en.py` 追加 P6 词表 → **619 条 / 0 unfinished、占位符 0 不匹配**；`lrelease` 619 finished。

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 构建（`-DKVM_UI_BACKEND=qml -DKVM_BUILTIN_CONSOLE=ON`，-j1） | 成功；`kvm-assistant-qml` / `qml-matrix` / `consolecontroller` / `qml-theme-probe` 链接通过 |
| `--smoke` 离屏 | `AppShell loaded, backend=qml`，exit 0（需 `LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu` 规避 linglong Qt Wayland 符号冲突） |
| `consolecontroller` | **Passed**（4 用例） |
| `qml-matrix` | **Passed**（13 测试槽，新增 `test_consoleView`） |
| `qml-theme-probe` | **Passed**，产出 `evidence/2.0.0/theme/console_light.png` |
| qml 后端全量 ctest | 61 项：**60 通过**；仅既有基线 `libvirtwrite` 失败 |
| widgets 后端（build-1.4.1） | 53 项：**52 通过**；仅既有基线 `libvirtwrite` 失败 |
| 禁色值门禁 / qmllint | 通过 / 0 error（DTK qmltypes 缺失仅 unresolved/unqualified 警告） |
| en.ts / lrelease | 619 条 / 0 unfinished / 占位符 0 不匹配 / 619 finished |

## 6. 已知风险与待办

- **本机 SPICE 开发包缺失**：`pkg-config spice-client-glib-2.0` 不存在，已把顶层 `REQUIRED` 改为可选并定义 `KVM_HAVE_SPICE_GLIB`；本会话验证的是降级骨架（连接返回明确错误、输入/截图为安全空操作），未验证真实帧缓冲、光标叠绘、鼠标/键盘转发与 ≥2 画面并发流畅度。装好 `spice-client-glib-2.0-dev` 后需重配 `build-qml` 并重跑真机点验。
- **SECURE XML 边界**：未改 `src/base` 读取接口；密码型 SPICE 域需调用方显式传 `secureXml`；`DomainDetail` 回退路径无密码，可能在受保护域上认证失败（错误文案可见）。P7 全量正交时可评估新增只读 SECURE XML 接口。
- **亮/暗 × 中/英矩阵**：本轮只产出控制台亮色截图；暗色与英文长文案布局、真机 1.75 缩放与键盘焦点留给 P7 截图矩阵。
- **外置回退**：`openExternal` 在本环境 virt-viewer 缺失时返回明确错误，未做真实 virt-viewer 启动/关闭验证；Widget 控制台承载层冻结保留至 P7。
- 运行时新坑：`Popup` 的 `objectName` 需经 `PowerButton.menuObjectName` 显式透传才能被对象树断言定位；QML 函数 `requestAction` 的元对象签名是 `(QVariant,QVariant)`，测试不能用 `(QString,bool)` 调用；`QMetaObject::invokeMethod(confirm,"accepted")` 可绕开窗口查找直接验证二次确认链路；截图探针须在析构前断开 QML item 与 `QQuickWindow.contentItem` 的父子关系，否则 teardown 段错误。
- 下一步：**P7 切默认、清理与 2.0.0 交付**（含全量英文/亮暗截图矩阵、旧 Widgets 层删除、deb 打包与验收矩阵）。
