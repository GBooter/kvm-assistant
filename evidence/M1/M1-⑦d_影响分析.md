# M1-⑦d 一键卸载：影响分析

- 日期：2026-11-25
- 触发：T-04/T-05 仅到包级子项；环境管家「卸载环境」按钮仍为禁用态，应用内一键卸载端到端不可达
- 依据：方案 §2.1.5、F2（共存消费者）、§4.4 helper 边界；`evidence/M1/M1-⑦_影响分析.md` §2/§7
- 已确认口径（2026-11-24）：彻底删除 = 仅删池内卷，绝不递归删池目录；F2 = dpkg 客户端检测 + helper 只读枚举

## 1. 缺口盘点

| 层 | 已有 | 缺 |
|---|---|---|
| 判定 | `decideUnload()`（有消费者→保留服务/组；无→禁用/移除） | 消费者数据采集；包移除是否受 F2 约束的决策位 |
| 包管理 | `PackageKitService::Method::RemovePackages`（四参签名） | 卸载调用与失败分支 |
| helper | `add/remove-groups`、`service-ctl start/stop/enable/disable`、`read-vm-log` | `list-libvirt-clients`（只读枚举，F2）；`purge-libvirt-config`（固定路径清配置） |
| 数据 | `deletePool(name, deleteVolumes)`、`requestPools()`（含卷/引用） | 只删 `default` 池内卷的执行路径与确认页卷清单 |
| 编排/UI | 安装/修复编排、进度与结果组件 | 卸载预检、选项（保留/彻底、purge）、执行链、结果页、状态文件清理 |

## 2. 范围与决策

1. **预检**：读取只读快照；有运行中 VM 时阻止并给「先关机」指引（不自动关机）；读取 `default` 池卷清单（数量/容量）供确认页展示。
2. **F2**：`virt-manager`/`virt-viewer`/`gnome-boxes`（dpkg）+ helper 只读枚举的其他活跃 libvirt 连接。
   - 有消费者：**保留 libvirt/qemu 组件、libvirtd 服务与组权限**，仅清理本应用安装状态并说明原因；
   - 无消费者：停止并禁用 libvirtd、移除 `m4tes` 的 libvirt/kvm 组、移除安装集。
3. **数据处理单选**：保留（默认）/ 彻底删除。彻底删除只对 `default` 池执行，列出卷数与容量，二次确认；**只删卷，不删池目录，不碰其他池**。
4. **配置清除**：可选 purge（删除 `/etc/libvirt`），默认不勾选；helper 以固定路径执行，无参数。
5. **执行顺序**：删卷 → 停服务 → 禁用服务 → 移组 → 移除包 →（可选）清配置 → 清状态文件。先删卷再卸包，保证卷操作时 libvirt 仍可用；停服务先于卸包，保证 systemd 单元仍存在。
6. **应用自身 deb 卸载独立**：本批次不做，结果页提示可另行卸载本应用。
7. 授权：PackageKit 一次（remove）+ helper 若干次（`auth_admin_keep` 5 分钟内复用），UI 明示。

## 3. 文件级影响

修改：
- `src/base/repairplan.h/.cpp`：`UnloadDecision` 增加 `removePackages`；新增 `UninstallOptions`、`UninstallAction`、`uninstallSteps()`（纯函数，受 F2/选项门控）、`uninstallActionTitle()`、`UninstallPrecheck`（运行域/卷汇总/消费者）
- `src/helper/helperguard.h/.cpp`：新增 `ListLibvirtClients`（扫描 `/proc/<pid>/fd` 指向 `/run/libvirt/libvirt-sock*` 的连接数，排除调用者 PID）与 `PurgeConfig`（固定 `/etc/libvirt`）；新增 PID 参数校验
- `src/helper/setup_helper.cpp`：两个新操作分支；只读操作内置扫描、不走外部二进制
- `src/base/helperclient.h/.cpp`：`listLibvirtClients(pid)`、`purgeLibvirtConfig()`
- `src/base/setuporchestrator.h/.cpp`：`checkUninstall()`（异步预检）+ `beginUninstall(options)`（串行执行）+ `uninstallStarted/Progress/Finished`；与安装/修复互斥
- `src/ui/envmanagerpage.h/.cpp`：「卸载环境」可用：预检 → 选项确认（保留/彻底、purge、卷清单、消费者提示）→ 进度 → 结果 → 重检
- `tests/test_orchestrator.cpp`、`tests/test_helper.cpp`：步骤门控/顺序、消费者决策、只读扫描计数与排除、purge 固定参数

不改：`envdetector`（复用 dpkg 安装集）、`libvirtwriter`（复用 `deletePool`）、`setupstate`（仅清理状态文件）。

## 4. 风险与对策

| 级别 | 点 | 对策 |
|---|---|---|
| 高 | 误删用户数据 | 只对 `default` 池；二次确认列卷；`usedBy` 非空的卷在确认页显著提示；绝不递归删目录 |
| 高 | 有 virt-manager 时卸载废掉其环境 | F2 同时保留包/服务/组，并在结果页说明 |
| 高 | helper 新增 rm 类操作 | 固定路径、无参数、白名单、syslog 审计；单测覆盖参数与拒绝分支 |
| 中 | 消费者检测需授权，用户取消 | 取消即中止卸载并提示可重试；不把「未知」当作「无消费者」 |
| 中 | Python/Qt 主线程阻塞 | 预检 libvirt 数据走服务线程；dpkg 扫描与 `/proc` 扫描在后台/helper 内执行 |
| 中 | 卸载后应用自身失去 libvirt 能力 | 结果页明确「VM 定义与磁盘是否保留」，并提示应用可继续保留或另行卸载 |

## 5. 验证计划

- 单元：`uninstallSteps()`（无消费者全量/有消费者仅清状态/彻底删除插入删卷/purge 插入清配置/顺序）、`helperguard` 扫描函数（假 proc 树计数与 PID 排除）、purge 固定参数。
- 全量 ctest。
- V1（真实卸载，可回滚）：
  1. 保留磁盘：创建测试卷与标记文件 → 应用内卸载（默认保留）→ 校验 `dpkg -l` 无安装集、libvirtd 停止且非 enabled、`getent group` 无 `m4tes`、`/var/lib/libvirt/images` 内测试卷与文件保留、状态文件清除。
  2. 彻底删除：恢复环境（apt 重装）→ 创建测试卷与池外标记文件 → 应用内卸载（彻底删除，purge）→ 校验卷被删、池目录与池外文件保留、`/etc/libvirt` 不存在。
- T-35：无消费者路径 V1 端到端；有 virt-manager 路径以单元断言 + 结果文案为子项证据（V1 未安装 virt-manager）。

## 6. 验收映射

| 验收项 | 本轮覆盖 |
|---|---|
| T-04 | V1 端到端（保留磁盘） |
| T-05 | V1 端到端（彻底删除，池目录与无关文件不受影响） |
| T-35 | 子项（决策逻辑）+ V1 无消费者路径 |
