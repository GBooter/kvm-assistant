# M3a-D3 扩容与回收验证记录

- 日期：2026-11-23
- 授权范围：磁盘扩容（含快照门控，T-09）与 discard 回收（T-28）
- 方案依据：§2.4.2 磁盘与存储、§4.2 API 映射、§5 边缘场景 13
- 门控口径：本机 libvirt 9.10 无 dirty bitmap 查询 API；扩容门控为「内部快照数 + 错误串兜底」，不宣称覆盖位图

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 纯逻辑 | `src/base/capabilitytable.*` | `resizeRule`（增长/快照门控）与 `resizeErrorText` 错误串映射 |
| 数据模型 | `src/base/libvirttypes.h` | `DiskInfo.discard` |
| 读取层 | `src/base/libvirtreader.cpp` | 解析 `driver discard='unmap'` |
| 写入层 | `src/base/libvirtwriter.cpp` | `resizeDisk`：运行中 `virDomainBlockResize(BYTES)`；关机态 `virStorageVolResize`；仅增长；快照数>0 拒绝 |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `ResizeDisk` 请求与结果 |
| UI | `src/ui/vmdetailpage.cpp` | 磁盘表格、扩容对话框、含快照时预先禁用+原因、discard 状态与 guest 指引 |

## 2. 测试结果

- 全量：`ctest` **24/24 通过**，断言合计 **632**（D1/D2 为 599）。
- 新增：`resize` 21 check（真实 libvirt 集成）。
- 扩展：`capabilitytable` 30→36；`vmdetailpage` 12→18。
- 证据：
  - `evidence/M3a/M3a-D3_ctest.log`
  - `evidence/M3a/M3a-D3_unit-checks.log`

## 3. 关键实测（`m3-test-resize`，关机态 BIOS/q35/qcow2 256 MiB，discard=unmap）

| 步骤 | 结果 |
|---|---|
| 详情读取 | 1 GiB（256 MiB 向上取整）、discard=unmap、快照数 0 |
| 关机态扩容 1→2 GiB | 成功，卷容量变 2 GiB |
| 缩小到 1 GiB / 持平 2 GiB | 均拒绝，文案“新容量必须大于当前容量” |
| 创建快照后扩容到 3 GiB | 拒绝，文案含“内部快照…请先删除快照” |
| 删除快照后扩容到 3 GiB | 成功 |
| 启动域后在线扩容 3→4 GiB | 成功（`virDomainBlockResize`），读取容量为 4 GiB，随后强制断电 |
| 清理 | 域、池、目录全部移除；既有资产未变 |

UI 冒烟（offscreen）：磁盘表格填充；未选磁盘时扩容禁用；选中本地磁盘后启用；`snapshotCount=1` 时预先禁用且 tooltip 含“快照”。

## 4. 边界与未覆盖

- **T-09**：guest 内分区/文件系统扩展（deepin 磁盘管理器 / Windows 磁盘管理 / growpart+resize2fs）无已安装 guest，未实测；仅验证 libvirt 层容量增长与 guest 指引展示。
- **T-28**：仅验证 `discard=unmap` 在 XML 中在位并在 UI 展示；guest 执行 `fstrim` 后宿主 qcow2 实际占用下降未实测（无已安装 guest）。
- 扩容对话框上限 4096 GiB 为界面约束，未做池剩余空间预检（当前卷扩容只增不减，空间不足由 libvirt 报错）；错误原文折叠留 D7。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 清理核验

- `virsh list --all` 仅 `linux2022`（关闭）；既有池 `default`/`pool`/`系统镜像` 未变。
- `/tmp/kvm-assistant-m3-resize` 已删除，无 `m3-test-resize*` 残留。
