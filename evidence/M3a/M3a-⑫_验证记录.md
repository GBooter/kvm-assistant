# M3a-⑫ 验证记录：链接克隆

- 日期：2026-11-27
- 版本：kvm-assistant 0.5.0-21（changelog 含 M3a-⑫ 条目）
- 范围：详情页克隆对话框新增链接克隆（qcow2 叠加盘，不复制数据），依赖源磁盘
- 结论：**构建与全量单测通过（40/40）；真实叠加盘克隆未端到端，按受限归档，不计为通过。**

## 1. 构建与全量测试

| 项 | 命令 | 结果 |
|---|---|---|
| 构建 | `cmake --build build -j$(nproc)` | 成功 |
| 全量测试 | `ctest --test-dir build --output-on-failure` | **40/40 通过**，29.17s，见 `M3a-⑫_ctest.log` |
| 定向单测 | `kvm-assistant-test-clonelogic` | **15 checks / 0 失败**，见 `M3a-⑫_unit-checks.log` |

## 2. 逐项验证

| 验证项 | 方式 | 结果 |
|---|---|---|
| 基础盘格式：qcow2/raw 支持，其他拒绝并给原因 | `test_clonelogic` 断言（5 条） | 通过（单元层） |
| 叠加卷 XML：卷名/容量/qcow2 目标/backingStore 路径与格式/权限 | 同上（5 条） | 通过（单元层） |
| XML 转义（名称与 backing 路径含特殊字符） | 同上（3 条） | 通过（单元层） |
| 依赖提示包含源名称与「请勿删除」 | 同上（2 条） | 通过（单元层） |
| 链接克隆链路：关机前置 → 同名检查 → 逐盘建叠加卷 → XML 重写 → define → 失败删卷 | 代码评审 `libvirtwriter.cpp` `cloneDomainLinked()` | 逻辑完成；**未对真实域执行** |
| worker/service 复用取消与进度 | 代码评审 `libvirtworker.cpp` `CloneLinked`、`libvirtservice.cpp` | 编译链接通过；**未实测** |
| 详情页勾选链接克隆并走对应服务 | 代码评审 `vmdetailpage.cpp` `cloneDomain()` | 逻辑完成；**弹窗未交互** |

## 3. 受限说明

1. **无法端到端克隆**：V1 已卸载 KVM 组件且无嵌套虚拟化，无法创建测试域；宿主生产域禁止触碰。因此「关机域 → 创建 qcow2 叠加卷 → 新域启动 → 删除源盘后克隆失效」未验证。
2. **libvirt backingStore 建卷能力未实测**：本实现依赖 `virStorageVolCreateXML` 的 `<backingStore>` 创建叠加盘；若目标 libvirt 不支持会返回明确错误并清理，需在可用环境确认。
3. 与 M2-⑧ / M3a-⑨/⑩/⑪ 一致，不使用「宿主装 KVM 组件/建域」绕过。

## 4. 证据清单

- `evidence/M3a/M3a-⑫_影响分析.md`
- `evidence/M3a/M3a-⑫_验证记录.md`（本文件）
- `evidence/M3a/M3a-⑫_ctest.log`（40/40）
- `evidence/M3a/M3a-⑫_unit-checks.log`（15 checks）
- 代码：`src/base/{clonelogic.h,libvirtwriter,libvirtworker,libvirtservice}`、`src/ui/vmdetailpage.cpp`、`tests/{test_clonelogic.cpp,CMakeLists.txt}`
