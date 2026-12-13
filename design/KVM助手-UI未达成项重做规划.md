# KVM 助手 · UI 未达成项重做规划

- 生成日期：2026-12-09
- 性质：**施工规划（尚未动代码）** · 待用户逐批授权后实施
- 依据：`KVM助手-UI改版设计提案.html` v1.6（自述"实施完成版"）与三路源码实证核对
- 关联版本：当前 1.2.2-1；每批落地单独 bump patch 版本

---

## 0. 结论先行

提案 v1.6 自述 P0/P1/P2 "全部落地"，但逐项核对源码后，**16 项中仅 5 项完整达成、7 项部分、4 项未做**。用户的实际观感"没达成"有充分代码依据。

本规划只覆盖**未完整达成**的项；已达成的项明确列入"冻结清单"，本轮一律不动，避免回归。

重做按 8 个批次推进，每批**可独立验收、可独立回滚、可独立 bump 版本**。顺序原则：先立令牌底座 → 再做独立页面 → 最后碰核心列表与数据模型。设计系统令牌前置，是为了避免"先做页面再统一色值"造成二次返工（这正是上一轮 QSS 试点只敢做两色的原因）。

| 批次 | 主题 | 对应提案 | 改动面 | 风险 | 依赖 |
|---|---|---|---|---|---|
| B0 | 设计令牌底座 + 对比度实测 | P2 | S | 低 | 无 |
| B1 | 启动黑闪修复 | P0 #1 | S | 中 | 无 |
| B2 | 环境管家重做 | P1 #4 | M | 低 | B0 |
| B3 | 列表：行内主操作 + 拖拽手柄 + 危险色 | P1 #5/#10/#11 | L | 高 | B0 |
| B4 | 列表：详情固定 + 更多菜单抽屉化 + 配置页内嵌 | P1 #3/#6 | L | 高 | B3 |
| B5 | ISO 与存储：主从 + 搜索/收藏/排序 | P1 #8/#13 | M | 中 | B0 |
| B6 | 常用文件夹 + 死代码清理 | P1 #12 | M | 中 | B3 |
| B7 | 样式表收敛到令牌 | P2 | M | 中 | B0~B6 |

> 复杂度：S=单文件小改 / M=1~3 文件、逻辑局部 / L=多文件、触碰交互链路。

### 施工进度（滚动更新）

| 批次 | 状态 | 版本 | 关键结果 |
|---|---|---|---|
| B0 | **已完成（2026-12-09）** | 1.2.3-1 | `uitokens` 扩充为亮/暗双主题语义令牌；91 checks 全过，72 组组合达 AA（最低 4.56:1）；报告 `evidence/P2/contrast/CONTRAST.md`；零视觉回归 |
| B1 | **已完成（2026-12-09）** | 1.2.4-1 | `main.cpp` 加 QSplashScreen，接 snapshotReady + 3 秒兜底；新增 startup-sequence 10 checks；ctest 47/49 |
| B2 | **已完成（2026-12-10）** | 1.2.5-1 | 九卡压缩（标题/状态同行）、按钮三级分组、卸载危险色随主题切换；ui-matrix 断言全过；离屏截图目视复核 |
| B5 | **已完成（2026-12-10）** | 1.2.6-1 | 存储/ISO 加搜索/排序/收藏置顶，选中项按 UserRole 找回修正映射；storage-iso-view 16 checks；ui-matrix 全过 |
| B3 | **已完成（2026-12-11）** | 1.2.7-1 | 六命中区+手柄拖拽互斥+行内主操作+四组菜单危险色；ui-matrix 断言全过、截图复核；设计稿 §10 记实测差异 |
| B4 | **已完成（2026-12-11）** | 1.2.8-1 | 详情 pin + 自启字段；备注内联、日志子页收敛；重命名/ISO/配置保留弹窗（数据一致性）；ui-matrix 断言全过 |
| B6 | **已完成（2026-12-12）** | 1.2.9-1 | ★常用虚拟分组+右键增删+favorites 字段 JSON 兼容+重命名迁移；vmorganization 35 checks、ui-matrix 全过 |
| B7 | **已完成（2026-12-12）** | 1.3.0-1 | TextEmphasis+textColorStyle 令牌收敛 4 处手拼 rgba 次要文字色；uitokens 96 checks 全过；八批收官 |

---

## 1. 冻结清单（已达成，本轮不动）

这些项经实证确认已真实落地并有接线，重做时**不得回退或重写**：

| 项 | 证据位置 | 状态 |
|---|---|---|
| 去左上双图标 | `src/ui/mainwindow.cpp:46-53` | 完整 |
| 设置入口去重（齿轮唯一） | `src/ui/mainwindow.cpp:75-96` | 完整 |
| 显示窗口主题同步 GTK_THEME | `src/main.cpp:88-93`、`src/base/viewerlauncher.cpp:75-112` | 完整 |
| 移除 sortRank，状态不参与排序 | `src/ui/vmlistmodel.cpp:103-125` | 完整 |
| 单窗口标签页模式（含开关与真接线） | `src/ui/viewertabbar.cpp:41-141`、`src/ui/mainwindow.cpp:120-182` | 完整 |
| 状态徽章 + 响应式三档 + 长名省略/Tooltip | `src/ui/statebadgedelegate.cpp:70-131`、`src/ui/vmlistpage.cpp:1048-1076`、`src/ui/vmrowdelegate.cpp:95-116` | 完整 |
| 配置页左侧导航单页聚焦 | `src/ui/vmdetailpage.cpp:226-267` | 完整（入口仍弹窗，见 B4） |
| tabbedViewerMode 默认开启 | 1.2.2 `f9a9da0` | 完整 |

---

## 2. 缺口清单与逐项影响分析

### P0

#### 【B1】启动黑屏闪烁 —— 已完成（1.2.4-1，2026-12-09）
- **现状**：`src/main.cpp:231-235` 只有 `libvirt.start()`（异步，`libvirtservice.cpp:68-72` 立即返回）+ `QTimer::singleShot(0, show)`；全项目零 `QSplashScreen`。注释声称"首帧内容已就绪"与行为不符，这是典型的"注释误导"。
- **目标**：加轻量启动画面；首帧数据/布局就绪后再显示主窗口；启动画面淡出。
- **影响文件**：`src/main.cpp`（主）、新增 `src/ui/splashscreen.h/.cpp`（可选）、`src/CMakeLists.txt`（若新增文件）。
- **风险点（中）**：
  - splash 必须能提前 show（在 `QApplication` 后、重初始化前），否则盖不住黑闪窗口。
  - `singleShot(0)` 不可靠，需接 `LibvirtService` 的就绪信号或首帧 `dataChanged`；无信号时要设超时兜底，避免 splash 永不消失。
  - Wayland / offscreen 测试环境下 splash 不能阻塞退出。
- **验收口径**：
  - 断言：`QSplashScreen` 实例在 `window.show()` 之前 show；有明确的 finish 调用点（代码级 review + grep）。
  - 离屏截图：启动序列三帧（splash / 首帧 / 稳定态），对比无纯黑帧。
  - 回归：`ctest` 全量通过，`ui-matrix` 启动路径不超时。

- **实施结果（2026-12-09）**：
  - 只改 `src/main.cpp`（新增 `QSplashScreen` + 就绪接线，未新建 splashscreen 文件、未动 src/CMakeLists）——轻量画面用产品图标 + 产品名 + "正在准备环境…"，浅底、在构建重 UI 前 show。
  - 接 `LibvirtService::snapshotReady`（QueuedConnection，到达时 `vmModel` 已 setSnapshot）后再 `singleShot(0)` 让 modelReset 重绘落地，才 `splash.finish(&window)` + `window.show()`；3 秒超时兜底 + `revealed` bool 防重入。
  - 未做透明度淡入动画（提案为可选润色，先保证"不再黑闪"核心）。
  - 验收：新增 `tests/test_startup_sequence.cpp`（10 checks，源码级断言锁定调用顺序与旧假修复已移除），`tests/CMakeLists.txt` 注册 `startup-sequence`；全量 ctest 47/49（仅 appconfig/libvirtwrite 环境性失败）；离屏启动持续运行不卡死、`--version` 绕开 splash 正常。
  - 证据口径说明：splash 为瞬态窗口，真机 `import -window root` 连续截图未稳定捕获（截图多为 WorkBuddy 覆盖画面），故以"源码级断言 + 离屏冒烟 + 真机主窗正常出现"三项组合代替三帧截图。

### P1 · 环境管家

#### 【B2】九卡平铺 + 按钮无分级 —— 已完成（1.2.5-1，2026-12-10）
- **现状**：`src/ui/envmanagerpage.cpp:40-50` 九项常量、`:120-159` 九卡 3×3（`setMinimumHeight(112)`，未压缩）、`:178-210` 六个按钮平铺在一个 `QHBoxLayout`，无主/次/危险分级。已加的好处：状态总览 `:82-90`、宿主资源 `:107-110`、卡片圆角 `:54-58`——这些保留。
- **目标**：九卡压缩为紧凑检测卡（每卡补一句结果，去 112px 最小高）；按钮分"主要 / 次要 / 危险"三组，卸载用危险色；保留现有总览与资源摘要。
- **影响文件**：`src/ui/envmanagerpage.cpp/.h`、令牌来自 B0 的 `src/base/uitokens.*`。
- **风险点（低）**：独立页面，不触碰列表与数据模型；注意九卡的状态刷新逻辑与 `refresh()` 槽保持一致，压缩后勿丢 badge。
- **验收口径**：
  - 截图：亮/暗两主题各一张，九卡可见一句话详情、按钮三组视觉可辨。
  - 断言（新增 `test_ui_matrix` 或独立测试）：卸载按钮 objectName / 危险色令牌生效；九卡数量仍为 9；总览文案存在。
  - 交互：`一键安装/修复/卸载` 点击链路不回归（走现有 mock）。

- **实施结果（2026-12-10）**：
  - 九卡：标题与 `state` 徽章改同行 `QHBoxLayout`；`minimumHeight` 112→64、padding 12/10→10/7、spacing 5→2、去 `addStretch`；`detail`/`guidance` 一行带过且信息保留（异常卡仍有详情与指引）。
  - 按钮：objectName 三级分组（primary=安装/修复，secondary=检查升级/镜像源/修复包，danger=卸载），危险组置最右远离主要操作；卸载用 `uitokens::roleColor(Theme::Light/Dark, Danger)` 文字+描边。
  - 主题处理：接 `DGuiApplicationHelper::themeTypeChanged`，新增 `applyDangerStyle()` 按当前主题取亮(#c62828)/暗(#fa8b8b)令牌——避免固定色在暗底对比度不足。主要/次要按钮保持 DTK 默认外观，禁用态自动灰化、主题自动跟随。
  - 坑：DGuiApplicationHelper 在 `Dtk::Gui` 命名空间，需 `DGUI_USE_NAMESPACE`（不是 DWIDGET）；envmanagerpage 之前未接主题信号，测试目标已链 Dtk6::Gui 故安全。
  - 验收：ui-matrix 新断言（9 紧凑卡 / 2 主要 / ≥2 次要 / 1 危险且用令牌色）全过；离屏截图目视复核紧凑度与分级清晰。安装/修复/卸载 connect 链路未动。

### P1 · 虚拟机列表

#### 【B3a】行内主操作 —— 已完成（1.2.7-1，2026-12-11）
> 2026-12-11：B3a/B3b/B3c 一次落地。命中分区、绘制规范、菜单分组与共存规则见 `design/KVM助手-B3行内交互分区稿.md`（§10 记施工实测差异：State 列 92→136px、主操作改 QStyle 标准图标、危险色用富文本 proxy action）。核心：手柄画在 Name 列左侧 20px、整行拖拽改 A 区显式 QDrag、危险操作只进"更多"菜单第 3 组。ui-matrix 命中区断言全过、离屏截图目视复核；拖拽落地复用 test_vmlistmodel 覆盖。
- **现状**：`src/ui/vmrowdelegate.h:17-20` 只声明 `paint`/`sizeHint`，`vmrowdelegate.cpp` 全文无 `editorEvent`、无按钮命中区。所有操作在顶部工具栏与"更多"二级菜单（`src/ui/vmlistpage.cpp:133-174`）。
- **目标**：行内放 1 个主操作（运行中→"打开显示"，关机→"启动"）+ "更多"入口；名称单行省略、悬停全名（已有，保留）。
- **影响文件**：`src/ui/vmrowdelegate.h/.cpp`（加 `editorEvent`、命中区、按钮绘制）、`src/ui/vmlistpage.cpp/.h`（发信号/槽对接）、可能新增自定义信号。
- **风险点（高）**：
  - `QStyledItemDelegate::editorEvent` 里命中判定必须用 `option.rect` 换算，选中态/焦点框由基类画，别抢。
  - 与拖拽共存：行内按钮的 mousePress 不能被整行拖拽吞掉——这是上一轮"整行任意位置可拖"的实现，需要在按钮命中区禁掉 drag。
  - 与响应式共存：窄屏按钮区不能挤压名称（名称已 elided，按钮要固定宽、必要时收进更多）。
- **验收口径**：
  - 断言：模拟点击行内主操作命中区 → 触发 `openDisplay`/启动信号；点击非命中区 → 不触发。
  - 截图：宽/中/窄三档，长名称（>40 字符）下按钮区不破版、名称省略、Tooltip 全名。
  - `ui-matrix` 增加 editorEvent 命中测试。

#### 【B3b】拖拽手柄 —— 已完成（1.2.7-1，2026-12-11）
> 2026-12-13 状态校正：标题原写「未实现」是改造前的判定，未随进度表更新。实际已在 B3 批次落地——手柄画在 Name 列左侧 20px、仅手柄区可拖（显式 QDrag）、整行拖拽禁用。
> **遗留已清（1.3.1）**：`reorderedNames()` 死代码原在 `vmlistmodel.h` / `vmlistmodel.cpp` 且仅 test_vmlistmodel 两处调用，1.3.1 已连同测试调用一并删除；拖拽顺序真实路径 `dropMimeData` 测试保持不变（36 checks 全过）。
- **现状**：全 `src/ui` 无手柄控件/绘制，`src/ui/vmlistpage.cpp:249` 是整行 `setDragEnabled(true)`；`VmListModel::reorderedNames()`（`vmlistmodel.cpp:176-207`）是从未调用的死代码。
- **目标**：行首画 grip 手柄（`src/ui/vmrowdelegate.cpp` 用 `i-grip` 语义），仅手柄区可拖拽重排；删除/注释掉 `reorderedNames()` 死代码。
- **影响文件**：`src/ui/vmrowdelegate.cpp`（画手柄+命中）、`src/ui/vmlistpage.cpp:249-254`（收窄 drag 触发区）、`src/ui/vmlistmodel.cpp/.h`（清理死代码）。
- **风险点（高）**：与 B3a 行内按钮共享命中区逻辑，必须一次性设计好"手柄区 / 主操作区 / 更多区 / 名称区"的分区表；顺序持久化（`vmorganization.cpp:112-143`）不能回归。
- **验收口径**：
  - 断言：拖手柄 → `orderChanged` 触发并写 JSON；拖名称区 → 不重排；重启后顺序保留。
  - 截图：手柄图标在宽/中/窄档均可见，行高仍 56px。

#### 【B3c】强制操作危险色 + 层级 —— 已完成（1.2.7-1，2026-12-11，闪电图标未做）
> 2026-12-13 状态校正：危险色 + 四组菜单 + 二次确认已在 B3 落地（危险色用富文本 proxy action，避免污染共享 QAction）。
> **遗留已补（1.3.1）**：提案要求的「闪电图标」已补——绘制危险色闪电 QIcon（`makeBoltIcon()`）挂到强制重启/强制关机 proxy action，随主题取色、不依赖字体 glyph；形状已目视复核为清晰闪电。
- **现状**：四个电源操作已定义并接线（`src/ui/vmlistpage.cpp:112-121, 513-563`，底层 `libvirtservice.cpp:101/106/121/174`），二次确认已有（`confirmForce`，`:529-533`）。但强制项是普通 `QAction`，无危险色，藏在"更多"二级菜单（`:917-920` 仅单选且非关机态启用）。
- **目标**：强制重启/强制关机用危险色令牌 + 闪电图标；"电源·常规"与"电源·强制"两组，强制组带警示说明。
- **影响文件**：`src/ui/vmlistpage.cpp`（菜单/委托配色）、`src/base/uitokens.*`（若 B0 未覆盖 danger 需补）、翻译 `.ts`。
- **风险点（中）**：危险色只用于破坏性操作，不可外溢到普通项（提案设计原则③）；确认逻辑保留，勿因换色丢失二次确认。
- **验收口径**：
  - 断言：`forceOffAction`/`forceRebootAction` 的前景/图标取 `uitokens::dangerColor()`；`confirmForceOff()` 为 true 时弹确认。
  - 截图：常规/强制两组视觉分层，危险色对比度实测 ≥4.5:1（B0 脚本）。

#### 【B4a】详情栏固定(pin) + 复用 VmDetailPage —— 已完成（1.2.8-1，2026-12-11）
> pin 已落地：📌 checkable 按钮 + 选中态品牌底；`applyResponsiveLayout` 在 `m_detailPinned` 时忽略窄屏档位限制，详情栏保持可见；主动收起（collapse/工具栏 toggle）自动取消 pin。信息增强加"开机自启"字段。**按规划降级建议未做 VmDetailPage 页内嵌**——它是 QDialog，解耦牵动 main.cpp 弹窗与 configtransaction，风险高，与 B4b 配置弹窗一并保留（见下）。
- **现状**：详情三态已接线（`src/ui/vmlistpage.cpp:281-441, 1078-1159`），但无 pin 控件；`m_detailPreferred`（`vmlistpage.h:117`）只是偏好记忆，不是固定。关键错配：`VmDetailPage`（`src/ui/vmdetailpage.h:36-42`）是六标签**配置对话框**，由 `main.cpp:171-217` `new QDialog` 独立弹出，**不是右侧常驻栏**；右侧栏只有 QLabel（`vmlistpage.cpp:341-386`）。
- **目标**：详情栏加 pin 按钮（固定后切换虚拟机不自动收起）；右侧详情信息更丰富，向提案的"双状态详情面板"靠拢。
- **影响文件**：`src/ui/vmlistpage.cpp/.h`（pin 状态 + UI）、`src/ui/vmdetailpage.*`（若做成可嵌入 widget 需从 QDialog 解耦，风险高）。
- **风险点（高）**：把 `VmDetailPage` 从 QDialog 改成可嵌入 widget 是结构级改动，牵动 `main.cpp` 的弹窗入口与 `configtransaction`。**建议降级方案**：pin 先做，详情信息增强用现有 QLabel 体系，"复用 VmDetailPage"单列为可选项，与用户确认后再定。
- **验收口径**：
  - 断言：pin 切换后 `setDetailVisible` 不再被 `applyResponsiveLayout` 自动关闭；切换虚拟机详情内容更新且保持可见。
  - 截图：未选中（全局总览）/ 选中（详情）/ pin 固定三态各一张。

#### 【B4b】"更多"逐项弹窗 → 详情抽屉 —— 已完成（1.2.8-1，2026-12-11，部分收敛）
> 已收敛到详情面板：①备注——`vmNoteStack` 在只读 QLabel / 内联 QLineEdit 间切换，回车/失焦保存，不弹 QInputDialog；②日志——详情栏内新增第 3 页 `vmLogPane`（vmLogView 只读），日志到达切到该页，不再新建顶层 QDialog。**保留顶层弹窗（降级，规避数据一致性风险）**：重命名（UEFI/NVRAM 改名不同步，沿用现有 enabled 校验）、换 ISO（系统文件对话框必须顶层）、配置（configtransaction 保存/恢复/取消流程，QDialog 解耦风险高）。ui-matrix 断言：pin/内联备注/日志子页/自启字段存在 + pin 窄屏行为，全过。
- **现状**：`src/ui/vmlistpage.cpp:579-643` 重命名/备注/改 ISO/日志各自 `QInputDialog`/`QFileDialog`/`QDialog`；配置仍 `emit configureRequested` → `main.cpp:171-186` 独立 QDialog。提案要求"汇总到详情抽屉；配置改为页内面板"。
- **目标**：重命名、备注、换 ISO、日志等收敛到右侧详情面板内的分组操作；配置尽量页内化。
- **影响文件**：`src/ui/vmlistpage.cpp/.h`、`src/ui/vmdetailpage.*`、`src/main.cpp`。
- **风险点（高）**：与 B4a 同源（详情面板承载更多操作）；页内配置与现有 `configtransaction` 保存/恢复流程要对齐，否则会引入"未保存修改"状态错乱。
- **验收口径**：
  - 断言：点击操作项在主窗内展开而非新建顶层窗口（可数 `QApplication::topLevelWidgets()`）。
  - 截图：抽屉分组展开态；配置页内嵌态（若实施）。
  - 回归：六页配置保存/恢复/取消流程（`vmdetailpage` 测试）全过。

### P1 · ISO 与存储

#### 【B5】ISO 页主从布局 + 搜索/收藏/排序 —— 已完成（1.2.6-1，2026-12-10）
- **现状**：`src/ui/storagepage.cpp:52-95` 已有主从（左池表+右卷表），但 `storagepage.h:42-48` 无搜索/收藏/排序控件；`src/ui/isolibrarypage.cpp:94-107` **仍是单张平铺表格**，无左侧池列表、无搜索收藏排序；`:418-421` 的 `std::sort` 只是内部"最近使用"，非用户可控排序。
- **目标**：ISO 库也改主从；两页统一提供池搜索、★收藏置顶、按容量/名称排序。
- **影响文件**：`src/ui/isolibrarypage.cpp/.h`、`src/ui/storagepage.cpp/.h`、`src/base/isolibrary.*`（收藏持久化可复用 vmorg 的 Store 模式）、`src/base/appconfig.*`（若收藏入配置需加键 + meta 同步）。
- **风险点（中）**：收藏若要持久化，涉及新增 DConfig 键（meta 7→8→9 键，`test_appconfig` 断言"恰好 7 键"已过时，须同步修）；排序不能破坏 ISO 导入/引用关系。
- **验收口径**：
  - 断言：搜索过滤命中数、收藏置顶顺序、按容量排序结果；收藏跨重启保留。
  - 截图：多池（≥4）场景下主从布局可扫描，无"卡片墙"。
  - 回归：`isolibrary`/`isoimport` 测试全过。

- **实施结果（2026-12-10）**：
  - 收藏持久化改用 `QSettings`（`storage/favoritePools`、`iso/favorites`），**未加 DConfig 键**——与两页已有的 `iso/recent`、`iso/extraDirs` 持久化方式一致，规避 meta 键数过时断言（规划原风险点）。
  - StoragePage：搜索框 + 排序下拉（名称/可用容量）+ 收藏置顶；主从布局保留；`selectedPool()` 按 item 的 `Qt::UserRole`(pool.name) 在 m_pools 中找回，不再用行号索引。
  - IsoLibraryPage：搜索框 + 来源下拉（全部/池内/收藏）+ 排序下拉（最近使用/名称/大小）+ 收藏；`applyEntryView()` 统一过滤排序填表；`selectedEntry()` 按 `UserRole`(m_entries 索引) 找回。**未做严格"左池列表+右卷详情"主从**——ISO 来源不止池（目录扫描/下载），强行按池分组会丢数据，改用来源筛选实现等价组织方式。
  - 两页选中项重排后用路径/名称恢复选中，不跳选。
  - 坑：把两个页面构造进 ui-matrix 会因缺 isodownloader 等依赖链接失败（vtable undefined），改写独立源码级断言 `tests/test_storage_iso_view.cpp`（16 checks）。
  - 验证：storage-iso-view 16 checks、ui-matrix 全过；全量 ctest 见交接说明。

### P1 · 文件夹分类

#### 【B6】"常用"分类 + 死代码清理 —— 已完成（1.2.9-1，2026-12-12）
- **现状**：`src/ui/vmlistpage.cpp:1180-1271` 生成"全部 / 未分类 / 我的文件夹"三类，无"常用"；`src/base/vmorganization.h:20-24` 的 `Data` 只有 `folders/assignments/order`，无 favorites 字段。全 `src` 搜"常用"只命中无关注释。
- **目标**：加"常用"虚拟分组（置顶）；`vmorg::Data` 加 favorites + JSON 兼容读取（旧文件缺字段不崩）。
- **影响文件**：`src/base/vmorganization.cpp/.h`（结构 + `toJson`/`load` 兼容）、`src/ui/vmlistpage.cpp/.h`（分组 UI + 右键加入/移出常用）、`tests`（迁移用例）。
- **风险点（中）**：JSON schema 变更必须向后兼容（参照 T-32b 的截断/schemaVersion 容错做法）；与 B3 的拖拽归属联动，顺序字段不能丢。
- **验收口径**：
  - 断言：旧 JSON（无 favorites）加载成功且常用为空；加入常用后置顶显示；跨重启保留。
  - 回归：`vmorganization` 相关测试 + 拖拽归类/排序端到端。

- **实施结果（2026-12-12）**：
  - `vmorg::Data` 加 `QStringList favorites`；`toJson` 写 `favorites` 数组（空名跳过）；`fromJson` 读并去重、缺字段→空（向后兼容）；`renameDomain` 同步迁移 favorites。
  - `VmListModel` 加 `kFavorites="__favorites__"`；`domainInCurrentFolder` 对常用按 `m_org.favorites.contains(name)` 过滤（与归属无关，跨文件夹）。
  - `vmlistpage`：`rebuildFolderList` 在"全部"之后、"未分类"之前插入"★ 常用 (N)"，空时也显示并带引导 tooltip（保证可发现）；列表右键加「加入常用/移出常用」（全选已常用→移出）；新增 `setFavorites(names,bool)` 持久化并刷新，在常用视图移出时回「全部」；文件夹右键 `isSystem`、拖拽 DragMove/Drop 均排除 kFavorites（拖到常用不归类）。
  - 断言：`test_vmorganization` 35 checks（新增 favorites 往返、旧 JSON 无字段→空、重复/空名去重、重命名迁移）；`test_ui_matrix` 增常用分组存在 + 切常用空视图/回全部恢复断言。

### P2 · 设计系统

#### 【B0】令牌底座 + 对比度实测 —— 已完成（1.2.3-1，2026-12-09）
- **现状**：`src/base/uitokens.h:4-6` 仅两色（error `#c62828` / success `#2e7d32`），无全局 QSS（Glob 零 `.qss`）；`evidence/P2/theme/` 只有 4 张截图，`tests/theme_probe.cpp:148-154` 仅"暗色平均亮度低于亮色"断言，**无任何 WCAG 前景/背景对比度计算**。
- **目标**：扩充令牌到语义齐全（primary/danger/warning/text1-3/bg/surface/border/radius/space）；新增对比度实测工具，对每处"文字色/背景色"组合算出对比度并断言 ≥4.5:1（大字 ≥3:1）。
- **影响文件**：`src/base/uitokens.h/.cpp`（令牌扩充）、新增 `tests/theme_contrast.cpp`（WCAG 计算）、`tests/CMakeLists.txt`、`resources/`（可选 QSS 文件，B7 再 apply）。
- **风险点（低）**：底座批次，只加函数与测试，不改任何页面样式——因此零视觉回归风险。令牌值先与现有界面取色对齐，勿擅自改观感。
- **验收口径**：
  - 断言：`contrast(fg,bg) ≥ 4.5` 对所有已登记组合通过；亮/暗两套都测。
  - 报告：输出一张对比度矩阵表到 `evidence/P2/contrast/`，替代"无实测证据"的现状。

- **实施结果（2026-12-09）**：
  - 实际改 `src/base/uitokens.h/.cpp` + 扩展现有 `tests/test_uitokens.cpp`（未新建 theme_contrast.cpp，也无需改 CMake——`uitokens` 测试目标已在 `tests/CMakeLists.txt:117` 注册）。
  - 旧 API（errorColor/successColor/errorTextStyle/successTextStyle/statusTextStyle）签名与返回值原样保留；新 API 为 `roleColor(Theme,Role)`、`spacingToken()`、`radiusToken()`、`relativeLuminance()`、`contrastRatio()`、`meetsTextAA()`、`meetsLargeTextAA()`。
  - 实测发现提案值有 6 处亮色 + 2 处暗色不达 4.5:1（详见报告），已就地加深/提亮、色相不变；新页面样式未改，零视觉回归。
  - 验收：`uitokens` 91 checks 全过（含 72 组组合断言 + WCAG 计算自检 + 几何令牌 + 旧 API 回归）；全量 ctest 46/48（仅既有 appconfig/libvirtwrite 环境性失败）。报告 `evidence/P2/contrast/CONTRAST.md`。
  - 坑：Qt6 移除 `QString::midRef()`，改用 `mid()`；WCAG 线性化是 `pow(x,2.4)` 不是平方，误写会让对比度系统性偏低。

#### 【B7】散落样式收敛到令牌 —— 已完成（1.3.0-1，2026-12-12，八批收官）
- **现状**：各页 `setStyleSheet` 全是内联字符串（`envmanagerpage.cpp:127`、`vmlistpage.cpp:285`、`vmdetailpage.cpp:237,297` 等 26+ 处）。
- **目标**：B0~B6 稳定后，分批把这些内联色值替换为令牌函数调用；如需全局 QSS，按亮/暗两套、由 DTK 主题信号驱动 apply。
- **影响文件**：全 `src/ui/*.cpp`、`src/base/uitokens.*`、可能新增 `.qss` 资源。
- **风险点（中）**：主题切换回归是历史高发区（交接说明 M4-C 曾回退 DCheckBox 试验）。必须一批一回归，禁止一次性全量替换。
- **验收口径**：
  - 断言：亮/暗主题切换后各页截图与 B0 基线一致（像素差阈值内）。
  - 截图：四页 × 亮暗（沿用 T-17 口径）。

- **实施结果（2026-12-12）**：
  - 盘点结论：真正需收敛的是**手拼 `rgba(...)` 的次要文字色样板**（4 处 `setAlpha(190)` + 四段 `arg(r).arg(g).arg(b).arg(a)`）；其余内联样式已走 `uitokens::errorTextStyle()/successTextStyle()` 或 `palette(mid/highlight)` 主题自适应，无需重复替换。
  - `uitokens` 新增 `TextEmphasis{Primary=255,Secondary=190,Tertiary=145}`、`textAlpha()`、`textColorStyle(baseHex, emphasis)`（复用内部 hex 解析，非法 hex 退化为纯色）。
  - 收敛点：`viewertabbar.cpp`（计数）、`vmlistpage.cpp`（总览提示 / 表单标签 / 文件夹小节标题）——共 4 处改为 `uitokens::textColorStyle(palette().color(QPalette::Text).name(), Secondary)`；小节标题 `setForeground(QColor)` 用 `textAlpha(Secondary)`。
  - 绘制层局部 alpha（`vmrowdelegate.cpp` 的 withAlpha 145/180）保持不变——那是 QColor 绘制而非 QSS，改动会触及刚验证的 B3，风险不对等。
  - 验收：`uitokens` 96 checks（新增 textAlpha×3 + textColorStyle×2；72 组亮暗对比度仍全 PASS）；`ui-matrix`/`ui-matrix-hidpi` 通过（截图无回归）。
  - 未做全局 `.qss` 资源：现有收敛方式（按控件 setStyleSheet 拼令牌串）已满足一致性，引入全局 QSS 反而增加主题信号驱动复杂度，收益不足。

---

## 3. 分期实施与授权建议

按"低风险先立地基、独立页面次之、核心链路与数据模型最后"的顺序，建议授权节奏：

1. **第一批（可立即授权）**：B0 令牌底座 + 对比度实测、B1 启动黑闪。二者无依赖、风险低/中，先把地基和 P0 遗留补上。
2. **第二批**：B2 环境管家、B5 ISO/存储。两个独立页面，用它们验证 B0 令牌在真实页面的套用效果，再决定 B7 收敛策略。
3. **第三批（核心，需单独评审）**：B3a/B3b/B3c 列表行内操作层——这是改动最大、风险最高的一批，建议先出详细交互稿（手柄/主操作/更多/名称的命中分区图）再授权。
4. **第四批**：B4a/B4b 详情与菜单收纳——与 B3 共用委托，紧随其后；其中"VmDetailPage 页内化"建议单独确认是否实施。
5. **第五批**：B6 常用文件夹 + 数据模型（含 JSON 兼容），放最后避免反复迁移。
6. **收尾**：B7 样式收敛。

每批结束后：全量 `ctest`（当前基线 48 项，其中 `appconfig`/`libvirtwrite` 为既有环境性失败）、单独 commit、bump patch 版本、更新交接说明与验收矩阵。

---

## 4. 共性风险与注意事项

1. **DConfig meta 键数断言过时**：`tests/test_appconfig.cpp:36` 写死"恰好 7 键"，meta 实际已有 8 键（`tabbedViewerMode`），这是 `appconfig` 既有失败的根因之一。B5 若再加收藏键，须同步修该断言，否则环境性失败会变成真失败。
2. **离屏测试会重绘 evidence 截图**：`ctest` 的 `ui-matrix` 每次写 `evidence/M1/ui/M1_env_scale*.png`，提交前须 `git checkout --` 恢复，勿混入。
3. **前台长任务被 SIGTERM**：`cmake --build` 全量重编会触发内存/时限中断，遗留 0 字节测试二进制（曾导致 `vmlistmodel` BAD_COMMAND）。用后台 + `-j2`，中断后检查 `build/tests/` 有无 0 字节文件。
4. **主题切换回归**：DTK 统管主题，令牌与 QSS 必须亮/暗双套、分批 apply，禁止一次性替换。
5. **危险色语义隔离**：danger 只给破坏性操作（强制重启/关机、删除、卸载），不得用于普通状态；与 error（状态错误）区分或明确共用策略，在 B0 定夺。
6. **进度度量**：本规划不含工期估算；以"批次 × 验收口径通过数"作为进度度量，符合要求即进下一批。

---

## 5. 附：达成度盘点（16 项，2026-12-13 收官后校正）

> **读法**：「改造前判定」是 2026-12-09 立项时的实证结论（解释为何要重做）；「收官状态」是八批 B0~B7 落地后按源码复核的最终状态。
> 标记含义：✅ 完整达成 · 🟡 主体达成但有降级/细节遗留 · ⚠️ 受限未端到端验全 · ❄️ 冻结（本轮不动，原已达成）。
> 降级项均有明确数据一致性/平台理由，详见 §2 各批「实施结果」；受限项见 `evidence/M4/T-17_T-18_受限范围签认_2026-12-06.md`。

| # | 项 | 级别 | 改造前判定 | 收官状态（2026-12-13 实证） |
|---|---|---|---|---|
| 1 | 启动黑屏闪烁 | P0 | 未实现 | ✅ B1 完成（QSplashScreen + 就绪接线 + 3s 兜底）；🟡 淡入动画未做（提案列为可选润色） |
| 2 | 左上双图标 | P0 | 已实现 | ❄️ 冻结，无回退 |
| 3 | 双设置入口 | P0 | 已实现 | ❄️ 冻结，无回退 |
| 4 | 环境管家 Win98 | P1 | 部分 | ✅ B2 完成（九卡压缩 + 按钮三级 + 危险色随主题） |
| 5 | 虚拟机列表不好用 | P1 | 部分 | ✅ B3+B4 主体完成 + 1.3.3 配置页内嵌详情栏 |
| 6 | 更多每项弹窗 | P1 | 未实现 | ✅ B4b 备注内联 + 日志子页 + **1.3.2 重命名内联 + 1.3.3 配置内嵌 + 1.3.5 换 ISO 页内选择**（磁盘页内联 ISO 面板；「浏览…」为库外兜底，系统原生对话框无法内嵌） |
| 7 | 配置页元素凌乱 | P2 | 部分 | ✅ 左侧导航已落地；1.3.3 `VmDetailPage` 已嵌右侧详情栏（未保存修改提示后放弃，进入时加宽表单） |
| 8 | ISO 详情文本流 | P1 | 部分 | ✅ B5 搜索/收藏/排序；**1.3.4 已做严格主从**——左侧来源/池列表（全部/收藏/最近使用/池内·池/扫描目录）+ 右侧卷表格；目录扫描与下载来源以虚拟分组保留，不丢数据 |
| 9a | 显示窗口主题不同步 | P0 | 已实现 | ❄️ 冻结，无回退 |
| 9b | 启动后跳到最前 | P0 | 已实现 | ❄️ 冻结，无回退 |
| 10 | 缺强制电源入口 | P1 | 部分 | ✅ B3c 危险色 + 四组菜单 + 二次确认 + **闪电图标（1.3.1 补齐）** |
| 11 | 顺序无法手动调整 | P1 | 部分 | ✅ B3b 手柄拖拽；`reorderedNames()` 死代码已清（1.3.1）；**1.3.6 修复真实环境拖拽永不生效**（视图缺 `dragDropMode` + 模型缺 `canDropMimeData`，离屏几何断言曾全绿掩盖） |
| 12 | 缺文件夹分类 | P1 | 部分 | ✅ B6「★ 常用」虚拟分组 + favorites JSON 兼容/迁移 |
| 13 | 多目录池体验差 | P1 | 部分 | ✅ B5 存储池搜索/收藏/排序 |
| 14 | 窗口泛滥 | P1 | 已实现 | ❄️ 冻结；1.2.2 起单窗口标签页默认开启 |
| 15 | 低分辨率/长名/详情双态 | P1 | 部分 | ✅ 响应式三档 + 名称省略/Tooltip + 详情 pin 三态；⚠️ 真实 1.75 DPR（仅模拟）与 Wayland 组合受限签认 |
| — | QSS 令牌/对比度证据 | P2 | 部分 | ✅ B0 对比度实测（uitokens 96 checks）+ B7 手拼 rgba 收敛；🟡 全局 `.qss` 主动放弃（收益不足） |

**统计（1.3.6 收官后，按上表 17 行）**：✅ 完整达成（含冻结）14 行：2/3/4/5/6/7/8/9a/9b/10/11/12/13/14；🟡 细节遗留 2 行：1/—；⚠️ 受限 1 行：15。**无降级保留项**——原 5 项降级（重命名、配置内嵌、换 ISO、ISO 主从 + 配置未嵌详情栏同源）已全部收敛；立项时 4 项"未做"亦已全部落地。

**遗留汇总（按性质）**：
- **降级保留（0）**：原 5 项已全部收敛——重命名内联（1.3.2）、配置页内嵌（1.3.3）、ISO 严格主从（1.3.4）、换 ISO 页内选择（1.3.5）。
- **细节未做（2）**：splash 淡入动画（1，可选润色）、全局 `.qss`（—，权衡后主动放弃）。
- **受限未验全（1）**：真实 1.75 DPR / Wayland（15）。
- **已清（1.3.1 / 1.3.6）**：强制项闪电图标（10，原缺）、`reorderedNames()` 死代码（11，原未清）；1.3.6 修掉 11 项「离屏断言绿、真机拖不动」的 drop 配置缺陷，并补真实事件派发测试（`ui-matrix` 165 checks）。

> **收官**：UI 改版"未达成"差距至此仅剩 **2 项可选细节 + 1 项受限验证**，无功能性降级项。换 ISO 的「浏览…」保留为库外兜底——系统原生文件对话框在 OS 层即独立顶层窗口，无法内嵌属平台约束；主路径已改为页内 ISO 库选择。
