# M1-⑦e 影响分析：卸载后文案 / PackageKit 兜底 / S5 网段冲突

- 触发：⑦d 验证收尾时记录的三项遗留，用户已确认「加上吧」
- 范围：
  1. **P2 文案**：卸载后组件处于 `rc`（deinstall ok config-files）被检测卡判为「半配置状态：需修复软件包」，与事实（已卸载、仅余配置文件）不符。
  2. **产品决策**：PackageKit 不可用（D-Bus 不可激活 / 事务无法建立）时，用特权 helper 走 apt 兜底，保证一键安装/卸载仍可完成。
  3. **产品决策**：default 网络 `192.168.122.0/24` 与主机网段冲突时，给出明确文案，并在「新建 default 网络」时自动改用备用网段。

## 1. 设计

### 1.1 rc 视为未安装（检测层）
- `EnvDetector::packages`：把 `deinstall ok config-files`、`deinstall ok not-installed`、`unknown ok not-installed` 归入 **missing**（红 / 一键安装）；
  仅真正的中间态（`unpacked`、`half-configured`、`half-installed`、`triggers-pending` 等）才归入 **broken**（黄 / 修复软件包）。
- 不改变卸载实现（仍为 `apt remove` 语义，保留配置文件），只修正判定与文案。
- `envmanagerlogic` 的 `RepairPackages` 文案保留，用于真正的半配置态。

### 1.2 PackageKit 不可用时的 apt 兜底
- helper 新增两个白名单操作（argv 直传、不经 shell）：
  - `apt-install`：`/usr/bin/apt-get -y -o DPkg::Lock::Timeout=120 install -- <包名…>`
  - `apt-remove`：`/usr/bin/apt-get -y -o DPkg::Lock::Timeout=120 remove -- <包名…>`
  - 包名参数**必须**属于固定 KVM 安装集（`qemu-system-x86, qemu-utils, libvirt-daemon-system, libvirt-clients, ovmf, swtpm`），否则拒绝；不提供任意包安装能力。
  - 环境变量 `DEBIAN_FRONTEND=noninteractive`；apt 操作超时放宽到 15 分钟。
- 编排（`SetupOrchestrator`）：
  - 触发条件（仅这三类，避免与 PackageKit 抢锁）：
    a) `m_packageKit == nullptr`；
    b) Resolve 事务未能建立（`beginTransaction` 返回 false 且非「忙」——用错误文案区分）；
    c) Resolve 返回 0 个包（原「无法解析组件包」路径）。
  - PackageKit 事务**已执行但失败**时仍按 dpkg 实况判定（0.5.0-12 已有），不叠加兜底，避免重复安装/卸载。
  - 兜底执行后同样以 `dpkg-query` 实况判定成败；成功时在结果备注中注明「PackageKit 不可用，已通过 apt 完成」。
  - 一键修复的 `RepairPackages`（RepairSystem）不纳入本次兜底（保持 F4 降级文案）。
- UI：进度文案区分来源（如「正在通过 apt 安装 KVM 组件…」）。

### 1.3 S5 网段冲突与备用网段
- 新增纯逻辑（头文件内联，避免改动十余个测试目标的源列表）：
  - `ipv4ToUint`、`cidrOverlaps`、`pickNatSubnet(hostCidrs)`：优先 `192.168.122.0/24`，冲突时依次选择
    `10.0.122.0/24`、`10.0.123.0/24`、`172.16.122.0/24` 中第一个与主机地址不重叠的网段；
  - `natNetworkXml(name, cidr)`：由网段推导网关 `.1` 与 DHCP 池 `.2 ~ .254`。
- `libvirtwrite::ensureDefaultNetwork(QString *error, QString *note)`：
  - 网络不存在 → 按 `pickNatSubnet` 结果定义；若未用标准网段，`note` 说明原因与最终网段。
  - 网络已存在 → 解析其 `<ip address>`；若与主机网段冲突，`note` 提示「虚拟机可能无法联网，可删除并按备用网段重建 default 网络」。不擅自修改既有网络。
  - 主机网段来源：`getifaddrs`，排除 `lo` 与 `virbr*`（桥由 libvirt 自建）。
- 传递链：`libvirtwriter → libvirtworker（operationFinished 的 message 复用 note）→ SetupOrchestrator`；
  安装完成时把 note 追加到阶段文案；一键修复成功时并入 `repairNotes`。

## 2. 文件级影响

| 文件 | 变更 |
|---|---|
| `src/base/envdetector.cpp` | `packages()` 状态归类（rc → missing） |
| `tests/test_envdetector.cpp` | 新增 rc 用例 |
| `src/helper/helperguard.h/.cpp` | `AptInstall/AptRemove` 枚举、KVM 包白名单校验、`aptArgv`、`binaryFor` |
| `src/helper/setup_helper.cpp` | 两个新操作分支；apt 超时与非交互环境变量 |
| `src/base/helperclient.h/.cpp` | `aptPackages(bool install, ...)` |
| `src/base/netlogic.h` | 新增（纯逻辑，内联） |
| `src/base/libvirtwriter.cpp` | `ensureDefaultNetwork` 选网段/冲突提示；`hostIpv4Cidrs()` |
| `src/base/libvirtworker.cpp` | 传递 note |
| `src/base/setuporchestrator.h/.cpp` | apt 兜底状态与分支、`notice` 信号、S5 note 处理 |
| `src/ui/envmanagerpage.cpp` | `notice` 展示（阶段文案追加） |
| `tests/test_helper.cpp` | apt 操作名/白名单/argv/非法包名拒绝 |
| `tests/test_envmanagerlogic.cpp` 或新增 | 备用网段纯函数用例（含冲突/不冲突） |

## 3. 风险与约束

| 风险 | 处理 |
|---|---|
| helper 变成任意包安装器 | 包名强制属于固定安装集；argv 直传；syslog 审计 |
| apt 与 PackageKit 抢锁 | 仅在 PackageKit 不可用路径触发；`DPkg::Lock::Timeout=120`，失败提示稍后重试 |
| 兜底重复执行 | 每轮只兜底一次（`m_aptTried`），之后仍以 dpkg 实况判定 |
| 修改既有 default 网络 | 已存在时只提示、不擅自改；仅新建时使用备用网段 |
| 网段判定误伤 | 只比较 IPv4 /24 重叠；排除 `lo`、`virbr*`；候选网段固定四个 |
| 测试目标源列表膨胀 | 网络纯逻辑使用头文件内联，避免改动十余个 CMake 目标 |

## 4. 验证计划（V1 `m4-test-v1`）

1. **文案**：卸载后（`rc`）重新检测，组件卡为红色「缺少 KVM 组件包：可用一键安装补齐」，不再出现「半配置状态」。
2. **apt 兜底（卸载）**：停用 PackageKit（`systemctl stop packagekit` + 屏蔽 socket 激活）→ 一键卸载 → 走 helper apt，`dpkg` 校验组件全移除，备注注明 apt 兜底。
3. **apt 兜底（安装）**：同上前提 → 一键安装 → apt 装齐 6 包；S1 不再因 PackageKit 不可用而阻塞（T-01 子项改善，是否记端到端另议）。
4. **网段**：在 V1 内构造与 `192.168.122.0/24` 冲突的主机地址（如宿主上联即该网段），删除并重建 default 网络 → 自动使用 `10.0.122.0/24`，阶段文案含冲突说明；guest 内 `ip addr` 可见 `10.0.122.x`。
5. 全量 `ctest`，取证 `evidence/M1/M1-⑦e_ctest.log` 与 `ui/M1_e_*.png`。

## 5. 追溯

| 追溯项 | 说明 |
|---|---|
| T-04 / T-05 | 回归：卸载主链路不变；兜底路径新增证据 |
| T-01 | 装包不再单点依赖 PackageKit（子项改善；端到端仍以 S1 全流程实测为准） |
| T-16 | 抢锁：仅不可用路径触发，且带锁等待超时 |
