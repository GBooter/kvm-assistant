# M3a-D6 ISO 库与日志验证记录

- 日期：2026-11-24
- 授权范围：ISO 库三来源/导入/清理（T-29、T-37 复验）与 VM 日志展示侧（T-30）
- 方案依据：§2.4.3 存储池管理（ISO 库）、§2.3 U2 静默导入、§2.2 查看日志
- 设计口径：清理只删池内 ISO 卷，不碰原始文件；日志读取沿用 M1 helper 的 `read-vm-log` 白名单

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 纯逻辑 | `src/base/isolibrary.*` | 目录扫描（限量/排序/告警）、池内卷唯一命名、大小文案、清理候选 |
| 写入层 | `src/base/libvirtwriter.cpp` | `importIsoToPool`（流上传+取消+失败清理+池刷新）、`deleteIsoVolume`（仅 ISO 卷） |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `ImportIso`/`DeleteIso`，导入进度复用 `importProgress` |
| UI | `src/ui/isolibrarypage.*` | 三来源列表（扫描目录/池内/最近使用）、导入、挂到光驱、清理未用、添加扫描目录 |
| UI | `src/ui/vmlistpage.*` | “查看日志”动作调用 `HelperClient::readVmLog`，结果对话框展示 |
| 组合 | `src/main.cpp` | 第三页改为「存储池 / ISO 库」标签；注入 HelperClient |

## 2. 测试结果

- 全量：`ctest` **30/30 通过**，断言合计 **813**（D5 为 779）。
- 新增：`isolibrary` 17 check（纯逻辑）、`isoimport` 17 check（真实 libvirt 集成）。
- 证据：
  - `evidence/M3a/M3a-D6_ctest.log`
  - `evidence/M3a/M3a-D6_unit-checks.log`
  - `evidence/M3a/M3a-D6_app-smoke.log`（离屏启动 6 秒，三窗口构造正常，124 为超时预期）

## 3. 关键实测（`m3-test-iso-pool`，1 MiB 假 ISO）

| 检查 | 结果 |
|---|---|
| 导入到池：返回池内路径、文件存在、大小与源一致 | 通过 |
| 池卷列表出现 `m3-test-source.iso` | 通过 |
| 同名再次导入自动生成 `m3-test-source-1.iso` | 通过 |
| 删除池内卷成功，原始 ISO 仍存在 | 通过 |
| 非 `.iso` 卷拒绝删除 | 通过 |
| 导入进度回调 | 通过 |
| 清理测试池/目录 | 通过 |

纯逻辑：目录扫描只收 ISO（大小写）、按修改时间倒序、限量、缺失目录告警；唯一卷名后缀；清理候选仅包含“已导入且超期”条目。

## 4. 边界与未覆盖

- **T-29**：用假 ISO 验证导入链路与池内卷可用性；未用可启动 ISO 复跑安装（M2 T-06/T-37 已有真实 ISO 导入子项）。「导入后启动」仍属 guest 级未验。
- **T-37**：清理入口只删池内卷、原始文件保留已验；拖拽 UI 未在本批新增（M2 向导已实现拖拽入口）。
- **T-30**：UI 已接 `read-vm-log`（helper 白名单与 argv 由 M1 单元层覆盖），但本机未安装 helper/polkit 规则，真实提权读取日志的端到端未执行。
- 三来源中的“最近使用”使用 QSettings 本地记录（挂载/导入时写入），未改为 DConfig；扫描为非递归、上限 200 条。
- 清理依据 lastUsedAt（无则文件修改时间），不按池卷占用自动判断。
- 未做 GUI 视觉复跑（亮暗/高分屏）。

## 5. 清理核验

- `virsh pool-list --all` 仅既有 `default`/`pool`/`系统镜像`；`m3-test-iso-pool` 已删除。
- `/tmp/kvm-assistant-m3-iso`、`/tmp/m3-test-source.iso` 已清理。
