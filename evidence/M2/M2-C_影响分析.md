# M2-C 写操作与向导影响分析

- 日期：2026-11-23
- 任务：M2-C 批次——生命周期写操作、删除/保存状态、创建向导（U1/U2）
- 方案依据：§2.2 虚拟机列表与生命周期、§2.3 创建向导、§4.2 libvirt 集成
- 验收项：T-06、T-07、T-08、T-21~T-25、T-36、T-37（端到端仍归 D 批，本批只落实现与可验证子项）
- 风险等级：**P0**（首次引入 libvirt 写操作与不可逆删除；必须测试资产隔离）

## 1. 为什么是 P0

- 涉及 `virDomainDefineXML/Create/Destroy/Undefine/Rename/Save/Restore/SendKey`、`virStorageVolCreateXML/Upload`、`virStoragePoolDefineXML/Build/Create`。
- 删除类操作不可逆；宿主有用户生产域 `linux2022` 与既有池 `pool`/`系统镜像`。
- 一旦写错对象或路径，可能破坏用户资产。故本批所有实施与测试**只允许操作 `m2-test-` 前缀的独立域/池/卷**，禁止触碰既有对象。

## 2. 环境核对（2026-11-23 只读实测）

| 项 | 结果 |
|---|---|
| `/dev/kvm` | 存在且当前用户可读写（`crw-rw----+ root kvm`） |
| 用户组 | 已含 `libvirt`、`kvm` |
| 宿主域 | `linux2022` 当前**关闭**（仍禁止操作） |
| 池 | `default` / `pool` / `系统镜像` 均活动+自启（禁止改动） |
| 网络 | `default` 活动+自启 |
| home 余量 | 44 GiB（C 批测试用小卷即可） |
| 工具 | `virt-viewer`、`swtpm`、`qemu-img` 均在位 |

## 3. 改动文件（预计）

| 文件 | 动作 |
|---|---|
| `src/base/libvirtwriter.h/.cpp` | 新增：写操作封装（每个操作短连接 RW，见 §5） |
| `src/base/libvirtworker.h/.cpp` | 扩展：接收写命令/进度信号；保持读连接只读 |
| `src/base/libvirtservice.h/.cpp` | 扩展：写操作门面与结果信号 |
| `src/base/isocatalog.h/.cpp` | 新增：最近 ISO/目录增量扫描/可读性判定（纯逻辑） |
| `src/base/osidentity.h/.cpp` | 新增：libosinfo 识别 + curated 兜底（C9） |
| `src/ui/vmlistpage.h/.cpp` | 扩展：工具栏动作、右键菜单、确认对话框、批量选择 |
| `src/ui/vmconfirmdialog.h/.cpp` | 新增：删除/强制断电等危险确认 |
| `src/ui/wizard/*` | 新增：4 步向导、拖拽区、资源页、摘要页 |
| `src/ui/mainwindow.cpp` | 向导入口接线 |
| `tests/test_*` | 新增写路径集成测试与纯逻辑测试 |
| `evidence/M2/M2-C_*.log` | 实施后补 |

## 4. 波及模块

- 服务层：LibvirtService/Worker 从只读扩展为“读连接只读 + 写操作短连接 RW”。
- 基础层：XmlBuilder 首次被真实 `virDomainDefineXML` 消费；可能暴露 XML 与 libvirt schema 的差异。
- UI 层：列表页从展示变为可操作；新增向导。
- 不触碰 helper/polkit、PackageKit、快照 UI（M3a）。

## 5. 写连接策略（重要设计点）

- 保留 B 批的**只读长连接**用于列表轮询，正常浏览界面上不具备写能力。
- 每个写操作在 worker 线程内**临时打开 RW 连接**（`virConnectOpen("qemu:///system")`）→ 执行 → 立即关闭。
- 创建向导的一次创建流程共享一个短连接（建卷→定义→开机→viewer）。
- 好处：最小权限、写失败不污染轮询连接、权限边界清晰；代价是每次写多一次连接开销（可接受）。
- B 批自实现事件循环天然支持动态增删 handle，短连接打开/关闭会走同一套 add/remove。

## 6. 任务拆分与影响

| ID | 任务 | 关键调用 | 验收 | 风险控制 |
|---|---|---|---|---|
| C1 | 启停/暂停/恢复/重启/强制断电 | `virDomainCreate/Destroy/Shutdown/Suspend/Resume/Reboot` | T-25 | 运行态互斥；危险动作二次确认 |
| C2 | 保存状态/恢复/放弃 | `virDomainManagedSave/ManagedSaveRemove/Restore`（或 `virDomainSave/Restore`） | T-24 | UEFI/TPM 若不支持则禁用并说明 |
| C3 | 重命名 + 备注 | `virDomainRename`、`virDomainSetMetadata` | T-21 | 关机才允许；UEFI nvram 同步未验前禁 UEFI 重命名 |
| C4 | 删除域 | 先列快照→批量删快照→`virDomainUndefineFlags`→可选删卷 | T-21 相邻 | 默认不删磁盘；删除前列容量/快照数 |
| C5 | 发送按键/批量启停/换盘 | `virDomainSendKey`、批量循环、`virDomainUpdateDeviceFlags` | T-22/23/25 | 批量逐台串行，失败汇总不中断 |
| C6 | 向导框架 4 步 | DDialog + DStackWidget + 步骤条 | T-06/07 前置 | 每步可回退，末步失败可清理 |
| C7 | 第 1 步 ISO/拖拽 | QMimeData、QFileInfo 可读性 | T-06/37 | 只接受本地普通文件；拒绝目录 |
| C8 | U2 静默导入 | `virStorageVolCreateXML` + `virStorageVolUpload` | T-37 | 先算占用空间；失败不保留半截卷 |
| C9 | 第 2 步 OS 识别 | libosinfo + curated 列表 | T-06/07 | 识别失败不阻塞，手动可选 |
| C10 | 第 3 步资源/U1/空间/自定义位置 | CPU/内存校验、建 qcow2 卷、建目录池 | T-08/36 | 建卷前实时查池可用空间 |
| C11 | 第 4 步创建编排 | XmlBuilder → DefineXML → Start → Viewer | T-06/07 | 失败保留卷并给清理入口 |
| C12 | Win11 附加 | 下限校验、第二光驱 virtio-win | T-07 | 不内置/不代下载驱动 ISO |

## 7. 测试资产隔离方案（强制）

- 域名统一 `m2-test-*`；池名统一 `m2-test-pool`；卷名 `m2-test-*.qcow2`。
- 测试目录：`/tmp/kvm-assistant-m2-test`（实测 `$HOME` 为 0750，qemu 用户无法穿越；改放 1777 的 /tmp 隔离目录，测试后清理）。
- 测试域使用最小配置：1 vCPU / 512 MiB / 256 MiB qcow2 / 无 ISO 或临时假 ISO，足以验证生命周期。
- 测试前脚本断言名称前缀与目标路径；**任何非 `m2-test-` 对象直接拒绝**。
- 测试后清理：删除测试域、卷、池与目录；保留日志。
- 绝不执行：对 `linux2022` 的任何操作、对 `default`/`pool`/`系统镜像` 的卷删除或池修改。

## 8. 与既有验收的关系

- T-06/T-07/T-08/T-36/T-37 的**端到端**仍归 D 批（需 ISO/安装/Win11）；C 批只落实现，并在真实 libvirt 上用 `m2-test-*` 验证到“能定义/能启动/能清理”。
- T-21 的 UEFI nvram 同步性仍归 D5；C3 若不能确认同步，则对 UEFI 域禁用重命名并明示。
- T-22~T-25 可在测试域上真实集成验证，但 guest 内效果（按键送达、换盘识别）仍属 D6。
- T-24 的 UEFI/TPM 保存状态支持性属 D6；C2 先实现并在不支持时给明确错误。

## 9. 回归范围

- 既有 14 个测试目标必须保持全绿（379 断言）。
- M2-A/B 的只读路径不改语义；只读连接仍只读。
- XmlBuilder 若因真实 define 需要调整，只允许增量修正并用既有 67 条断言回归。

## 10. 回退与应急

- 回退点：`8742af7`（M2-B 完成）。
- 所有测试资产在独立目录/前缀；失败时按前缀清理，不触碰用户资产。
- 若真实 define 暴露 XML 问题：保留失败日志，回退本次写代码，修正 XmlBuilder 后重试。
- 若自定义位置 DAC relabel 失败：保留现有池与目录，记录错误，T-08 记“受限”，不强行改权限。

## 11. 未决与需确认

1. **C4 快照处理**：建议“有快照则列出并要求确认后批量删除”，不做快照树 UI（M3a）；请确认可接受。
2. **C2 保存状态实现**：优先 managed save；UEFI/TPM 不支持时禁用并说明，是否接受？
3. **UEFI 重命名**：D5 未验前直接禁用 UEFI 重命名，是否接受？
4. **向导第 1 步拖拽**：只接受本地 ISO 文件，不做网络 URL；是否足够？
5. **测试域规模**：用 1 vCPU / 512 MiB / 256 MiB 卷做写路径验证，不做真实系统安装；端到端留 D 批。

## 12. 授权请求

【授权请求】任务：M2-C 写操作与向导
方案依据：§2.2 / §2.3，T-06/07/08/21~25/36/37（实现与子项）
改动摘要：新增写操作封装（短连接 RW）、生命周期/删除/保存状态/重命名、4 步向导与 U1/U2；读连接保持只读。
风险等级：**P0**　回归：既有 14 目标全绿 + 新增写路径测试；仅操作 `m2-test-*` 资产。
回退点：8742af7
请确认 §11 的 5 个未决项后回复「授权执行」；如需分批，建议先授权 C1~C5（生命周期写核心），再授权 C6~C12（向导）。
