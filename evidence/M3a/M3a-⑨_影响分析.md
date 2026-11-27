# M3a-⑨ 影响分析：配置中心拖拽挂载 ISO

- 触发：M2-⑧ 受限归档后，按计划顺序执行 M3a-⑨（用户已授权实施）。
- 目标：详情页光驱区接受拖入单个 ISO；私有权限 ISO 静默导入池后直接挂载，失败保留原文件；ISO 库列表接受拖拽导入。

## 1. 现状核对

| 位置 | 现状 |
|---|---|
| `src/ui/vmdetailpage.cpp` `buildDiskTab()` | 磁盘表 + 添加/移除/弹出/插入按钮；`insertMedia()` 只弹文件对话框后 `changeMedia`，**不判断 qemu 是否可读**，私有权限 ISO 会在启动虚拟机时才失败 |
| `src/ui/vmdetailpage.cpp` `setPools()/beginCopy()/showCopyProgress()` | 已接收 `poolsReady` 与 `importProgress`，可直接复用导入进度对话框 |
| `src/base/wizardlogic.cpp` `needsImportForQemu()` | 已有「文件 other-read + 各级父目录 other-exec」判定 |
| `src/base/libvirtwriter.cpp` `importIsoToPool()` | 已实现卷创建/上传/清理，并**返回导入后的卷路径**（`importedPath`） |
| `src/base/libvirtworker.cpp` `ImportIso` | 调用了 `importIsoToPool`，但丢弃 `importedPath`，只回「已导入 ISO」；UI 无法得知卷路径 |
| `src/ui/isolibrarypage.cpp` | 只有「导入到池」按钮；无拖拽；`importSelected()` 内含进度对话框与确认流程 |
| `src/ui/wizard/createwizard.cpp` | 已有页面级 `dragEnterEvent/dropEvent`（仅过滤扩展名，无单文件/目录原因提示） |

## 2. 设计

### 2.1 纯逻辑：拖拽入口校验

`wizardlogic::dropIsoError(const QList<QUrl> &urls)` 返回空串表示可接受，否则返回面向用户的原因：

- 空列表 → 「未识别到拖入的文件」
- 多于一个 → 「一次只能拖入一个 ISO 文件」
- 非本地 URL → 「仅支持本地文件，不支持链接或网络位置」
- 目录 → 「请拖入 ISO 文件，而不是目录」
- 扩展名非 `.iso` → 「仅支持 .iso 镜像文件」
- 文件不存在 → 「文件不存在或不可读：…」

`dragEnter` 仅在通过校验时 `acceptProposedAction`；`drop` 校验失败时 `showResult(false, 原因)` 并在状态栏给出红字，不静默忽略。

### 2.2 导入完成回传

- `LibvirtWorker` 新增信号 `isoImported(bool ok, QString sourcePath, QString volumePath)`，在 `ImportIso` 分支带出 `importedPath`（失败为空）。
- `LibvirtService` 同名信号转发（`Qt::QueuedConnection`）。
- 详情页记录拖入的源路径，收到同源 `isoImported(ok, path, volume)` 时：成功 → `changeMedia(domain, volume)`；失败 → 不挂载（错误文案已由 `operationFinished`/`showResult` 展示），并清空待处理状态。

### 2.3 详情页（磁盘与存储标签）

- 磁盘页 `setAcceptDrops(true)`，`VmDetailPage::eventFilter` 处理 `DragEnter/DragMove/Drop`；磁盘表显式 `setAcceptDrops(false)`，避免视图吞掉事件。
- 校验顺序：拖拽合法性 → 详情报文是否已加载 → 是否存在 `device=="cdrom"` → `needsImportForQemu`。
- qemu 可读 → 直接 `changeMedia`；
- 私有权限 → 选池（优先 `AppConfig::poolDefault()`，其次 `default`，再次活动池/首个池）→ `beginCopy("正在准备安装镜像…")` → `importIso`；无可用池时明确报错。
- 挂载目标沿用 `changeMedia` 现有语义（更新光驱介质），不改域图形/总线配置。
- `VmDetailPage` 新增 `setAppConfig()`，由 `main.cpp` 注入（与其他页一致），仅用于读取默认池。

### 2.4 ISO 库页

- 页面 `setAcceptDrops(true)` + `dropEvent`：校验通过后对所选池执行导入；无池或未选池 → 状态栏报错。
- 抽出 `startImport(path)`，与原「导入到池」按钮共用进度对话框/取消逻辑；`recordRecent` 保留在按钮路径。
- 导入完成沿用现有 `showResult → refreshRequested` 刷新条目。

### 2.5 明确不做

- 不支持多文件批量拖拽、不支持从压缩包/网络位置拖入；
- 不自动删除源文件、不自动弹出光驱、不改域 XML 的光驱数量；
- 不改变「插入 ISO…」按钮原有文件对话框行为（本批只收拖拽路径）。

## 3. 文件级影响

| 文件 | 变更 |
|---|---|
| `src/base/wizardlogic.h/.cpp` | 新增 `dropIsoError()` |
| `src/base/libvirtworker.h/.cpp` | 新增 `isoImported` 信号并携带卷路径 |
| `src/base/libvirtservice.h/.cpp` | 转发 `isoImported` |
| `src/ui/vmdetailpage.h/.cpp` | 磁盘页拖拽、`eventFilter`、导入→挂载衔接、`setAppConfig` |
| `src/ui/isolibrarypage.h/.cpp` | 页面拖拽导入、`startImport()` 复用 |
| `src/main.cpp` | 详情页注入 `AppConfig`、连接 `isoImported` |
| `tests/test_wizardlogic.cpp` | 拖拽校验断言（单文件/多文件/目录/非 ISO/远程 URL） |
| `tests/test_vmdetailpage.cpp` | 磁盘页 `acceptDrops` 与 objectName 断言 |

## 4. 风险

| 风险 | 处理 |
|---|---|
| 拖拽落到表格视图被吞 | 磁盘表与 viewport 关闭 acceptDrops，由磁盘页接收 |
| 无光驱的域拖入 ISO | 状态栏提示「当前虚拟机没有光驱」，不隐式加设备 |
| 私有 ISO 导入失败/取消 | 源文件不动；`m_pendingDropIso` 清空，不挂载半成品；池内残留由导入实现自行删除 |
| 多域并发导入/进度互相串扰 | 详情页一次只保留一个待挂载源；进度对话框 WindowModal |
| 池选择与既有设置不一致 | 先读 `poolDefault`，再 `default`，再活动池；与 M1-⑧ 设置语义一致 |
| 运行中域挂载 | 沿用既有 `changeMedia` 行为，不新增重启提示（本批不扩范围） |
| V1 无法端到端 | V1 已卸载 KVM 组件且无嵌套虚拟化，无法建域；本批以单元 + 构建 + 代码评审归档，拖拽交互与真实挂载标注受限 |

## 5. 验证计划

1. `cmake --build build`，`ctest --test-dir build --output-on-failure` 全量（新增断言，不新增测试目标），日志入 `evidence/M3a/M3a-⑨_ctest.log`。
2. 单测：`wizardlogic` 新增拖拽校验；`vmdetailpage` 新增磁盘页拖放开关断言。
3. 受限说明：真实拖拽手势、私有 ISO 导入后挂载、ISO 库拖拽导入未做端到端（原因同 §4 末行），不记为通过。
4. 证据：`evidence/M3a/M3a-⑨_验证记录.md`；矩阵补注记（不新增 T 编号）；计划状态更新；提交。

## 6. 验收口径

- 方案 §2.3 / 计划 M3a-⑨；关联 T-37（私有 ISO 导入后可直接挂载）与 T-06（安装器可引导）。
- 「拖拽手势 + 真实导入 + 光驱 XML 指向池卷」端到端由后续 Track V 在可用环境补；本批只记单元/构建/代码评审子项。
