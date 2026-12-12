#ifndef UITOKENS_H
#define UITOKENS_H

// 设计令牌底座（B0）：把语义色、文字色、背景色、间距与圆角收敛到单一来源，
// 并提供 WCAG 2.1 相对亮度/对比度计算，供测试实测亮/暗两套组合是否达 AA。
//
// 兼容约束：文件下半部分的 errorColor()/successColor() 等旧函数签名与返回值
// 完全保留（现有页面仍在使用），新增 API 一律走 roleColor()/contrastRatio()。
// 本批次只提供 token 与计算函数，不修改任何页面样式——零视觉回归。

#include <QString>

namespace uitokens {

// ---------- 主题 ----------
enum class Theme { Light, Dark };

// ---------- 语义角色 ----------
// 取值来自 design/KVM助手-UI改版设计提案.html v1.6；其中亮色主题下若干色经
// WCAG 实测不达 4.5:1（见 evidence/P2/contrast/CONTRAST.md），已就地加深到
// 满足 AA 的最近色，色相保持不变。暗色主题为净新增（旧界面无暗色专用令牌）。
enum class Role {
    // 文字（前景）
    TextPrimary,    // 正文 / 标题
    TextSecondary,  // 次要说明
    TextTertiary,   // 辅助信息（原提案亮色 2.88:1，实测后加深）
    // 语义色（状态与操作）
    Brand,          // 品牌主色
    Success,        // 成功 / 正常
    Warning,        // 警告 / 待处理
    Danger,         // 危险 / 破坏性操作
    Info,           // 信息
    // 背景 / 表面
    Bg,             // 页面底色
    Surface,        // 卡片表面
    Surface2,       // 次级表面
    Surface3,       // 三级表面 / 占位
    // 语义色配套浅背景（badge / chip）
    SuccessBg,
    WarningBg,
    DangerBg,
    InfoBg,
};

// 按主题取角色的色值，返回 "#rrggbb"。未知组合返回空串。
QString roleColor(Theme theme, Role role);

// ---------- 几何令牌 ----------
// 间距：4px 基准；圆角：提案的 8/12/16。以字符串返回，便于直接拼 QSS。
QString spacingToken(int step);   // step ∈ {1,2,3,4,6,8,12,16}，返回 "Npx"
QString radiusToken(int size);    // size ∈ {8,12,16}，返回 "Npx"

// ---------- 文字弱化层级（B7） ----------
// 次要/弱化文字的统一透明度，替代各页散落的 190/145 魔法数。
//   Primary=255（不透明）· Secondary=190（次要说明）· Tertiary=145（更弱的辅助文字）
enum class TextEmphasis { Primary, Secondary, Tertiary };
int textAlpha(TextEmphasis emphasis);

// 生成 "color: rgba(r,g,b,a);"，baseHex 通常取 palette().color(QPalette::Text).name()，
// 这样既随主题（亮暗）自适应，又让透明度走统一语义。无效 hex 退化为不透明纯色。
QString textColorStyle(const QString &baseHex, TextEmphasis emphasis);

// ---------- WCAG 2.1 对比度 ----------
// 相对亮度：sRGB 分量线性化后按 0.2126R+0.7152G+0.0722B 加权。
// 入参为 "#rrggbb"；无效输入返回 -1。
double relativeLuminance(const QString &hexColor);

// 对比度：(L_light+0.05)/(L_dark+0.05)，范围 1~21；无效输入返回 -1。
double contrastRatio(const QString &fg, const QString &bg);

// AA 阈值判断：正文 4.5:1，大号文字（≥18pt 或 ≥14pt 粗体）3:1。
bool meetsTextAA(const QString &fg, const QString &bg);
bool meetsLargeTextAA(const QString &fg, const QString &bg);

// ---------- 向后兼容（旧 API，勿改返回值） ----------
QString errorColor();
QString successColor();
QString errorTextStyle();
QString successTextStyle();
QString statusTextStyle(bool ok);

} // namespace uitokens

#endif // UITOKENS_H
