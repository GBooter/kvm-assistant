# 阶段 1 · SPICE/Qt 桥接 spike 报告（2026-12-16）

- 关联方案：`design/KVM助手-独立SPICE查看器方案设计_2026-12-16.md` v2 §3.1 / §6 阶段 1
- 版本线：1.5.0（与已签字的 1.4.1 分离；本轮不动产品主代码、不 bump 版本）
- 代码：`spike/阶段1-spice-qt桥接/`（独立 CMake 工程，未并入主程序）

## 0. 结论先行

阶段 1 的**技术可行性验证通过**：spice-glib 0.42 的 channel、原始帧缓冲、脏矩形、输入通道均可在 Qt6 进程内驱动；glib/Qt 双事件循环用 `QTimer(1ms)` 非阻塞驱动可达约 **935 次/秒**，帧缓冲可实时转 `QImage` 并显示。

但方案 §9 的“阶段 1 硬指标（无 virt-viewer 环境下对运行中 deepin25.3 打开显示并完成一次登录）”**未在本容器环境完全达成**：Deepin ISO 在 TCG 下报 `Boot failed: could not read from CDROM (code 0003)`，没有进入可登录的 guest 桌面；这是宿主/ guest 引导环境问题，不是桥接链路问题。真实 libvirt 域（V1）与 `/dev/kvm` 仍不具备，运行态 XML 解析部分留待具备条件的宿主验证。

## 1. 实测结果

| 验证项 | 结果 | 证据 |
|---|---|---|
| 构建（Qt6 Widgets + spice-glib 0.42） | ✅ 通过 | `cmake --build build2`：编译、MOC、链接全通过 |
| `channel-new` 四类通道 | ✅ main(1)/display(2)/inputs(3)/cursor(4) 全部到达 | `spice-channel-connect-5912.log` |
| `display-primary-create` | ✅ 720x400 stride=2880 fmt=32；640x480 stride=2560；1024x768 stride=4096 | 各 spike 日志 |
| `display-invalidate` 脏矩形 | ✅ 首帧全量 + 后续局部更新，BIOS/iPXE 文本画面持续刷新 | `spice-frame-bios.png` |
| 帧缓冲 → QImage | ✅ `SPICE_SURFACE_FMT_32_xRGB(32)` → `QImage::Format_RGB32`，`stride=width*4` 正确 | 日志 `QtFmt=4` |
| 分辨率动态切换 | ✅ 720x400 → 1024x768 时收到第二次 `primary-create` | `spike-ventoy-5913.log` |
| `inputs` 通道 | ✅ 鼠标移动/左键、按键 A、Ctrl+Alt+Del 调用成功；`input=2` | `spike-ventoy-5913.log` |
| `cursor` 通道 | ✅ 收到 `cursor-move`，坐标准确更新（512,384） | `spike-ventoy-5913.log` |
| glib/Qt 桥接 | ✅ `g_main_context_iteration(nullptr, FALSE)` 由 QTimer 驱动约 935 次/秒 | 状态行 `glib=~935/s` |
| 无 virt-viewer 打开显示 | ✅ spike 进程不依赖 virt-viewer，纯 spice-glib 连 SPICE 端口 | 进程依赖检查 |

## 2. 关键 API 校正（写进阶段 2 代码）

1. **`channel-new` 后必须显式调用 `spice_channel_connect(channel)`**。只等 `spice_session_connect()` 会创建通道但不连接，display/cursor/inputs 信号永远不到来。加上后四类通道立即 `channel-event 10`（OPENED），帧回调随之出现。
2. **`SpiceSession` 的 `host`/`port` 属性都是 `gchar*`（字符串）**，不是整数。传 `int port` 会破坏 GObject varargs 并导致段错误；正确写法：
   ```cpp
   const QByteArray hostBytes = host.toUtf8();
   const QByteArray portBytes = QByteArray::number(port);
   g_object_set(session, "host", hostBytes.constData(),
                "port", portBytes.constData(), nullptr);
   ```
3. `display-primary-create` 回调参数是拆开的 `(format, width, height, stride, shmid, data)`，不是 `SpiceDisplayPrimary*`；`SpiceDisplayPrimary` 结构供 `spice_display_channel_get_primary()` 使用。
4. Qt 与 glib/gio 同翻译单元时，`GDBusSignalInfo::signals` 与 Qt 的 `signals` 宏冲突；先包含 glib/spice 头再 `#undef signals`，最后包含 Qt 头。
5. 本机 spice-glib 运行时额外缺 `libphodav-3.0-0`、`libusbredirhost1`，已从 apt 解包到 `/tmp/spice-probe/root`，链接与运行依赖已补齐（见 spike README）。

## 3. 未达项与限制（如实记录）

| 项 | 状态 | 原因 |
|---|---|---|
| Deepin 25.3 guest 登录 | ❌ 未达 | TCG 下 ISO 引导失败：`Boot failed: could not read from CDROM (code 0003)`；首帧为黑屏，无后续脏矩形 |
| V1 真实 libvirt 域 / `/dev/kvm` | ❌ 不具备 | 与 T-20 同批环境闸门，容器无 KVM 设备、无 qemu 用户、域列表空 |
| 运行态 XML 取 SPICE 端口 | ⏸ 未实测 | 代码路径已在方案中确认（`virDomainGetXMLDesc(VIR_DOMAIN_XML_SECURE)`），spike 用直连端口 5911/5912/5913 替代 |
| 生产级 glib/Qt 桥接 | ⏸ 未做 | spike 用 QTimer，生产版应按方案改 `QSocketNotifier` 监听 glib wakeup fd |
| 脏矩形局部重绘 / QOpenGLWidget | ⏸ 未做 | spike 用 QLabel 全量刷新；已证明回调与数据可用，性能可再测 |

## 4. 结论与下一步

- **可以进入阶段 2**：真内嵌的核心不确定点（glib/Qt 桥接、原始帧缓冲、输入通道）已实证；且已拿到阶段 2 必须遵循的 `spice_channel_connect` 与属性类型坑位。
- 不建议现在改产品主代码前再等 Deepin guest：guest 引导失败是 QEMU/ISO 环境问题，不阻塞控制台骨架开发；阶段 2-6 完成后，在具备 KVM/V1 的宿主做完整端到端验收。
- 本轮**未提交 Git**（用户尚未要求提交；效果图与 spike 均处于评审/验证态）。

## 5. 证据文件

- `spice-channel-connect-5912.log`：显式连接后的四类通道、primary-create、first invalidate、帧率基线。
- `spice-frame-bios.png`：SeaBIOS/iPXE 文本画面，证明原始帧缓冲正确转为可视画面。
- `spike-deepin-5911.log`：Deepin ISO 实例，primary 640x480、输入事件成功、但 guest 未引导。
- `spike-ventoy-5913.log`：Ventoy 实例，分辨率切换、鼠标点击、按键、光标移动。
- `spice-frame-ventoy-boot.png`：Ventoy 引导早期文本帧。
- 源码与构建说明：`spike/阶段1-spice-qt桥接/main.cpp`、`README.md`、`CMakeLists.txt`。
