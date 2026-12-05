# G5-B 发布材料验证记录（man page / lintian 清零）

- 日期：2026-12-06
- 版本：`0.5.0-39`（`debian/changelog`）
- 范围：G4 条件清单中的「man page」项
- 载体：测试 VM `m4-test-v1`（deepin 25.3）
- 约束：未在宿主安装包；验证后 V1 卸载并清理

## 1. 改动

| 项 | 内容 |
|---|---|
| man 源 | 新增 `resources/man/kvm-assistant.1`（英文 groff man，含 NAME/SYNOPSIS/DESCRIPTION/OPTIONS/FILES/ENVIRONMENT/SEE ALSO/AUTHOR/COPYRIGHT） |
| 安装 | `src/CMakeLists.txt` 增加 `install(... DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)` |
| 版本 | `0.5.0-39` |

说明：命令行选项来自 `QCommandLineParser` 的 `-h/--help` 与 `-v/--version`；配置文件与状态文件路径按 `QStandardPaths` 实际位置书写；polkit action 与 DConfig 路径与包内一致。

## 2. 验证

| 检查 | 结果 | 证据 |
|---|---|---|
| 渲染 | `groff -man -Tutf8` 与 `man --local-file` 正常，无 groff 告警 | `G5B_man_render.log` |
| 打包 | `0.5.0-39` 构建成功，包内 `/usr/share/man/man1/kvm-assistant.1.gz` | `deb/G5B_deb-build.log`、`dpkg-deb -c` |
| lintian | **0E / 0I / 0W**（`no-manual-page` 已消除，rc=0 无输出） | `deb/G5B_lintian.log` |
| V1 安装 | 0.5.0-39 安装成功；`man --where kvm-assistant` → `/usr/share/man/man1/kvm-assistant.1.gz` | `G5B_man_render.log` |
| V1 渲染 | `man kvm-assistant` 首屏正常（NAME/SYNOPSIS/DESCRIPTION） | 同上 |
| 卸载 | `dpkg -P` 后查无此包 | 终端记录 |
| 回归 | `ctest` 44/44（无源码变更） | `G5B_ctest.log` |

## 3. 结论

- **man page 完成，lintian 告警清零（0E/0I/0W）**。
- G4 条件清单剩余 2 项：商店材料与隐私声明、helper/polkit 预审材料。

## 4. 清理

- V1 内卸载包；删除 `/tmp` deb 与安装/卸载日志。
