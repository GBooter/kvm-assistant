#ifndef KVM_CONSOLE_SPICEFRAME_H
#define KVM_CONSOLE_SPICEFRAME_H

// 帧缓冲转换的纯逻辑（阶段 2）：SPICE surface 格式 → Qt 像素格式、
// 脏矩形裁剪、逐行拷贝的字节数计算。刻意不 include spice / QImage，
// 让格式映射与边界裁剪能在无图形会话环境下单测。
// 格式整数取自 spice-protocol enums.h（见阶段 1 报告）：
//   SPICE_SURFACE_FMT_32_xRGB = 32, 16_565 = 80, 32_ARGB = 96。

#include <QByteArray>
#include <QRect>
#include <QString>

namespace console {
namespace spiceframe {

// 以 spice 格式整数返回每像素字节数；未知格式返回 0。
int bytesPerPixel(int spiceFormat);

// 人类可读格式名（仅用于诊断日志，不含敏感信息）。
QString formatName(int spiceFormat);

// 把 SPICE display-invalidate 的 (x,y,w,h) 裁到 [0,width)×[0,height)，
// 返回空 QRect 表示无需重绘（越界或零面积）。
QRect clampDirtyRect(int x, int y, int w, int h, int width, int height);

// 计算单行需要拷贝的字节数（已裁剪的矩形 + stride/bpp 合法）。
// 任一参数非法返回 0。
int rowCopyBytes(int copyWidth, int bytesPerPixelValue);

// 控制台画面从 src 尺寸缩放到 dst 尺寸时是否应使用最近邻采样（而不是平滑插值）。
// 客户机 BIOS/GRUB/启动画面通常只有 640×480、1024×768，而窗口往往更大；
// 放大时用平滑插值会把小字号笔画抹糊（GRUB 中文菜单难以辨认），因此放大用最近邻
// 保留像素边界，缩小时仍用平滑采样避免锯齿。
// 任一尺寸非正时返回 false。
bool useNearestFilter(int sourceWidth, int sourceHeight,
                      int targetWidth, int targetHeight);

// 构造旧版客户机代理可接受的单显示器配置消息帧（SPICE mini-header +
// SPICE_MSGC_MAIN_AGENT_DATA + VDAgentMessage + VDAgentMonitorsConfig）。
// 不带 VD_AGENT_CONFIG_MONITORS_FLAG_PHYSICAL_SIZE / VDAgentMonitorMM 数组：
// spice-gtk 0.42 的 send_monitor_config 无条件附加物理尺寸数组，而
// spice-vdagent 0.22.1 等旧代理按旧长度精确校验并丢弃消息。
// width/height 非正时返回空 QByteArray。
QByteArray legacyMonitorConfigFrame(int width, int height);

} // namespace spiceframe
} // namespace console

#endif // KVM_CONSOLE_SPICEFRAME_H
