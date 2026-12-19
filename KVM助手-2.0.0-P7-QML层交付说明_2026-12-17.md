# KVM 助手 2.0.0 · P7 交付说明（切默认、清理与 2.0.0 交付）

日期：2026-12-18　版本：**2.0.0**（P7 完成版本 bump，不再保留 1.4.1 作为默认）

## 0. 结论

- 默认后端切为 QML，内嵌 SPICE 控制台默认 ON；旧 Widgets 层与 Widget 控制台承载已删除，
  `kvm-assistant` 可执行文件由 QML 入口产生（desktop `Exec=kvm-assistant` 契约不变）。
- 全量 ctest 56 项 **55 通过**（仅既有 `libvirtwrite` 基线失败）；`--smoke` 离屏加载通过。
- 亮/暗 × 中/英截图矩阵 36 张（9 场景 × 4 组合）产出，亮度断言证明真重绘。
- 2.0.0-1 包已构建并做包内容校验；`dh`/`lintian` 未安装，按环境性偏差如实登记。

## 1. 边界

- 删除：`src/ui/` 全部文件、`src/main.cpp`、Widget 控制台承载 4 模块
  （`spicedisplay`/`consoletabwidget`/`powercontrolbutton`/`mediacontrolwidget`）。
- 保留：`src/base`、`src/console` 纯逻辑 6 模块、`src/core` 静态库、`src/helper`；
  `src/console/glibeventbridge.*` 保留并补入 QML 目标（SPICE 完整路径所需）。
- 未改 `src/base` 业务逻辑；git 未提交；1.4.1 回退资产完好
  （`evidence/deb/kvm-assistant_1.4.1-1_amd64.deb`、`build-1.4.1/src/kvm-assistant`）。

## 2. 切默认（P7-1）

| 文件 | 变更 |
|---|---|
| `CMakeLists.txt` | `KVM_UI_BACKEND` 默认 `qml`（兼容变量仅告警）；`KVM_BUILTIN_CONSOLE` 默认 `ON`；`find_package` 移除 `Qt6::Widgets`/`Dtk6::Widget`，改 `Qt6::Qml Quick Test` + `Dtk6::Declarative` |
| `src/CMakeLists.txt` | 单一 `kvm-assistant` 目标由 `main_qml.cpp` + `VIEW_SOURCES` + qrc 构成；SPICE 完整路径补 `console/glibeventbridge.cpp`；en/zh 双 QM 安装 |
| 验证 | `build-rel` 全新配置默认 `KVM_UI_BACKEND=qml`、`KVM_BUILTIN_CONSOLE=ON`；`--smoke` exit 0 |

## 3. 清理（P7-2）

| 类别 | 变更 |
|---|---|
| 入口 | `src/main_qml.cpp`：`DApplication`→`QGuiApplication`；`--smoke` 用 `app.exit(0)`（DTK 主题插件下 `quit()` 不结束事件循环）；`DGUI_USE_NAMESPACE` 接主题 |
| 主题 | `ShellState` 增 `darkTheme` 属性；`Tokens.qml` 的 `dark` 单一绑定到 `Shell.darkTheme`；`main_qml.cpp` 订阅 `DGuiApplicationHelper::themeTypeChanged` |
| 测试删除 | `test_ui_matrix.cpp`、`theme_probe.cpp`、`test_vmdetailpage.cpp`、`test_createwizard.cpp`、`test_storage_iso_view.cpp`、`isocontrol_ui.cpp`、`powercontrol_ui.cpp`、`console_integration.cpp` |
| 测试重写 | `test_configtransaction.cpp`/`test_vmlistmodel.cpp` 改指 `src/view` 版（列表模型 role 语义、文件夹过滤、保存状态）；`test_startup_sequence.cpp` 改断言 QML 入口顺序 |
| 测试修正 | `test_isolibrary.cpp` 在 `QFile::setFileTime` 不支持时以写入时间差兜底，消除容器 mtime 排序 flaky |
| 结果 | 56 项 55 通过（余 `libvirtwrite` 基线）；两次全套运行无其它失败 |

## 4. 2.0.0 交付（P7-3）

| 项 | 内容 |
|---|---|
| 版本 bump | `CMakeLists.txt` VERSION 2.0.0；`resources/man/kvm-assistant.1` 版本/内嵌控制台描述；`debian/changelog` 新增 2.0.0-1；新建 `store/发布说明_2.0.0.md` |
| debian | `debian/control` 移除 `libdtk6widget-dev`；保留 declarative 构建依赖与 qml6-module-* 运行时依赖 |
| 截图矩阵 | `tests/qml_theme_probe.cpp` 扩为 9 场景 × 亮暗 × 中英 = 36 张；输出 `evidence/2.0.0/theme/`；同步 DTK palette 与 Tokens，亮度差断言 >25 |
| 翻译 | lupdate 619 条（0 new）；`fill_p1_en.py` 幂等覆盖；0 unfinished、占位符 0 不匹配；lrelease 619 finished；英文长标签缩短以适配 100px 标签列硬规则 |
| 包 | `evidence/2.0.0/deb/kvm-assistant_2.0.0-1_amd64.deb`（SHA-256 见 `p7_sha256.txt`）；`dpkg-deb -c/-I` 校验通过；`P7_打包验证记录.md` 登记偏差 |
| 文档 | 本说明；QML 方案 §23；功能分配 §9 追加行；验收矩阵 §6 追加 2.0.0 UI 证据；工作日志 P7 记录 |

## 5. 验证结果

| 项 | 结果 |
|---|---|
| qml 后端全量 ctest | 56 项：55 Passed，1 Failed（`libvirtwrite` 既有基线） |
| `--smoke` | `[QML] AppShell loaded, backend=qml`，exit 0 |
| `qml-matrix` | Passed（13 测试槽，含全部 §7.3 项） |
| `qml-theme-probe` | Passed，36 张截图 + 亮度断言 |
| 翻译/门禁 | en.ts 619 条 0 unfinished；qmllint 0 error；禁色值门禁通过 |
| 包级 | `dpkg-deb -c/-I` 通过；**dh/lintian 未安装**，未达 0E/0I/0W 门禁，须目标机补跑 |

## 6. 已知风险与遗留

> **2026-12-18 补记**：下列 4 条中第 1~4 条已在《KVM助手-2.0.0-真机端对与英文标签统一说明_2026-12-18.md》
> 中处理（SPICE 本地解包 lib 真机端对 5/5、polkit 布局/helper/退出码核对+容器受限说明、qsTr 数组全绑定化、
> 英文标签/截断/重叠统一，en.ts 增至 636 条 0 unfinished，36 张截图重出）。仍未闭环的是
> 「干净 deepin 25 真机装/卸 + 真实 polkit 交互提示 + 系统安装 spice 运行库 + 重新打包 deb」。
> 以下原文保留作历史记录：

- 本机缺 `spice-client-glib-2.0`/`virt-viewer`，真实帧缓冲、多画面并发、polkit 授权与真机点验未做。
  → **部分闭环（2026-12-18）**：本地解包 libspice-client-glib 后真实 QEMU 帧缓冲/输入/截图/认证通过；polkit 真实提示仍受限；真机点验待目标机。
- `D.DialogWindow` 内少量 JS 数组字面量的 `qsTr` 不随 `retranslate()` 重求值，英文截图个别标签仍取首次语言；
  后续改为属性绑定或在语言变化后重建模型。
  → **已修复（2026-12-18）**：所有数组模型改绑定块并读取 `I18n.languageMode`；探针新增加断言。
- 首选项英文长标签在 100px 标签列下仍有省略号；`CollapsibleHelp` 行高已固定 24px 避免重叠。
  → **已修复（2026-12-18）**：`FieldRow` 改两行 `ColumnLayout`；`SearchBox` 换 `D.LineEdit` 消除 DTK 内置中文占位。
- 电源按钮/状态栏少量 C++ 动态文案未全量英文化；按【方案】§3.2 的 A 方案后续补齐。
  → **已补齐（2026-12-18）**：电源、环境管家、首页缺失项、SPICE 错误、存储状态均经 `qsTr`/`qsTranslate` 映射。
- 未做干净 deepin 25 安装的端到端装/卸复验；1.4.1 安装包保留可回装。
