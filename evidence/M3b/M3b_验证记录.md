# M3b NAT 与 IP 直显验证记录

- 日期：2026-11-24
- 授权范围：T-38 一期子项——NAT 一键上网 + IP 直显；桥接入口灰置与原因说明
- 方案依据：§2.4.6（v4.2：NAT 一期、桥接二期）、§4.2 网络 API
- 硬约束：桥接不实现、不触碰宿主网络配置

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 写入层 | `libvirtwriter.cpp` | `ensureDefaultNetwork`（存在/启动/自启）、`connectNat`（确保网络活动 + 无 default 网卡时自动挂 virtio） |
| 读取层 | `libvirtreader.cpp` | `DomainDetail.ip`：运行中域读取 NAT 租约 |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `ConnectNat` 请求与结果 |
| UI | `vmdetailpage.cpp` | 网络标签：NAT 一键按钮、网络状态、IP 展示；桥接按钮灰置 + 原因；保留高级网卡增删 |

## 2. 测试结果

- 全量：`ctest` **32/32 通过**，断言合计 **893**（D8 为 870）。
- 新增：`nat` 17 check（真实 libvirt 集成）。
- 扩展：`vmdetailpage` 49→55（NAT 状态/IP/桥接灰置）。
- 证据：
  - `evidence/M3b/M3b_ctest.log`
  - `evidence/M3b/M3b_unit-checks.log`
  - `evidence/M3b/M3b_app-smoke.log`（离屏启动正常，124 为超时预期）

## 3. 关键实测（`m3-test-nat`，起始无网卡）

| 检查 | 结果 |
|---|---|
| `ensureDefaultNetwork`：default 存在并活动 | 通过 |
| 初始域无网卡 | 通过 |
| 一键 NAT：自动添加 1 块 virtio 网卡，source=default | 通过 |
| 再次一键 NAT：保持 1 块（幂等） | 通过 |
| 关机态 IP 为空（不符合租约条件） | 通过 |
| 运行中再次一键 NAT 成功 | 通过 |
| UI：NAT 状态/已接入判定、IP 展示、桥接禁用并显示原因 | 通过 |

## 4. 边界与未覆盖

- **未验证真实 guest 上网/DHCP 租约**：测试域为空盘，无 guest OS 发起 DHCP，因此 IP 直显只验证读取路径与 UI；真实租约需已安装 guest（留 M4 测试 VM）。
- 网卡型号固定 virtio；Windows 免驱阶段 e1000e 自动选择未做（详情页无 OS 识别结果）。
- 桥接：仅灰置入口 + 原因说明，未实现任何桥接/宿主网络改动（符合一期决策）。
- IP 的 guest agent 增强（`virDomainGetInterfaceAddresses` SRC_AGENT）未在 UI 触发；当前仅 NAT 租约。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 清理核验

- 既有池 `default`/`pool`/`系统镜像` 未变；default 网络保持活动+自启。
- `/tmp/kvm-assistant-m3-nat` 已删除，无 `m3-test-nat*` 残留；未改动宿主网络配置。
