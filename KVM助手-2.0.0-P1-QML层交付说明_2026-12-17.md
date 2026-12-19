# KVM 助手 2.0.0 · P1 阶段交付说明（2026-12-17）

> 依据 `KVM助手-2.0.0-QML改造实施计划_2026-12-17.md` P1 阶段执行。
> 最终版：用户装好 `qt6-declarative-dev` 后，P1 **全部 7 项已完成**（QML 层 + C++ 双轨/core 库/5 控制器/翻译接入/编译验证）。
> 版本号：**P1 保持 1.4.1**（用户确认；2.0.0 留到 P7 切 QML 默认时一次 bump）。
> 编译环境：Qt6 Declarative dev 6.8.0 系统就位；DTK Declarative dev config 用 linglong 层补位（`Dtk6Declarative_DIR`）。

## 0. 结论（最终）

P1 全 7 项完成并实证：QML 后端可执行文件 `kvm-assistant-qml` 编译链接成功、`--smoke` 离屏加载 AppShell 成功；
widgets 后端（1.4.1）构建与 48 项纯逻辑 ctest 全绿；appconfig(9 键)/powercontrol(9 动作) 单测通过。
未改 1.4.1 逻辑、未覆盖 7 项 console 未提交改动。详见 §4。

---

## 1. 本阶段交付边界

| 范围 | 本阶段状态 |
|---|---|
| 纯 QML 层（外壳 7 + 组件 17 + 首选项 1 = 25 个 QML） | ✅ 已交付 |
| qml.qrc 资源清单 | ✅ 已交付 |
| 翻译 en.ts（86 条全译）+ 填充工具 | ✅ 已交付 |
| 禁色值门禁脚本 + 负向测试 | ✅ 已交付 |
| C++ core 库拆分 / `KVM_UI_BACKEND` 双轨 / 5 个控制器 | ✅ 已完成（P1-C1~C5） |
| QML 目标接入 CMake / en.ts 编译 / `--smoke` 实跑 | ✅ 已完成（P1-C6/C7） |
| Makefile 层 ctest：`test_qml_matrix` 对象树断言 | ⏸ P2（计划 §P2 行 246，非 P1 范围） |

**1.4.1 逻辑未改、7 项 console 未提交改动完好**（git 逐项核对）；P1 新增/修改均围绕双轨 QML 后端，
`KVM_UI_BACKEND=widgets` 默认时行为与基线一致。

## 2. 交付物清单（均为新增文件）

### 2.1 外壳骨架（src/qml/）
| 文件 | 职责 | 对齐 |
|---|---|---|
| AppShell.qml | D.ApplicationWindow 根 + 全局 ConfirmDialog/Toast/启动遮罩宿主 | 【方案】§4.1 |
| MenuBar.qml | 恰 5 顶级菜单（文件/编辑/查看/虚拟机/帮助），**无标签页菜单**，含二级子菜单 | §7.3-1 |
| MainToolBar.qml | 首控件电源下拉、**无库按钮**、快照/ISO/CAD/视图、环境 chip、设置 | §7.3-2/5 |
| LibraryPanel.qml | 库标题折叠箭头（库显隐入口1）+ 搜索 + ListView 树 + 底部工具 | §7.3-3、Q3 |
| WorkspaceTabs.qml | 主页常驻 + VM 标签 + 工具标签单例（P1 占位路由） | §7.3-4 |
| StatusBar.qml | 硬盘/CD/网络/USB/显示 + Ctrl+Alt 提示 | 【方案】§5 |
| StartupOverlay.qml | 启动遮罩 3s 兜底 | 【方案】§4.3 |

### 2.2 设计系统组件（src/qml/components/，17 个）
Tokens（单例，镜像 uitokens.cpp 真实色值）、PowerButton、PowerMenu（9 项动作 + 危险确认）、
FormGrid、FieldRow（标签定宽 100px 硬规则）、Card、PageHeader、SectionTitle、StatusBadge、
ConfirmDialog、EmptyState、Banner、CollapsibleHelp、SearchBox、CheckCard、QuickAction、OperationToast。

### 2.3 首选项（src/qml/dialogs/PreferencesDialog.qml）
常规 › 语言三档（跟随系统/简体中文/English），经 `I18n.setLanguage(mode)` 即时生效；
危险操作确认开关绑定 `Settings.confirmForceOff`（复用既有 AppConfig 键）。

### 2.4 资源 / 翻译 / 门禁
- `src/qml/qml.qrc`：26 项资源清单（25 QML + qmldir）
- `translations/kvm-assistant_en.ts`：86 条文案全译（14 context），占位符 `%1` 完整保留
- `tests/fill_p1_en.py`：en.ts 译文填充工具（幂等）
- `tests/check_no_hardcoded_colors.py`：禁硬编码色值门禁（Tokens.qml 白名单）

## 3. 静态验证结果（本环境可跑部分）

| 验证项 | 命令 | 结果 |
|---|---|---|
| QML 语法 | linglong qmllint 6.8.0 逐文件 + `-I` 系统模块路径 | **25 文件 / 0 error** |
| 禁色值门禁 | `python3 tests/check_no_hardcoded_colors.py src/qml` | 通过；负向注入 1 处能被抓到（exit=1） |
| 翻译编译 | `lrelease translations/kvm-assistant_en.ts -qm` | 86 finished / 0 unfinished |
| 占位符完整 | 脚本比对 source/translation 的 `%1` 计数 | 0 处不一致 |
| qrc 完整性 | 脚本比对 qrc 引用 vs 磁盘 QML | 引用 26、缺失 0、未登记 0 |
| git 安全 | `git status --short` | 仅新增 P1 文件；7 项 console 改动完好 |

> qmllint 对 `D.*` 控件会输出 "does not exist" 类 **warning**（DTK 组件编译进插件 qrc、静态扫描看不到），
> 属 P0 已记录的工具局限，非 error，不影响门禁（门禁判 error）。

## 4. C++ 部分完成记录（P1-C1~C7，全部实证）

| 项 | 文件 | 结果 |
|---|---|---|
| C1 双轨开关 | 顶层 `CMakeLists.txt` | `KVM_UI_BACKEND=widgets\|qml`（默认 widgets）；Declarative 仅 qml 轨 find_package；widgets 构建零变化 ✓ |
| C2 ui/language | `appconfig.h/.cpp`、DConfig meta、`test_appconfig.cpp` | 8→9 键，三档 system/zh_CN/en_US 校验；test_appconfig Passed ✓ |
| C3 电源 9 项 | `powercontrol.h/.cpp`、`test_powercontrol.cpp` | 前 6 项 index 不变 + 追加 save/restore/abort；`hasSavedState` 重载门控；test_powercontrol Passed ✓ |
| C4 core 库 | 新增 `src/core/CMakeLists.txt` | 37 base + 5 console 纯逻辑 → `libkvm-assistant-core.a`(13MB)；widgets 不链接它 ✓ |
| C5 入口/控制器 | `src/main_qml.cpp` + `src/view/` 5 类 | ShellState/PowerModel/I18nController/SettingsController/AppController；9 项电源动作闭环到 LibvirtService ✓ |
| C6 QML 目标 | `src/CMakeLists.txt`、`debian/control` | `kvm-assistant-qml` 用 `qt6_add_resources`(实测裸 .qrc 不触发 RCC)；en.ts lrelease 86 条；QML 运行依赖入 control ✓ |
| C7 全量验证 | — | qml 目标编译链接成功；`--smoke` 离屏加载 AppShell 成功(exit 0)；widgets 48/48 逻辑 ctest 绿；qmllint 25/0 error；门禁通过 ✓ |

### 实测命令（qml 后端，含 linglong DTK config 补位）

```bash
LL=/var/lib/linglong/layers/1e4123fe.../files
cmake -S . -B build-qml -DKVM_UI_BACKEND=qml \
  -DDtk6Declarative_DIR="$LL/lib/x86_64-linux-gnu/cmake/Dtk6Declarative"
cmake --build build-qml --target kvm-assistant-qml -j2
env LD_LIBRARY_PATH="$LL/lib/x86_64-linux-gnu:$LL/lib" \
    QML2_IMPORT_PATH="$LL/lib/x86_64-linux-gnu/qt6/qml:/usr/lib/x86_64-linux-gnu/qt6/qml" \
    QT_QUICK_BACKEND=software QT_QPA_PLATFORM=offscreen \
    ./build-qml/src/kvm-assistant-qml --smoke    # => [QML] AppShell loaded, backend=qml
```

### 过程中修复的隐藏问题（qmllint 静态发现不了、运行时才暴露）

- `AppShell.qml`：`property alias AppShellHost` 大写开头非法 → 改 `appShellHost`（MainToolBar 引用同步）。
- `components/qmldir`：`module KVM.Components 1.0` 多写版本号 → `module KVM.Components`。
- `MenuBar.qml`：`D.MenuItem` 无 `separator` 属性 → 移除（P2 用 MenuSeparator）。
- `OperationToast.qml`：`D.FloatingMessage` 无 `text` 属性 → 纯 QtQuick 自绘 Rectangle+Text。
- CMake：`.qrc` 仅列源文件不触发 RCC → 改 `qt6_add_resources`。
- DConfig `ui/language` 警告：meta 未安装到系统时后端读不到，代码 fallback 到 system，功能正常（安装后消失）。

### 已知非本次引入的测试状态

- `libvirtwrite`：基线既有失败（custom disk volume owned by qemu uid，需特权环境），改动前后均失败。
- `isolibrary`：flaky（mtime 精度，并发下偶发失败；单独重跑 3/3 Passed），源码未改。
- `test_qml_matrix`：计划归属 P2（实施计划 P2 行 246），P1 以 `--smoke` + P0 qmltestrunner 探针覆盖对象树链。

## 5. 文档同步
按实施计划 §8 强制要求，P1 结论已登记：本说明 + 【方案】修订说明 + 【分配】§9 + 工作日志。
