# KVM助手 项目进度与交接说明

- 生成日期：2026-12-05（2026-12-15 更新至 1.4.1）
- 代码基线：`master`（1.2.0：`6e558e7` 代码、`780e316` 发布产物；1.2.1 修复验收发现的 4 项体验问题）
- 应用版本：`1.4.1-1`（**已真实构建并打包**，P3 lintian 清零后重打包，`evidence/deb/kvm-assistant_1.4.1-1_amd64.deb`，SHA-256 `114a452b…42eb117`，lintian 0E/0I/0W；`debian/changelog`）
- 验收矩阵：`KVM助手-验收追溯矩阵.md` v1.73
- 回归现状：`ctest` **49/50**（唯一失败 `libvirtwrite` 属本机无 qemu 用户 uid 64055 的环境性断言，与本次改动无关）；`appconfig`（断言 7→8）、`createwizard`（0 字节产物重编）、`orchestrator`（S4 标题断言同步）均已修复并通过；`ui-matrix` / `ui-matrix-hidpi` / `theme-probe` 全通过。详见 `KVM助手-P1验证报告_2026-12-15.md`
- P2 收尾（2026-12-15）：G0 闸门未过（无 `/dev/kvm`、无 qemu 用户、V1 不可达、无 Wayland、无真实 1.75 DPR、无 virt-viewer），经用户决策回退「公开限制 + 签字」；T-12/T-27/T-17/T-18 维持既有结论，T-20 只做 1.4.1（包级验证完成、端到端待 V1 回填）；1.4.1 G5 评审稿已起草待签字。详见 `KVM助手-P2收尾报告_2026-12-15.md`
- 用途：新建会话时直接交接，不必重新盘点环境

---

## 0. 一句话现状

**M1（环境管家）阶段按用户判定已收口；M2（虚拟机基础）G3 已签字放行；M3a 端到端已完成；M3b T-38 端到端通过。** 一期 39 条验收项中，当前 **35 条端到端通过**：M1 10 条（T-01~T-05、T-16、T-32a、T-33、T-34、T-35）、M2 11 条（T-06、T-07、T-08、T-21、T-22~T-26、T-36、T-37）、M3a 10 条（T-09、T-10、T-11、T-13、T-14、T-15、T-28、T-29、T-30、T-31）、M3b 1 条（T-38）、M4 3 条（T-19、T-20、T-32b）。**T-27 为部分通过/受限**（客机无桌面，剪贴板/绝对指针桌面级联动未验，不计端到端）；**T-12（UEFI 快照）仅能力层**。**T-17/T-18 为受限通过（2026-12-05，M4-C；2026-12-06 用户签认）**：X11 亮/暗四页视觉与 1.75 模拟缩放布局已实测，Wayland 组合与真实 1.75 DPR 会话受 V1 载体限制；签认记录 `evidence/M4/T-17_T-18_受限范围签认_2026-12-06.md`。**G4 总门已于 2026-12-06 经用户签字有条件通过**（`evidence/G4_总门评审_2026-12-06.md`），M4 结项，发布材料 5 项进入 G5/上架前必办清单。**G5 收尾已完成（2026-12-06）**：版本 bump `1.0.0-1`，打包/终检（ctest 44/44、lintian 0E/0I/0W）与 V1 安装验证通过，发布物见 `evidence/G5/`，待用户签 G5 发布评审。

> **1.3.1（2026-12-13，B3 遗留清理）**：删除 `VmListModel::reorderedNames()` 死代码（生产零调用，仅 test_vmlistmodel 两处调用一并移除；拖拽顺序真实路径 `dropMimeData` 测试保持不变，36 checks 全过）；补齐提案 B3c 要求的强制电源「闪电图标」——绘制危险色闪电 QIcon 挂到强制重启/强制关机 proxy action，随主题取色、不依赖字体 glyph，形状目视复核为清晰闪电。ui-matrix 新增两项源码断言锁定清理（死代码已删 + 闪电图标已加）。详见规划 §5 遗留汇总。
>
> **1.3.2（2026-12-13，重命名内联 / 降级收敛 1）**：详情栏名称行加 ✎ 按钮（品牌色），点击切内联编辑框、回车/失焦保存；工具栏与右键「重命名」action 统一收口到 `beginInlineRename()`，不再弹 `QInputDialog`。UEFI 域仍按 `m_renameAction` enabled 校验禁用，NVRAM 校验保留在 service 层；切换虚拟机/退出编辑态自动退回只读避免草稿串机。ui-matrix 控件存在性 + action 路由源码断言全过，离屏截图复核 ✎ 醒目无重叠。**降级收敛剩余**：配置页内嵌（下一版 1.3.3）；换 ISO / ISO 主从为合理平台约束，保留不动。
>
> **1.3.3（2026-12-13，配置页内嵌 / 降级收敛 2）**：`VmDetailPage` 从 main.cpp 独立 QDialog 收敛为右侧详情栏第 5 页（`vmConfigHost`）；6 条 libvirt 信号接线内聚到 VmListPage，`configureRequested` 页内消化，**不再新建顶层窗口**。`ConfigTransaction::isDirty` 未保存修改在切换虚拟机/收起/返回时"提示后放弃"（VmDetailPage 新增 `hasUnsavedChanges()`/`discardChanges()`）。进入配置临时加宽详情栏至约 620px（保存/恢复分栏比例），解决表单挤压——**截图实证**：首次内嵌表单挤成一团、文字重叠，加宽后 6 标签与 CPU/内存字段完整可读。ui-matrix 行为冒烟（切页/parent 关系/返回）+ 源码断言全过，`vmdetailpage` 测试通过（configtransaction 无回归）。**至此 5 项降级里 2 项已收敛**（其余见 1.3.4 / 1.3.5）。
>
> **1.3.5（2026-12-13，换 ISO 页内选择 / 降级收敛 4）**：磁盘页「插入 ISO…」不再直接弹系统文件对话框，改为展开**页内 ISO 选择面板**（`isoInsertPanel`：ISO 库标签 + 搜索框 + 刷新/浏览…/插入 + 候选列表），候选来自 `isolibrary::scanDirectories(defaultScanDirs + AppConfig 扫描目录)` 与 `m_pools` 卷，双击或「插入」即 `changeMedia`；面板 `Show` 事件自动填充（避免展开后空白）。**「浏览…」仅作 ISO 不在库时的兜底**——系统原生文件对话框在 OS 层就是独立顶层窗口，无法内嵌，这是平台硬约束而非遗漏。列表「更换 ISO」快捷入口改为 `showConfigInline()` + `showDiskSection()`，落到内嵌配置页磁盘分节，同样不弹窗。顺带修磁盘页视觉缺陷：8 个操作按钮排一行在 620px 下截断（「插入 ISO…」显示成「入 ISC」），改为 **4×2 网格**。ui-matrix 新增源码断言（vmlistpage 路由到 showDiskSection、vmdetailpage 含 isoInsertPanel/refreshIsoCandidates/browseIso）+ 行为断言（内嵌配置页内含 isoInsertList/isoInsertSearch）；截图 `evidence/P1/ui/P1_vmlist_iso_picker_scale1.png` 复核：按钮文字完整、搜索框正常、空库提示正确。
>
> **1.3.6（2026-12-13，手柄拖拽真实环境修复 + 行内交互补测）**：1.3.5 的 V1 手点复验发现 **B3 列表「手柄拖拽重排」在真实安装环境完全不可用**——手柄能按下、拖拽中途光标变「禁止」符号，但顺序永不改变、`vm-organization.json` 从不生成。拖拽中途截图 + 临时日志逐层定位到两处根因：① `m_view` **从未 `setDragDropMode`**（默认 `NoDragDrop`），viewport 根本不接收拖拽；② `VmListModel` 只覆盖 `dropMimeData`、**未覆盖 `canDropMimeData`**（基类默认返回 `false`），视图在 dragEnter 探测阶段即判定不可放置。修复为 **`InternalMove` + `setDragEnabled(false)` + `QDrag(view)`**（既让 Qt 接受"自己拖自己"，又保住"整行不可拖、仅手柄可拖"），并补齐 `canDropMimeData`（放行 `IgnoreAction` 探测、非本应用 MIME 仍拒绝）。试错中被排除的三个方向写进源码注释防重走：`DragDrop + dragEnabled(false)` 会被 Qt 退化成 `DragOnly`、`DropOnly` 不接自拖、把 `QDrag` 源换成顶层窗口会走外部 Xdnd 路径反而到不了 view。**单测此前一直绿是因为 `test_vmlistmodel` 直接调 `dropMimeData`，绕过了 view 的 dragEnter→canDrop 链路**。同批补行内交互真实事件派发测试：`QMouseEvent` 经 viewport→view→delegate 覆盖主操作/更多/手柄/名称区四区，详情栏 pin/内联重命名/备注三键，另加拖拽三前提断言；做过变异验证（注释掉 release 后 5 条断言精准失败），`ui-matrix` 128 → **165 checks**，scale=1 与 1.75 双档通过。**限制**：`xdotool` 的 XTest 事件与 QMP `input-send-event` 均无法驱动 X11 的 XDND 投递（QDrag 能启动但目标收不到 dragEnter），V1 内的拖拽 drop 仍需人工点一次确认。
>
> **1.4.0 deb 打包（2026-12-14）**：`evidence/deb/kvm-assistant_1.4.0-1_amd64.deb`（1,268,444 字节，Installed-Size 3043 KiB，SHA-256 `55cb01ec…1d2cd`），隔离副本 `/tmp/kvmdeb-1.4.0` + 同两条 override 构建（`dpkg-buildpackage -b -us -uc -d -j4`，`DPKG_EXIT=0`），源工程 `debian/rules` 未改；lintian **0E/0I/1W**（同一条 `debug-suffix-not-dbg`），包内 man/changelog 已压缩且均为 1.4.0，`.changes` SHA-256 交叉核对一致，依赖与 1.3.6 完全相同（无新增运行时依赖），硬化 `BIND_NOW`+`NOW PIE`。**未在宿主安装**（硬约束）。**T-20 已在 V1 内端到端通过（2026-12-14，1.4.0-1）**：装前快照 `pre-1.4.0-e2e`，起点无包 → `dpkg -i` 后 `Status: install ok installed`/`Version: 1.4.0-1`、8 类关键文件齐全 → 图形会话九项检测全绿「环境已就绪」、`--version`=1.4.0 → `dpkg -P` 后包查无、8 类文件零残留、`dpkg --audit` 空，V1 恢复关机。全程宿主零装/卸（已装 1.3.6-1 未动）。详见 `evidence/deb/构建记录_1.4.0.md` 与 `evidence/deb/T-20_1.4.0_V1验证记录.md`。
>
> **1.4.0（2026-12-14，配置窗口六分节统一栅格）**：1.3.9 只重做了「显示」分节，其余五个仍是旧版式；本版新增共享实现 `src/ui/configgrid.{h,cpp}`，六节统一为标签列定宽 100px + 值列一条基线 + 块标题分隔线 + 折叠说明/常驻状态。修掉「值列被推到卡片右缘」——根因是 `QGridLayout` 中控件的最大宽度会卡死整列上限，多余空间全流到标签列；改用手套一层可增长容器。顺带补回 1.3.9 漏掉的每分节滚动区（当时发布说明写了但代码未落地）。ui-matrix 200 checks / 0 failures，全量 ctest 47/50。提交 `59d81f6`（功能）/ `af97d3d`（changelog 签名行修复）。
>
> **1.3.6 deb 打包（2026-12-13）**：`evidence/deb/kvm-assistant_1.3.6-1_amd64.deb`（1,251,876 字节，Installed-Size 2976 KiB，SHA-256 `f74a5a05…4523e`），隔离副本 `/tmp/kvmdeb-1.3.6` + 同两条 override 构建（`dpkg-buildpackage -b -us -uc -d -j4`，`DPKG_EXIT=0`），源工程 `debian/rules` 未改；lintian **0E/0I/1W**（同一条 `debug-suffix-not-dbg`），包内 man/changelog 已压缩且均为 1.3.6，`.changes` SHA-256 交叉核对一致，依赖与 1.3.5 完全相同（无新增运行时依赖），硬化 `BIND_NOW`+`NOW PIE`。**未在宿主安装**（硬约束）；**1.3.6 尚未做 V1 的 T-20 端到端**，拖拽修复的权威验证（V1 内人工点一次）亦待补。详见 `evidence/deb/构建记录_1.3.6.md`。
>
> **1.3.4（2026-12-13，ISO 库主从 / 降级收敛 3）**：ISO 页的「来源」下拉升级为**左侧来源/池主列表**（`isoSourceList`：全部 ISO / 收藏 / 最近使用 / 池内·\<池\> / 扫描目录，均带条数），右侧保留搜索、排序、收藏与卷表格，`QSplitter` 分栏与存储页主从结构对齐。分组按 `entry.poolName` 与收藏/最近记录聚合，**功能零损失**（原下拉的池内/收藏两种筛选全部保留并更细分）；「最近使用」以 QSettings 记录为准，不再误用扫描项的文件修改时间。收藏计数随左列表同步刷新。ui-matrix 新增 `testIsoLibraryPage`（左列表/分栏/表格存在 + 固定分组齐全 + 收藏分组收窄表格），离屏截图 `evidence/P1/ui/P1_iso_master_scale1.png` 复核：左列表分组完整、排序下拉补齐宽度后不再截断。`storage-iso-view` 源码断言同步（`isoSource` → `isoSourceList` 并加主从断言）。
>
> **1.3.5 deb 打包 + T-20 端到端（2026-12-13）**：`evidence/deb/kvm-assistant_1.3.5-1_amd64.deb`（1,251,004 字节，Installed-Size 2976 KiB，SHA-256 `0b0c468b…2159f`），隔离副本 `/tmp/kvmdeb-1.3.5` + 同两条 override 构建，源工程 rules 未改；lintian **0E/0I/1W**（同一条 `debug-suffix-not-dbg`），man/changelog 已压缩，`.changes` SHA-256 交叉核对一致。**T-20 已在 V1 内端到端通过（2026-12-13，1.3.5-1）**：装包前建回滚快照 `pre-1.3.5-e2e`，起点无旧包 → `dpkg -i` 后 `Status: install ok installed`/`Version: 1.3.5-1`、8 类关键文件齐全 → 图形会话启动九卡全绿「九项检测全部正常」、`--version`=1.3.5 → `dpkg -P` 后包查无、8 类文件零残留、`dpkg --audit` 空。附加冒烟：1.3.4 ISO 库主从与存储池页在真实安装环境渲染正常（`T20_iso_library_1.3.5.png`、`T20_iso_storage_1.3.5.png`）。**未在宿主安装**（遵守硬约束）。详见 `evidence/deb/构建记录_1.3.5.md` 与 `evidence/deb/T-20_1.3.5_V1验证记录.md`。
>
> **1.3.5 的 T-19 / T-32b / 关于页复验（2026-12-13，V1）**：三项均在 1.3.5-1 安装态完成，全程宿主零安装（装前快照 `pre-t32b-t19-1.3.5`）。**T-19 断线重连**：停 `libvirtd.socket`/`-ro.socket`/`-admin.socket`/`libvirtd.service` 四单元（只停 service 会被 socket 激活拉起）后，环境管家转为「正常 6 · 注意 0 · 需处理 3」（libvirtd 服务 / default 网络 / default 存储池），虚拟机页右上「已连接 qemu:///system」被红字错误替换、新建/导入/启动/关机/更多/删除六键全灰置；四单元重启后应用**约 8 秒内自愈**回「九项检测全部正常」，进程未重启、无需手动刷新。**T-32b 跨版本升级**：V1 内留有 1.3.1 时代的 `schemaVersion 1 / stage S6 / appVersion 0.5.0` 旧状态，以已发布 1.3.1-1 为升级源 `dpkg -i` 到 1.3.5-1，状态文件 md5 `3bc61924…` **逐字节未变**；1.3.5 读旧状态九卡全绿、无「继续安装」横幅；注入 `schemaVersion=999` 与 120 字节截断 JSON 均不崩溃、无错误弹窗且底栏「环境已就绪」消失（状态被丢弃重建的可观察证据），恢复原文件后正常。**关于页首次 UI 点击验证成功**（此前 1.3.0/1.3.5 两轮均记为「xdotool 对 DTK 弹出菜单无效」）：关键在于 `virsh screenshot` 输出 1280×800 原尺寸，而预览按 1080 宽缩放，坐标需按 1280/1080 换算——菜单按钮实际在 (1085,98)、「关于」项在 (1141,167)。对话框显示版本 **1.3.5**、产品名「KVM 助手」、主页 github.com、描述与「KVM 助手遵循GPL-3.0-or-later协议发布」，与包内 `--version`、man page、changelog 完全一致。**附带观察**：对话框标题为 `kvm-assistant <2>`，经上游 `dapplication.cpp`/`daboutdialog.cpp` 源码核对，DTK 的 `handleAboutAction()` 与 `DAboutDialog` 构造均未设置窗口标题，该 `<2>` 后缀由 DTK/窗管运行时补充，非本项目代码引入。证据 `evidence/deb/T-19_1.3.5_V1验证记录.md`、`T-32b_1.3.5_V1验证记录.md` 及同名 `T19_*`/`T32b_*/T20b_*` 日志与截图。
>
> **1.3.1 deb 打包（2026-12-13）**：`evidence/deb/kvm-assistant_1.3.1-1_amd64.deb`（1,243,908 字节，SHA-256 `1add5022…98f`），隔离副本 `/tmp/kvmdeb-1.3.1` + 同两条 override 构建，源工程 rules 未改。产物 lintian **0E/0I/1W**（同一条 `debug-suffix-not-dbg`）、man/changelog 已压缩、依赖与关键文件齐全，`.changes` SHA-256 交叉核对一致。相对 1.3.0 仅两项源码改动（删死代码 + 闪电图标），无新增依赖。**未在 V1 做 1.3.1 安装端到端**（如需逐版本复验须重跑 T-20 + 快照回滚）。详见 `evidence/deb/构建记录_1.3.1.md`。
>
> **1.3.0（2026-12-12，UI 重做 B7 样式收敛 / 八批收官）**：uitokens 新增文字弱化层级 `TextEmphasis`（Primary 255 / Secondary 190 / Tertiary 145）与 `textColorStyle()`，把 viewertabbar 计数、vmlist 总览提示/表单标签/文件夹小节标题四处手拼 `rgba(...)` 半透明文字色收敛到统一令牌，消除 190 魔法数与四段 arg 样板。语义色（error/success/danger）此前已走令牌函数、绘制层局部 alpha 保持不变以避免视觉回归。uitokens 96 checks（新增 5 条，亮暗 72 组对比度全 PASS）、ui-matrix 通过。**八批 UI 改版（B0~B7）至此全部完成**。
>
> **1.3.0 deb 打包（2026-12-12）**：八批 UI 改版累积打成 `evidence/deb/kvm-assistant_1.3.0-1_amd64.deb`（1,243,832 字节，SHA-256 `e9927489…6881a7`）。沿用 1.2.8 流程：仓库外隔离副本 `/tmp/kvmdeb-1.3.0` 构建、源工程 `debian/rules` 未改；副本两条 override 绕沙箱 gzip/cp 时间戳限制（`dh_compress` 手动 gzip + `dh_strip --no-automatic-dbgsym`）。产物 0E/0I/1W（`debug-suffix-not-dbg`），man/changelog 已压缩，关键文件与依赖齐全。**T-20 已在 V1 内端到端通过（2026-12-13）**：`dpkg -i` 后 `Status: install ok installed`/`Version: 1.3.0-1`、依赖与 8 类关键文件齐全，图形会话启动九卡全绿、`--version`=1.3.0，`dpkg -P` 后包查无、8 类文件零残留、`dpkg --audit` 空。装包前建回滚快照 `pre-1.3.0-e2e`（V1 此前无快照），验证后恢复 V1 关机。未在宿主安装（遵守硬约束）。详见 `evidence/deb/构建记录_1.3.0.md` 与 `evidence/deb/T-20_1.3.0_V1验证记录.md`。

> **1.2.9（2026-12-12，UI 重做 B6 常用分组）**：文件夹导航新增"★ 常用"虚拟分组（置顶、跨文件夹收藏），空时也显示并带引导 tooltip；列表右键「加入常用 / 移出常用」，在常用视图下移出自动回「全部」；常用随虚拟机重命名自动迁移。`vmorg::Data` 新增 favorites 字段并写入 JSON，旧 JSON 缺字段时加载为空（向后兼容）。拖到"常用"分组不触发归类。vmorganization 35 checks（新增 favorites 往返/旧 JSON 兼容/去重/重命名迁移）、ui-matrix 通过（常用分组存在 + 筛选行为）。详见规划 B6。

> **1.2.8（2026-12-11，UI 重做 B4 详情与菜单收敛）**：详情栏加 pin 按钮（📌，选中态品牌底）——固定后窄屏/切换虚拟机不再自动收起；详情信息增强加"开机自启"字段。备注改为详情栏内联编辑（QStackedWidget 切只读/编辑，回车/失焦保存，不弹 QInputDialog）；日志改在详情栏内子页展开（vmLogPane/vmLogView），不再新建顶层 QDialog。**保留顶层弹窗**：重命名（UEFI/NVRAM 校验）、换 ISO（系统文件对话框）、配置（configtransaction 流程）——遵循规划 B4 降级建议，避免数据一致性风险。ui-matrix 增加 pin/内联备注/日志子页/自启字段断言及 pin 行为测试全过；离屏截图目视复核（图钉渲染正常、无重叠）。详见 `design/KVM助手-UI未达成项重做规划.md` B4。
>
> **1.2.8 deb 打包（2026-12-11）**：累积六批 UI 改版打成 `evidence/deb/kvm-assistant_1.2.8-1_amd64.deb`（SHA-256 `c94d0553…9c99b6`）。隔离副本构建、源工程 `debian/rules` 未改；副本加两条 override 绕沙箱 gzip/cp 时间戳限制。产物 0E/0I/1W（`debug-suffix-not-dbg`），关键文件与依赖齐全。未在宿主/V1 安装验证（需单独授权）。详见 `evidence/deb/构建记录_1.2.8.md`。

> **1.2.7（2026-12-11，UI 重做 B3 行内操作）**：VM 行加命中分区——Name 列左侧拖拽手柄、State 列加宽 136px 容纳「状态徽章+主操作+更多」。整行拖拽改为仅手柄可拖（显式 QDrag，避免吞掉按钮点击），主操作关机=启动/运行=打开显示（QStyle 标准图标），"更多"弹出四组菜单（显示/常规电源/强制电源/维护），强制组用危险色富文本+二次确认。用户授权"按设计判断决定"，3 项决策按推荐落地。ui-matrix 命中区断言全过、离屏截图目视复核（图标语义正确无重叠）；拖拽落地复用 test_vmlistmodel 覆盖。**行为变化**：整行拖拽禁用后，拖入文件夹归类也改从手柄区发起（MIME 与落点逻辑不变，归类功能不丢）。全量 ctest 47/50（含 B3 相关 ui-matrix/hidpi/vmlistmodel 全过）；失败为 appconfig/libvirtwrite（既有环境性）与 isolibrary（环境性 mtime 排序断言，测试目标只含 base/isolibrary.cpp，与 B3 零关系）。详见 `design/KVM助手-B3行内交互分区稿.md` §10 与规划 B3。

> **1.2.6（2026-12-10，UI 重做 B5 存储与 ISO 库）**：存储池加搜索/按名称或可用容量排序/★收藏置顶（QSettings 持久化 `storage/favoritePools`），主从布局保留；ISO 库加搜索/来源筛选（全部/池内/收藏）/按最近使用或名称或大小排序/★收藏（QSettings `iso/favorites`）。两页选中项改为按 UserRole 找回（存储按 pool.name、ISO 按 m_entries 索引），修正过滤排序后行号错位隐患。源码级断言 `storage-iso-view` 16 checks 全过。**范围说明**：ISO 未做严格"左侧池列表+右侧卷详情"主从（ISO 来源不止池，含目录扫描/下载），改用来源筛选下拉实现等价的"选来源看列表"组织方式。详见 `design/KVM助手-UI未达成项重做规划.md` B5。

> **1.2.5（2026-12-10，UI 重做 B2 环境管家）**：九张检测卡压缩为紧凑卡（标题与状态同行、去 112px 固定高、收紧内边距，详情/指引信息保留）；入口按钮分主要（安装/修复）/次要（检查升级/镜像源/修复包）/危险（卸载）三级，卸载用危险色令牌并接 `DGuiApplicationHelper::themeTypeChanged` 随主题切换亮(#c62828)/暗(#fa8b8b)色，主要/次要保持系统默认外观避免禁用态误显示。ui-matrix 增加卡片压缩、三级分组、危险色令牌断言，全过。离屏截图 `evidence/M1/ui/M1_env_scale*.png` 已目视复核（紧凑、分级清晰）。详见 `design/KVM助手-UI未达成项重做规划.md` B2。

> **1.2.4（2026-12-09，UI 重做 B1 启动黑闪修复）**：`src/main.cpp` 加入轻量 `QSplashScreen`（产品图标 + 产品名 + "正在准备环境…"，浅底，构建重 UI 前 show），接 `LibvirtService::snapshotReady` 后再 0 tick 收起画面并显示主窗（等 modelReset 重绘落地），3 秒超时兜底 + bool 防重入；替代原 `singleShot(0)` 假修复。新增 `tests/test_startup_sequence.cpp`（10 checks，源码级断言锁定 splash.show 在 libvirt.start 之前、finish 在 show 之前、超时兜底与防重入存在、旧假修复已移除）。离屏启动不卡死、`--version` 路径不受影响；全量 ctest 47/49（含新增 startup-sequence 全过，仅 appconfig/libvirtwrite 环境性失败）。splash 为瞬态，真机稳定截图未取到，以源码断言 + 离屏冒烟作证据。详见 `design/KVM助手-UI未达成项重做规划.md` B1。

> **1.2.3（2026-12-09，UI 重做 B0 令牌底座）**：`src/base/uitokens.*` 扩充为亮/暗双主题语义令牌（文字三级、品牌/语义色、四级表面、徽章底色、间距/圆角），旧两色 API 返回值不变；新增 WCAG 2.1 对比度计算与实测——`tests/test_uitokens.cpp` 91 checks（72 组组合断言）全过，最低 4.56:1，报告 `evidence/P2/contrast/CONTRAST.md`。实测发现提案 6 处亮色 + 2 处暗色令牌不达 4.5:1，已就地加深/提亮（色相不变）。本批次只加令牌与测试、未改任何页面样式（零视觉回归），供 B2/B3 起逐步套用。全量 ctest 46/48（含新增 uitokens 全过，仍仅 appconfig/libvirtwrite 环境性失败）。详见 `design/KVM助手-UI未达成项重做规划.md` B0。

> **1.2.2（2026-12-09，小行为变更）**：将「单窗口标签页模式」默认从关闭改为开启——`resources/config/io.github.kvmassistant.settings.json` 的 `tabbedViewerMode.value` 与 `src/base/appconfig.cpp` 的代码回退值同步改为 `true`；`test_ui_matrix.cpp` 的标签栏可见性断言改为跟随配置值，不再写死默认关闭。**仅影响未写入过该键的用户**；已手动切换过的设备因 DConfig 用户值优先仍保持原选择，需在设置里重开或清除该键。未打包（发布说明占位 SHA-256）。同轮审计结论：`design/KVM助手-UI改版设计提案.html` v1.6 自述「P0/P1/P2 全部落地」与代码不符——启动黑闪未真正实现、列表行内操作/拖拽手柄/危险色/常用分类缺失、更多菜单仍逐项弹窗、QSS 令牌仅两色试点、对比度无实测证据；用户观感「没达成」有代码依据。详见 `.workbuddy/memory/2026-12-09.md`。

> E1/E2/E3/E4 结论：真实 deepin 25.3 ISO 创建（T-06）后，E2 完成换盘 guest 识别、CAD 触发重启、UEFI managed save 恢复保持内存与 NVRAM、双域批量启停/强制断电/重启、真实 DHCP 租约 IP；E3 完成一键加盘（guest 见 vdb）、自定义目录池端到端、0600 ISO 拖拽导入与清理只删池卷；E4 完成 virt-manager 5.0 双向共存与 `/dev/kvm` 缺失故障注入 UI 引导。证据见 `evidence/M2/T-*_V1验证记录.md`、`evidence/M1/T-32a_V1验证记录.md`、`evidence/M1/T-34_V1验证记录.md`。

> **1.2.0 UI 改版（2026-12-08 ~ 12-09，P0/P1/P2 全部落地）**：列表页改为「文件夹侧栏 + 卡片式行 + 详情栏」三栏，支持拖拽重排与跨文件夹归类（JSON 持久化）；新增可回退的单窗口标签页模式（`tabbedViewerMode`，默认关闭）；配置页横向标签改为左侧导航；状态徽章、响应式三档、无障碍对比度（次要文字 4.71:1、错误红 5.34:1）均已实测。真机 X11 亮/暗复核见 `evidence/P2/theme/`。安装包 `kvm-assistant_1.2.0-1_amd64.deb`，SHA-256 `852519f1…87ee35`，见 `evidence/G5/`。

---

## 1. 已经完成的（按阶段）

| 阶段 | 状态 | 主要内容 |
|---|---|---|
| P0 前置门（G0） | 通过 | 7 项前置闭环；桥接灰置（一期只做 NAT）；GPL-3.0-or-later；pkexec + D-Bus 双路线 |
| M0 骨架（G1） | 通过（待签字） | CMake/Qt6/DTK6、三页壳、DConfig、翻译、debian、单实例、亮暗截图、lintian 0E/0I |
| M1 环境管家（G2） | 用户判定已完成 | 九卡检测、PackageKit 封装、setup-helper/polkit、S0~S6 状态机、一键安装/续装/修复/卸载、版本检测与受控升级、镜像探测换源、ISO URL 下载、aria2 预取 |
| M2 虚拟机基础 | 实现完成，G3 门评审中（11/13 通过，T-12 能力层、T-27 受限） | XmlBuilder、能力表、ViewerLauncher、LibvirtService 线程/事件/重连、生命周期写操作、创建向导 4 步、静默导入、U1 容量式建盘、打开显示；E1~E3 已验证创建、换盘、保存恢复（含放弃保存）、批量启停、IP、加盘、自定义存储、拖拽 ISO、UEFI 重命名预置灰；T-07 已用产品向导创建 Win11 并通过安装器硬件检查 |
| M3a 配置中心 | 实现完成，端到端 10/10 通过（T-09/10/11/13/14/15/28/29/30/31） | 六标签详情、扩容门控、快照、迁移、克隆（含 UEFI nvram 独立文件）、备份导出/导入恢复、ISO 库导入与启动、日志查看、错误本地化；0.5.0-35 修复 UEFI 详情解析、ISO 导入崩溃、启动失败仍拉起查看器 |
| M3b 网络 | 实现完成，端到端 1/1 通过（T-38） | NAT 一键接入 + IP 直显；V1 内 guest 实际上网与 DHCP 租约一致；**Host-Only（hostonly0，VMware VMnet1 等价）一键接入，双网卡租约 IP 分列，guest 经该网卡不能上外网**；桥接入口灰置并说明（二期） |
| M4 上架打磨 | **已结项（G4 有条件通过 2026-12-06）** | T-20 0.5.0-37 干净安装/启动即用/卸载；T-19 真实 libvirtd 断线中文错误与自动重连；T-32b 0.4.0-1→0.5.0-37 升级与 schema/截断 JSON 容错；T-17 X11 亮/暗四页视觉与 T-18 1.75 模拟缩放布局（受限项已签认）；发布材料 5 项转 G5/上架前清单 |
| 1.2.0 UI 改版（P0/P1/P2） | **已落地（2026-12-09）** | P0 启动黑闪/双图标/双设置入口清理、更多菜单、ISO 详情文本流、强制关机重启入口；P1 列表改版（文件夹分组、拖拽排序、卡片式行、状态徽章、详情栏三态、响应式三档、单窗口标签页）；P2 配置页左侧导航、QSS 令牌收敛、无障碍对比度校验；设计稿 v1.6 |

### 1.1 M1 收口明细（G2）

- 端到端通过：T-01（V1 内一键安装九卡全绿）、T-02（重启后断点续装幂等）、T-03（停服务/停网络/删组后一键修复）、T-04（卸载保留磁盘）、T-05（彻底删除 + 清配置）、T-16（apt 忙友好提示不抢锁）、T-32a（virt-manager 共存双向操作）、T-33（应用内修复 dpkg 半配置）、T-34（V1 内 `/dev/kvm` 缺失故障注入与恢复）、T-35（有 virt-manager 消费者时保留服务与组）。
- 方案功能批次 M1-⑧~⑯ 全部落地，其中 M1-⑭⑮⑯（换源、ISO URL 下载、aria2 预取）在 V1 端到端通过。
- 已知遗留体验问题：修复成功提示仍附带「另有需手动处理的项」；修复后卡片需手动「重新检测」才转绿；预取只显示状态文字、无百分比。
- E1 异常：文件选择器直接粘贴含空格路径会截断（路径补全可正常选择）；应用日志出现非致命「无法写入数据：断开的管道」，创建/导入/开机/显示均未受影响，根因待查。

### 1.2 最近两个批次

1. **E1 / T-06 创建链路**：在 V1 内用真实 deepin 25.3 ISO 走 Linux 模板完成 BIOS+virtio 创建，ISO 导入 default 池、自动开机、virt-viewer 自动打开进入安装器，运行态双击重新打开显示；中文/空格路径补充复验通过，测试资产已清理。
2. **V3 创建链路**：在 V1 内用 Windows 10 + UEFI + 占位可引导 ISO 走通「ISO 导入 → define → 自动开机 → 列表运行中」，修复两处真实缺陷（ISO 导入 100% 时 `domainCreated` 重入导致进度框空指针崩溃；列表空态不随模型刷新）。
3. **aria2 加速扩展**：M1-⑯ 让安装/升级前经 `apt-prefetch` 预取 .deb（默认关闭，第 7 个 DConfig 键 `downloadAccelerate`）；同时修复 aria2 1.37 的 `addUri` 参数形态缺陷（`uris` 必须为字符串数组）。
4. **E2 生命周期 guest 级（2026-12-05）**：T-22 换盘后 guest `blkid` 识别 `M2TESTDATA`；T-23 CAD 后 `boot_id` 变化；T-24 UEFI managed save 恢复后 `boot_id`/uptime/`efibootmgr` 全保持（discard 未单独验、TPM 环境不支持）；T-25 批量启动/关机、强制断电、重启均按预期；T-26 IP 与 `net-dhcp-leases` 一致；T-27 设备与 vdagent 在位但客机无桌面，剪贴板/指针受限。
5. **E3 列表与磁盘（2026-12-05）**：T-36 加盘后 guest `lsblk` 见 `vdb 1G`；T-08 `/var/tmp` 自定义目录池建卷并运行（home 0750 被向导拒绝）；T-37 0600 ISO 拖拽静默导入并换盘，清理只删池卷保留原文件。
6. **E4 M1 尾巴（2026-12-05）**：T-32a 装 virt-manager 5.0 后双方列表一致、双向暂停/恢复互相同步；T-34 在 V1 内改名 `/dev/kvm` 后 UI 显示「需处理 + 透传/嵌套」文案，恢复后九卡全绿。
7. **本轮修复的 3 处缺陷**：0.5.0-30 列表 3 秒刷新清空选中（modelReset 后恢复）；0.5.0-31 向导新建目录尚未创建时误判「空间不足」；0.5.0-32 ISO 库清理候选缺 `modified` 导致恒为空。全量 ctest 44/44。
8. **G3 前补验（2026-12-05）**：T-24「放弃保存」在真实 managed save 上验证（`管理的保存 是→否`，域定义保留）；T-21 真实 UEFI 域（pflash+OVMF）在列表页「重命名」已预置灰并提示，同屏 BIOS 域保留可用（0.5.0-33）。
9. **T-07 端到端（2026-12-05）**：Win11 26H2 ISO 校验通过；普通 OVMF 被安装器拒绝（「必须支持安全启动」），0.5.0-36 改 secboot OVMF + SMM；在 Date 盘建 `m4-test-win11-pool`（99 GiB）后，产品向导完成创建，虚拟机进入安装器并通过检查、识别 64.0 GB SATA 盘，VGA 渲染正常 → B17 定稿 VGA。证据 `evidence/M2/ui/T07_E2E_*.png`、`evidence/M2/T07_E2E_domain.xml`。
10. **T-38 Host-Only 扩展（2026-12-05，0.5.0-37）**：新增 `hostonly0` 隔离网络（`forward mode='none'`，virbr1=192.168.150.1/24，网段冲突自动避让）与网络页入口；V1 内 guest 取得 192.168.150.58，可与宿主双向 ping，经该网卡访问公网 100% 失败；详情页按 MAC 分列 default/hostonly0 租约 IP。期间修复运行中 q35 热插第二块网卡报「没有更多可用 PCI 插槽」：QEMU 不支持热插 pcie-root-port，现降级只写配置并提示「关机重启后生效」，NAT/仅主机/添加网卡三条路径统一处理。全量 ctest 44/44。证据 `evidence/M3b/T-38_HostOnly_验证记录.md`、`ui/T38_HostOnly_*.png`、`T-38_HostOnly_*.log`。
11. **M4-B 三项端到端（2026-12-05）**：V1 内 `dpkg -P` 旧包后安装 0.5.0-37，启动九卡全绿、卸载无残留（T-20）；应用打开时停止 libvirtd 及 socket 单元，环境页与虚拟机页显示中文连接错误、按钮禁用，重启后约 20 秒自动重连（T-19）；0.5.0-37 降级 0.4.0-1 再升级回 0.5.0-37，旧状态文件正常读取，注入 `schemaVersion=999` 与截断 JSON 均不崩溃并丢弃（T-32b）。全量 ctest 44/44。证据 `evidence/M4/M4-B_验证记录.md`、`ui/T19_*.png`、`ui/T20_installed_app.png`、`ui/T32b_*.png`。

---

## 2. 当前正在做的

**G5 / 上架前发布材料（G4 已于 2026-12-06 有条件通过）**：M4 五项已结项（T-19/T-20/T-32b 端到端，T-17/T-18 受限已签认）；以下 5 项为 G4 放行条件，须在上架前完成。

| 待办项 | 说明 | 状态 |
|---|---|---|
| DCI 亮暗图标 | 品牌色 SVG/hicolor PNG/DCI 双态，已接入 desktop 与标题栏；V1 亮/暗启动器实测 | **已完成（2026-12-06）** |
| appId 定稿 | 定稿 `io.github.kvmassistant`；polkit 保持 `org.kvmassistant.*` 安全域 | **已完成（2026-12-06）** |
| man page | `kvm-assistant(1)` 已入库并安装，lintian 0E/0I/0W | **已完成（2026-12-06）** |
| 商店材料 | 文案、3 张 1.75 缩放截图、隐私声明已成文 | **已完成（2026-12-06）** |

**G4 条件清单 5/5 全部闭环**（i18n、DCI 图标与 appId、man page、helper/polkit 预审、商店材料）。**G5 收尾已完成（2026-12-06）**：版本 `1.0.0-1`，`ctest` 44/44、lintian 0E/0I/0W，V1 安装/关于页版本/man/卸载验证通过；发布说明与商店材料就位，待用户签 G5 发布评审。
| helper/polkit 预审材料 | 单 action、11 项白名单、审计与授权证据已成文 | **已完成（2026-12-06）** |
| i18n 全量 | 源文案中文，`lupdate`/`lrelease` 318/318 已过；英文界面非本期目标 | 已完成 |

---

## 3. 即将要做的（建议顺序）

1. **E2/E3/E4 已完成**：T-22/T-23/T-24（UEFI 保存恢复 + 放弃保存）/T-25/T-26/T-36/T-37/T-08/T-21、T-32a/T-34 均已归档（T-27 受限）。
2. **收口动作**：全量 `ctest` 已过（44/44），证据与矩阵 v1.51/计划 v1.6 已更新；修复单独 commit（0.5.0-30~33）。
3. **T-07 已完成（2026-12-05）**：Win11 26H2 ISO 校验通过；0.5.0-36 将 Win11 模板改为 secboot OVMF + SMM（普通 OVMF 会被安装器拒绝）；随后在 Date 盘建 `m4-test-win11-pool`（99 GiB），产品向导端到端创建 `m4-test-win11`，安装器通过硬件检查并识别 64.0 GB SATA 磁盘，B17 定稿 VGA。测试域/池/ISO 副本已清理。
4. **G3 门评审已签字（2026-12-05）**：用户接受 T-07/T-12/T-27 三项受限，G3 有条件通过；M3a-A 已完成 6 项端到端（T-09/10/11/14/15/28），期间修复计算冷配置重启与快照状态守卫两处缺陷（0.5.0-34），证据见 `evidence/M3a/M3a-A_T-09_T-10_T-11_T-14_T-15_T-28_V1验证记录.md`。
5. **M3a-B 已完成（2026-12-05）**：T-13/29/30/31 端到端通过，M3a 收口 10/10；期间修复 UEFI 详情解析、ISO 导入 100% 崩溃、缺盘错误映射、启动失败仍拉起 virt-viewer 四处问题（0.5.0-35），证据见 `evidence/M3a/M3a-B_T-13_T-29_T-30_T-31_V1验证记录.md`。下一阶段为 M3b（T-38）与 G4a/G4 门评审。
6. **M3b T-38 已完成（2026-12-05）**：V1 内 guest 实际访问公网（ping/DNS/curl 200）成功；guest `192.168.122.195` 与 `virsh net-dhcp-leases` 的 IP/MAC/主机名一致；应用列表与详情页直显 IP，一键 NAT 幂等；桥接按钮灰置并直接说明「宿主仅有无线网卡」（lspci 仅 Wi-Fi AX201）；polkit 保持 2 个触点；全量 ctest 44/44。证据 `evidence/M3b/T-38_验证记录.md`、`evidence/M3b/ui/T38_*.png`、`evidence/M3b/T-38_*.log`。
7. **Host-Only 扩展与 G4a 正式评审（2026-12-05）**：新增 `hostonly0` 隔离网络与网络页入口，V1 内完成双网卡 IP、宿主双向互通、外网隔离实测；修复 q35 运行态热插第二块网卡无 PCIe 插槽的真实缺陷（降级写配置并提示重启）；**G4a 已于 2026-12-05 经用户签字通过**，记录 `evidence/G4a_正式评审_2026-12-05.md`，覆盖 M3a 10/10 与 M3b 1/1。下一步为 M4 上架打磨与 G4 总门评审。
8. **M4-B 已完成（2026-12-05）**：T-20/T-19/T-32b 端到端通过（详见 §1.2 第 11 条），矩阵 v1.59、总 35/39。
9. **M4-C 已完成（2026-12-05）**：T-17 X11 亮/暗各 4 页截图、T-18 1920×1200+`QT_SCALE_FACTOR=1.75` 四类界面验收，均无样式破损/截断；暗色经应用级 `themeType=2` 与 AM 启动取得，Wayland 与真实 1.75 DPR 会话受 V1 限制；设置对话框复选框指示器在模拟缩放下黑块，DCheckBox 试验更差已回退（无代码变更）。矩阵 v1.60，T-17/T-18 记受限通过待 G4 签认；证据 `evidence/M4/M4-C_T17_T18_V1验证记录.md`、`evidence/M4/ui/T17_*.png`、`T18_*.png`。**2026-12-06 用户签认 T-17/T-18 受限范围**（`evidence/M4/T-17_T-18_受限范围签认_2026-12-06.md`），矩阵升 v1.61；**G4 总门同日经用户签字有条件通过**（`evidence/G4_总门评审_2026-12-06.md`，矩阵 v1.62），M4 结项；下一步按 §2 清单推进 DCI 图标、appId、man page、商店材料与 helper/polkit 预审。
10. **G5-A 发布材料（2026-12-06，0.5.0-38）**：DCI 亮暗图标与 appId 定稿完成。新增品牌色应用图标（亮/暗 SVG、hicolor 48/64/128/scalable、DCI 16~512×双态×1/2/3），desktop `Icon=io.github.kvmassistant`，标题栏与产品图标接入；V1 亮/暗启动器实测 DCI 双态生效，卸载无残留；ctest 44/44、lintian 0E/0I/1W。证据 `evidence/M4/G5-A_图标与appId定稿_验证记录.md`、`ui/G5_icon_light.png`、`ui/G5_launcher.png`、`ui/G5_launcher_dark.png`、`ui/G5_dci_light_dark.png`。G4 剩余清单 3 项：man page、商店材料与隐私声明、helper/polkit 预审。
11. **G5-B man page（2026-12-06，0.5.0-39）**：新增 `kvm-assistant(1)`（英文 groff，含选项/文件/环境/许可），经 CMake 安装到 man1；V1 内 `man --where` 与首屏渲染通过；lintian `no-manual-page` 消除，达 **0E/0I/0W**；ctest 44/44。证据 `evidence/M4/G5-B_manpage与lintian清零_验证记录.md`、`G5B_man_render.log`、`deb/G5B_lintian.log`。G4 剩余清单 2 项：商店材料与隐私声明、helper/polkit 预审。
12. **G5-C helper/polkit 预审（2026-12-06）**：材料成文 `evidence/G5-C_helper_polkit_预审材料_2026-12-06.md`——单 action `org.kvmassistant.setup-helper.exec`（`auth_admin_keep`）、11 项白名单操作 + `bridge-ctl` 拒绝、kvm 组件 6 包白名单、固定路径、argv 直传、ALLOW/DENY 审计；附 helper 108 checks 与 T-01/T-04/T-05/T-16/T-30/T-33/T-35/T-38 证据；5 条低风险建议。G4 剩余清单 1 项：商店材料与隐私声明。
13. **G5-D 商店材料（2026-12-06）**：`store/商店文案.md`（简介/详细描述/亮点/系统要求/截图说明/关键词）、`store/隐私声明.md`（不收集数据、本地数据清单与删除方式、四类网络访问、polkit 权限与审计、第三方组件）、`store/screenshots/`（01 环境检测、02 虚拟机管理、03 虚拟机配置，1.75 缩放 1680×1120/1575×1085）。截图在 V1 内用 0.5.0-39 采集，演示域 `deepin-25.3` 与磁盘已删除、包已卸载、分辨率复位。**G4 条件清单 5/5 闭环**，进入 G5/v1.0.0 发布流程。
14. **G5 收尾（2026-12-06，1.0.0-1）**：版本 bump（CMake/关于页、changelog、man page、商店文案与隐私声明），新增 `store/发布说明_1.0.0.md` 与 `evidence/G5_正式发布评审_2026-12-06.md`；最终包 `evidence/G5/kvm-assistant_1.0.0-1_amd64.deb`（SHA-256 `d6f64efb…8ff6b`）。终检：`ctest` 44/44（串行；并行时 orchestrator 会触发沙箱临时文件误报，串行通过）、lintian **0E/0I/0W**；V1 安装显示 `1.0.0-1`、关于页版本 1.0.0（`evidence/G5/ui/G5_about_1.0.0.png`）、man 定位与首屏正常、卸载无残留。证据 `evidence/G5/`（ctest/lintian/build/install/man/uninstall 日志与 SHA256SUMS）。待用户签 G5。

---

## 4. 后续阶段计划

### N2：M3a 端到端（G4a 正式评审）

已完成（10/10）：T-09 guest 内分区/文件系统扩展；T-10 关机态迁移（快照保留、旧卷删除）；T-11 快照 GUI 创建/回滚/删除；T-13 UEFI nvram 克隆；T-14 guest 重启后资源可见；T-15 guest 网卡识别/自启/实际引导；T-28 fstrim 后宿主占用下降；T-29 ISO 库导入后启动；T-30 真实 pkexec 日志读取；T-31 真实错误中文映射与原文保留。证据分见 `evidence/M3a/M3a-A_*.md` 与 `evidence/M3a/M3a-B_*.md`，可进入 G4a 正式评审判定。

### N3：M3b 端到端（G4）

已完成（1/1）：T-38 guest 实际上网 + DHCP 租约核对；桥接入口灰置文案与原因复核；polkit 触点保持 2 个。证据见 `evidence/M3b/T-38_验证记录.md`、`evidence/M3b/ui/T38_*.png`、`evidence/M3b/T-38_*.log`，可进入 G4 正式评审判定。

### N4：M4 上架打磨（G5 → v1.0.0）

- 视觉：T-17 亮/暗 × X11/Wayland 四组合（**当前只有 X11，需 Wayland 会话**）；T-18 真实 1.75 DPR 人眼验收。
- 故障：**T-19 已端到端通过**（V1 内停 libvirtd + socket 单元，中文错误与自动重连，2026-12-05）；**T-32b 已端到端通过**（0.4.0-1↔0.5.0-37 升级与 schema/截断 JSON 容错）。
- 发布：i18n 全量、DCI 亮暗图标、错误/空态补全、lintian 清洁 + man page、**appId 由占位 `io.github.kvmassistant` 替换**、商店材料与隐私声明、helper/polkit 预审材料。
- 版本 bump 到 v0.3.0（G3）→ v0.4.0（G4）→ v1.0.0（G5），并做门评审签字。

---

## 5. 环境情况（已实测）

### 5.1 宿主

| 项 | 值 |
|---|---|
| 系统 | deepin 25（amd64），内核加载 `kvm_intel`，`nested=Y` |
| CPU/内存 | 8 vCPU / 15 GiB（可用约 9 GiB） |
| 磁盘 | `/` 剩 49G；`/var`（数据盘）79G 剩约 29G；`/media/Another/Date` 317G 剩约 100G（测试时在此建池，qemu 经 ACL `user:libvirt-qemu:--x` 可穿越 `/media/Another`） |
| 会话 | X11，`DISPLAY=:0`，无 Wayland |
| 权限 | 当前用户 `Another` 已在 `libvirt`、`kvm` 组；`libvirtd` active |
| `/dev/kvm` | 存在，`crw-rw----+ root kvm` |
| 连接 URI | 固定 `qemu:///system` |

### 5.2 虚拟机

| 名称 | 状态 | 用途 | 说明 |
|---|---|---|---|
| `m4-test-v1`（简称 V1） | 运行中（2026-12-05） | **唯一测试 VM**，M1~M4 端到端验证载体 | deepin 25.3；BIOS（`pc-q35-8.2`，非 UEFI）；2 vCPU；6 GiB；磁盘 64 GiB；光驱 `m1-deb10.iso`；virtio 网卡接 `default`（IP `192.168.122.195`）；VNC 仅监听 `127.0.0.1`；M4-B 验证后已卸载包内测试安装 |
| `linux2022` | 关闭 | **用户生产机，禁止启动/修改/删除** | 任何测试不得触碰 |

V1 磁盘与池：

- 域磁盘：`/media/Another/Date/m4-test-v1/m4-test-v1.qcow2`
- 存储池 `m4-test-v1-pool` → `/media/Another/Date/m4-test-v1`（活动，不自动启动；目录属 qemu，宿主普通用户无读权限，属正常）

### 5.3 V1 登录信息

| 项 | 值 |
|---|---|
| 用户名 | `m4tes` |
| 密码 | `123456` |
| sudo | 同密码 `123456`（如 V1 内未改） |
| 图形 | LightDM 登录界面 |
| 网络 | NAT（`default` 网络，`virbr0`） |

> 该密码是此前按要求重置后的结果，T-02 重启验证即用 `m4tes/123456` 登录，已确认可用。E1 为远程取证再次安装了 `openssh-server`；临时公钥已清理，但卸载该包的命令被安全策略拦截，当前 V1 仍保留 `openssh-server`。下次具备交互授权时再卸载并清理。

### 5.4 存储池 / 网络

| 类型 | 名称 | 状态 | 路径/说明 |
|---|---|---|---|
| 池 | `default` | 活动 + 自启 | 目前为空，测试创建默认落这里 |
| 池 | `pool` | 活动 + 自启 | `new.qcow2` → `/media/Another/Date/软件/系统镜像/虚拟机/new.qcow2`，**只读引用** |
| 池 | `系统镜像` | 活动 + 自启 | 用户 ISO 库：deepin 25.3、openEuler 24.03、ubuntu 26.04、UOS 20、Win7、XP 等，**只读引用，导入须复制到测试池** |
| 池 | `m4-test-v1-pool` | 活动，不自启 | 测试专用 |
| 网络 | `default` | 活动 + 自启 | NAT，`192.168.122.0/24` |

### 5.5 怎么用

```bash
# 启动 V1
virsh -c qemu:///system start m4-test-v1

# 取 IP（开机后等 20~60s；lease 查不到时用 agent）
virsh -c qemu:///system domifaddr m4-test-v1 --source lease
virsh -c qemu:///system domifaddr m4-test-v1 --source agent

# 打开图形界面（宿主已装 virt-viewer）
virt-viewer -c qemu:///system m4-test-v1 &

# 或走 VNC（仅本机）
virsh -c qemu:///system vncdisplay m4-test-v1

# 关机
virsh -c qemu:///system shutdown m4-test-v1
```

应用与测试：

```bash
# 编译（增量）
cmake --build build -j8

# 全量测试
ctest --test-dir build --output-on-failure

# 运行应用（宿主，X11 会话下）
./build/src/kvm-assistant

# 打 deb（建议在干净副本目录，避免污染仓库）
dpkg-buildpackage -b -us -uc -d
```

当前工作构建目录为 `build-1.4.1`（`build/` 的 CMakeCache 硬编码 `/media/Another/...` 旧源路径，不可复用）；1.4.1 全量构建 532/532 成功。最新 deb 产物 `evidence/deb/kvm-assistant_1.4.1-1_amd64.deb`（P3 lintian 清零后重打包，SHA-256 `114a452b…42eb117`，lintian 0E/0I/0W；同目录留档 1.4.0/1.3.6/1.3.5/1.3.1/1.3.0 包，其中 1.4.0/1.3.5/1.3.0 已 V1 T-20 端到端验证）。1.4.1 包完成包级验证，端到端装/卸待 V1 环境回填（见 `evidence/deb/T-20_1.4.1_宿主终端执行清单.md`）。宿主曾装有 1.4.0-1，V1 内曾装过多版用于验证；1.3.1 包尚未做 V1 安装端到端。

---

## 6. 硬约束（务必遵守）

1. 测试资产统一用 `m2-test-` / `m3-test-` / `m4-test-` 前缀，结束后清理域、池、卷。
2. 禁止对 `linux2022`、`pool`、`系统镜像` 做任何写操作；ISO 只读引用。
3. 不在宿主安装/卸载 KVM 组件，所有安装/卸载类验证只在 V1 内做。
4. 宿主 `/home/Another` 权限 `0750`，qemu 无法穿越，自定义存储位置不要用该路径下目录。
5. 本机 libvirt 9.10 已知缺陷：UEFI 域重命名时 nvram 路径不同步（产品已禁 UEFI 重命名）；不支持带 pflash 固件的运行态内部快照。
6. 子项证据不得冒充端到端通过；失败必须有断言/截图/日志。
7. libvirt 写操作走「专属工作线程 + 主线程门面」，事件循环自实现 poll/timer。

---

## 7. 待处理杂项

1. ~~**未提交内容**~~：已于 2026-12-09 处理——全部源码/文档提交为 `6e558e7`，发布产物与证据提交为 `780e316`；`rayburst-main/`、`.workbuddy/`、导出的会话记录已加入 `.gitignore`。工作区现为干净状态。
2. **后台打包任务失败**：一次 `dpkg-buildpackage -b -us -uc -d` 以 exit 2 结束，且 `/tmp/build29.log` 已不存在，无法定位原因；需要时重跑并在仓库外目录取证。
3. **矩阵统计偏差**：§0 与 §2 的 M1 端到端计数不一致（T-16），下次更新一并修正。
4. **一期缺口收尾计划**未登记 V3 批次（矩阵 v1.48 已记录），可补一行保持两文档一致。
5. **1.2.0 包的 lintian 为 0E/0I/3W**（`debug-suffix-not-dbg` ×1、`package-contains-timestamped-gzip` ×2）。原因是构建环境无 fakeroot 且 pkexec 非 setuid，只能在隔离副本加三条 debhelper override 绕过；**源工程 `debian/rules` 未改动**。要求 0W 时需在有 fakeroot 的环境用标准 rules 重打。
6. **1.2.0 真机功能验收已完成（2026-12-09）**：X11 真机、系统安装版 1.2.0，验证「文件夹归类 + 拖拽排序 + 重启持久化」与「单窗口标签页（双标签、切换置前、单标签关闭、全关自动隐藏）」均通过；记录见 `evidence/G6_1.2.0_acceptance/验收记录_1.2.0_真机功能验收_2026-12-09.md`。
    - **验收发现的 4 项已在 1.2.1 修掉并在真机复验**：新开显示接管当前标签（`ViewerTabBar::setSessions()` 改为识别本轮新增会话）、空文件夹空态文案按筛选区分、UUID 单行中部省略 + ToolTip、设置按钮点击后清除焦点。记录见 `evidence/G7_1.2.1_fix/修复验证记录_1.2.1_真机_2026-12-09.md`。回归 46/48（同基线，仅 `appconfig`/`libvirtwrite` 环境性失败）。
    - 受限未覆盖：Wayland 与真实 1.75 DPR（同 T-17/T-18 结论范围）、同时打开的显示 >2、跨文件夹拖拽的其它落点、创建流程自动开标签。
    - 验收产生的 `工作环境` 文件夹与 `m4-test-v1` 归属保留在组织结构文件中，用户可在应用内删除。
7. **测试失败项口径（2026-12-15 审计更正）**：`libvirtwrite`（qemu 属主）仍属环境性；但 `appconfig` 并非纯环境性——其断言 meta 恰为 7 键，而 meta 实际已有 8 键（1.2.2 加入 `tabbedViewerMode` 后测试未同步），已于 12-15 修正为 8 并补 `tabbedViewerMode` 默认值断言，同时用临时 `XDG_CONFIG_HOME` 隔离旧 DConfig 值以消除 `isoDirectory` 假失败。`createwizard` 上次失败系 `build/tests/kvm-assistant-test-createwizard` 为 0 字节损坏产物（非 `isolibrary`，也非环境问题）——该产物已在 P1 于 `build-1.4.1` 重编为 10.4MB 并通过测试。注意：在旧 build 目录直接运行会读到系统旧 meta 而提示 `value error key: tabbedViewerMode`，安装包内已带新 meta。
8. ~~**1.4.1 交互修复待复验（2026-12-15）**~~ **已完成（2026-12-15 P1）**：进度条补无百分比阶段反馈；用户组生效提示由「注销重登」改为「重启系统优先」（真实宿主重启后九卡全绿验证有效）；版本升至 1.4.1。已在具备完整工具链的会话真实全量构建（532/532）与 ctest（49/50，唯一失败为环境性 `libvirtwrite`），并产出经包级验证的 deb。详见 `KVM助手-P1验证报告_2026-12-15.md`、`store/发布说明_1.4.1.md`。
9. **P2 收尾（2026-12-15）**：G0 闸门未过，经用户决策回退「公开限制 + 签字」；T-12/T-27/T-17/T-18 维持既有结论不补端到端；T-20 只做 1.4.1（包级验证完成、端到端待 V1 环境回填）；1.4.1 G5 评审稿已起草待用户签字。详见 `KVM助手-P2收尾报告_2026-12-15.md`。
10. **P3（2026-12-15）**：用户全选 4 项，代码探查后收敛——仅做 lintian 1W 清零（隔离副本 `override_dh_strip` 删 debug 目录 + 修 PATH 顺序，源工程 rules 未改），1.4.1 重打包 SHA-256 `114a452b…42eb117`、lintian 0E/0I/0W；splash 淡入（已有 QSplashScreen+不黑闪时序，低收益）、全局 QSS（现按控件拼令牌串，引入反增复杂度）维持不做；桥接网络做不成（无网卡检测代码、bridge-ctl 白名单永久拒绝、宿主仅无线网卡），归档二期不可行。

---

## 8. 新会话开场提示（可直接粘贴）

> 项目在 `/media/Nano/Date1/AI-Date/WorkBuddy-Date/KVM虚拟机助手`（原 `/media/Another/...` 未挂载；当前 Agent 会话为容器，无 `/dev/kvm`/qemu 用户、V1 `192.168.122.195` 不可达、无法 sudo，编译类操作本轮已借完整工具链会话完成，KVM 端到端类操作仍需真实宿主/V1），先读 `KVM助手-项目进度与交接说明.md`、`KVM助手-验收追溯矩阵.md`（v1.73）、`KVM助手-一期缺口收尾计划.md`、`design/KVM助手-UI改版设计提案.html`（v1.6）。当前应用版本 `1.4.1-1`（已真实构建并打包，`evidence/deb/kvm-assistant_1.4.1-1_amd64.deb`；1.2.1 修复四体验问题、1.2.2 标签页默认开启、1.2.3 B0 令牌底座、1.2.4 B1 启动黑闪、1.2.5 B2 环境管家、1.2.6 B5 存储与 ISO 库、1.2.7 B3 行内操作、1.2.8 B4 详情与菜单收敛、1.2.9 B6 常用分组、1.3.0 B7 样式收敛、1.3.1 B3 遗留清理、1.3.2 重命名内联、1.3.3 配置页内嵌、1.3.4 ISO 库主从、1.3.5 换 ISO 页内选择、1.3.6 手柄拖拽真实环境修复，八批 UI 改版收官 + 降级收敛四项，1.3.0/1.3.5/1.4.0 已在 V1 通过 T-20；1.4.1 为进度条反馈+用户组重启提示修复，已构建打包+包级验证，端到端装/卸待 V1 回填），一期验收 35/39 端到端通过，G5 发布物已归档 `evidence/G5/`，1.4.1 评审稿 `evidence/G5_正式发布评审_1.4.1_2026-12-15.md` 待签字。P1/P2 全貌见 `KVM助手-P1验证报告_2026-12-15.md`、`KVM助手-P2收尾报告_2026-12-15.md`。UI 改版 P0/P1/P2 的主体已按八批落地（1.2.3→1.3.0），逐项审计的遗留降级/受限项见规划 §5 达成度盘点。测试虚拟机 `m4-test-v1`（BIOS，2C/6G，登录 `m4tes/123456`；当前本机不可达）。遵守：不碰 `linux2022` 与 `pool`/`系统镜像`，测试资产用 `m*-test-` 前缀并清理，子项证据不得记为端到端通过，每批结束跑全量 ctest 后单独提交。
