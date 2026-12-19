# 2.0.0 P0-S1 技术验证报告

- 日期：2026-12-17（初版）；2026-12-17 晚补跑并升级为「全部实证」
- 依据：`KVM助手-2.0.0-QML改造实施计划_2026-12-17.md` §4 P0、§7「评审通过后立即执行的第一步」
- 范围：仅 `spike/2.0.0-p0/`，未改任何产品源码、未碰 1.4.1、未覆盖未提交 console 改动。

## 0. 结论先行（最终）

| 验证项 | 结果 | 关键证据 |
|---|---|---|
| ① CMake 目标名 + DTK QML 类型 | **全部实证** | CMake configure 实测 `Dtk6::Declarative` target OK；DTK 102 类型、六类关键控件齐全；`p0_minimal` 编译链接成功（28/28） |
| ② 翻译链 + retranslate 即时切换 | **全部实证** | lupdate 11 条、lrelease 11/11；`--lang=zh_CN` 与 `--lang=en_US` 均 `retranslate() done` + `minimal demo loaded OK` |
| ③ qmltestrunner 对象树断言 + 离屏截图 | **全部实证** | `tst_minimal.qml` **5 passed / 0 failed**；`/tmp/p0_grab_software.png` 出图成功 |
| ④ SPICE 1080p 性能（定 Q4） | **全部实证** | 真 `QQuickPaintedItem` + `grabWindow` 同步渲染：1080p **365 fps**、720p 2113 fps、4K 71 fps，单核 GPU offscreen |

**定案**：Q3=自建树/表、Q4=QQuickPaintedItem 起步（真 QML 1080p 365fps，余量充足）、Q7=qt_add_qml_module、Q8=不装 qmlformat（用 qmllint）。详见 §6。

**总体判定**：**P0 关闭**。四项验证全部实证通过，技术路线可行、无致命阻塞。初版记录的「dev 包无法安装」阻塞已由用户在系统侧装包解除；本轮补跑全部完成。

---

## 1. 验证点①：CMake 目标名 + DTK QML 类型（全部实证）

### 实测命令

```bash
cd spike/2.0.0-p0
LL=/var/lib/linglong/layers/1e4123.../files
cmake -S . -B build-sys -G Ninja \
  -DDtk6Declarative_DIR="$LL/lib/x86_64-linux-gnu/cmake/Dtk6Declarative"
cmake --build build-sys -j4
# => -- P0-CHECK: Dtk6::Declarative target OK
# => -- P0-CHECK: p0_en.qm generated
# => [28/28] Linking CXX executable p0_minimal / spice_probe
```

### 实测数据

| 检查 | 结果 |
|---|---|
| Qt6 Declarative dev | 已装：`libqt6qml6/quick6/quicktest6/qmlcompiler6` 6.8.0；QtQml/QtQuick 开发头齐全；Qt6Qml/Qt6Quick CMake config 在系统路径 |
| `org.deepin.dtk` 模块 | 已装，`/usr/lib/x86_64-linux-gnu/qt6/qml/org/deepin/dtk/`（runtime `libdtk6declarative 6.7.52`） |
| DTK QML 类型总数 | **102**（qmldir 声明），六类关键控件 `ApplicationWindow`/`TitleBar`/`Menu`/`MenuItem`/`DialogWindow`/`Button`/`Switch` 全部在列 |
| QML import 版本 | **1.0**（`import org.deepin.dtk 1.0`，计划文档未写明，此次精确化） |
| `Dtk6::Declarative` CMake 目标 | **configure 实测 OK**。系统缺该 dev config，用 `-DDtk6Declarative_DIR` 指向 linglong 层 config（指向其 `libdtk6declarative.so.6.7.44`），Qt6 其余组件仍用系统 6.8.0 |
| CMake 目标名/链接 | `p0_minimal` 编译链接成功，链接 `Dtk6::Core Dtk6::Gui Dtk6::Widget Dtk6::Declarative`；`DApplication` 实测在 `DWidget` 模块（产品同款） |
| `qmllint` 语法 | Minimal.qml / Tokens.qml 无 error（DTK 类型 "does not exist" 警告系插件内资源静态解析局限） |

### 结论

CMake 目标名 `Dtk6::Declarative` 实证成立，DTK 组件齐备、QML 语法正确，路线成立。**打包注意（交付 P1/P7）**：标准 dev 环境装 `libdtk6declarative-dev` 后该系统 config 会就位；本容器需用 linglong 层 config 补位。

---

## 2. 验证点②：翻译链 + retranslate 即时切换（全部实证）

### 实测命令与结果

```bash
/usr/lib/qt6/bin/lupdate Minimal.qml Tokens.qml -ts /tmp/p0_lupdate_check.ts
# => Found 11 source text(s)，context=Minimal
/usr/lib/qt6/bin/lrelease translations/p0_en.ts -qm build-sys/p0_en.qm
# => Generated 11 translation(s) (11 finished and 0 unfinished)
diff <(手写 ts sources) <(lupdate sources)  # => 完全一致 11/11

# 运行时即时切换（编译后的 QML 应用）：
./build-sys/p0_minimal --lang=zh_CN   # => [P0-I18N] setLanguage: "zh_CN" -> retranslate() done ; [P0] minimal demo loaded OK
./build-sys/p0_minimal --lang=en_US   # => [P0-I18N] setLanguage: "en_US" -> retranslate() done ; [P0] minimal demo loaded OK
```

| 检查 | 结果 |
|---|---|
| lupdate 抽 QML `qsTr` | ✓ 11 条，context = QML 文件名 `Minimal` |
| en.ts source 对齐 | ✓ 11/11 完全一致 |
| lrelease 生成 qm | ✓ 11 条译文，0 unfinished |
| `QQmlEngine::retranslate()` 即时切换 | ✓ **实证**：中英两态均先 load QML 再 setLanguage → retranslate()，日志确认执行，无崩溃 |
| 英文缺失回落中文源 | ✓ 机制实现于 `main.cpp::P0I18n::setLanguage`（英文装 en.qm 覆盖；中文/默认不装应用 qm 回落源文案 + 装 qtbase_zh_CN） |

### 结论

翻译抽取/编译/运行时即时切换全链成立。§2.6 的「卸旧装新 + retranslate」流程在真实 QML 应用上跑通。

---

## 3. 验证点③：测试链（qmltestrunner 对象树断言 + 离屏截图，全部实证）

### 实测命令

```bash
LL=.../files
env LD_LIBRARY_PATH="$LL/lib/x86_64-linux-gnu:$LL/lib" \
    QML2_IMPORT_PATH="$LL/lib/x86_64-linux-gnu/qt6/qml:/usr/lib/x86_64-linux-gnu/qt6/qml" \
    QT_QPA_PLATFORM_PLUGIN_PATH=/usr/lib/x86_64-linux-gnu/qt6/plugins/platforms \
    QT_QUICK_BACKEND=software \
    /usr/lib/qt6/bin/qmltestrunner -input tst_minimal.qml
# => Totals: 5 passed, 0 failed, 0 skipped
```

### 实测数据

| 项 | 结果 |
|---|---|
| 工具本体 | 系统 `/usr/bin/*` 为 qtchooser 软链；`/usr/lib/qt6/bin/{qmllint,qmltestrunner,qmlformat}` 为真本体（6.8.0） |
| QtTest QML 模块 | 系统缺 `libquicktestplugin.so`，从 linglong 层 `QtTest/qmldir` 补 `QML2_IMPORT_PATH`；`import QtTest 1.2`（原 2.0 是 Qt5 遗留，Qt6 提供 1.0/6.0） |
| 对象树断言 | ✓ `test_controls_exist`（menuButton/langButton/fileMenu/titleBar 等 objectName 均可查） |
| 开关/属性断言 | ✓ `test_switch_toggle` |
| 离屏截图 | ✓ `grabToImage` + `saveToFile("/tmp/p0_grab_software.png")` 成功（697 字节，非空） |
| 合计 | **5 passed / 0 failed** |

### 结论

测试链全通。`test_qml_matrix` 可用 qmltestrunner + 对象树断言实现；`qml_theme_probe` 可用 `grabToImage` 软件出图（QML 侧无 `grabWindow()`，那是 C++ `QQuickWindow` API；离屏截图走 Item.grabToImage 回调）。

---

## 4. 验证点④：SPICE 1080p 性能（定 Q4，真 QML 实证）

### 实测（真 QQuickPaintedItem + grabWindow 同步渲染）

编译：`cmake` 目标 `spice_probe`（链接 Qt6::Quick），静态合成帧喂 `QQuickPaintedItem::paint`，循环 `item.update()+window.grabWindow()` 强制同步渲染一帧，getrusage 差值测 CPU。

| 分辨率 | 帧数 | 耗时 | 渲染帧率 (fps) | CPU |
|---|---|---|---|---|
| 1920×1080 | 300 | 821 ms | **365.4** | ≈100%（单核） |
| 1280×720 | 300 | 142 ms | **2112.7** | ≈100% |
| 3840×2160 | 300 | 4224 ms | **71.0** | ≈100% |

对照：CPU-only 纯 blit 下界 1080p ≈2400–2551 fps（见初版 / `spice_cpu_probe.cpp`）。真 QML 场景帧率较低属正常（含场景图合成 + grabWindow 同步开销）。

### 结论

真 QML 渲染路径 1080p 365fps，是 60fps 目标的 6 倍余量。**Q4 定案：A 路线 QQuickPaintedItem 起步**，符合【方案】§8.3 首选。P6 真机多标签并发仍需复核（并发场景帧率可能下降），不达标再按备选转 `QQuickRhiItem`/纹理节点（【方案】§8.3）。

---

## 5. 环境记录（本轮已解除阻塞）

| 项 | 初版状态 | 本轮状态 |
|---|---|---|
| dev 包 | `sudo apt install` 被容器 `no_new_privileges` 阻止 | **用户在系统侧装好 Qt6 Declarative dev**（6.8.0 头/config/工具齐全） |
| `Dtk6Declarative` dev config | 系统缺 | 仍不在系统路径；用 `-DDtk6Declarative_DIR` 指向 linglong 层 config 补位（runtime 6.7.52 在系统，config/头在层内 6.7.44）；不影响验证，标准 dev 环境装 `libdtk6declarative-dev` 即无需补位 |
| QtTest QML 插件 | 缺 | 系统缺 `libquicktestplugin.so`；从 linglong 层补 `QML2_IMPORT_PATH`；标准 dev 环境装 `qml6-module-qttest` 即可 |

> 说明：本轮所有补位均为**进程级环境变量 / CMake 参数**，未改系统、未改产品源码。

---

## 6. 待确认问题定案（Q3/Q4/Q7/Q8）

| # | 问题 | 定案 | 依据 |
|---|---|---|---|
| **Q3** | TreeView/TableView 本机缺失 | **A：自建 ListView+TreeRow，不引依赖** | 调研实证本机 QtQuick.Controls 裁剪了 TreeView/TableView.qml；【方案】§10 自建方案成立 |
| **Q4** | SPICE 渲染路线 | **A：QQuickPaintedItem 起步** | 真 QML 1080p 365fps 余量充足；P6 真机多标签复测，不达标转 RhiItem（【方案】§8.3） |
| **Q7** | QML 资源打包 | **A：qt_add_qml_module** | 类型注册 + qmllint 友好；spike CMake 已按此写并编译通过 |
| **Q8** | qmlformat 缺失 | **A：不装，手工格式 + qmllint 门禁** | qmllint 6.8.0 可用；qmlformat 非必需 |

> Q1/Q2/Q5/Q6/Q9~Q13 维持实施计划推荐默认，P0 不涉及。

---

## 7. 复现命令汇总（本环境，含补位）

```bash
cd spike/2.0.0-p0
LL=/var/lib/linglong/layers/1e4123fe7a666118662a9af1ff40633e3c37056b8a21a817222c7e30ef3a070e/files

# 编译
cmake -S . -B build-sys -G Ninja -DDtk6Declarative_DIR="$LL/lib/x86_64-linux-gnu/cmake/Dtk6Declarative"
cmake --build build-sys -j4

# ② retranslate
./build-sys/p0_minimal --lang=zh_CN    # 另开终端 kill；观察 retranslate() done
./build-sys/p0_minimal --lang=en_US

# ③ 对象树 + 截图
env LD_LIBRARY_PATH="$LL/lib/x86_64-linux-gnu:$LL/lib" \
    QML2_IMPORT_PATH="$LL/lib/x86_64-linux-gnu/qt6/qml:/usr/lib/x86_64-linux-gnu/qt6/qml" \
    QT_QPA_PLATFORM_PLUGIN_PATH=/usr/lib/x86_64-linux-gnu/qt6/plugins/platforms \
    QT_QUICK_BACKEND=software \
    /usr/lib/qt6/bin/qmltestrunner -input tst_minimal.qml

# ④ SPICE 帧率
env QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    ./build-sys/spice_probe --frames 300 --size 1920x1080
```

标准 dev 环境（装有 `libdtk6declarative-dev` + `qml6-module-qttest`）无需 LL 补位，去掉 `-DDtk6Declarative_DIR` 与 LD/QML2 路径即可。

---

## 8. 交付物

`spike/2.0.0-p0/`：`CMakeLists.txt`、`main.cpp`、`uitokens_bridge.{h,cpp}`、`Minimal.qml`、`Tokens.qml`、`spice_probe.cpp`、`spice_cpu_probe.cpp`、`tst_minimal.qml`、`translations/p0_en.ts`、`README.md`、本报告 `report.md`，构建产物 `build-sys/`。除 `build-sys/` 外全部为新增文本文件，独立可删（P0 回退方式）。
