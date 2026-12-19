#ifndef KVM_CONSOLE_SPICEFRAME_H
#define KVM_CONSOLE_SPICEFRAME_H

// 帧缓冲转换的纯逻辑（阶段 2）：SPICE surface 格式 → Qt 像素格式、
// 脏矩形裁剪、逐行拷贝的字节数计算。刻意不 include spice / QImage，
// 让格式映射与边界裁剪能在无图形会话环境下单测。
// 格式整数取自 spice-protocol enums.h（见阶段 1 报告）：
//   SPICE_SURFACE_FMT_32_xRGB = 32, 16_565 = 80, 32_ARGB = 96。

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

} // namespace spiceframe
} // namespace console

#endif // KVM_CONSOLE_SPICEFRAME_H
