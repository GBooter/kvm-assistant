# M3a-D4 迁移与克隆验证记录

- 日期：2026-11-24
- 授权范围：存储位置迁移（T-10）与克隆/离线备份（T-13）
- 方案依据：§2.4.2 更改存储位置、§2.4.5 克隆 / 离线备份、§4.2 卷 Download/Upload
- 设计口径：字节级卷复制保留 qcow2 内部快照数据；libvirt 快照元数据按域名存放，克隆后用 `VIR_DOMAIN_SNAPSHOT_CREATE_REDEFINE` 重新登记

## 1. 交付内容

| 层 | 文件 | 说明 |
|---|---|---|
| 纯逻辑 | `src/base/domaincopy.*` | 名称校验、新 UUID、MAC 生成、克隆/迁移 XML 重写、快照 XML 重写、空间预检 |
| 写入层 | `src/base/libvirtwriter.cpp` | 卷流复制（Download→临时文件→Upload）、取消清理、迁移编排、克隆编排、快照 REDEFINE |
| 服务层 | `libvirtworker.*`、`libvirtservice.*` | `MigrateDisks`/`CloneDomain` 请求、进度信号、`cancelCopy` |
| UI | `src/ui/vmdetailpage.cpp` | 「克隆…」「迁移存储…」入口、目标池/自动删旧卷选择、进度对话框与取消、关机门控 |

## 2. 测试结果

- 全量：`ctest` **26/26 通过**，断言合计 **712**（D3 为 632）。
- 新增：`domaincopy` 36 check（纯逻辑）、`clone-migrate` 39 check（真实 libvirt 集成）。
- 扩展：`vmdetailpage` 18→23（克隆/迁移按钮门控）。
- 证据：
  - `evidence/M3a/M3a-D4_ctest.log`
  - `evidence/M3a/M3a-D4_unit-checks.log`

## 3. 关键实测（`m3-test-src`，两块 qcow2，关机态，含内部快照 s1）

### 3.1 克隆（A 池 → B 池）

| 检查 | 结果 |
|---|---|
| 克隆成功，进度回调触发 | 通过 |
| 新域 UUID ≠ 源、格式为 36 字符 | 通过 |
| 两块盘均指向 B 池，源盘仍在 A 池 | 通过 |
| MAC 与源不同且格式合法，源 MAC 不变 | 通过 |
| 快照 s1 在克隆域可见（REDEFINE 登记） | 通过 |
| 同名克隆被拒绝（错误含“已存在”） | 通过 |
| 取消克隆：域未定义、目的卷被清理（错误含“已取消”） | 通过 |
| 克隆域可独立启动（空盘域保持运行后强制断电） | 通过 |

### 3.2 迁移（A 池 → B 池，删除旧卷）

| 检查 | 结果 |
|---|---|
| 迁移前源卷存在于 A 池 | 通过 |
| 迁移成功，磁盘路径全部指向 B 池 | 通过 |
| name/UUID/MAC 保持不变 | 通过 |
| 内部快照 s1 仍可见 | 通过 |
| 旧卷 A 池文件已删除 | 通过 |

## 4. 边界与未覆盖

- 仅支持关机态迁移/克隆；运行中明确拒绝。
- 仅处理 `type='file'` 的本地磁盘；网络盘、外部快照、链接克隆不在本期（外部快照/链接克隆为二期）。
- UEFI nvram 新路径重写已由纯逻辑单测覆盖（保留 template 属性），但未用 pflash 域做集成克隆；nvram 由 libvirt 按 template 创建。
- 取消在流复制的块间检查，极小磁盘可能来不及在首个块前响应；取消后已复制卷会清理。
- 未验证 guest 内磁盘/系统可启动性（空盘域仅验证 libvirt 层独立运行）。
- 迁移/克隆的空间预检使用实际占用（allocation）；池容量取不到时交由复制阶段报错。
- 错误原文折叠与完整本地化留 D7。

## 5. 清理核验

- `virsh list --all` 仅 `linux2022`（关闭）；既有池 `default`/`pool`/`系统镜像` 未变。
- `/tmp/kvm-assistant-m3-copy-a`、`/tmp/kvm-assistant-m3-copy-b` 已删除；无 `m3-test-src`/`m3-test-clone`/`m3-test-cancel` 残留。
