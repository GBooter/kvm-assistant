# M3a-⑩ 备份导出 — 实施规格

- 状态：待用户批准（批准后进入实施）
- 来源：`KVM助手-一期缺口收尾计划.md` §M3a-⑩（用户已授权实施该子项）
- 版本基线：kvm-assistant 0.5.0-18，全量 ctest 37/37
- 目标：把指定虚拟机的全部本地磁盘卷流下载到用户目录，附 `domain.xml` 与 `README.txt`；支持进度与取消；失败/取消清理半成品。

## 1. 现状核对（已读代码）

| 位置 | 现状 |
|---|---|
| [libvirtwriter.h](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/libvirtwriter.h) | 已有 `ProgressCallback`、`CancelCheck`、`RW_URI`、`cloneDomain/migrateDisks/importIsoToPool` |
| [libvirtwriter.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/libvirtwriter.cpp#L385-L520) | `copyVolumeToPool` 已示范 `virStorageVolDownload` + `virStreamRecv` + 取消/失败清理 |
| 同一文件 `fileDisks()` | 按 XML 顺序枚举 `device=disk` 且 `type=file` 的磁盘，含 `path` 与 `dev` |
| [libvirtworker.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/libvirtworker.cpp#L284-L351) | `MigrateDisks/CloneDomain/ImportIso` 已有 `m_cancelCopy` + `importProgress` + `operationFinished` 模式 |
| [libvirtservice.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/base/libvirtservice.cpp#L345-L352) | `importIso` 为“构造 WriteRequest → postWrite”模式 |
| [vmdetailpage.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/ui/vmdetailpage.cpp#L929-L974) | `updateDiskActions()` 以 `shutoff` 门控迁移/克隆；`beginCopy()/showCopyProgress()` 可复用 |
| [main.cpp](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/src/main.cpp#L169-L186) | 详情页已连接 `importProgress`、`operationFinished` |
| [tests/CMakeLists.txt](file:///media/Another/Date/AI-Date/WorkBuddy-Date/KVM虚拟机助手/tests/CMakeLists.txt) | 无框架 `main()` + `check(bool,"…")` 风格；目标名 `kvm-assistant-test-xxx` |

## 2. 设计决策

### 2.1 纯逻辑模块（新增 `src/base/exportlogic.h`，header-only）

为避免给十余个已编译 `libvirtwriter.cpp` 的测试目标逐个追加源文件，纯函数以 `inline` 放在头文件：

```cpp
namespace exportlogic {
struct DiskSource { QString path; QString dev; };          // XML 顺序
QVector<DiskSource> diskSourcesFromXml(const QString &xml);
QString exportFileName(const QString &domainName, int index, const QStringList &existing);
qint64 requiredBytes(const QVector<qint64> &allocations);
bool hasEnoughSpace(qint64 availableBytes, qint64 requiredBytes);
QStringList cleanupTargets(bool ok, const QStringList &writtenFiles);
}
```

规则：
- 枚举：只取 `disk@device=disk` 且 `disk@type=file`，保持 XML 顺序，忽略光驱/网络盘。
- 命名：`<域名>-<盘序>.qcow2`（盘序从 1 开始）；域名中的 `/` 替换为 `_`；与 `existing`（目标目录已有文件 + 本次已定名文件）重名时追加 `-2`、`-3`…。
- 空间：`requiredBytes` 为各卷 allocation 之和；`hasEnoughSpace` 为 `available >= required`（严格小于才拒绝）。
- 清理：`cleanupTargets(ok, written)` 成功返回空，失败/取消返回全部已写文件（含当前半成品）。

### 2.2 写操作 `libvirtwrite::exportDomainDisks`

签名：

```cpp
bool exportDomainDisks(const QString &domainName, const QString &destDir,
                       const ProgressCallback &progress, const CancelCheck &cancelled,
                       QString *error);
```

流程：
1. 校验 `destDir` 存在且为目录；不存在则报错（不静默创建）。
2. `openRw` + `virDomainLookupByName`；`virDomainIsActive==1` 时拒绝：「请先关机再备份导出」。
3. `virDomainGetXMLDesc(INACTIVE)` → `fileDisks()`；为空则报「该虚拟机没有可导出的本地磁盘」。
4. 逐盘 `virStorageVolLookupByPath`：失败即报「无法读取磁盘卷：<path>」；`virStorageVolGetInfo` 取 `allocation`（取不到时回退 `QFileInfo::size`）。
5. 空间预检：`QStorageInfo(destDir).bytesAvailable()` 与 allocation 之和交给 `exportlogic`；不足时报所需/可用 GiB。
6. 逐盘下载：
   - 目标名 `exportlogic::exportFileName(domain, i+1, existing)`；`existing` 初始为目录现有文件名。
   - `QFile` 只写打开 → `virStreamNew` → `virStorageVolDownload` → 循环 `virStreamRecv` 4 MiB 写入。
   - 进度：单盘按 allocation 估算 0–99，整体 `(i*100+perDisk)/diskCount`；完成后 100。
   - 取消：`virStreamAbort`、关闭并删除当前文件，再删除本次已写文件，返回「已取消」。
   - 任一步失败：同上清理后返回具体错误。
7. 全部磁盘成功后写 `domain.xml`（关机态 XML 原文）与 `README.txt`：
   - 恢复步骤：复制磁盘回存储池目录 → 按实际路径修改 `domain.xml` → `virsh define domain.xml` → 启动。
   - UEFI 说明：`isUefiXml()` 为真时注明 nvram 不在备份内，需复制原 `/var/lib/libvirt/qemu/nvram/<uuid>_VARS.fd` 或重建固件变量；BIOS 无额外固件。
   - 写明备份为关机态磁盘原始内容（qcow2 保留内部快照），网络/直通设备需按目标环境调整。
   - 写 XML/README 失败也按失败清理全部磁盘文件。

### 2.3 worker / service

- `LibvirtWorker::WriteRequest` 枚举新增 `ExportDisks`；分支复用 `m_cancelCopy` + `importProgress`，调用 `exportDomainDisks(request.name, request.arg, …)`；成功消息「已导出到：<目录>」。
- `LibvirtService` 新增 slot `exportDomainDisks(const QString &domainName, const QString &destDir)`，构造 `WriteRequest` 并 `postWrite`；沿用现有 `operationFinished/importProgress` 信号，不新增信号。

### 2.4 详情页 UI

- `buildDiskTab()` 按钮行新增「备份导出…」，objectName `exportDisks`。
- `updateDiskActions()`：`m_detailLoaded && shutoff` 才启用；非关机提示「请先关机再备份导出」。
- 点击：`QFileDialog::getExistingDirectory(this, "选择备份导出目录")`；选中后 `beginCopy("正在备份导出…")` + `m_service->exportDomainDisks(m_domainName, dir)`；取消由进度对话框接 `cancelCopy()`。

### 2.5 明确不做

- 不打包 tar/zip，不做链接克隆，不做增量备份。
- 不自动修改 `domain.xml` 中的路径，不自动 `virsh define`。
- 不动宿主生产域 `linux2022`、既有池与宿主网络；不在宿主安装/卸载 KVM 组件。

## 3. 文件级改动

| 文件 | 变更 |
|---|---|
| `src/base/exportlogic.h` | 新增纯逻辑（header-only） |
| `src/base/libvirtwriter.h/.cpp` | 新增 `exportDomainDisks` 声明与实现（含 README/XML/清理） |
| `src/base/libvirtworker.h/.cpp` | `WriteRequest::ExportDisks` + 分支 |
| `src/base/libvirtservice.h/.cpp` | 对外 `exportDomainDisks` slot |
| `src/ui/vmdetailpage.h/.cpp` | 按钮、槽、门控、目录选择 |
| `src/CMakeLists.txt` | 将 `base/exportlogic.h` 加入源列表（仅展示） |
| `tests/test_exportlogic.cpp` | 新增纯逻辑断言 |
| `tests/CMakeLists.txt` | 注册 `kvm-assistant-test-exportlogic` / `add_test(exportlogic)` |

## 4. 验证计划

1. `cmake --build build -j$(nproc)` 成功。
2. `ctest --test-dir build --output-on-failure`：预期 **38/38**（新增 exportlogic），日志 `evidence/M3a/M3a-⑩_ctest.log`。
3. 定向 `kvm-assistant-test-exportlogic`：断言
   - 磁盘枚举顺序与过滤（disk/file、跳过 cdrom/network）；
   - 文件名 `<域>-1.qcow2`、重名 `-2`；
   - 空间预检边界（等于可用通过、超出拒绝）；
   - 清理决策（成功不删、失败/取消返回全部已写）。
   日志 `evidence/M3a/M3a-⑩_unit-checks.log`。
4. 代码评审：导出链路（关机前置、清理、XML/README）与 UI 门控。
5. 归档：`evidence/M3a/M3a-⑩_影响分析.md`、`M3a-⑩_验证记录.md`；计划状态表更新；矩阵版本注记 v1.35；`debian/changelog` 0.5.0-19；提交 `feat(m3a): 备份导出（M3a-⑩）`。
6. 受限如实标注：V1 已卸载 KVM 组件、无嵌套虚拟化，无法建域；真实导出/取消/进度未端到端，不计为通过。

## 5. 验收口径

- 计划 §M3a-⑩ 全部改动点落地；构建 + 全量 ctest + 定向单测通过；证据与计划/矩阵同步。
- 端到端导出由后续 Track V 在可用环境补验，本次仅记单元/构建/代码评审子项。

## 6. 需要批准的事项

请批准按上述规格实施 M3a-⑩（新增 `exportlogic.h`、导出写操作、worker/service/UI、单测与归档）。
