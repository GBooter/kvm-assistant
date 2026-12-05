# G5-A 发布材料验证记录（DCI 图标 / appId 定稿）

- 日期：2026-12-06
- 版本：`0.5.0-38`（`debian/changelog`）
- 范围：G4 条件清单中的「DCI 亮暗图标」与「appId 定稿」两项
- 载体：测试 VM `m4-test-v1`（deepin 25.3，X11 `:0`，1280×800）
- 约束：未在宿主安装包；未触碰生产域/池/镜像；验证后 V1 恢复亮色与 1280×800

## 1. 改动

| 项 | 内容 |
|---|---|
| appId 定稿 | `io.github.kvmassistant`；CMake 单一来源（desktop basename / DConfig / 单实例 / 图标名）。polkit action 保持 `org.kvmassistant.*`，属 helper 安全域，不与 appId 混用 |
| 图标资产 | `resources/icons/`：亮色 `io.github.kvmassistant.svg`、暗色 `io.github.kvmassistant-dark.svg`；hicolor 48/64/128 PNG；DCI `io.github.kvmassistant.dci`（16/24/32/48/64/96/128/256/512 × light/dark × 1/2/3） |
| 安装规则 | hicolor `scalable/apps`、`48x48/apps`、`64x64/apps`、`128x128/apps`；DCI 安装到 `/usr/share/dsg/icons/` |
| desktop | `Icon=kvm-assistant` → `Icon=io.github.kvmassistant`（`StartupWMClass` 保持 `kvm-assistant`） |
| 代码 | `main.cpp` 产品图标与 `MainWindow` 标题栏改用 `QIcon::fromTheme(APP_ID)`，缺失回退 `computer`；标题栏左侧图标 + 名称自绘，避免与 DTabBar 重叠 |

## 2. 验证

| 检查 | 结果 | 证据 |
|---|---|---|
| 构建 | 成功（Qt6/DTK6） | `G5A_deb-build.log` |
| 回归 | `ctest` 44/44 | `G5A_ctest.log` |
| desktop 校验 | `desktop-file-validate` 通过 | 运行输出 |
| lintian | `0E / 0I / 1W`（仅 `no-manual-page`，属剩余清单） | `deb/G5A_lintian.log` |
| 包内容 | desktop、hicolor SVG/PNG、DCI 均在包内 | `dpkg-deb -c` |
| V1 安装启动 | 0.5.0-38 安装成功，标题栏左侧显示品牌图标 + 「KVM 助手」 | `ui/G5_icon_light.png` |
| 启动器亮色 | 启动器显示品牌蓝圆角图标 | `ui/G5_launcher.png` |
| 启动器暗色 | 系统 `nirvana.dark` + 应用级 `themeType=2` 下，启动器取 DCI `normal.dark` 变体（背景更深） | `ui/G5_launcher_dark.png`、`ui/G5_dci_light_dark.png` |
| 卸载 | `dpkg -P` 后查无此包，图标/desktop/DCI 无残留 | 终端记录 |

## 3. 结论

- **DCI 亮暗图标与 appId 定稿完成**，G4 条件清单减少至 3 项（man page、商店材料与隐私声明、helper/polkit 预审材料）。
- appId 与 polkit 命名边界已明确：应用标识 `io.github.kvmassistant`；特权助手 action `org.kvmassistant.setup-helper`。

## 4. 清理

- V1 内卸载包；删除 `/tmp` deb、截图、日志、单实例 socket 与图标检查程序。
- 系统外观恢复 `nirvana.light`，应用级 `themeType` 恢复 1；启动器已关闭。
