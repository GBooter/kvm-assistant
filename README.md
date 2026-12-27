<div align="center">

<img src="docs/images/icon.png" width="104" alt="KVM 虚拟机助手图标" />

# KVM 虚拟机助手

面向 deepin / UOS 25 的 KVM 虚拟机管理工具

[English](README.en.md) · **简体中文**

[![最新版本](https://img.shields.io/github/v/release/GBooter/kvm-assistant?display_name=tag)](https://github.com/GBooter/kvm-assistant/releases/latest)
[![许可证](https://img.shields.io/github/license/GBooter/kvm-assistant)](LICENSE)
![平台](https://img.shields.io/badge/platform-deepin%20%7C%20UOS%2025-0088cc)
![语言](https://img.shields.io/badge/language-中文%20%7C%20English-brightgreen)

</div>

> 本项目是社区开源项目，**不是 deepin 官方应用**。

**KVM 虚拟机助手（KVM Assistant）** 是一款为 deepin / UOS 25 打造的 KVM 虚拟机管理工具，基于 **Qt 6 / DTK 6 QML** 与 **libvirt** 实现。它提供类似 VMware Workstation 的主从布局与标签页控制台，内置 SPICE 显示，覆盖从环境检测、创建安装、日常开关机到快照、网络、存储与 ISO 管理的一站式体验。

## 界面截图

| 内置 SPICE 控制台 | 外部 virt-viewer 窗口显示 |
| :---: | :---: |
| ![主界面与内置 SPICE 控制台](docs/images/console.png) | ![外部 virt-viewer 窗口显示](docs/images/external-viewer.png) |
| 在主窗口标签页中直接显示虚拟机画面，支持适应窗口、全屏、截图、发送按键与更换 ISO | 可切换为外部 virt-viewer 窗口显示，关闭外部窗口后自动切回内置控制台 |

| 环境管家 | 网络编辑器 |
| :---: | :---: |
| ![环境管家](docs/images/environment.png) | ![网络编辑器](docs/images/network-editor.png) |
| 九项环境检测一屏总览，缺失项可一键安装或修复 | 自定义 NAT / 仅主机网段，管理仅用于虚拟机互通的私有网络 |

## 功能特性

### 环境管家

- **九项检测**：CPU 虚拟化、KVM 内核模块、`/dev/kvm` 设备、组件包、libvirtd 服务、用户组权限、`default` 网络、`default` 存储池、Win11 就绪度（OVMF / vTPM）。
- **一键处理**：一键安装缺失项、一键修复、卸载环境组件，执行进度与日志清晰可见；需要管理员权限时通过 polkit 弹窗授权。

### 虚拟机管理

- **6 步新建向导**：配置类型 → 安装介质 → 客户机系统 → 名称和位置 → 硬件 → 即将创建；支持典型 / 自定义两种配置、客户机系统自动识别，以及 Win11 UEFI / TPM 提示。
- **完整电源与生命周期**：启动、关机、重启、暂停、恢复、强制断电、重启到固件；危险操作独立分组并需二次确认。
- **快照与维护**：拍摄快照、转到快照、克隆、删除；虚拟机克隆、备份导出、重命名、备注、查看日志、删除。
- **虚拟机库**：文件夹分组、搜索、排序、收藏、拖拽归类，库面板宽度可拖动调整。

### 内置 SPICE 控制台

- 多标签内嵌 SPICE 显示，支持适应窗口、全屏、截图、发送常用按键（如 Ctrl+Alt+Del）、更换 ISO、切换外部显示。
- 关闭标签或切到主页只断开显示，**不会影响虚拟机电源状态**。
- 可切换使用外部 `virt-viewer` 窗口显示，关闭外部窗口后自动切回内置控制台。

### 网络编辑器

- 入口位于 **编辑 › 网络编辑器…**，也可在虚拟机 **设置 › 网络适配器** 页点击「管理网络…」进入。
- 支持修改 **NAT（default）** 与 **仅主机（hostonly0）** 网络网段；默认建议网段分别为 `192.168.1.0/24` 与 `192.168.10.0/24`。
- 保存前自动校验与主机网卡及其他虚拟网络的冲突，冲突配置会被提示并阻止；建议网段冲突时自动改用不冲突的候选网段。
- 支持创建 / 删除 **私有网络**（`forward mode='none'`）：接入同一私有网络的虚拟机之间可互相通信，但不能访问外部网络。
- 修改网段时自动热摘除并重挂运行中虚拟机使用该网络的网卡，任一步失败自动回滚，避免网络中断。

### ISO 镜像库与存储池

- **ISO 镜像库**：扫描目录、导入 / 下载镜像、收藏、搜索、计算 SHA-256、清理未使用项、一键挂载到虚拟机光驱。
- 本地 ISO 仅保存路径引用，**不会移动或复制用户文件**；当 QEMU 无法读取所选本地 ISO 时，会先征得用户同意再通过 POSIX ACL 授予最小读取权限。
- **存储池**：新建、查看、删除存储池，查看容量与卷列表。

### 外观与语言

- 亮色 / 暗色主题：跟随系统或手动指定，色值统一由 `Tokens.qml` 管理。
- 简体中文 / English 实时切换并持久化。

## 安装

### 系统要求

- deepin / UOS 25（amd64）
- DTK 6.7+、Qt 6.8+、libvirt / QEMU/KVM 运行环境

### 从 Release 安装

前往 [Releases](https://github.com/GBooter/kvm-assistant/releases/latest) 下载最新的 `.deb` 安装包（例如 `kvm-assistant_2.0.21-1_amd64.deb`），然后执行：

```bash
sudo apt install ./kvm-assistant_2.0.21-1_amd64.deb
```

`apt` 会自动补齐依赖，包括 `libdtk6declarative`、`libspice-client-glib-2.0-8`、`qml6-module-qtquick-shapes`、`libvirt0`、`aria2`、`acl` 等系统包。

### 从源码构建

安装构建依赖（deepin / UOS 25，可参考 `debian/control`）：

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
  libdtk6core-dev libdtk6gui-dev libdtk6declarative-dev \
  libvirt-dev libosinfo-1.0-dev libspice-client-glib-2.0-dev \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
  qml6-module-qtquick-window qml6-module-qtquick-shapes qml6-module-qtquick-dialogs \
  qml6-module-qt-labs-folderlistmodel qml6-module-qtquick-controls2-styles-chameleon
```

配置、构建并运行：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKVM_REQUIRE_SPICE=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
./build/src/kvm-assistant
```

> 说明：内置 SPICE 控制台需要 `spice-client-glib-2.0` 开发包。缺少该开发包时可将 `-DKVM_REQUIRE_SPICE=ON` 改为 `OFF`，构建会以外部 viewer 降级模式继续；正式 Release 安装包已内嵌 SPICE 控制台。

## 使用说明

首次启动可先在 **环境管家** 中完成九项检测；全部就绪后即可通过 **文件 › 新建虚拟机…** 或工具栏按钮创建虚拟机。

常用快捷键：

| 快捷键 | 功能 |
| --- | --- |
| `Ctrl+N` | 新建虚拟机 |
| `Ctrl+O` | 导入虚拟机 |
| `Ctrl+G` | 打开当前虚拟机设置 |
| `Ctrl+Alt+Enter` | 全屏 / 退出全屏控制台（`Esc` 也可退出全屏） |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | 下一个 / 上一个标签页 |
| `Ctrl+W` | 关闭当前标签页 |
| `F5` | 刷新 |
| `Ctrl+Q` | 退出 |

在虚拟机控制台内，按 `Ctrl+Alt` 可将鼠标和键盘释放回本机。

## 项目结构

| 路径 | 说明 |
| --- | --- |
| `src/base/` | libvirt 数据层与专属工作线程（读写、事件、网络逻辑） |
| `src/view/` | 控制器层（外壳状态、电源、配置、快照、存储、ISO、控制台、网络等） |
| `src/qml/` | Qt 6 / DTK 6 QML 界面（主窗口、对话框、配置页、向导、工具页） |
| `src/console/` | SPICE 控制台纯逻辑与 GLib 事件桥 |
| `src/helper/` | polkit 提权助手 `setup-helper` |
| `tests/` | CTest 单元测试与 QML 矩阵 / 主题探针测试 |
| `resources/` | 图标、桌面入口、polkit 策略、DConfig 元数据、手册页 |
| `debian/` | Debian 打包配置与 changelog |
| `store/` | 历史发布说明 |
| `evidence/` | 界面截图与验证证据 |

## 许可证

本项目基于 [GPL-3.0-or-later](LICENSE) 许可证开源。本项目为社区开源项目，与 deepin 官方无关。
