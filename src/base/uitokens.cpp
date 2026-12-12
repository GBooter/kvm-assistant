#include "uitokens.h"

#include <QRegularExpression>

#include <cmath>

namespace uitokens {

namespace {

// 色值表：design/KVM助手-UI改版设计提案.html v1.6 的 :root / [data-theme=dark]。
// 亮色中被 WCAG 实测判不达 4.5:1 的四个值就地加深（色相不变），理由与前后
// 对比度记于 evidence/P2/contrast/CONTRAST.md。括号内为该色在最差浅背景
// Surface3(#eef2f4) 上的对比度，原值→修正后：
//   TextTertiary #8d9aa5 -> #5f6b76   (2.55 -> 4.84)
//   Brand        #0d9488 -> #0a6e66   (3.32 -> 5.43)
//   Success      #159447 -> #0f7a3a   (3.48 -> 4.82)
//   Warning      #b8700a -> #9a5f08   (3.48 -> 4.64)
// 暗色中 TextTertiary 提案 #8d9aa5 在 Surface3 仅 4.33、Danger #f87171 仅 4.50
// （贴线），分别提到 #9fadb8 (5.42) 与 #fa8b8b (5.42)，色相不变。

const char *colorFor(Theme theme, const char *lightValue, const char *darkValue)
{
    return theme == Theme::Dark ? darkValue : lightValue;
}

} // namespace

QString roleColor(Theme theme, Role role)
{
    // 亮色取提案 :root（含实测修正），暗色取 [data-theme=dark]。
    switch (role) {
    case Role::TextPrimary:
        return QStringLiteral("%1").arg(colorFor(theme, "#16212b", "#e8edf1"));
    case Role::TextSecondary:
        return QStringLiteral("%1").arg(colorFor(theme, "#5b6b78", "#aab7c2"));
    case Role::TextTertiary:
        return QStringLiteral("%1").arg(colorFor(theme, "#5f6b76", "#9fadb8"));
    case Role::Brand:
        return QStringLiteral("%1").arg(colorFor(theme, "#0a6e66", "#5dcaa5"));
    case Role::Success:
        return QStringLiteral("%1").arg(colorFor(theme, "#0f7a3a", "#4ade80"));
    case Role::Warning:
        return QStringLiteral("%1").arg(colorFor(theme, "#9a5f08", "#fbbf24"));
    case Role::Danger:
        return QStringLiteral("%1").arg(colorFor(theme, "#c62828", "#fa8b8b"));
    case Role::Info:
        return QStringLiteral("%1").arg(colorFor(theme, "#2563eb", "#7aa2ff"));
    case Role::Bg:
        return QStringLiteral("%1").arg(colorFor(theme, "#f2f5f7", "#14181c"));
    case Role::Surface:
        return QStringLiteral("%1").arg(colorFor(theme, "#ffffff", "#1f252a"));
    case Role::Surface2:
        return QStringLiteral("%1").arg(colorFor(theme, "#f7f9fa", "#252c32"));
    case Role::Surface3:
        return QStringLiteral("%1").arg(colorFor(theme, "#eef2f4", "#2d353c"));
    case Role::SuccessBg:
        return QStringLiteral("%1").arg(colorFor(theme, "#e8f7ee", "#143024"));
    case Role::WarningBg:
        return QStringLiteral("%1").arg(colorFor(theme, "#fff4e2", "#3a2b12"));
    case Role::DangerBg:
        return QStringLiteral("%1").arg(colorFor(theme, "#fdecea", "#3a1e1e"));
    case Role::InfoBg:
        return QStringLiteral("%1").arg(colorFor(theme, "#eaf1ff", "#1c2a46"));
    }
    return QString();
}

QString spacingToken(int step)
{
    switch (step) {
    case 1: return QStringLiteral("4px");
    case 2: return QStringLiteral("8px");
    case 3: return QStringLiteral("12px");
    case 4: return QStringLiteral("16px");
    case 6: return QStringLiteral("24px");
    case 8: return QStringLiteral("32px");
    case 12: return QStringLiteral("48px");
    case 16: return QStringLiteral("64px");
    default: return QString();
    }
}

QString radiusToken(int size)
{
    switch (size) {
    case 8: return QStringLiteral("8px");
    case 12: return QStringLiteral("12px");
    case 16: return QStringLiteral("16px");
    default: return QString();
    }
}

namespace {

// 解析 "#rrggbb"，失败返回 false。
bool parseHex(const QString &hexColor, int &r, int &g, int &b)
{
    static const QRegularExpression re(QStringLiteral("^#([0-9a-fA-F]{6})$"));
    const auto match = re.match(hexColor);
    if (!match.hasMatch())
        return false;
    const QString h = match.captured(1);
    r = h.mid(0, 2).toInt(nullptr, 16);
    g = h.mid(2, 2).toInt(nullptr, 16);
    b = h.mid(4, 2).toInt(nullptr, 16);
    return true;
}

double linearize(int channel)
{
    const double c = channel / 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

} // namespace

double relativeLuminance(const QString &hexColor)
{
    int r = 0, g = 0, b = 0;
    if (!parseHex(hexColor, r, g, b))
        return -1.0;
    return 0.2126 * linearize(r) + 0.7152 * linearize(g) + 0.0722 * linearize(b);
}

double contrastRatio(const QString &fg, const QString &bg)
{
    const double l1 = relativeLuminance(fg);
    const double l2 = relativeLuminance(bg);
    if (l1 < 0 || l2 < 0)
        return -1.0;
    const double light = l1 > l2 ? l1 : l2;
    const double dark = l1 > l2 ? l2 : l1;
    return (light + 0.05) / (dark + 0.05);
}

bool meetsTextAA(const QString &fg, const QString &bg)
{
    return contrastRatio(fg, bg) >= 4.5;
}

bool meetsLargeTextAA(const QString &fg, const QString &bg)
{
    return contrastRatio(fg, bg) >= 3.0;
}

int textAlpha(TextEmphasis emphasis)
{
    switch (emphasis) {
    case TextEmphasis::Primary:   return 255;
    case TextEmphasis::Secondary: return 190;
    case TextEmphasis::Tertiary:  return 145;
    }
    return 255;
}

QString textColorStyle(const QString &baseHex, TextEmphasis emphasis)
{
    int r = 0, g = 0, b = 0;
    if (!parseHex(baseHex, r, g, b))
        return QStringLiteral("color: %1;").arg(baseHex);  // 非法 hex 退化为纯色
    return QStringLiteral("color: rgba(%1,%2,%3,%4);")
        .arg(r).arg(g).arg(b).arg(textAlpha(emphasis));
}

// ---------- 向后兼容（旧 API，返回值保持不变） ----------
QString errorColor()
{
    return QStringLiteral("#c62828");
}

QString successColor()
{
    return QStringLiteral("#2e7d32");
}

QString errorTextStyle()
{
    return QStringLiteral("color: %1;").arg(errorColor());
}

QString successTextStyle()
{
    return QStringLiteral("color: %1;").arg(successColor());
}

QString statusTextStyle(bool ok)
{
    return ok ? successTextStyle() : errorTextStyle();
}

} // namespace uitokens
