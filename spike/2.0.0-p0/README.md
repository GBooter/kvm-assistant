# 2.0.0 P0-S1 技术验证 spike

独立目录，不接入产品构建，不触碰 1.4.1 / 未提交 console 改动。删除即净（回退方式）。

## 目标（对应实施计划 §7 第一步四项）

1. **CMake 目标名 + DTK 类型**：`Dtk6::Declarative` 可 find_package；`D.ApplicationWindow/D.TitleBar/D.Menu/D.DialogWindow/D.Button/D.Switch` 可运行（**定 Q7**）。
2. **翻译链**：`lupdate` 抽 QML `qsTr` → `en.ts`；`lrelease` → `en.qm`；`QTranslator` 装卸 + `QQmlEngine::retranslate()` 即时切换（验【方案】§2.6）。
3. **测试链**：`QQuickWindow::grabWindow()` 软件后端出图 + `qmltestrunner` 对象树断言（验 §2.7）。
4. **SPICE 性能**：静态帧喂 `QQuickPaintedItem` 的 1080p 帧率/CPU（**定 Q4**）。

## 前置：dev 包（需单独授权安装）

```bash
sudo apt install qt6-declarative-dev libdtk6declarative-dev
```

本机实测（2026-12-17）：`qt6-declarative-dev` / `libdtk6declarative-dev` apt 有候选但未安装；
DTK QML 运行时模块 `org.deepin.dtk` 已安装，102 个类型齐全；工具链 `qmllint`/`qmltestrunner`/
`lupdate`/`lrelease`/`qmlimportscanner`/`qmake6` 均在 `/usr/bin`。

## 构建与验证命令

```bash
cd spike/2.0.0-p0
cmake -S . -B build -G Ninja && cmake --build build

# 1+2：最小 demo（默认中文源；--lang=en_US 验证英文切换 + retranslate）
QT_QUICK_BACKEND=software QT_QPA_PLATFORM=offscreen ./build/p0_minimal --lang=en_US

# 4：SPICE 渲染性能（1080p / 300 帧）
QT_QPA_PLATFORM=offscreen ./build/spice_probe --frames 300 --size 1920x1080

# 3：对象树断言 + grabWindow 出图
QT_QUICK_BACKEND=software QT_QPA_PLATFORM=offscreen qmltestrunner -input tst_minimal.qml

# 翻译抽取与编译
lupdate Minimal.qml Tokens.qml -ts translations/p0_en.ts
lrelease translations/p0_en.ts -qm build/p0_en.qm

# lint 与模块集
qmllint Minimal.qml Tokens.qml tst_minimal.qml
qmlimportscanner -root . -importPath /usr/lib/x86_64-linux-gnu/qt6/qml
```

## Q7 回退分支

若 `qt_add_qml_module`（Qt 6.4+ 宏，随 `qt6-declarative-dev` 提供）在本机 Qt 版本不可用：
改用 `qt_add_resources`，把 QML 打入 qrc，`main.cpp` 的 URL 改为 `qrc:/Minimal.qml`
（并去掉 `qt_add_qml_module` 块）。两条路径的取舍与实测结论写入 `report.md`。

## 文件清单

| 文件 | 作用 |
|---|---|
| `CMakeLists.txt` | find_package + 目标名检查 + qt_add_qml_module + 翻译 + 两个可执行 |
| `main.cpp` | DApplication + QQmlApplicationEngine + P0I18n(retranslate) + 注入 Tokens/I18n |
| `uitokens_bridge.{h,cpp}` | base/uitokens → QML 的 Q_PROPERTY/Q_INVOKABLE 桥（验 Tokens 通路） |
| `Minimal.qml` | 六类 DTK 控件 + 亮暗切换 + 语言切换 |
| `Tokens.qml` | 令牌色板展示（随主题重绑） |
| `spice_probe.cpp` | 静态帧喂 QQuickPaintedItem，测帧率/CPU（需 dev 包） |
| `spice_cpu_probe.cpp` | CPU-only 降级基准：QImage blit 吞吐（无需 dev 包，定 Q4 下界） |
| `tst_minimal.qml` | 对象树断言 + grabWindow 软件出图 |

## CPU-only 探针（无 dev 包时可用，已在 P0 实测）

```bash
g++ -O2 -fPIC spice_cpu_probe.cpp -o /tmp/spice_cpu_probe \
    -I/usr/include/x86_64-linux-gnu/qt6 \
    -I/usr/include/x86_64-linux-gnu/qt6/QtCore \
    -I/usr/include/x86_64-linux-gnu/qt6/QtGui \
    -lQt6Core -lQt6Gui
QT_QPA_PLATFORM=offscreen /tmp/spice_cpu_probe --frames 500 --size 1920x1080
```

只依赖已安装的 QtCore/QtGui 头，测 QQuickPaintedItem::paint 核心成本（1080p QImage blit）。
| `translations/p0_en.ts` | QML qsTr 英文译文（lupdate/lrelease 验证用） |
| `report.md` | 三项结论 + 四项实测 + Q3/Q4/Q7/Q8 定案（验证完成后产出） |
