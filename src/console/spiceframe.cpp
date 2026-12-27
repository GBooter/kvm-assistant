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

bool useNearestFilter(int sourceWidth, int sourceHeight,
                      int targetWidth, int targetHeight)
{
    if (sourceWidth <= 0 || sourceHeight <= 0 || targetWidth <= 0 || targetHeight <= 0)
        return false;
    // 只要有一个方向被放大就按放大处理：宽高比一致时两个方向结论相同。
    return targetWidth > sourceWidth || targetHeight > sourceHeight;
}

namespace {

// SPICE wire 常量（取自 spice-protocol enums.h / protocol.h / vd_agent.h）。
// 纯逻辑层刻意不 include spice 头，故在此以具名常量固化数值。
constexpr quint16 kMsgcMainAgentData = 107;   // SPICE_MSGC_MAIN_AGENT_DATA
constexpr quint32 kVdAgentProtocol = 1;       // VD_AGENT_PROTOCOL
constexpr quint32 kVdAgentMonitorsConfig = 2; // VD_AGENT_MONITORS_CONFIG
constexpr quint32 kFlagUsePos = 1;            // VD_AGENT_CONFIG_MONITORS_FLAG_USE_POS

constexpr int kMiniHeaderSize = 6;            // SpiceMiniDataHeader
constexpr int kVdAgentMessageSize = 20;       // VDAgentMessage
constexpr int kMonitorsConfigHeaderSize = 8;  // num_of_monitors + flags
constexpr int kMonConfigSize = 20;            // VDAgentMonConfig

void putU16(char *dst, quint16 value)
{
    dst[0] = static_cast<char>(value & 0xFF);
    dst[1] = static_cast<char>((value >> 8) & 0xFF);
}

void putU32(char *dst, quint32 value)
{
    dst[0] = static_cast<char>(value & 0xFF);
    dst[1] = static_cast<char>((value >> 8) & 0xFF);
    dst[2] = static_cast<char>((value >> 16) & 0xFF);
    dst[3] = static_cast<char>((value >> 24) & 0xFF);
}

} // namespace

QByteArray legacyMonitorConfigFrame(int width, int height)
{
    if (width <= 0 || height <= 0)
        return QByteArray();

    const quint32 payloadSize = static_cast<quint32>(kMonitorsConfigHeaderSize + kMonConfigSize);
    const quint32 bodySize = static_cast<quint32>(kVdAgentMessageSize) + payloadSize;
    QByteArray frame(kMiniHeaderSize + static_cast<int>(bodySize), Qt::Uninitialized);
    char *p = frame.data();

    // SpiceMiniDataHeader
    putU16(p, kMsgcMainAgentData);
    putU32(p + 2, bodySize);
    p += kMiniHeaderSize;

    // VDAgentMessage
    putU32(p, kVdAgentProtocol);
    putU32(p + 4, kVdAgentMonitorsConfig);
    putU32(p + 8, 0);          // opaque 低 32 位
    putU32(p + 12, 0);         // opaque 高 32 位
    putU32(p + 16, payloadSize);
    p += kVdAgentMessageSize;

    // VDAgentMonitorsConfig
    putU32(p, 1);              // num_of_monitors
    putU32(p + 4, kFlagUsePos); // 不置 PHYSICAL_SIZE：兼容旧版 vdagent 精确长度校验
    p += kMonitorsConfigHeaderSize;

    // VDAgentMonConfig（字段顺序 height, width, depth, x, y）
    putU32(p, static_cast<quint32>(height));
    putU32(p + 4, static_cast<quint32>(width));
    putU32(p + 8, 32);
    putU32(p + 12, 0);
    putU32(p + 16, 0);
    return frame;
}

} // namespace spiceframe
} // namespace console
