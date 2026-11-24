# M3a-D5 计算与网络验证记录

- 日期：2026-11-24
- 授权范围：CPU/内存持久化（T-14）与网卡增删/引导顺序/自启（T-15）
- 方案依据：§2.4.1 计算、§2.4.6/2.4.7 网络与引导、§4.2 API 映射
- 设计口径：计算为冷修改（保存后重启生效，多项合并一次应用）；自启立即生效；引导顺序冷修改；网卡支持关机态与运行中热插拔

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 数据模型 | `src/base/libvirttypes.h` | `NicInfo`、`DomainDetail.nics`；CPU/内存改为读取持久 XML 值 |
| 读取层 | `src/base/libvirtreader.cpp` | 解析 vcpu/memory（含 unit）、interface（MAC/型号/类型/来源） |
| 纯逻辑 | `src/base/vmconfiglogic.*` | 计算范围校验、网卡型号/MAC/数量校验、网卡设备 XML、引导设备校验 |
| 写入层 | `src/base/libvirtwriter.cpp` | `applyComputeConfig`（读-改-写持久 XML + 可选重启）、`setAutostart`、`setBootOrder`、`addNic`、`removeNic` |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `SetCompute`/`SetAutostart`/`SetBootOrder`/`AddNic`/`RemoveNic` |
| UI | `src/ui/vmdetailpage.cpp` | 计算标签滑块+事务栏（应用/恢复、运行中“保存并重启”）、引导顺序上下移+自启开关、网卡表格+增删对话框 |

## 2. 测试结果

- 全量：`ctest` **28/28 通过**，断言合计 **779**（D4 为 712）。
- 新增：`vmconfiglogic` 25 check（纯逻辑）、`compute-network` 30 check（真实 libvirt 集成）。
- 扩展：`vmdetailpage` 23→35（计算事务、网络/引导控件与回退）。
- 证据：
  - `evidence/M3a/M3a-D5_ctest.log`
  - `evidence/M3a/M3a-D5_unit-checks.log`

## 3. 关键实测（`m3-test-config`，关机态起步）

| 检查 | 结果 |
|---|---|
| 初始详情：1 vCPU / 512 MiB / 1 网卡(virtio) / 引导 hd | 通过 |
| 计算改为 2 vCPU / 1024 MiB → 重新读取持久值 | 通过 |
| 开机自启开→关，持久值跟随 | 通过 |
| 引导顺序改为 network,hd → 持久值保持顺序 | 通过 |
| 关机态添加 e1000e 网卡（指定 MAC）→ 详情显示 2 块 | 通过 |
| 移除该网卡 → 详情回到 1 块 | 通过 |
| 运行中冷修改 3 vCPU / 1536 MiB → 持久配置生效 | 通过 |
| 运行中热插拔 virtio 网卡 → 详情可见；热拔出 → 消失 | 通过 |
| 清理：域/池/目录全部移除 | 通过 |

UI 冒烟（offscreen）：计算滑块反映详情；修改后“应用/恢复”启用；恢复回退到已应用值；网卡表与引导列表按详情填充；自启勾选状态正确。

## 4. 边界与未覆盖

- **T-14**：“保存并重启”路径只验证到 `virDomainReboot` 调用层；无已安装 guest，重启后的 guest 内资源可见性未验。Windows 内存下限提示未做（详情页无 OS 识别结果）。
- **T-15**：只验证 libvirt 层 XML/热插拔结果；guest 内网卡识别、引导顺序实际生效未验。UI 仅支持 `network=default`（桥接与场景化一键切换归 M3b）；网卡链路状态/端口转发未做。
- 计算应用采用“读-改-写持久 XML + DefineXML”，未使用 `virDomainSetVcpusFlags/SetMemoryFlags`（本机语义在关机/运行态不一致）；实现与方案 API 行有差异，需在文档中留痕。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 清理核验

- `virsh list --all` 仅 `linux2022`（关闭）；既有池 `default`/`pool`/`系统镜像` 未变。
- `/tmp/kvm-assistant-m3-config` 已删除，无 `m3-test-config*` 残留。
