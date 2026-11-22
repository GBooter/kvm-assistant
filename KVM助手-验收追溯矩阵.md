# KVM助手 验收追溯矩阵

- 版本：v1.0
- 日期：2026-11-22
- 来源：《KVM助手-详细开发指导方案.md》v4.1 §6（T-01~T-38）、《KVM助手-开发流程.md》v1.1 §3.1
- 用途：把每条验收项绑定到阶段门、任务、验证层次与证据路径；任务归档时必须填入实际证据路径

---

## 0. 结论先行

**38 条验收项已全量映射到 P0~M4，无孤儿项。** 其中 T-32 按职责拆为 T-32a / T-32b 两个子项（分别归 M1 与 M4），T-36 / T-37 在 M2 主验、M3a 复验配置中心侧，T-38 单列 M3b 作为桥接风险闸门。

**当前 38 项全部为「未开始」状态**——项目尚无代码，任何 T-xx 都无实现证据。

---

## 1. 证据目录约定

```
evidence/
  P0/    环境基线截图、策略输出、决策记录
  M0/    编译日志、运行截图、lint 输出
  M1/    T-xx_*.log / *.png / *.json
  M2/
  M3a/
  M3b/
  M4/
```

- 每条证据文件名以 `T-xx_` 开头，便于审计时定位。
- 单元层证据＝断言测试输出；集成层＝真实 API 调用日志；能力层＝能力矩阵回归表；系统层＝截图/录屏；故障层＝故障注入记录。
- 每条失败都要有断言或截图证据，禁止文字描述代替。

---

## 2. 全量映射表

状态列：`未开始` / `进行中` / `通过` / `失败` / `受限通过`。

| ID | 验收项 | 门 | 关联任务 | 层次 | 证据路径（待填） | 状态 |
|---|---|---|---|---|---|---|
| T-01 | 干净环境一键安装，≤2 次授权，九卡全绿 | M1 | M1-①_envdetector、M1-④_orchestrator | 集成 | `evidence/M1/T-01_*` | 未开始 |
| T-02 | 中途重启 / 注销断点续装幂等 | M1 | M1-④_orchestrator | 集成 | `evidence/M1/T-02_*` | 未开始 |
| T-03 | 一键修复（停服务/停网络/删组） | M1 | M1-⑤_repair | 集成 | `evidence/M1/T-03_*` | 未开始 |
| T-04 | 卸载-保留磁盘 | M1 | M1-⑥_uninstall | 集成 | `evidence/M1/T-04_*` | 未开始 |
| T-05 | 卸载-彻底删除，池目录与无关文件不受影响 | M1 | M1-⑥_uninstall | 故障 | `evidence/M1/T-05_*` | 未开始 |
| T-06 | 向导创建 deepin 25（BIOS+virtio），含中文/空格 ISO 路径 | M2 | M2-①_libvirt、M2-④_wizard | 系统 | `evidence/M2/T-06_*` | 未开始 |
| T-07 | 向导创建 Win11（UEFI+TPM+SATA/e1000e），显卡定稿 | M2 | M2-④_wizard、M2-⑦_capability | 系统 | `evidence/M2/T-07_*` | 未开始 |
| T-08 | 自定义存储位置（home 新目录），DAC relabel | M2 | M2-④_wizard | 集成 | `evidence/M2/T-08_*` | 未开始 |
| T-09 | 磁盘扩容在线成功 + 含快照禁用门控 | M3a | M3a-②_disk | 能力 | `evidence/M3a/T-09_*` | 未开始 |
| T-10 | 磁盘迁移，快照随迁保留，旧卷可选删 | M3a | M3a-②_disk | 集成 | `evidence/M3a/T-10_*` | 未开始 |
| T-11 | BIOS 快照创建→回滚→删除，分支正确 | M3a | M3a-④_snapshot | 能力 | `evidence/M3a/T-11_*` | 未开始 |
| T-12 | UEFI 快照能力回归：关机态全通过，运行态禁用+引导 | M2 | M2-⑦_capability | 能力 | `evidence/M2/T-12_*` | 未开始 |
| T-13 | 克隆独立运行，UUID/MAC 不冲突，快照保留 | M3a | M3a-⑤_clone | 集成 | `evidence/M3a/T-13_*` | 未开始 |
| T-14 | CPU/内存修改持久化，聚合重启生效 | M3a | M3a-①_compute | 集成 | `evidence/M3a/T-14_*` | 未开始 |
| T-15 | 网卡增删/引导/自启生效，XML 正确 | M3a | M3a-⑥_network_basic | 集成 | `evidence/M3a/T-15_*` | 未开始 |
| T-16 | apt 忙模拟，友好提示不抢锁 | M1 | M1-②_packagekit | 故障 | `evidence/M1/T-16_*` | 未开始 |
| T-17 | 亮×暗 × X11×Wayland 四组合无样式破损 | M4 | M4-①_i18n、M4-④_matrix | 系统 | `evidence/M4/T-17_*` | 未开始 |
| T-18 | 高分屏/字体缩放不溢出不截断 | M4 | M4-④_matrix | 系统 | `evidence/M4/T-18_*` | 未开始 |
| T-19 | 单实例/异常 XML/断线重连 | M4（M0 基础） | M0-②_single、M4-③_errorstate | 故障 | `evidence/M4/T-19_*` | 未开始 |
| T-20 | deb 干净安装，lintian 清洁，装完即用 | M4 | M4-⑤_package | 系统 | `evidence/M4/T-20_*` | 未开始 |
| T-21 | 重命名 BIOS/UEFI，nvram 同步性验证 | M2 | M2-③_lifecycle | 能力 | `evidence/M2/T-21_*` | 未开始 |
| T-22 | 光驱弹出/插入运行中换盘 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/T-22_*` | 未开始 |
| T-23 | 发送按键 Ctrl+Alt+Del 送达 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/T-23_*` | 未开始 |
| T-24 | 保存状态/恢复/放弃保存 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/T-24_*` | 未开始 |
| T-25 | 强制重启、批量启停 | M2 | M2-③_lifecycle | 集成 | `evidence/M2/T-25_*` | 未开始 |
| T-26 | IP 展示（NAT 租约 + agent 增强） | M2 | M2-②_vmlist | 集成 | `evidence/M2/T-26_*` | 未开始 |
| T-27 | 声音/剪贴板/绝对指针模板设备在位 + guest vdagent | M2 | M2-⑤_xmltemplate | 集成 | `evidence/M2/T-27_*` | 未开始 |
| T-28 | discard 空间回收，fstrim 后 qcow2 占用下降 | M3a | M3a-②_disk | 集成 | `evidence/M3a/T-28_*` | 未开始 |
| T-29 | 私有 ISO 导入池后可启动 | M3a（M2 主验） | M2-④_wizard、M3a-⑦_isolibrary | 集成 | `evidence/M3a/T-29_*` | 未开始 |
| T-30 | VM 日志查看，helper 只读，越权路径拒绝 | M3a（M1 基础） | M1-③_helper、M3a-⑦_isolibrary | 故障 | `evidence/M3a/T-30_*` | 未开始 |
| T-31 | 池引用删除阻止、错误中文映射、qtbase 翻译 | M3a（M4 复验翻译） | M3a-⑧_errorl10n | 单元 | `evidence/M3a/T-31_*` | 未开始 |
| T-32a | 与 virt-manager 共存、RepairSystem 入口可用 | M1 | M1-⑤_repair、M1-⑥_uninstall | 集成 | `evidence/M1/T-32a_*` | 未开始 |
| T-32b | 应用升级状态文件兼容（schema 不匹配重建） | M4 | M4-③_errorstate | 故障 | `evidence/M4/T-32b_*` | 未开始 |
| T-33 | RepairSystem 真实修复效果；不通过则 UI 已降级 | M1 | M1-⑤_repair | 故障 | `evidence/M1/T-33_*` | 未开始 |
| T-34 | /dev/kvm 节点缺失引导，不误导为「加组即可」 | M1 | M1-①_envdetector | 故障 | `evidence/M1/T-34_*` | 未开始 |
| T-35 | 卸载消费者检测：有 virt-manager 时保留服务与组 | M1 | M1-⑥_uninstall | 故障 | `evidence/M1/T-35_*` | 未开始 |
| T-36 | 一键添加磁盘全流程：只填容量→建卷挂载，空间不足拦截 | M2（M3a 复验配置中心侧） | M2-④_wizard、M3a-②_disk | 集成 | `evidence/M2/T-36_*` | 未开始 |
| T-37 | 拖拽 ISO + 静默导入，清理入口只删池卷不删原文件 | M2（M3a 复验 ISO 库侧） | M2-④_wizard、M3a-⑦_isolibrary | 系统 | `evidence/M2/T-37_*` | 未开始 |
| T-38 | NAT 一键上网 + 桥接同网段；断网注入回滚成功 | M3b | M3b-①_nat_bridge | 故障 | `evidence/M3b/T-38_*` | 未开始 |

---

## 3. 门与验收项对照

| 门 | 验收项 | 数量 |
|---|---|---|
| P0 | 无 T-xx，以 7 项前置为准（见《KVM助手-P0环境基线与决策记录.md》§4） | — |
| M0 | 无 T-xx，以编译/亮暗/单实例/关于/DConfig 为准 | — |
| M1 | T-01、T-02、T-03、T-04、T-05、T-16、T-32a、T-33、T-34、T-35 | 10 |
| M2 | T-06、T-07、T-08、T-12、T-21、T-22、T-23、T-24、T-25、T-26、T-27、T-36、T-37 | 13 |
| M3a | T-09、T-10、T-11、T-13、T-14、T-15、T-28、T-29、T-30、T-31 | 10 |
| M3b | T-38 | 1 |
| M4 | T-17、T-18、T-19、T-20、T-32b | 5 |

> 计数说明：原 38 项中 T-32 拆为 a/b 两个子项，故映射表共 39 行；T-29/T-30/T-31/T-36/T-37 存在跨门主验/复验，计数只归主验门。

---

## 4. 当前受限项（P0 预判）

| 验收项 | 预判风险 | 前置条件 |
|---|---|---|
| T-34 | 本机 `/dev/kvm` 缺失，正好可用于故障注入；但正常路径无法在 bare-metal 验证 | 需透传设备或备用机 |
| T-33 | RepairSystem 真实修复效果未验证，可能触发 UI 降级分支 | 测试 VM 注入 dpkg 半配置 |
| T-38 | 本机无有线物理网卡，桥接无法通过 | 需外部测试机，否则灰置并按「受限通过」记录 |
| T-21 / T-07 | UEFI nvram 同步性、显卡型号需实测定稿 | 依赖 /dev/kvm 可用 |
| T-01 / T-03 / T-35 | 涉及 pkexec 与消费者检测，非交互会话无法执行 | 交互桌面会话 |

---

## 5. 维护规则

1. 每个任务归档时，把对应 T-xx 的状态改为「通过 / 失败 / 受限通过」，并填入实际证据路径。
2. 门评审前按 §3 对照表逐项核对；有未通过项则门不开放。
3. 「受限通过」必须写明受限原因与补偿验证，且需用户签字确认；不得直接记为「通过」。
4. 本矩阵随方案/流程版本变更同步更新版本号，但不改变发布版本号。
