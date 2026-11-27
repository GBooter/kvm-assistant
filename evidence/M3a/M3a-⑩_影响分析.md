# M3a-⑩ 影响分析：备份导出

- 触发：M3a-⑨ 归档后，按计划顺序执行 M3a-⑩（用户已授权实施）。
- 目标：把指定虚拟机的全部本地磁盘卷流下载到用户目录，附 `domain.xml` 与 `README.txt`；支持进度与取消；失败/取消清理半成品。

## 1. 现状核对

| 位置 | 现状 |
|---|---|
| `src/base/libvirtwriter.cpp` `copyVolumeToPool()` | 已有 `virStorageVolDownload` + `virStreamRecv` + 取消/失败清理的成熟写法，可复用为导出 |
| `src/base/libvirtwriter.cpp` `fileDisks()` | 按 XML 顺序枚举 `device=disk` 且 `type=file` 的磁盘，含 `path` 与 `dev` |
| `src/base/libvirtworker.cpp` `MigrateDisks/CloneDomain/ImportIso` | 已有 `m_cancelCopy` + `importProgress` + `operationFinished` 模式 |
| `src/base/libvirtservice.cpp` `importIso()` | 构造 `WriteRequest` → `postWrite` 的薄门面写法 |
| `src/ui/vmdetailpage.cpp` `updateDiskActions()` | 以 `shutoff` 门控迁移/克隆；`beginCopy()/showCopyProgress()` 可直接复用 |
| `src/main.cpp` 详情页接线 | 已连接 `importProgress`、`operationFinished`，无需新增信号 |

## 2. 设计

### 2.1 纯逻辑（新增 `src/base/exportlogic.h`，header-only）

为避免给十余个已编译 `libvirtwriter.cpp` 的测试目标逐个追加源文件，纯函数以 `inline` 提供：

- `diskSourcesFromXml()`：只取 `disk@device=disk` 且 `type=file`，保持 XML 顺序，跳过光驱/网络盘。
- `exportFileName(domain, index, existing)`：`<域名>-<盘序>.qcow2`；路径分隔符替换为 `_`；重名追加 `-2`、`-3`…
- `requiredBytes()` / `hasEnoughSpace()`：allocation 求和与空间判定（等于可用即通过）。
- `cleanupTargets(ok, written)`：成功不清理；失败/取消返回全部已写文件（含半成品）。

### 2.2 写操作 `libvirtwrite::exportDomainDisks`

1. 目标目录必须已存在；`destDir` 非目录直接报错。
2. 关机前置：`virDomainIsActive==1` 拒绝「请先关机再备份导出」。
3. 读关机态 XML → `fileDisks()`；无本地磁盘报错。
4. 逐卷 `virStorageVolLookupByPath` + `virStorageVolGetInfo` 取 allocation（失败回退文件大小）。
5. 空间预检：`QStorageInfo(dest).bytesAvailable()` 与 allocation 之和比较，不足时报所需/可用 GiB。
6. 逐盘下载：`QFile` 只写 → `virStorageVolDownload` → 4 MiB 循环 `virStreamRecv`；整体进度 `(i*100+perDisk)/n`。
7. 取消/失败：`virStreamAbort`、关闭当前文件并删除本次全部已写文件。
8. 成功后写 `domain.xml`（关机态原文）与 `README.txt`（恢复步骤、UEFI nvram/BIOS 说明、qcow2 内部快照与宿主环境调整提示）；元数据写入失败同样清理全部磁盘文件。

### 2.3 worker / service

- `WriteRequest::ExportDisks`：复用 `m_cancelCopy` + `importProgress`；成功消息「已导出到：<目录>」。
- `LibvirtService::exportDomainDisks(name, destDir)`：只负责构造请求并投递。

### 2.4 详情页

- 磁盘页新增「备份导出…」按钮（objectName `exportDisks`），`m_detailLoaded && shutoff` 才启用。
- 点击 → `QFileDialog::getExistingDirectory` → `beginCopy("正在备份导出…")` → `exportDomainDisks`；取消接既有 `cancelCopy()`。

### 2.5 明确不做

- 不打包 tar/zip、不做链接克隆/增量备份；不自动改 `domain.xml` 路径、不自动 `virsh define`。
- 不动宿主生产域与既有池/网络；不在宿主安装或卸载 KVM 组件。

## 3. 文件级影响

| 文件 | 变更 |
|---|---|
| `src/base/exportlogic.h` | 新增纯逻辑（header-only） |
| `src/base/libvirtwriter.h/.cpp` | 新增 `exportDomainDisks()` 与 XML/README/清理 |
| `src/base/libvirtworker.h/.cpp` | `WriteRequest::ExportDisks` + 分支 |
| `src/base/libvirtservice.h/.cpp` | 新增 `exportDomainDisks` slot |
| `src/ui/vmdetailpage.h/.cpp` | 按钮、槽、关机门控、目录选择 |
| `src/CMakeLists.txt` | 头文件加入源列表 |
| `tests/test_exportlogic.cpp`、`tests/CMakeLists.txt` | 新增纯逻辑测试目标 |

## 4. 风险

| 风险 | 处理 |
|---|---|
| 目标目录空间不足 | 导出前按 allocation 之和预检并拒绝，提示所需/可用 |
| 中途取消/磁盘写失败 | 删除本次已写全部文件（含当前半成品），不留下不完整备份 |
| 重名覆盖既有备份 | 文件名自动追加 `-2`、`-3`…；`domain.xml`/`README.txt` 按约定同名覆盖 |
| 运行中导出数据不一致 | 仅允许关机态导出 |
| UEFI nvram 未包含 | README 明确说明需复制原 nvram 或重建固件变量 |
| V1 无法端到端 | V1 已卸载 KVM 组件且无嵌套虚拟化，无法建域；本批以单元/构建/代码评审归档，真实导出标注受限 |

## 5. 验证计划

1. `cmake --build build` 成功；全量 `ctest` 预期 38/38，日志 `evidence/M3a/M3a-⑩_ctest.log`。
2. 定向 `kvm-assistant-test-exportlogic`：枚举顺序/过滤、命名与重名、空间边界、清理决策，日志 `M3a-⑩_unit-checks.log`。
3. 代码评审导出链路与 UI 门控。
4. 归档验证记录、更新计划状态/矩阵版本/`debian/changelog`、提交。

## 6. 验收口径

- 计划 §M3a-⑩ 改动点落地；构建与全量/定向测试通过；证据同步。
- 「真实域导出 → 比对文件大小/qcow2 头 → 二次导出后缀」端到端留待 Track V 在可用环境补验，本次不计为通过。
