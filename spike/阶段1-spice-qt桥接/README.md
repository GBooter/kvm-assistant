# 阶段 1 · SPICE/Qt 桥接 spike

目的：验证方案 v2 §3.1/§6 阶段 1 的三个关键假设，不接入产品主代码：

1. spice-glib 0.42 的 `channel-new` / `display-primary-create` / `display-invalidate` 回调能在 Qt 进程内收到；
2. `SpiceDisplayPrimary` 原始帧缓冲能按 `SPICE_SURFACE_FMT_*` 转成 `QImage` 并实时显示；
3. `inputs` / `cursor` 通道能收到 Qt 侧转发的鼠标/键盘事件，且 glib 主循环可由 Qt 事件循环非阻塞驱动。

## 依赖（本机为免安装解包方式）

spice-glib dev/runtime 与 spice-protocol dev 解包在 `/tmp/spice-probe/root`，构建/运行需设置：

```bash
export PKG_CONFIG_SYSROOT_DIR=/tmp/spice-probe/root
export PKG_CONFIG_PATH=/tmp/spice-probe/root/usr/lib/x86_64-linux-gnu/pkgconfig:/tmp/spice-probe/root/usr/share/pkgconfig
export LD_LIBRARY_PATH=/tmp/spice-probe/root/usr/lib/x86_64-linux-gnu:$LD_LIBRARY_PATH
```

> 运行时当前缺 `libphodav-3.0.so.0` 与 `libusbredirhost.so.1` 两个间接依赖；解包这两个库的操作在受限沙箱中未获放行，见阶段 1 报告。

## 构建

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

## 运行

先启动一个开启 SPICE 的 VM，例如：

```bash
qemu-system-x86_64 -m 2048 -accel tcg -vga qxl -display none \
  -spice port=5900,disable-ticketing=on \
  -cdrom "/media/Nano/Date1/软件/ISO/deepin-desktop-community-25.3.0-amd64.iso"
```

再运行 spike：

```bash
./build/spice-qt-spike 127.0.0.1 5900
```

窗口底部实时显示：帧尺寸/stride/格式、`display-primary-create` 次数、invalidate 次数与每秒次数、glib 迭代次数、输入事件数与光标坐标。点击「发送鼠标点击」「发送按键 A」「发送 Ctrl+Alt+Del」验证 inputs 通道。

## 与生产代码的差异

- 桥接用 `QTimer(1ms)` 驱动 `g_main_context_iteration(nullptr, FALSE)`；生产版应改为 `QSocketNotifier` 监听 glib wakeup fd。
- 显示用 `QLabel::setPixmap` 全量刷新；生产版应按 `display-invalidate` 脏矩形局部 `update()`，必要时换 `QOpenGLWidget`。
- 未做 glib 工作线程隔离；生产版按方案 v2 把连接/渲染放线程，主线程只收 `QImage`。
- 光标用红色矩形示意，未解析 `SpiceCursorShape.data` 的真实像素。
