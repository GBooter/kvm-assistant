# M3a-⑩ 验证记录：备份导出

- 日期：2026-11-27
- 版本：kvm-assistant 0.5.0-19（changelog 含 M3a-⑩ 条目）
- 范围：关机态导出全部本地磁盘 + `domain.xml` + `README.txt`，进度/取消/失败清理；详情页入口
- 结论：**构建与全量单测通过（38/38）；真实域导出未端到端，按受限归档，不计为通过。**

## 1. 构建与全量测试

| 项 | 命令 | 结果 |
|---|---|---|
| 构建 | `cmake --build build -j$(nproc)` | 成功 |
| 全量测试 | `ctest --test-dir build --output-on-failure` | **38/38 通过**，29.16s，见 `M3a-⑩_ctest.log` |
| 定向单测 | `kvm-assistant-test-exportlogic` | **20 checks / 0 失败**，见 `M3a-⑩_unit-checks.log` |

## 2. 逐项验证

| 验证项 | 方式 | 结果 |
|---|---|---|
| 磁盘枚举：仅 `device=disk` 且 `type=file`，保持 XML 顺序 | `test_exportlogic` 断言（2 盘顺序/设备名，跳过 cdrom/网络盘） | 通过（单元层） |
| 目标命名 `<域>-<盘序>.qcow2`、重名 `-2/-3`、路径分隔符替换、空域名回退 | 同上（5 条断言） | 通过（单元层） |
| 空间预检：allocation 求和、等于可用通过、缺口拒绝 | 同上（5 条断言） | 通过（单元层） |
| 清理决策：成功不删、失败/取消删除全部已写文件 | 同上（3 条断言） | 通过（单元层） |
| 关机前置、空间预检、逐盘下载、取消清理、XML/README | 代码评审 `libvirtwriter.cpp` `exportDomainDisks()` | 逻辑完成；**未对真实域执行** |
| worker 复用 `importProgress` 与取消 | 代码评审 `libvirtworker.cpp` `ExportDisks` | 编译链接通过；**未实测** |
| 详情页「备份导出…」按钮与关机门控 | 代码评审 `vmdetailpage.cpp` `exportDisks()/updateDiskActions()`；离屏 `vmdetailpage` 用例通过 | 逻辑完成；**弹窗未交互** |

## 3. 受限说明

1. **无法端到端导出**：V1 已卸载 KVM 组件且无嵌套虚拟化，无法创建测试域；宿主生产域禁止触碰。因此「关机域 → 导出全部磁盘 → 比对文件大小与 qcow2 头 → 二次导出出现 `-2` 后缀 → `domain.xml`/`README.txt` 可读」未验证。
2. **进度/取消未实测**：真实卷流下载的进度百分比与中途取消清理需在有域环境补验；本次仅验证纯逻辑的清理决策。
3. 与 M2-⑧ / M3a-⑨ 一致，不使用「宿主装 KVM 组件/建域」绕过。

## 4. 证据清单

- `evidence/M3a/M3a-⑩_影响分析.md`
- `evidence/M3a/M3a-⑩_验证记录.md`（本文件）
- `evidence/M3a/M3a-⑩_ctest.log`（38/38）
- `evidence/M3a/M3a-⑩_unit-checks.log`（20 checks）
- 代码：`src/base/{exportlogic.h,libvirtwriter,libvirtworker,libvirtservice}`、`src/ui/vmdetailpage`、`src/CMakeLists.txt`、`tests/{test_exportlogic.cpp,CMakeLists.txt}`
- 规格：`specs/M3a-⑩-备份导出/{spec.md,tasks.md}`
