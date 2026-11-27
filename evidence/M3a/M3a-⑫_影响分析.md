# M3a-⑫ 影响分析：链接克隆

- 触发：M3a-⑪ 导入恢复归档后，用户明确选择实施「链接克隆」（原为二期项，经决策纳入一期收尾）。
- 目标：保留现有全量克隆，另提供 qcow2 叠加盘链接克隆；新虚拟机与源虚拟机共享基础盘，创建快、不复制数据。

## 1. 现状核对

| 位置 | 现状 |
|---|---|
| `src/base/libvirtwriter.cpp` `cloneDomain()` | 已实现全量克隆：逐盘 `copyVolumeToPool` 字节复制 → `rewriteForClone` → define |
| `src/base/domaincopy.{h,cpp}` | 已提供 `nameError/newUuid/rewriteForClone`（名称/UUID/MAC/nvram/磁盘路径） |
| `src/base/libvirtworker.cpp` `CloneDomain` | 已有 `m_cancelCopy` + `importProgress` 模式 |
| `src/ui/vmdetailpage.cpp` `cloneDomain()` | 克隆对话框（新名称/目标池）+ 进度对话框 |
| `src/base/isolibrary.h` / `importlogic.h` | 已有卷名唯一化逻辑可复用（`importlogic::volumeName`） |
| 方案 §2.4.5 / 计划 | 链接克隆原列二期，不在本期范围 |

## 2. 设计

### 2.1 纯逻辑（新增 `src/base/clonelogic.h`，header-only）

- `supportedBackingFormat()` / `formatError()`：仅 qcow2/raw 基础盘可做叠加。
- `linkedVolumeXml(name, capacity, backingPath, backingFormat)`：生成 qcow2 目标 + `<backingStore>` 的卷 XML，XML 转义。
- `dependencyNote(sourceName)`：提示「删除源虚拟机或其磁盘会导致克隆无法启动」。

### 2.2 写操作 `libvirtwrite::cloneDomainLinked`

1. 名称校验、同名域检查；源域须关机（「请先关机再链接克隆」）。
2. 读关机态 XML → `fileDisks()`；目标池激活/刷新。
3. 逐盘：`virStorageVolLookupByPath` 取源卷容量/格式 → `virStorageVolCreateXML` 创建 qcow2 叠加卷（`backingStore` 指向源路径，不复制数据）→ 记录新路径。
4. `domaincopy::rewriteForClone` 重写名称/UUID/MAC/nvram/磁盘路径 → `virDomainDefineXML`（不启动）。
5. 取消/失败：删除本次创建的叠加卷。

### 2.3 worker / service

- `WriteRequest::CloneLinked`：复用 `m_cancelCopy` + `importProgress`；成功消息「已创建链接克隆：<名称>」。
- `LibvirtService::cloneDomainLinked(source, newName, targetPool)`。

### 2.4 详情页 UI

- 克隆对话框新增「链接克隆（快速，不复制磁盘）」勾选项；勾选时说明文字切换为依赖提示。
- 勾选 → `beginCopy("正在创建链接克隆…")` + `cloneDomainLinked`；不勾选保持原全量克隆。
- 关闭源域或删除源磁盘的风险由提示文案显式告知，不做自动预防。

### 2.5 明确不做

- 不做反向合并（blockcommit）、不自动搬迁/删除基础盘、不做快照链管理。
- 不改变全量克隆行为；不在宿主安装/卸载 KVM 组件，不触碰生产域。

## 3. 文件级影响

| 文件 | 变更 |
|---|---|
| `src/base/clonelogic.h` | 新增纯逻辑（header-only） |
| `src/base/libvirtwriter.h/.cpp` | 新增 `cloneDomainLinked()` |
| `src/base/libvirtworker.h/.cpp` | `WriteRequest::CloneLinked` + 分支 |
| `src/base/libvirtservice.h/.cpp` | 新增 `cloneDomainLinked` slot |
| `src/ui/vmdetailpage.cpp` | 克隆对话框链接克隆勾选项与分支 |
| `src/CMakeLists.txt` | 头文件加入源列表 |
| `tests/test_clonelogic.cpp`、`tests/CMakeLists.txt` | 新增纯逻辑测试目标 |

## 4. 风险

| 风险 | 处理 |
|---|---|
| 源磁盘被删除导致克隆损坏 | 对话框提示 + 文档说明；不自动删除基础盘 |
| 基础盘格式不支持 | 创建前 `formatError()` 拒绝，仅 qcow2/raw |
| libvirt 不支持 backingStore 建卷 | 创建失败时返回明确错误并清理已创建叠加卷；留待 Track V 实测确认 |
| 源域运行中克隆 | 关机前置拒绝 |
| 取消/失败残留叠加卷 | 删除本次创建的池卷 |
| V1 无法端到端 | V1 已卸载 KVM 组件且无嵌套虚拟化；本批以单元/构建/代码评审归档，真实克隆与依赖启动标注受限 |

## 5. 验证计划

1. `cmake --build build` 成功；全量 `ctest` 预期 40/40，日志 `evidence/M3a/M3a-⑫_ctest.log`。
2. 定向 `kvm-assistant-test-clonelogic`：格式校验、叠加卷 XML/转义、依赖提示，日志 `M3a-⑫_unit-checks.log`。
3. 代码评审克隆链路与 UI 勾选分支。
4. 归档验证记录、更新计划（§M3a-⑫ 与状态表、范围说明）、矩阵 v1.37、`debian/changelog`、提交。

## 6. 验收口径

- 链接克隆链路（叠加卷创建 → XML 重写 → define）落地；构建与全量/定向测试通过；证据同步。
- 真实叠加盘克隆、克隆机启动与源盘依赖行为留待 Track V 在可用环境补验，本次不计为通过。
