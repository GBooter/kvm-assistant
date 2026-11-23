# M3a-D1/D2 验证记录

- 日期：2026-11-23
- 授权范围（用户确认）：D1 配置中心壳（详情读取、六标签、统一事务模型、存储池管理与引用检查）+ D2 快照全流程与 F3 三层门控
- 方案依据：§2.4 配置中心、§2.4.3 存储池、§2.4.4 快照、§4.2 API 映射
- 对应验收：T-11、T-12（UI 门控复验）、T-31（池引用检查子项）

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 数据模型 | `src/base/libvirttypes.h` | DomainDetail / DiskInfo / SnapshotInfo / PoolDetail / PoolVolumeInfo |
| 纯逻辑 | `src/base/snapshotlogic.*` | 快照树、XML、名称校验、删除/回滚文案 |
| 纯逻辑 | `src/base/capabilitytable.*` | F3 三层门控（静态表/探测/错误串）与中文兜底 |
| 纯逻辑 | `src/base/poolpolicy.*` | 池名称/路径校验、引用阻止、容量摘要 |
| 纯逻辑 | `src/ui/configtransaction.*` | 修改→预览→应用→恢复事务状态机 |
| 读取层 | `src/base/libvirtreader.*` | 单域详情（固件/磁盘/引导）、快照列表与父子、池卷与引用反查 |
| 写入层 | `src/base/libvirtwriter.*` | 快照创建/回滚/删除、目录池新建/删除 |
| 服务层 | `src/base/libvirtworker.*`、`libvirtservice.*` | 只读请求队列与信号、快照/池写操作 |
| UI | `src/ui/vmdetailpage.*` | 六标签、快照树、门控横幅、创建/回滚/删除、事务栏 |
| UI | `src/ui/storagepage.*` | 池列表、卷与引用、新建目录池、删除阻止 |
| UI | `vmlistpage.*`、`mainwindow.*`、`main.cpp` | 配置入口/双击、第三页接线、详情窗口 |

## 2. 测试结果

- 全量：`ctest` **23/23 通过**，断言合计 **599**（原 463，新增 136）。
- 新增目标：`snapshotlogic`(24)、`configtransaction`(16)、`poolpolicy`(13)、`snapshotwrite`(30)、`vmdetailpage`(12)。
- 扩展目标：`capabilitytable` 新增 13 项（共 30）；`libvirtreader` 新增详情/快照/池卷检查（本次 34 项，含按卷计数的检查）。
- 证据：
  - `evidence/M3a/M3a-D1D2_ctest.log`（全量输出）
  - `evidence/M3a/M3a-D1D2_unit-checks.log`（逐项断言数）
  - `evidence/M3a/M3a-D1D2_app-smoke.log`（离屏启动 6 秒，事件循环正常驻留，退出码 124 为超时预期）

## 3. 关键实测

### 3.1 快照全流程（真实 libvirt，`m3-test-snap`，BIOS/q35/qcow2）

- 详情读取：关机态、1 vCPU / 512 MiB、1 块 virtio 磁盘、非 UEFI、无 raw、快照数 0。
- 创建 `s1` → 创建 `s2`：列表 2 条；`s2` 为当前；`s2.parent == s1`；描述持久化；树为 1 根 1 子。
- 回滚 `s1`：当前标记回到 `s1`。
- 删除 `s2` → 删除 `s1`：列表清空。
- UEFI 关机态（`m3-test-uefi`，OVMF 4M pflash + nvram）：创建/删除快照均成功，与 T-12 实测结论一致。

### 3.2 F3 三层门控

- 静态表：BIOS 任意态允许；UEFI 运行/暂停态拒绝并要求关机；raw/直通设备拒绝。
- 运行时探测：`Probe::Allowed` 可覆盖静态拒绝，`Probe::Denied` 带自定义原因；来源标记为 RuntimeProbe。
- 错误串兜底：pflash / raw 快照错误识别并映射中文；无关错误不误判。
- UI 冒烟：六标签构造；BIOS 运行态创建按钮可用；UEFI 运行态禁用且横幅含“关机”；UEFI 关机态恢复可用；快照树根/子与“当前”标记正确。

### 3.3 存储池与引用检查

- `defineDirectoryPool` 新建 `/tmp/kvm-assistant-m3-test` 目录池；卷权限 owner/group 64055。
- `readPools` 返回 `usedBy`：测试卷被 `m3-test-snap` 引用。
- `poolpolicy::deleteBlocker` 对引用池返回阻止原因（含域名与卷名），无引用时放行。

## 4. 边界与未覆盖

- 未做 GUI 视觉复跑（亮暗/高分屏/真实点击），仅离屏冒烟；UI 交互细节留 M4/T-17/T-18。
- 快照树删除“含子快照保留提升”仅验证单链场景；复杂分支（多子）未构造数据实测，文案按 E4 口径实现。
- L1 实例探测未接入 UI：当前 UI 使用静态表 + 错误串兜底；`probeRecommended` 已由逻辑层给出，显式“检测能力”入口留后续批次。
- 其余标签（计算/磁盘/网络/引导/显示）为只读预览；T-09/T-10/T-13/T-14/T-15/T-28/T-29 仍未开始。
- 错误本地化层（ErrorL10n）未做；当前仅为快照错误串兜底文案。T-31 仅“池引用检查”子项通过。

## 5. 清理核验

- `virsh list --all` 仅剩 `linux2022`（关闭）；既有池 `default`/`pool`/`系统镜像` 未变且活动+自启。
- `/tmp/kvm-assistant-m3-test` 已删除；无残留 `m3-test-*` 域、池、nvram。
- 未触碰用户生产资产与系统镜像。

## 6. 回退点

- 本批实施前 HEAD：`fcf4760`。
- 回退方式：回退本批提交；运行 `rm -rf /tmp/kvm-assistant-m3-test` 与 `virsh undefine m3-test-*` 即可复原测试环境。
