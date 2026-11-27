# M3a-⑪ 影响分析：导入恢复

- 触发：M3a-⑩ 备份导出归档后，用户授权新增并实施 M3a-⑪（范围经确认：恢复为新建虚拟机、入口在虚拟机列表页）。
- 目标：选择 M3a-⑩ 导出的备份目录，把磁盘复制到所选存储池，重写名称/UUID/MAC/nvram/磁盘路径后 define；支持进度与取消，失败清理。

## 1. 现状核对

| 位置 | 现状 |
|---|---|
| `src/base/exportlogic.h` | 已有 `diskSourcesFromXml()` 与导出命名规则，可复用于读取备份 `domain.xml` |
| `src/base/libvirtwriter.cpp` `createVolume()/importIsoToPool()` | 已有池内建卷 + 流上传 + 失败删卷写法 |
| `src/base/libvirtwriter.cpp` `cloneDomain()` | 已用 `domaincopy::rewriteForClone()` 重写名称/UUID/MAC/nvram/磁盘路径 |
| `src/base/libvirtwriter.cpp` `deleteVolumeByPath()` | 已用于迁移/克隆失败清理 |
| `src/base/domaincopy.{h,cpp}` | 提供 `nameError/newUuid/rewriteForClone` |
| `src/ui/vmlistpage.cpp` | 「新建」等工具栏动作；`operationFinished` 已驱动状态栏 |
| `src/main.cpp` | 列表页已连接 `operationFinished`；未接 `poolsReady/importProgress` |

## 2. 设计

### 2.1 纯逻辑（新增 `src/base/importlogic.h`，header-only）

- `inspectBackupDir(dir)`：要求存在可解析的 `domain.xml`（根为 `domain`、含 `<name>`）；按 XML 顺序把本地磁盘映射到 `<域名>-<序号>.qcow2`，缺失时回退为原文件名；任一缺失返回「备份缺少磁盘文件：…」。同时识别 UEFI（`<nvram>`/`pflash`）。
- `defaultRestoreName()`：`<原名>-restored`，冲突追加 `-2`、`-3`…
- `volumeName()`：池内卷名 `<新名>-disk<序号>.qcow2`，冲突追加后缀。
- `requiredGiB()` / `spaceError()`：空间预检；`spaceError` 按字节比较、以 GiB 展示。
- `qcow2VirtualSize()`：读取 qcow2 头（magic `QFI\xfb`，偏移 24 的 64 位大端虚拟容量）；非 qcow2 返回 0。

### 2.2 写操作 `libvirtwrite::importDomainBackup`

签名：

```cpp
bool importDomainBackup(const QString &backupDir, const QString &newName,
                        const QString &targetPoolName, const ProgressCallback &progress,
                        const CancelCheck &cancelled, QString *error);
```

流程：
1. `inspectBackupDir()` 校验；`domaincopy::nameError()` 校验新名称。
2. 打开 RW 连接，检查同名域；查找目标池并激活/刷新。
3. 按备份磁盘文件大小求和，与池 `available` 字节比较，不足即拒绝。
4. 逐盘：按 qcow2 头取虚拟容量（非 qcow2 用文件大小、格式 `raw`）→ `createVolume()` → `virStorageVolUpload` 流式上传（4 MiB，支持取消）→ 记录新卷路径。
5. `domaincopy::rewriteForClone()` 生成新 XML（新名称/UUID/MAC/nvram/磁盘路径），`virDomainDefineXML` 注册，不启动。
6. 取消/任一步失败：删除本次创建的全部池卷。

### 2.3 worker / service

- `WriteRequest::ImportBackup`：`name`=新名称、`arg`=备份目录、`description`=目标池；复用 `m_cancelCopy` 与 `importProgress`；成功消息「已导入恢复：<名称>」。
- `LibvirtService::importDomainBackup(backupDir, newName, targetPool)`。

### 2.4 列表页 UI

- 「新建」旁新增「导入…」；点击 → 选择备份目录 → `inspectBackupDir` 校验 → 对话框显示来源虚拟机/磁盘数，编辑新名称（默认 `<原名>-restored`）、选择目标池 → 进度对话框（可取消）→ `importDomainBackup`。
- `main.cpp` 将 `poolsReady` 注入列表页、`importProgress` 驱动进度框；操作结束由既有 `operationFinished` 关闭进度框并刷新列表。

### 2.5 明确不做

- 不覆盖同名虚拟机（名称冲突直接拒绝，可改新名称）。
- 不打包/解包 tar；不做增量恢复；不自动启动恢复后的虚拟机。
- 不修改备份源目录；不动宿主生产域/既有池/网络；不在宿主安装或卸载 KVM 组件。

## 3. 文件级影响

| 文件 | 变更 |
|---|---|
| `src/base/importlogic.h` | 新增纯逻辑（header-only） |
| `src/base/libvirtwriter.h/.cpp` | 新增 `importDomainBackup()` |
| `src/base/libvirtworker.h/.cpp` | `WriteRequest::ImportBackup` + 分支 |
| `src/base/libvirtservice.h/.cpp` | 新增 `importDomainBackup` slot |
| `src/ui/vmlistpage.h/.cpp` | 「导入…」动作、备份/名称/池对话框、进度与取消 |
| `src/main.cpp` | 列表页接 `poolsReady`、`importProgress` |
| `src/CMakeLists.txt` | 头文件加入源列表 |
| `tests/test_importlogic.cpp`、`tests/CMakeLists.txt` | 新增纯逻辑测试目标 |

## 4. 风险

| 风险 | 处理 |
|---|---|
| 备份目录不完整/XML 损坏 | `inspectBackupDir` 明确报错并列出缺失文件，不进入写流程 |
| 目标池空间不足 | 按备份文件字节数预检并拒绝 |
| 名称冲突 | 默认 `<原名>-restored`，冲突追加后缀；仍冲突则拒绝 |
| 中途取消/上传失败 | 删除本次创建的全部池卷，避免残留 |
| qcow2 容量识别失败 | 回退按文件大小创建 raw 卷，保证可恢复 |
| UEFI nvram 缺失 | `rewriteForClone` 指向新 nvram 路径；与克隆一致，README/导出侧已说明需补 nvram |
| V1 无法端到端 | V1 已卸载 KVM 组件且无嵌套虚拟化；本批以单元/构建/代码评审归档，真实恢复标注受限 |

## 5. 验证计划

1. `cmake --build build` 成功；全量 `ctest` 预期 39/39，日志 `evidence/M3a/M3a-⑪_ctest.log`。
2. 定向 `kvm-assistant-test-importlogic`：目录校验、映射与回退、默认名/卷名、空间、qcow2 头，日志 `M3a-⑪_unit-checks.log`。
3. 代码评审恢复链路与 UI 门控。
4. 归档验证记录、更新计划（新增 §M3a-⑪ 与状态表）、矩阵 v1.36、`debian/changelog`、提交。

## 6. 验收口径

- 备份目录 → 新虚拟机（新 UUID/MAC/磁盘路径）链路落地；构建与全量/定向测试通过；证据同步。
- 真实备份恢复端到端留待 Track V 在可用环境补验，本次不计为通过。
