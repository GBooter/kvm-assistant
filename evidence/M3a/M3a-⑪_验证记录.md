# M3a-⑪ 验证记录：导入恢复

- 日期：2026-11-27
- 版本：kvm-assistant 0.5.0-20（changelog 含 M3a-⑪ 条目）
- 范围：虚拟机列表页从 M3a-⑩ 备份目录恢复为新建虚拟机（磁盘复制到所选池，重写 UUID/MAC/nvram/路径，define 不启动）
- 结论：**构建与全量单测通过（39/39）；真实备份恢复未端到端，按受限归档，不计为通过。**

## 1. 构建与全量测试

| 项 | 命令 | 结果 |
|---|---|---|
| 构建 | `cmake --build build -j$(nproc)` | 成功 |
| 全量测试 | `ctest --test-dir build --output-on-failure` | **39/39 通过**，29.15s，见 `M3a-⑪_ctest.log` |
| 定向单测 | `kvm-assistant-test-importlogic` | **29 checks / 0 失败**，见 `M3a-⑪_unit-checks.log` |

## 2. 逐项验证

| 验证项 | 方式 | 结果 |
|---|---|---|
| 备份目录校验：domain.xml 必需、可解析、含名称 | `test_importlogic` 断言（缺目录/缺 XML） | 通过（单元层） |
| 磁盘映射：按 XML 顺序取 `<域名>-<序号>.qcow2`，缺失回退原文件名 | 同上（2 盘映射与回退） | 通过（单元层） |
| 磁盘缺失时报错并列出期望文件名 | 同上（`win11-2.qcow2`） | 通过（单元层） |
| 默认恢复名与卷名：`-restored`、`-disk<N>.qcow2`、冲突后缀、分隔符替换 | 同上（6 条断言） | 通过（单元层） |
| 空间预检：字节比较、等于可用通过、缺口报错 | 同上（3 条断言） | 通过（单元层） |
| qcow2 头虚拟容量识别，非 qcow2 返回 0 | 同上（2 条断言） | 通过（单元层） |
| 恢复链路：名称冲突 → 空间预检 → 逐盘建卷/上传 → XML 重写 → define → 失败删卷 | 代码评审 `libvirtwriter.cpp` `importDomainBackup()` | 逻辑完成；**未对真实备份执行** |
| worker/service 复用取消与进度 | 代码评审 `libvirtworker.cpp` `ImportBackup`、`libvirtservice.cpp` | 编译链接通过；**未实测** |
| 列表页「导入…」、备份/名称/池对话框、进度与取消 | 代码评审 `vmlistpage.cpp` `importBackup()`；`qt-offscreen` UI 用例随全量通过 | 逻辑完成；**弹窗未交互** |

## 3. 受限说明

1. **无法端到端恢复**：V1 已卸载 KVM 组件且无嵌套虚拟化，无法创建/恢复测试域；宿主生产域禁止触碰。因此「M3a-⑩ 备份目录 → 新域 define → 磁盘/QCOW2 可启动」未验证。
2. **进度/取消未实测**：真实卷上传的进度与中途取消清理需在有域环境补验；本次仅验证纯逻辑的目录校验、映射与空间判定。
3. 与 M2-⑧ / M3a-⑨ / M3a-⑩ 一致，不使用「宿主装 KVM 组件/建域」绕过。

## 4. 证据清单

- `evidence/M3a/M3a-⑪_影响分析.md`
- `evidence/M3a/M3a-⑪_验证记录.md`（本文件）
- `evidence/M3a/M3a-⑪_ctest.log`（39/39）
- `evidence/M3a/M3a-⑪_unit-checks.log`（29 checks）
- 代码：`src/base/{importlogic.h,libvirtwriter,libvirtworker,libvirtservice}`、`src/ui/vmlistpage`、`src/main.cpp`、`tests/{test_importlogic.cpp,CMakeLists.txt}`
