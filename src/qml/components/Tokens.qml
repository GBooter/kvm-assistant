// 设计令牌（QML 侧统一色值/间距/圆角来源）——【方案】§2.4 / §5
// 色值严格镜像 src/base/uitokens.cpp::roleColor（亮/暗两套），确保与 test_uitokens 一致。
// 用法：import "components" 后直接 Tokens.textPrimary / Tokens.spacing(2) / Tokens.radius(8)
// 门禁：本文件是唯一允许出现 #rrggbb 的 QML（tests/check_no_hardcoded_colors.py 白名单）。
pragma Singleton
import QtQuick 2.15

QtObject {
    readonly property bool isQt6: true

    // 主题：false=亮色 / true=暗色，由 Shell.darkTheme 单一来源驱动
    // （C++ main_qml.cpp 订阅 DGuiApplicationHelper::themeTypeChanged 并写入 Shell）。
    readonly property bool dark: (typeof Shell !== "undefined" && Shell) ? Shell.darkTheme : false

    // ---- 语义色（对齐 uitokens::Role，亮色取提案实测修正，暗色取 dark 主题）----
    readonly property color textPrimary:   dark ? "#e8edf1" : "#16212b"
    readonly property color textSecondary: dark ? "#aab7c2" : "#5b6b78"
    readonly property color textTertiary:  dark ? "#9fadb8" : "#5f6b76"

    readonly property color brand:   dark ? "#5dcaa5" : "#0a6e66"
    readonly property color success: dark ? "#4ade80" : "#0f7a3a"
    readonly property color warning: dark ? "#fbbf24" : "#9a5f08"
    readonly property color danger:  dark ? "#fa8b8b" : "#c62828"
    readonly property color info:    dark ? "#7aa2ff" : "#2563eb"

    readonly property color bg:       dark ? "#14181c" : "#f2f5f7"
    readonly property color surface:  dark ? "#1f252a" : "#ffffff"
    readonly property color surface2: dark ? "#252c32" : "#f7f9fa"
    readonly property color surface3: dark ? "#2d353c" : "#eef2f4"

    readonly property color successBg: dark ? "#143024" : "#e8f7ee"
    readonly property color warningBg: dark ? "#3a2b12" : "#fff4e2"
    readonly property color dangerBg:  dark ? "#3a1e1e" : "#fdecea"
    readonly property color infoBg:    dark ? "#1c2a46" : "#eaf1ff"

    // ---- 几何令牌（对齐 uitokens::spacingToken / radiusToken）----
    function spacing(step) {
        switch (step) {
        case 1: return 4;  case 2: return 8;  case 3: return 12; case 4: return 16;
        case 6: return 24; case 8: return 32; case 12: return 48; case 16: return 64;
        default: return 0;
        }
    }
    function radius(size) {
        return size === 8 || size === 12 || size === 16 ? size : 0;
    }
    // ---- 文字弱化透明度（对齐 uitokens::textAlpha: 255/190/145）----
    function alpha(emphasis) {
        switch (emphasis) {
        case "primary":   return 1.0;
        case "secondary": return 190 / 255;
        case "tertiary":  return 145 / 255;
        default:          return 1.0;
        }
    }
}
