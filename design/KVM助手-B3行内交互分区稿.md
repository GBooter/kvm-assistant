# B3 行内交互分区稿（施工前设计交付）

- 日期：2026-12-11
- 性质：**交互设计交付，尚未动代码** —— 供用户评审后作为 B3 施工依据
- 关联：`design/KVM助手-UI未达成项重做规划.md` B3（P1 #5/#10/#11）
- 目标：定义 `VmRowDelegate` 行内各「命中区」的边界、绘制、交互与共存规则，解决"行内操作 / 拖拽手柄 / 危险色 / 更多入口"与现有卡片式行布局的空间矛盾

---

## 0. 结论先行

B3 的核心矛盾：现有行只有 **Name（Stretch）/ State（92px）/ Note（176px）** 三列可见，名称与摘要占满 Name 列，State 列放状态徽章，Note 列放备注。要在行内塞进"拖拽手柄 + 主操作 + 更多 + 危险色操作"，必须重新划分命中区。

**设计决策（克制方案，不动列结构）**：
1. **拖拽手柄**：画在 Name 列最左侧 20px，仅该区可拖；名称整体右移 20px。
2. **操作簇**：State 列从 92px **加宽到 136px**（施工实测修正，原稿写 120px），容纳「状态徽章 + 主操作按钮 + 更多按钮」。
3. **危险色**：不在行内直接放强制电源按钮（误触风险高），而是"更多"菜单内的强制组用危险色；行内主操作只放安全的"打开显示/启动"。
4. **命中分区**用一张"分区表"统一定义，委托的 `editorEvent` 按此表分发，避免各功能各自判断导致冲突。

此方案**不改列数、不改 Vcpu/Memory/Ip 隐藏、不改摘要布局**，只加宽 State 列 + 委托内绘制与命中——把改动收敛在 `vmrowdelegate.cpp/.h` + `vmlistpage.cpp` 的列宽/拖拽设置 + 少量信号接线。

---

## 1. 现状基线（实证）

| 项 | 现状 | 位置 |
|---|---|---|
| 行高 | 56px（`kRowHeight`） | `vmrowdelegate.h:23` |
| 可见列 | Name(Stretch) / State(92px) / Note(176px) | `vmlistpage.cpp:266-269` |
| 隐藏列 | Vcpu / Memory / Ip（并入名称摘要） | `vmlistpage.cpp:270-272` |
| 表头 | 隐藏 | `vmlistpage.cpp:264` |
| 委托 | 只 `paint`/`sizeHint`，无 `editorEvent` | `vmrowdelegate.cpp` 全文 |
| 拖拽 | 整行 `setDragEnabled(true)` | `vmlistpage.cpp:249` |
| 选择 | `ExtendedSelection` | `vmlistpage.cpp:242` |
| 操作入口 | 顶部工具栏 + "更多"二级菜单（14 项） | `vmlistpage.cpp:133-173` |
| 右键菜单 | 移动到文件夹 / 打开显示 | `vmlistpage.cpp:1420-1464` |
| 死代码 | `reorderedNames()` 无调用 | `vmlistmodel.cpp:176-207` |

---

## 2. 命中分区表（核心交付）

以行高 56px、行内左内边距 12px、右内边距 10px 为基准。 horizontally 从左到右划分：

| 区 | 所在列 | x 范围（相对行） | 宽 | 绘制内容 | 交互 | 优先级 |
|---|---|---|---|---|---|---|
| **A 拖拽手柄** | Name | `[left+0, left+20]` | 20px | 6 点 grip 图标（`palette().mid` 色） | 鼠标按下+拖动 → 重排；按下不触发选择 | 最高（先判） |
| **B 名称+摘要** | Name | `[left+20, Name 列右]` | 剩余 | 名称（粗体，省略）+ 摘要（小字） | 点击 → 选择行；悬停 → Tooltip 全名 | 中 |
| **C 状态徽章** | State | State 列左 4px 起 | 68px | 复用 `StateBadgeDelegate`（现有，限宽 68px 容得下「已关机」+色点） | 不响应点击（透传给行选择） | 低 |
| **D 主操作** | State | 徽章后 24px | 24px | 图标按钮：运行中→打开显示；关机→启动 | 点击 → 触发对应信号；禁用态灰显 | 高 |
| **E 更多** | State | 最右 24px | 24px | `⋯` 图标按钮 | 点击 → 弹出操作菜单（分组，见 §4） | 高 |
| **F 备注** | Note | Note 列 | 176px | 单行文本（现有） | 不响应点击 | 低 |

**分区判定顺序**：A → D → E → B → C/F（命中区不重叠，先判小控件区）。

**State 列加宽**：`resizeSection(State, 136)`（原 92），容纳 左padding(4)+C(68)+gap(4)+D(24)+gap(4)+E(24)+右余量(8)=136px。Name 列仍 Stretch，自动吸收宽度损失。

---

## 3. 绘制规范（像素级）

### 3.1 拖拽手柄（A 区）
- 位置：Name 列内容区最左，垂直居中于第一行（y = 行顶 + 7 ~ 31）。
- 图形：2 列 × 3 行共 6 个半径 1px 圆点，横向间距 3px、纵向间距 4px，总尺寸约 12×16px。
- 颜色：`option.palette.color(QPalette::Mid)`（随主题，不写死）。
- 悬停反馈：鼠标在 A 区时圆点加深一档（`QPalette::Text`），提示可拖。
- 态：选中行用 `HighlightedText` 的半透明版本，避免在蓝色高亮底上糊成一片。

### 3.2 主操作按钮（D 区）
- 运行中 / 暂停 → 图标 `view-fullscreen` 语义（打开显示），Tooltip "打开显示"。
- 关机 / 未知 → 图标 `play` 语义（启动），Tooltip "启动虚拟机"。
- 尺寸：24×24 图标，圆角 4px hover 底（半透明 `palette().highlight`）。
- 禁用态：如状态不支持（例如启动中），置灰 + Tooltip 说明。
- **不放危险操作**（强制关机/强制重启）——误触代价太高。

### 3.3 更多按钮（E 区）
- 图标：`⋯`（三点），24×24，圆角 hover 底。
- 弹出菜单按 §4 分组；危险组用 `uitokens::roleColor(theme, Danger)` 文字色。

### 3.4 名称与摘要（B 区）
- 名称左移 20px（给手柄让位），仍粗体、单行省略、悬停 Tooltip 全名（现有行为不变）。
- 摘要仍第二行小字（现有行为不变）。

---

## 4. "更多"菜单分组（B3c 电源操作层级 + 危险色）

行内 E 区点击后弹出菜单，按操作直觉分四组（顺序即视觉层级）：

| 组 | 项 | 危险色 | 说明 |
|---|---|---|---|
| 1 显示 | 打开显示 / 配置 | 否 | 高频、安全 |
| 2 电源·常规 | 启动 / 关机 / 重启 / 暂停 / 恢复 | 否 | 有二次确认的除外 |
| 3 电源·强制 | 强制重启 / 强制关机 | **是**（danger 令牌） | 带警示说明 + 二次确认（现有 `confirmForce`） |
| 4 维护 | 快照 / 重命名 / 备注 / 挂载介质 / 发送按键 / 日志 | 否 | 低频 |

- 强制组与常规组之间加分隔线 + 组标题"电源·强制（危险）"，危险色文字。
- 危险色取 `uitokens::roleColor(Theme::Light/Dark, Role::Danger)`（B0 实测亮 5.62 / 暗 5.60，均达 AA），主题切换跟随（参照 B2 的 `applyDangerStyle` 接线）。
- 所有项的 `setEnabled` 沿用 `updateActions()` 现有逻辑，**不改判定条件**。

---

## 5. 交互与共存规则

### 5.1 拖拽与点击的互斥（最关键）
委托 `editorEvent` 处理顺序：
1. `MouseButtonPress` 落在 A 区 → 记录 `m_dragPendingRow`，**不**让视图开始整行拖拽选择；返回 `true` 消费事件。
2. `MouseMove` 且离开 A 区超过阈值（qApp 的 `startDragDistance`，通常 10px）→ 触发重排（构造 QMimeData，走 `VmListModel::mimeData`）。
3. `MouseButtonPress` 落在 D/E 区 → 直接触发对应操作，返回 `true`。
4. 其它区域 → 返回 `false`，交给 `QTableView` 默认处理（选择行、扩展选择）。

**整行拖拽要禁用**：`m_view->setDragEnabled(false)`，改为委托在 A 区的 `editorEvent` 里显式 `QDrag`（避免"整行任意位置可拖"吞掉按钮点击）。这是 B3 与现状最大的交互改动，需在施工时重点验证。

### 5.2 与 ExtendedSelection 共存
- 点击 A/D/E 区不改变选择（委托消费事件）。
- 点击 B/C/F 区走默认选择（支持 Ctrl/Shift 多选，现有行为不变）。
- 多选时，D/E 区操作作用于当前点击行（单行），还是选中集？**设计决策**：D 主操作只作用单行（避免批量误开显示）；E 更多菜单的操作沿用现有 `selectedNames()`（多选批量），与工具栏一致。

### 5.3 与响应式三档共存
- 窄屏（w<1220）Note 列已隐藏，State 列 136px + Name Stretch 仍可容纳手柄+操作簇。
- 极窄（w<940）文件夹栏退化为下拉，Name 列更窄，名称省略但手柄/操作簇固定宽不被挤压。
- 行高始终 56px，不随档位变化（现有 `kRowHeight`）。

### 5.4 与拖拽重排数据共存
- `reorderedNames()` 死代码复活：A 区拖拽 → 调用 `reorderedNames(from,to)` → `setCustomOrder` 持久化（参照现有 dropMimeData 的持久化路径）。
- 拖入文件夹归类（拖到 m_folderList）保持现状，不受 A 区改动影响（那是 view→folderList 的跨控件拖拽）。

---

## 6. 无障碍与体验

- **键盘**：行内按钮不抢 Tab 焦点（用委托绘制而非真实 widget），键盘用户仍通过顶部工具栏与右键菜单操作（现有完整路径），不回归。
- **触控目标**：24px 按钮低于 44px 触控建议，但这是桌面应用（鼠标精度足够），且有顶部工具栏大按钮作为替代，可接受。
- **对比度**：危险色、徽章色均 B0 实测达标；hover 底用 palette 半透明，随主题。
- **可见性**：手柄常态淡、悬停加深，避免视觉噪音；操作图标常态显示（视觉引导"这行能操作"），禁用态灰显。

---

## 7. 验收口径（施工后逐项验）

| # | 断言/验证 | 方法 |
|---|---|---|
| 1 | A 区拖拽触发重排、其它区拖拽不触发 | ui-matrix 新增 editorEvent 命中测试（模拟 A/B/D/E 区 press+move） |
| 2 | D 主操作点击触发 openDisplay/start，B 区点击只选择 | 信号 spy 断言 |
| 3 | E 更多弹出菜单，强制组用 danger 令牌色 | 菜单项样式断言 + 截图 |
| 4 | 危险色亮/暗达 AA | 复用 B0 `contrastRatio` 断言 |
| 5 | 手柄/操作簇在三档宽度下不破版 | ui-matrix 三档截图（复用现有 scale 机制） |
| 6 | 多选 Ctrl/Shift 不受 A/D/E 区影响 | 选择模型断言 |
| 7 | 重排后顺序跨重启保留 | vmorganization 端到端 |
| 8 | 强制操作二次确认未丢失 | 现有 confirmForce 测试 |

---

## 8. 施工影响面预估（供授权参考）

| 文件 | 改动 | 复杂度 |
|---|---|---|
| `src/ui/vmrowdelegate.h/.cpp` | 加 `editorEvent`、分区常量、手柄/按钮绘制、hover 态 | L |
| `src/ui/vmlistpage.cpp` | State 列加宽 136、禁用整行拖拽、接 D/E 信号到现有槽 | M |
| `src/ui/vmlistmodel.cpp/.h` | 复活 `reorderedNames` 调用（或在委托里接） | S |
| `tests/test_ui_matrix.cpp` | editorEvent 命中测试 + 三档截图 | M |
| 版本 bump | 1.2.7 + 文档同步 | S |

**风险等级：高**（触碰 QTableView 选择/拖拽/委托事件链路，是本轮 8 批里最复杂的一批）。建议施工时单独一个 commit，且先做 A 区拖拽互斥的最小闭环验证，再叠加 D/E 操作。

---

## 9. 待用户确认的设计决策

1. **State 列加宽到 120px**（牺牲一点 Name 宽度）换取行内操作簇——是否接受？
   - 备选：状态徽章移到 Name 列名称旁，State 列纯做操作区（宽度不变，但名称区更挤）。
2. **行内不放危险操作**（强制电源只在"更多"菜单里，用危险色）——是否符合"危险色可见但不误触"的预期？
3. **拖拽手柄用绘制而非真实 widget**（键盘用户走工具栏/右键菜单）——是否接受这个无障碍折中？

确认后即可按 §7 验收口径施工。

---

## 10. 施工实测记录（2026-12-11，1.2.7）

用户授权"按设计判断决定"后施工完成，3 项决策均按推荐方案落地（State 加宽 / 危险操作不进行内 / 手柄绘制）。与设计的差异及原因：

| 项 | 设计稿 | 实际实现 | 原因 |
|---|---|---|---|
| State 列宽 | 120px | **136px** | 实测徽章「已关机」+色点需 68px（原估 56px 会截断），68+4+24+4+24+padding=136 |
| 主操作图标 | 通用按钮 | **QStyle 标准图标**（关机 `SP_MediaPlay` / 运行 `SP_ComputerIcon`） | 初版用 `■` 表示"打开显示"被截图发现易误解为"停止"，改标准图标语义清晰且随主题 |
| 更多菜单危险色 | danger 令牌 | **富文本 HTML 上色 + 临时 proxy action** | Qt6 Widgets 的 QAction 无 `setForeground`；用临时 action 富文本上色并转发 trigger 给共享 action，避免污染顶部工具栏 |

施工采用两阶段：先做委托命中区 + 手柄拖拽互斥闭环，再叠加 D/E 操作，符合 §8 风险建议。

**验证**：
- ui-matrix 新增 B3 断言（整行拖拽禁用 / State 列 136 / hitTest 六区命中）全过。
- 拖拽落地逻辑复用现有 `dropMimeData`，由 `test_vmlistmodel` 的 `reorderedNames`/`mimeData`/`dropMimeData`（含移到末尾/自拖/文件夹内）测试覆盖，无需重复。
- 离屏截图目视复核：手柄、徽章、▶/显示器/⋯ 图标清晰无重叠，语义正确。
- 坑：QDrag 构造需非 const QWidget（const_cast）；Qt6 QAction 无 setForeground。
- 行为变化（需告知用户）：整行 `dragEnabled(false)` 后，**拖入文件夹归类也改从手柄区发起**（原来可从行任意位置拖）。这是"仅手柄可拖"的一致性结果；delegate 的 QDrag 仍携带同一 MIME，eventFilter 的文件夹落点逻辑不变，归类功能本身不丢。
