# M3a-D8 门内补丁验证记录

- 日期：2026-11-24
- 授权范围：关闭 G4a 评审的 3 项 P1 缺口
  1. 显示标签可编辑（显卡型号 + SPICE 信息展示 + guest 指引）
  2. 详情页添加/移除磁盘、光驱弹出/插入
  3. L1 快照能力显式探测入口
- 方案依据：§2.4.2、§2.4.4（F3）、§2.4.8

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 数据模型 | `libvirttypes.h`、`libvirtreader.cpp` | 解析 video/model、SPICE 监听与端口 |
| 纯逻辑 | `vmconfiglogic.*` | 显卡型号校验、下一个 virtio 设备名、磁盘卷名 |
| 写入层 | `libvirtwriter.cpp` | `setVideoModel`、`addDisk`（建卷+热挂载+空间预检）、`removeDisk`（可选删卷）、`ejectMedia`、`probeSnapshot`（关机态创建→删除） |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `SetVideo`/`AddDisk`/`RemoveDisk`/`EjectMedia`/`ProbeSnapshot` |
| UI | `vmdetailpage.cpp` | 显示标签（显卡下拉/SPICE 信息/保存）、磁盘按钮组、光驱操作、探测按钮与 L1 门控合并 |

## 2. 测试结果

- 全量：`ctest` **31/31 通过**，断言合计 **870**（D7 为 838）。
- 扩展：`vmconfiglogic` 25→33、`compute-network` 30→44、`vmdetailpage` 39→49。
- 证据：
  - `evidence/M3a/M3a-D8_ctest.log`
  - `evidence/M3a/M3a-D8_unit-checks.log`
  - `evidence/M3a/M3a-D8_app-smoke.log`（离屏启动正常，124 为超时预期）

## 3. 关键实测

| 检查 | 结果 |
|---|---|
| 显卡 qxl→virtio 持久化 | 通过 |
| 添加 1 GiB 磁盘：自动 vdb、discard=unmap、容量正确 | 通过 |
| 移除 vdb 并删除卷 | 通过 |
| 光驱弹出后 source 清空 | 通过 |
| 插入 ISO 后 source 恢复 | 通过 |
| 关机态快照探测成功且临时快照清理 | 通过 |
| UI：显卡下拉、探测按钮关机可用/运行禁用、数据盘/光驱按钮互斥启用 | 通过 |

## 4. 边界与未覆盖

- 显示标签仅显卡可编辑；SPICE 监听/端口为只读展示，剪贴板/声音仍为 guest 侧指引。
- 添加磁盘固定 virtio + qcow2 + discard=unmap；未提供高级选项（池/总线/缓存折叠项）。
- 添加/移除磁盘、光驱弹出/插入在关机态验证；运行中热插拔沿用同一 API（M2 已验换盘），本批未复跑运行态磁盘热插拔。
- L1 探测仅关机态；UEFI 关机态探测未单独构造（逻辑与 BIOS 相同，M2 已验 UEFI 关机快照）。
- 探测结果为会话级缓存，磁盘格式/固件变更后未自动失效重探。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 清理核验

- 既有池未变；`/tmp/kvm-assistant-m3-config` 已删除。
- 无 `m3-test-config*` 域/卷残留。
