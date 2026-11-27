# M3a-⑩ 备份导出 — 任务清单

> 已完成；证据与提交见 T6。

## T1 纯逻辑 exportlogic.h
- [x] 新增 `src/base/exportlogic.h`：`DiskSource`、`diskSourcesFromXml`、`exportFileName`、`requiredBytes`、`hasEnoughSpace`、`cleanupTargets`。
- 验收：只依赖 Qt Core；不引用 libvirt。

## T2 写操作 exportDomainDisks
- [x] `libvirtwriter.h` 声明；`.cpp` 实现关机前置、卷查找、空间预检、逐盘下载、进度、取消清理、`domain.xml` + `README.txt`。
- 验收：复用既有 Guard 与错误文案风格；失败/取消删除本次全部已写文件。

## T3 worker / service
- [x] `WriteRequest::ExportDisks` 枚举与分支（复用 `m_cancelCopy/importProgress`）。
- [x] `LibvirtService::exportDomainDisks(name, destDir)`。
- 验收：成功消息「已导出到：…」；`operationFinished` 收口。

## T4 详情页入口
- [x] 磁盘页新增「备份导出…」按钮（objectName `exportDisks`）。
- [x] `updateDiskActions()` 关机门控；目录选择 + 进度对话框 + 取消。
- 验收：运行中禁用并提示先关机。

## T5 单测与构建
- [x] `tests/test_exportlogic.cpp`（枚举/命名重名/空间边界/清理决策）。
- [x] `tests/CMakeLists.txt` 注册目标；`src/CMakeLists.txt` 列出头文件。
- [x] 构建 + 全量 ctest（38/38）+ 定向单测（20 checks），日志入 `evidence/M3a/`。
- 验收：无失败；日志可追溯。

## T6 归档与提交
- [x] `evidence/M3a/M3a-⑩_影响分析.md`、`M3a-⑩_验证记录.md`。
- [x] 计划状态表 M3a-⑩ 更新；矩阵 v1.35 注记；`debian/changelog` 0.5.0-19。
- [x] `ctest` 后还原被 ui-matrix 重写的 `evidence/M1/ui/M1_env_scale*.png`。
- [x] 提交 `feat(m3a): 备份导出（M3a-⑩）`。
- 验收：受限项明确标注「真实导出未端到端」。
