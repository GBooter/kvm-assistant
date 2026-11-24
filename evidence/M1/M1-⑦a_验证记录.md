# M1-⑦a 环境管家只读仪表盘：验证记录

- 日期：2026-11-24
- 范围：环境管家页从占位替换为九卡只读仪表盘（安装/修复/卸载入口仅展示禁用态）
- 依据：`evidence/M1/M1-⑦_影响分析.md`（⑦a 子批）；方案 §2.1.1

## 1. 交付内容

| 文件 | 说明 |
|---|---|
| `src/base/envmanagerlogic.h/.cpp` | 新：九卡结果 → 展示模型（标题/状态文案/颜色/引导/动作文案/汇总/宿主与池文案），纯逻辑无 GUI 依赖 |
| `src/ui/envmanagerpage.h/.cpp` | 新：3×3 九卡 + 宿主资源 + 汇总 + 重新检测；检测在 QtConcurrent 线程池执行，不阻塞主线程 |
| `src/ui/mainwindow.h/.cpp` | 构造签名增加 `envPage`，占位仅在未注入时保留 |
| `src/main.cpp` | 组合根创建并注入 `EnvManagerPage` |
| `src/CMakeLists.txt`、`CMakeLists.txt` | 新增源文件；`Qt6::Concurrent` 依赖 |
| `tests/test_envmanagerlogic.cpp`、`tests/CMakeLists.txt` | 新单测 `envmanagerlogic`；`ui-matrix` 增加环境页构造/抓图断言 |

## 2. 单元与离屏验证

- 新单测 `envmanagerlogic`：**64 check / 0 fail**
  - 九卡标题唯一且齐全；三态文案与颜色互异
  - F1 两态：`/dev/kvm` 缺失的引导含「透传/嵌套」且明确「不是用户组权限问题」，与 `AddGroups` 文案不同
  - 动作映射：装包/修包/加组/重登/起服务/补网络/补池/Win11 组件；BIOS 与透传类无自动按钮
  - 只读批次动作全禁用；开启能力后仅非绿卡且可自动项可用
  - 汇总（空/全绿/混合计数）、宿主（线程/内存一位小数）、池可用空间文案
- `ui-matrix`（离屏）：**10 check / 0 fail**，新增「九卡构造 ≥9」「环境页抓图非空」
  - 截图：`evidence/M1/ui/M1_env_scale1.png`、`M1_env_scale1.75.png`（宿主全绿态；离屏不评亮暗主题）
- 全量回归：`evidence/M1/M1-⑦a_ctest.log`，**35/35 通过**，断言总数 982（原 915 + 新 64 + ui-matrix +3）

## 3. 真实环境验证（V1 测试 VM，无任何 KVM 组件）

把当前构建的二进制与 `kvm-assistant_zh_CN.qm` 打入 ISO，在 `m4-test-v1` 内挂载运行（未安装 deb，验证 UI 与检测在真实无 KVM 环境的表现）：

| 卡片 | 状态 | 详情（界面原文） | 引导 |
|---|---|---|---|
| CPU 虚拟化 | 注意 | `no vmx/svm flag in /proc/cpuinfo` | BIOS/UEFI 开启 VT-x/AMD-V |
| KVM 内核模块 | 需处理 | `kvm_intel/kvm_amd not loaded` | 重载模块或重启 |
| /dev/kvm 设备 | 需处理 | `/dev/kvm missing` | **透传/嵌套**，明确不是加组问题（F1） |
| 组件包 | 需处理 | 缺 `qemu-system-x86 qemu-utils libvirt-daemon-system libvirt-clients` | 一键安装 |
| libvirtd 服务 | 需处理 | 连接 `/var/run/libvirt/libvirt-sock` 失败 | 启动服务 |
| 用户组权限 | 需处理 | `not a member of libvirt/kvm in /etc/group` | 加组并重登 |
| default 网络 | 需处理 | 同上（无 libvirtd） | 自动补齐 |
| default 存储池 | 需处理 | 同上（无 libvirtd） | 自动补齐 |
| Win11 就绪度 | 需处理 | 缺 `ovmf swtpm` | 安装 Win11 组件 |

- 汇总：「九项检测：正常 0 · 注意 1 · 需处理 8」；宿主行「CPU 2 线程 · 内存 3.8 GiB」（无池可列）
- 点击「重新检测」→ 时间戳 23:19:37 → 23:20:01，状态保持一致，检测期间按钮变「检测中…」并禁用
- 证据：`evidence/M1/ui/M1_env_v1vm_zh.png`、`M1_env_v1vm_refresh.png`
- 对照：未随附 `.qm` 运行 → 界面英文且 stderr 报 `cannot find qm files for locales QList("zh_CN")`（`M1_env_v1vm_en-no-qm.png`），说明中文依赖安装包内翻译，符合预期

## 4. 结论与遗留

- ⑦a 达成：环境管家页不再占位；九卡在宿主全绿与无 KVM 环境均如实呈现；引导文案符合 F1 约束；刷新与线程化检测正常。
- 仍未交付（按计划 ⑦b~⑦d）：一键安装编排、断点续装、一键修复、一键卸载。三个入口当前为禁用态并给出说明。
- 观察到的问题：
  - P3：每次启动 stderr 仍有 `setHighDpiScaleFactorRoundingPolicy ...` 告警（来源 DTK6 `DApplication`，`src/` 无该调用）。
  - P3（V1 环境操作）：更换光驱介质后旧的 udisks 挂载会失效并占住设备，需先 `udisksctl unmount`（或重启）再挂载；与本应用无关，记录供后续 VM 验收复用。
