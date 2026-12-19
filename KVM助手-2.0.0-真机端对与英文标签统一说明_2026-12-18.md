# KVM 助手 2.0.0 · 真机端对与英文标签统一说明（补记）

日期：2026-12-18　基线：**2.0.0**（不 bump 版本号，仅补测与缺陷修复；未提交 git）

对应请求：「真机端对，把 SPICE 和 polkit 授权端对一遍，然后把 qsTr 重求值的问题修掉，英文截图标签统一」

---

## 0. 结论

| 项 | 结论 | 证据强度 |
|---|---|---|
| SPICE 控制台端对 | **通过**：真实 QEMU `-spice` 服务（禁用票据 5941 / 密码 secret 5942）跑通帧缓冲、输入、截图、认证失败/成功、不可达错误 | 本机真进程 + 5/5 自动测试 + `build-spice --smoke` exit 0 |
| polkit 授权端对 | **部分通过（容器受限）**：策略 XML、安装布局、`exec.path` 匹配、helper 拒绝码、`HelperClient` 退出码映射全部核对一致；真实 `pkexec` 提示框/取消/授权因容器内 `pkexec` 非 setuid、`polkitd` 未运行而**未端到端执行** | 静态/布局/helper 直跑；真机交互需目标机复验 |
| `qsTr` 重求值 | **修复**：`D.DialogWindow` 托管对话框内 JS 数组字面量不随 `retranslate()` 重求值 → 全部改为显式读 `I18n.languageMode` 的绑定块 | `qml-theme-probe` 新增切语言断言 3/3 Passed |
| 英文截图标签统一 | **修复**：C++ 动态中文文案在 QML 视图映射为 `qsTr`/`qsTranslate`；`D.SearchEdit` 内部硬编码「搜索」替换为 `D.LineEdit` + `placeholderText`；按钮/标签截断与 `FieldRow` 重叠逐项修正；36 张矩阵重出并逐张目检 | 36 张 PNG + 字体/截断目检 |
| 翻译文件 | `translations/kvm-assistant_en.ts` **636 条 / 0 unfinished / 0 中文残留**，`lrelease` 重新生成（原 619 条） | 脚本统计 |
| 回归 | `ctest` 55/56（唯一失败为既有基线 `libvirtwrite`）；`qml-matrix` Passed；`qml-theme-probe` Passed；`qmllint` rc 0；禁硬编码色门禁 OK | 本轮复跑 |

---

## 1. SPICE 控制台真机端对

环境事实：容器内原先没有 `libspice-client-glib-2.0` 开发包与运行库，从 deb 解包到
`/tmp/spice-probe/root` 并在 `/tmp/spice-probe/pc` 生成 pkg-config；构建目录 `build-spice`
（`CMAKE_PREFIX_PATH` 指向上面的 pkg-config，链接 `SPICE` 完整路径 + `glibeventbridge.cpp`）。
宿主 `libspice-client-glib-2.0-8` 未安装、系统包未安装（仅本地解包验证）。

| 对项 | 结果 |
|---|---|
| QEMU 启动参数 | QEMU 8.2 的 `-spice` **没有 `password=` 参数**（报 `Invalid parameter 'password'`）；改用 `-object secret,id=sec0,data=secret -spice port=5942,addr=127.0.0.1,password-secret=sec0` |
| 服务端 5941（disable-ticketing） | 连接成功，真实帧缓冲非黑帧（未加 `-S` 才会画出 BIOS，`-S` 下全黑） |
| 服务端 5942（密码 secret） | 正确密码认证成功并出帧；错误密码触发认证失败提示 |
| 测试可执行 | `kvm-assistant-test-spice-real` **5/5 Passed**：真实帧非黑、指针/键盘输入（含 Ctrl+Alt+Del）、PNG 截图、错误密码认证失败、正确密码成功、端口不可达错误 |
| 应用级 | `build-spice/src/kvm-assistant --smoke` → `[QML] AppShell loaded, backend=qml`，exit 0（`LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:/tmp/spice-probe/root/usr/lib/x86_64-linux-gnu`） |
| 运行时库坑 | 必须带 `LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu`：否则 RUNPATH 取到 linglong 层 Qt6Gui 而 `libQt6WaylandClient` 为系统版，报 `undefined symbol: _ZN22QWindowSystemInterface22handleExtendedKeyEvent...` 直接 rc 127（与本项目代码无关） |
| 构建门控 | `tests/CMakeLists.txt` 中 `kvm-assistant-test-spice-real` 仅在 `SPICE_FOUND` 时构建；普通离线构建不含该目标，无 SPICE 环境的机器不会失败 |
| 降级文案 | `SpiceDisplayItem.qml` 增加 `errorTextFor()`：`SPICE 认证失败`、`SPICE 连接错误`、`SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示` 均走 `qsTr`（中文串已补进 `en.ts`） |

---

## 2. polkit 授权端对

| 对项 | 结果 |
|---|---|
| 策略文件 | 仓库内 `data/org.kvmassistant.setup-helper.policy`（安装到 `/usr/share/polkit-1/actions/`）与本机已安装副本逐字节一致 |
| 安装布局 | `DESTDIR=/tmp/kvm-stage cmake --install build-rel --prefix /usr` 产出 `/usr/lib/kvm-assistant/setup-helper` + 上述 action；策略中 `org.freedesktop.policykit.exec.path=/usr/lib/kvm-assistant/setup-helper` 与 `HelperClient::defaultHelperPath()` 完全一致 |
| 策略语义 | `allow_gui=true`；默认值 `auth_admin/auth_admin/auth_admin_keep`；与 `pkexec <helper> <op> <args>` 调用形态匹配 `pkexec` 的路径匹配规则 |
| helper 直跑 | 无参数 → stdout `denied: missing operation`、rc 2；未知操作 → `denied: unknown operation`、rc 2（拒绝路径符合契约，不产生系统写入） |
| 退出码映射 | 读 `src/base/helperclient.cpp`：`resultFromExitCode` 0→Success，126/127→Cancelled，其余→Failed；`FailedToStart` 文案「无法启动 pkexec：请确认 policykit-1 与 helper 已安装」 |
| **未验证** | 本容器 `pkexec` 非 setuid（报 `pkexec must be setuid root`，rc 127）且 `polkitd` 未运行、无 `dde-polkit-agent`，**无法真实弹出授权框、取消或授权**；该路径须在真机桌面会话复验（不改变 2.0.0 交付口径） |

---

## 3. `qsTr` 重求值修复

根因：`D.DialogWindow` 托管页由 `QQmlEngine::retranslate()` 通知语言变化，属性绑定会重算，
但写在 JS 数组字面量里的 `qsTr()` 只在组件创建时求值一次，之后不再翻译。修复方式统一为
「绑定块首行显式读取语言状态作为依赖」：

```qml
readonly property var navItems: {
    var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : ""
    return [qsTr("常规"), qsTr("语言"), ...]
}
```

| 文件 | 修复对象 |
|---|---|
| `src/qml/components/FieldRow.qml` | 重写为 `ColumnLayout`：首行 `RowLayout`（`label` 固定宽 `labelWidth` + 控件槽），次行 `CollapsibleHelp` 左缩进对齐控件起始——修复说明文字与控件重叠 |
| `src/qml/components/SearchBox.qml` | `D.SearchEdit` 更换为 `D.LineEdit` + `D.DciIcon name:"action_search"` + 原生 `placeholderText: qsTr("搜索虚拟机…")`；根因是 DTK 内部 `qsTr("Search")` 会按宿主 locale（zh）取到「搜索」，与应用内英文模式冲突并撑爆窄侧栏的 `centerIndicator` |
| `src/qml/dialogs/PreferencesDialog.qml` | `navItems`、`languageItems` 绑定化；补 `function open() { visible = true }`（修 `AppShell.qml:83` 的 `TypeError: Property 'open' ... is not a function`） |
| `src/qml/dialogs/ConfigDialog.qml` | `hardwareNav`、`optionsNav` 绑定化 |
| `src/qml/dialogs/CreateWizard.qml` | `steps` 绑定化；步骤按钮字号 12、左右 padding 6；英文第 3 步 `Guest OS` / 中文「客户机系统」 |
| `src/qml/pages/VmTabView.qml` | `summaryItems` 绑定化 |
| `src/qml/pages/StorageView.qml` | 新增 `poolSortModel` 绑定 + `statusTextFor()` 映射「正在读取存储池…」 |
| `src/qml/pages/IsoLibraryView.qml` | 新增 `isoSortModel` 绑定（最近使用/按名称/按大小） |
| `src/qml/wizard/steps/LocationStep.qml` | `folderChoices()` 首行读 `I18n.languageMode` |
| `src/qml/MenuBar.qml` | `menus` 绑定化 |

---

## 4. 英文标签统一（含运行态动态文案）

| 文件 | 变更 |
|---|---|
| `src/qml/components/PowerMenu.qml`、`src/qml/LibraryPanel.qml` | 电源项文案改 `qsTranslate("PowerMenu", model.label \|\| "")`（C++ `PowerModel` 输出的原始中文需走 `PowerMenu` 上下文）；库面板宽 280、footer 按钮字号 11，工具按钮宽度 98/70/104 → 英文「Env (6/9)」「ISO Library」「Storage Pools (1)」不再省略 |
| `src/qml/AppShell.qml` | 库面板 `Layout.preferredWidth` 显隐联动 280/0 |
| `src/qml/console/ConsoleToolbar.qml` | 新增 `powerDefaultLabel`/`powerLabelFor()`：shutdown→关机 / resume→继续 / forceoff→强制关机 / forcereboot→强制重启 / 默认→启动；`PowerButton` `preferredWidth: 160`；各按钮改为自适应宽 + padding（ISO… 56/CAD 56/适应 56/全屏 96/截图 98/外部显示 124/断开 92），中英均完整显示 |
| `src/qml/pages/EnvManagerView.qml` | 新增 `cardDetailFor()`、`badgeText()`、`summaryText()`、`hostText()`：英文「6 / 9 ready」「Checks: 6 OK · 0 attention · 3 need action」「Host resources unknown」「libvirt is not connected yet」；`envSummaryBadge`/`envSummaryText`/`envHostText`/`CheckCard.detail` 接上 |
| `src/view/envcontroller.h/.cpp` | 新增 `Q_PROPERTY(int hostThreads)`、`Q_PROPERTY(double hostMemoryGiB)`，卡片映射补 `detailKey`（`libvirtDisconnected`/`waitingSnapshot`）；**未改 `src/base`** |
| `src/qml/pages/HomeView.qml` | `missingTitleText(title)` 走 `qsTranslate("EnvManagerView", title)`；环境条缺失标题本地化并以 `qsTr("、")` 连接；文本 `WordWrap`/`maximumLineCount: 2` 左对齐垂直居中 |
| `src/qml/console/SpiceDisplayItem.qml` | `errorTextFor(msg)` 映射三种 SPICE 错误/降级文案到 `qsTr` |
| `src/qml/components/FieldRow.qml` + 各页 | 100px 标签列英文不再溢出/重叠（`elide: ElideRight`，帮助行另起一行） |
| `tests/fill_p1_en.py` | 追加 P8 映射：九项检测全部正常、九项检测：正常 %1 · 注意 %2 · 需处理 %3、%1 / %2 项就绪、CPU %1 线程、内存 %1 GiB、宿主资源未知、libvirt 尚未连接、等待 libvirt 快照、SPICE 认证失败/连接错误/模块未编译、向导/库/存储/环境管家/新建虚拟机/强制关机/强制重启/客户机系统等 |
| `translations/kvm-assistant_en.ts`、`build-rel/src/translations/kvm-assistant_en.qm` | `lupdate -no-obsolete src/qml` → `fill_p1_en.py` → `lrelease`：**636 条 / 0 unfinished / 0 中文残留** |

---

## 5. 截图矩阵与探针

| 项 | 结果 |
|---|---|
| 输出 | `evidence/2.0.0/theme/` 36 张（9 场景 × 亮/暗 × 中/英）：01–05 为 1180×760；06 配置 900×700；07 快照 880×600；08 向导 900×680；09 首选项 860×480 |
| 探针 | `tests/qml_theme_probe.cpp`：`show()` 后按声明尺寸 resize（规避离屏 800×800 平台钳制）；新增 `findByObjectName`（递归 QObject 子对象 + `QQuickItem::childItems()` + `QQuickWindow::contentItem()`，覆盖 Repeater 生成项）；新增切语言断言 `prefCat_general`、`lang_system`、`configNav_memory`、`wizardStep_2`、`envSummaryText`、`envHostText` 中英双向校验，3/3 Passed |
| 目检 | 9 张 `*_en` 全检 + 关键 `*_zh` 复核：无中文残留、无截断省略、无重叠；`dark`/`light` 与 `zh`/`en` 成对一致 |

---

## 6. 验证结果（本轮复跑）

| 项 | 命令/范围 | 结果 |
|---|---|---|
| 回归子集 | `ctest --test-dir build-rel -R 'qml-theme-probe\|qml-matrix'` | 2/2 Passed |
| 全量 | `ctest --test-dir build-rel` | 55/56 Passed（唯一失败 `libvirtwrite`，既有基线：qemu 属主断言需 qemu 用户权限） |
| SPICE | `kvm-assistant-test-spice-real`（QEMU 5941/5942 真进程） | 5/5 Passed |
| 应用冒烟 | `build-spice/src/kvm-assistant --smoke` | exit 0 |
| 翻译 | `grep` 统计 | 636 条 / 0 unfinished / 0 中文 |
| 静态 | `qmllint`；`python3 tests/check_no_hardcoded_colors.py` | rc 0；OK |
| 禁止项 | 未改 `src/base` 业务逻辑；未执行任何真实安装/修复/卸载/提权；未提交 git | — |

---

## 7. 已知限制与遗留

1. **真实 polkit 交互未端到端验证**：容器 `pkexec` 非 setuid、`polkitd` 未运行、无 `dde-polkit-agent`；须真机桌面复验授权提示/取消/记住授权。
2. **SPICE 依赖为本地解包验证**：`libspice-client-glib-2.0-dev`/运行时未装进系统，仅在 `/tmp/spice-probe` 解包 + `LD_LIBRARY_PATH` 下构建/运行；目标机需安装 `libspice-client-glib-2.0-8` 或构建依赖后复验。
3. `libvirtwrite` 测试为环境基线失败，与本次改动无关。
4. 2.0.0-1 安装包（`evidence/2.0.0/deb/kvm-assistant_2.0.0-1_amd64.deb`）为本轮修改**之前**构建，未重新打包；如需含本轮 QML/翻译修复的包须重新构建（`dh`/`lintian` 本机仍缺失）。
5. 版本号仍为 2.0.0，`debian/changelog` 未追加新条目（仅缺陷修复与验证，不 bump）。
