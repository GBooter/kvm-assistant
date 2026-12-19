#include "spiceframe.h"

namespace console {
namespace spiceframe {

// spice-protocol enums.h：SPICE_SURFACE_FMT_*
namespace Fmt {
constexpr int xrgb32 = 32;
constexpr int rgb565 = 80;
constexpr int argb32 = 96;
} // namespace Fmt

int bytesPerPixel(int spiceFormat)
{
    switch (spiceFormat) {
    case Fmt::xrgb32:
    case Fmt::argb32:
        return 4;
    case Fmt::rgb565:
        return 2;
    default:
        return 0;
    }
}

QString formatName(int spiceFormat)
{
    switch (spiceFormat) {
    case Fmt::xrgb32: return QStringLiteral("32_xRGB");
    case Fmt::argb32: return QStringLiteral("32_ARGB");
    case Fmt::rgb565: return QStringLiteral("16_565");
    default: return QStringLiteral("unknown(%1)").arg(spiceFormat);
    }
}

QRect clampDirtyRect(int x, int y, int w, int h, int width, int height)
{
    if (width <= 0 || height <= 0 || w <= 0 || h <= 0)
        return QRect();
    // 脏矩形是半开区间 [x, x+w) × [y, y+h)。必须先用原始 x/y 算出右/下边界
    // 再整体夹到画布：若先把 x 夹到 0 再算 x+w，负起点矩形会被错误放大
    // （例：x=-20,w=40 应为 [0,20)，先夹 x 会得 [0,40)）。
    const int left = qBound(0, x, width);
    const int top = qBound(0, y, height);
    const int right = qBound(0, x + w, width);
    const int bottom = qBound(0, y + h, height);
    if (right <= left || bottom <= top)
        return QRect();
    return QRect(left, top, right - left, bottom - top);
}

int rowCopyBytes(int copyWidth, int bpp)
{
    if (copyWidth <= 0 || bpp <= 0)
        return 0;
    return copyWidth * bpp;
}

} // namespace spiceframe
} // namespace console
