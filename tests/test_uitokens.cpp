#include "base/uitokens.h"

#include <cstdio>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

const char *themeName(uitokens::Theme t)
{
    return t == uitokens::Theme::Light ? "light" : "dark";
}

const char *roleName(uitokens::Role r)
{
    switch (r) {
    case uitokens::Role::TextPrimary: return "TextPrimary";
    case uitokens::Role::TextSecondary: return "TextSecondary";
    case uitokens::Role::TextTertiary: return "TextTertiary";
    case uitokens::Role::Brand: return "Brand";
    case uitokens::Role::Success: return "Success";
    case uitokens::Role::Warning: return "Warning";
    case uitokens::Role::Danger: return "Danger";
    case uitokens::Role::Info: return "Info";
    case uitokens::Role::Bg: return "Bg";
    case uitokens::Role::Surface: return "Surface";
    case uitokens::Role::Surface2: return "Surface2";
    case uitokens::Role::Surface3: return "Surface3";
    case uitokens::Role::SuccessBg: return "SuccessBg";
    case uitokens::Role::WarningBg: return "WarningBg";
    case uitokens::Role::DangerBg: return "DangerBg";
    case uitokens::Role::InfoBg: return "InfoBg";
    }
    return "?";
}

// 正文与语义色（作为前景文字时）必须达 AA 4.5:1。
const uitokens::Role kForegroundRoles[] = {
    uitokens::Role::TextPrimary, uitokens::Role::TextSecondary,
    uitokens::Role::TextTertiary, uitokens::Role::Brand,
    uitokens::Role::Success, uitokens::Role::Warning,
    uitokens::Role::Danger, uitokens::Role::Info,
};

// 文字实际可能出现的背景（不含语义浅背景，那组单独测徽章）。
const uitokens::Role kBackgroundRoles[] = {
    uitokens::Role::Surface, uitokens::Role::Surface2,
    uitokens::Role::Surface3, uitokens::Role::Bg,
};

void checkContrast(uitokens::Theme theme, uitokens::Role fg, uitokens::Role bg,
                   const char *label)
{
    const QString fgColor = uitokens::roleColor(theme, fg);
    const QString bgColor = uitokens::roleColor(theme, bg);
    const double ratio = uitokens::contrastRatio(fgColor, bgColor);
    if (ratio < 0) {
        std::printf("FAIL: %s invalid color\n", label);
        ++failures;
        ++checks;
        return;
    }
    // 输出矩阵行，供 evidence/P2/contrast/CONTRAST.md 引用。
    std::printf("MATRIX\t%s\t%s\t%s\t%s\t%s\t%.2f\t%s\n",
                themeName(theme), roleName(fg), roleName(bg),
                fgColor.toUtf8().constData(), bgColor.toUtf8().constData(), ratio,
                ratio >= 4.5 ? "PASS" : "FAIL");
    check(uitokens::meetsTextAA(fgColor, bgColor), label);
}

} // namespace

int main(int, char **)
{
    // ---------- 旧 API 回归（锁定，不得改变返回值） ----------
    check(uitokens::errorColor() == QStringLiteral("#c62828"),
          "error token matches the dominant legacy red");
    check(uitokens::successColor() == QStringLiteral("#2e7d32"),
          "success token matches the legacy green");
    check(uitokens::errorTextStyle() == QStringLiteral("color: #c62828;"),
          "error style is a complete stylesheet");
    check(uitokens::successTextStyle() == QStringLiteral("color: #2e7d32;"),
          "success style is a complete stylesheet");
    check(uitokens::statusTextStyle(true) == uitokens::successTextStyle(),
          "status true maps to success");
    check(uitokens::statusTextStyle(false) == uitokens::errorTextStyle(),
          "status false maps to error");

    // ---------- WCAG 计算正确性（已知参考值） ----------
    // 纯黑 vs 纯白 = 21:1；同色 = 1:1。
    check(uitokens::contrastRatio("#000000", "#ffffff") > 20.99, "black/white is 21:1");
    check(uitokens::contrastRatio("#ffffff", "#ffffff") > 0.99 &&
          uitokens::contrastRatio("#ffffff", "#ffffff") < 1.01, "same color is 1:1");
    check(uitokens::relativeLuminance("#000000") == 0.0, "black luminance is 0");
    check(uitokens::relativeLuminance("#ffffff") > 0.999, "white luminance is 1");
    check(uitokens::relativeLuminance("not-a-color") < 0, "invalid hex returns -1");
    check(uitokens::contrastRatio("#12345", "#ffffff") < 0, "invalid fg returns -1");
    check(uitokens::meetsLargeTextAA("#777777", "#ffffff"), "large text needs 3:1");
    check(!uitokens::meetsTextAA("#777777", "#ffffff"), "normal text needs 4.5:1");

    // ---------- 几何令牌 ----------
    check(uitokens::spacingToken(1) == QStringLiteral("4px"), "spacing step 1");
    check(uitokens::spacingToken(16) == QStringLiteral("64px"), "spacing step 16");
    check(uitokens::spacingToken(5).isEmpty(), "invalid spacing step");
    check(uitokens::radiusToken(12) == QStringLiteral("12px"), "radius 12");
    check(uitokens::radiusToken(10).isEmpty(), "invalid radius");

    // ---------- B7 文字弱化层级 ----------
    check(uitokens::textAlpha(uitokens::TextEmphasis::Primary) == 255,
          "textAlpha primary opaque");
    check(uitokens::textAlpha(uitokens::TextEmphasis::Secondary) == 190,
          "textAlpha secondary 190");
    check(uitokens::textAlpha(uitokens::TextEmphasis::Tertiary) == 145,
          "textAlpha tertiary 145");
    check(uitokens::textColorStyle(QStringLiteral("#16212b"),
                                   uitokens::TextEmphasis::Secondary)
              == QStringLiteral("color: rgba(22,33,43,190);"),
          "textColorStyle builds rgba from hex");
    check(uitokens::textColorStyle(QStringLiteral("not-a-color"),
                                   uitokens::TextEmphasis::Primary)
              == QStringLiteral("color: not-a-color;"),
          "textColorStyle falls back on invalid hex");

    // ---------- 亮/暗两套：所有前景 × 所有背景 ≥ 4.5:1 ----------
    const uitokens::Theme themes[] = {uitokens::Theme::Light, uitokens::Theme::Dark};
    for (uitokens::Theme theme : themes) {
        for (uitokens::Role fg : kForegroundRoles) {
            for (uitokens::Role bg : kBackgroundRoles) {
                checkContrast(theme, fg, bg, "foreground/background meets AA 4.5:1");
            }
        }
    }

    // ---------- 徽章：语义前景 on 配套浅背景 ≥ 4.5:1 ----------
    struct BadgePair { uitokens::Role fg; uitokens::Role bg; const char *name; };
    const BadgePair badges[] = {
        {uitokens::Role::Success, uitokens::Role::SuccessBg, "success badge"},
        {uitokens::Role::Warning, uitokens::Role::WarningBg, "warning badge"},
        {uitokens::Role::Danger,  uitokens::Role::DangerBg,  "danger badge"},
        {uitokens::Role::Info,    uitokens::Role::InfoBg,    "info badge"},
    };
    for (uitokens::Theme theme : themes) {
        for (const BadgePair &b : badges) {
            char label[96];
            std::snprintf(label, sizeof(label), "%s %s meets AA 4.5:1",
                          themeName(theme), b.name);
            checkContrast(theme, b.fg, b.bg, label);
        }
    }

    std::printf("%s: uitokens %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
