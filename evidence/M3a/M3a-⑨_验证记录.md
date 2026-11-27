# M3a-⑨ 验证记录：配置中心拖拽挂载 ISO

- 日期：2026-11-27
- 版本：kvm-assistant 0.5.0-18（changelog 含 M3a-⑨ 条目）
- 范围：详情页磁盘页拖入单个 ISO（私有权限先导入池再挂载）、ISO 库页拖拽导入所选池、拖拽入口校验
- 结论：**构建与全量单测通过；拖拽手势/真实导入后挂载未端到端，按受限归档，不计为通过。**

## 1. 构建与全量测试

| 项 | 命令 | 结果 |
|---|---|---|
| 构建 | `cmake --build build -j$(nproc)` | 成功 |
| 全量测试 | `ctest --test-dir build --output-on-failure` | **37/37 通过**，32.15s，见 `M3a-⑨_ctest.log` |
| 定向单测 | `kvm-assistant-test-wizardlogic` / `-vmdetailpage` | 41 checks / 59 checks，0 失败，见 `M3a-⑨_unit-checks.log` |

## 2. 逐项验证

| 验证项 | 方式 | 结果 |
|---|---|---|
| 拖拽校验：单本地 ISO 接受 | `test_wizardlogic` 新增 `dropIsoError` 断言 | 通过（单元层） |
| 拖拽校验：空/多文件/目录/非 ISO/远程 URL/不存在文件 拒绝并给原因 | 同上（7 条断言） | 通过（单元层） |
| 磁盘页开启拖放、磁盘表与 viewport 不拦截 | `test_vmdetailpage` 断言 `diskTab.acceptDrops()`、`diskTable` 关闭 | 通过（离屏 UI） |
| 详情页灌入源 ISO → 私有权限检测 → 选池 → `importIso` → 收 `isoImported` → `changeMedia` | 代码评审 [`vmdetailpage.cpp`](../../src/ui/vmdetailpage.cpp) `eventFilter/mountDroppedIso/handleIsoImported/dropImportPool` | 逻辑完成；**手势与真实挂载未验** |
| 导入完成回传池内卷路径 | 代码评审 [`libvirtworker.cpp`](../../src/base/libvirtworker.cpp) `ImportIso` + [`libvirtservice.cpp`](../../src/base/libvirtservice.cpp) 信号转发 | 编译与链接通过；**未实测** |
| 无光驱/无池/导入失败的提示 | 代码评审；文案进入 `showResult` 状态栏 | 逻辑完成；**弹窗未交互** |
| ISO 库页拖拽导入所选池、与「导入到池」共用 `startImport` | 代码评审 [`isolibrarypage.cpp`](../../src/ui/isolibrarypage.cpp) | 逻辑完成；**手势未验** |
| 失败不删除源文件 | `importIsoToPool` 只写池卷，失败删卷；源文件全程只读 | 通过（复用既有实现与 M3a-D6 结论） |

## 3. 受限说明

1. **拖拽手势无法离屏合成**：`QCoreApplication::sendEvent` 合成的 `QDropEvent` 会被 `QApplication::notify` 的拖放专用处理吞掉，页面未收到事件（实测 2 条断言失败后移除合成用例，改为 `acceptDrops` 开关断言 + `dropIsoError` 单测）。真机手势需在有图形会话且可交互的环境补。
2. **无法端到端导入/挂载**：V1 已卸载 KVM 组件且无嵌套虚拟化，无法建域；宿主生产域禁止触碰。因此「私有 0600 ISO 拖入 → 池内出现卷 → 光驱 XML 指向池卷 → 安装器可引导」未验，T-37 仍保持「拖拽 UI 与真实 ISO 端到端未验」。
3. 与 M2-⑧ 相同，不使用「宿主装窗口管理器」或「宿主建域」绕过。

## 4. 证据清单

- `evidence/M3a/M3a-⑨_影响分析.md`
- `evidence/M3a/M3a-⑨_ctest.log`（37/37）
- `evidence/M3a/M3a-⑨_unit-checks.log`（wizardlogic 41 / vmdetailpage 59）
- 代码：`src/base/{wizardlogic,libvirtworker,libvirtservice}.{h,cpp}`、`src/ui/{vmdetailpage,isolibrarypage}.{h,cpp}`、`src/main.cpp`、`tests/{test_wizardlogic,test_vmdetailpage}.cpp`、`tests/CMakeLists.txt`
