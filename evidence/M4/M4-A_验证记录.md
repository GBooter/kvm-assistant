# M4-A 打磨验证记录

- 日期：2026-11-24
- 授权范围：M4-A（T-32b、T-20 打包、T-19 异常 XML/单实例、T-17/T-18 离屏矩阵、i18n）
- 约束遵守：未安装到宿主、未重启 libvirtd、未改动宿主网络
- 基线：`e21df1d` → 本批完成后版本 **0.4.0**

## 1. 交付与证据

| 批次 | 内容 | 结果 |
|---|---|---|
| A1 T-32b | 状态文件 schema/字段类型/损坏 JSON 丢弃重建 | 现有 orchestrator 51 check 已覆盖：schema 版本不匹配、非法 stage、bool 类型冒充、截断 JSON 均 `ok=false` 重建 |
| A2 T-20 | 隔离副本 `dpkg-buildpackage`、lintian、内容/依赖/hardening | deb `0.4.0-1` 构建成功；lintian **0 E / 0 I / 1 W**（仅 no-manual-page）；BIND_NOW + PIE 生效 |
| A3 T-19 | 单实例 + 异常 XML | 单实例沿用 M0 证据；新增非法 XML 6 check（克隆/迁移/快照重写均拒绝并给错误）；真实断线重连未注入 |
| A4 T-17/T-18 | 离屏亮/暗调用、1x 与 1.75x 缩放、窗口/详情构造与截图 | `ui-matrix` 8 check ×2 通过；1x：960×640 / 900×620；1.75x：1680×1120 / 1575×1085，DPR=1.75 |
| A5 i18n | `lupdate` 更新 ts、`lrelease` 校验、qtbase 加载顺序 | 318 条消息全部 finished，lrelease 生成 318/318；qtbase 仍在首个 tr() 前加载 |

证据：
- `evidence/M4/M4-A_ctest.log`、`M4-A_unit-checks.log`、`M4-A_app-smoke.log`
- `evidence/M4/deb/`：`M4_deb-build.log`、`M4_lintian.log`、`M4_deb-content.log`、`M4_deb-control.log`、`M4_hardening.log`、deb/changes/buildinfo
- `evidence/M4/ui/`：1x 与 1.75x 主窗口/详情截图

## 2. 回归

- ctest **34/34 通过**；按 ctest 计断言 **915**（二进制逐项合计 907 + 第二次 hiDPI 8）。
- 应用离屏启动正常（124 为超时预期）。
- 打包在 `/tmp` 隔离副本进行，未安装到宿主。

## 3. 关键结论

- T-32b：schema 升级兼容路径成立（不匹配即丢弃重建，不崩溃）。
- T-20：包元数据修正 `policykit-1` → `polkitd, pkexec` 后，lintian 仅剩 man page 警告；内容包含二进制、qm、desktop、polkit policy、helper、DConfig。
- T-19：异常 XML 不再穿透到写操作；真实断线与重连仍缺注入环境。
- T-17/T-18：离屏构造与 1.75x 缩放几何正常并留存截图；**离屏平台不重绘主题调色板**，亮/暗视觉仍以 M0 真机截图为准；Wayland 无合成器，未验。
- i18n：源文案为中文，lupdate 自动形成 zh_CN 完整翻译；英文界面仍非本期目标。

## 4. M4-B 受限项（未完成，需环境/授权）

| 项 | 缺失条件 | 说明 |
|---|---|---|
| T-20 干净安装/装完即用/卸载 | 测试 VM | 未在宿主安装；需测试 VM 内执行安装、启动、卸载（T-04/T-05 同步） |
| T-19 断线重连 | 可控 libvirtd 启停环境 | 宿主有用户生产域，禁止重启服务 |
| T-17 Wayland 两组合 | Wayland 合成器 | 当前 X11 会话 |
| T-17 亮暗真机视觉 | 图形会话人眼/截图 | 离屏主题不重绘；M0 已有亮暗截图，但未覆盖 M3a/M3b 新页面 |
| T-18 真实高分屏溢出/截断 | 1.75 DPR 真机会话 | 现有 1.75x 离屏截图为几何冒烟，不等同人眼验收 |

## 5. 清理

- 隔离构建目录与解包目录在 `/tmp`，未写入系统；deb 产物归档于 `evidence/M4/deb/`。
- 测试截图归档于 `evidence/M4/ui/`。
