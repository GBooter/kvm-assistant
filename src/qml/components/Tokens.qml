// 设计令牌（QML 侧统一色值/间距/圆角来源）——对齐《KVM助手-VMware风格界面设计图》
// 强调色与字体同步 DDE 系统设置（SystemTheme 由 C++ 注入）；亮/暗两套取值由活动色派生。
pragma Singleton
import QtQuick 2.15

QtObject {
    readonly property bool isQt6: true

    // 主题：false=亮色 / true=暗色，由 Shell.darkTheme 单一来源驱动
    readonly property bool dark: (typeof Shell !== "undefined" && Shell) ? Shell.darkTheme : false

    // ---- 系统活动色（DDE 外观设置）----
    readonly property color systemAccent: {
        if (typeof SystemTheme !== "undefined" && SystemTheme && SystemTheme.accentColor)
            return SystemTheme.accentColor;
        return "#0081ff";
    }
    readonly property color systemDarkAccent: {
        if (typeof SystemTheme !== "undefined" && SystemTheme && SystemTheme.darkAccentColor)
            return SystemTheme.darkAccentColor;
        return systemAccent;
    }
    function colorOf(c) {
        // 统一转换为带 r/g/b/a 通道的颜色对象（兼容字符串色值）。
        return (typeof c === "string") ? Qt.darker(c, 1.0) : c;
    }
    function mixColor(a, b, t) {
        var ca = colorOf(a);
        var cb = colorOf(b);
        return Qt.rgba(ca.r + (cb.r - ca.r) * t,
                       ca.g + (cb.g - ca.g) * t,
                       ca.b + (cb.b - ca.b) * t,
                       1.0);
    }
    function alphaColor(c, a) {
        var cc = colorOf(c);
        return Qt.rgba(cc.r, cc.g, cc.b, a);
    }

    // ---- 基础表面 ----
    readonly property color pageBg:      dark ? "#0d1116" : "#e9edf1"
    readonly property color windowBg:    dark ? "#1b1f25" : "#f4f6f8"
    readonly property color surface:     dark ? "#242930" : "#ffffff"
    readonly property color surface2:    dark ? "#2a3038" : "#f7f9fb"
    readonly property color sidebar:     dark ? "#171a1f" : "#eef1f5"
    readonly property color chrome:      dark ? "#1f242b" : "#f2f4f7"
    readonly property color menuBg:      dark ? "#282e36" : "#ffffff"
    readonly property color border:      dark ? "#333b46" : "#dde3ea"
    readonly property color borderStrong:dark ? "#44505e" : "#c7d0da"
    // 兼容旧令牌名：surface3 作为描边/分隔色使用
    readonly property color surface3:    border
    readonly property color bg:          dark ? "#1b1f25" : "#f4f6f8"

    // ---- 文本 ----
    readonly property color textPrimary:   dark ? "#e8edf3" : "#1b232c"
    readonly property color menuText:      dark ? "#f4f8fc" : "#080d12"
    readonly property color textSecondary: dark ? "#b6c2cf" : "#46535f"
    readonly property color textTertiary:  dark ? "#93a1af" : "#5a6773"

    // ---- 品牌与语义色（全部由系统活动色派生，随控制中心活动色即时同步）----
    readonly property color accent:       dark ? mixColor(systemAccent, "#ffffff", 0.18) : systemAccent
    readonly property color brand:        accent
    readonly property color brandStrong:  dark ? mixColor(accent, "#ffffff", 0.12) : Qt.darker(accent, 1.18)
    // 主按钮底色：白字对比度须 ≥4.5:1（亮色 darker 1.18 → 5.03；暗色需再压深至 4.76）。
    readonly property color primaryBg:      dark ? Qt.darker(accent, 1.30) : Qt.darker(accent, 1.18)
    readonly property color primaryBgHover: Qt.darker(primaryBg, 1.12)
    readonly property color brandWeak:   dark ? mixColor(surface, accent, 0.28) : mixColor(surface, accent, 0.14)
    readonly property color brandText:   dark ? mixColor(accent, "#ffffff", 0.38) : Qt.darker(accent, 1.32)
    // 选中态：活动色浅底 + 活动色深字，确保高亮下文字清晰可读。
    readonly property color selectedBg:     dark ? mixColor(surface, accent, 0.30) : mixColor(surface, accent, 0.14)
    readonly property color selectedBgHover:dark ? mixColor(surface, accent, 0.40) : mixColor(surface, accent, 0.22)
    readonly property color selectedFg:     dark ? mixColor(accent, "#ffffff", 0.50) : Qt.darker(accent, 1.38)
    readonly property color selectedBorder: dark ? mixColor(accent, "#ffffff", 0.25) : Qt.darker(accent, 1.08)
    readonly property color success:     dark ? "#4cc27f" : "#147a40"
    readonly property color warning:     dark ? "#e0aa3e" : "#8a5c00"
    readonly property color danger:      dark ? "#f47a7a" : "#c03333"
    readonly property color info:        dark ? "#57a8ff" : "#0064cc"
    readonly property color violet:      dark ? "#9b86ff" : "#7a5af8"

    // ---- 固定前景与装饰色（同样集中管理，避免散落硬编码）----
    readonly property color inverseText:     "#ffffff"
    readonly property color brandGlow:   mixColor(accent, "#ffffff", 0.35)
    readonly property color violetBg:    dark ? "#2c2a45" : "#efecff"
    readonly property color overImage:   "#ffffff"
    readonly property color overImageDim: Qt.rgba(1, 1, 1, 0.82)
    readonly property color glass:       Qt.rgba(0, 0, 0, 0.32)
    readonly property color glassBorder: Qt.rgba(1, 1, 1, 0.18)
    readonly property color guestPill:   Qt.rgba(255, 255, 255, 0.16)
    readonly property color wallpaper1:  dark ? "#08315d" : "#0a4a8a"
    readonly property color wallpaper2:  dark ? "#0b4b86" : "#1273c9"
    readonly property color wallpaper3:  dark ? "#14679f" : "#35a6e0"
    readonly property color wallpaper4:  dark ? "#2f8fbf" : "#7fd4f0"

    readonly property color successBg: dark ? "#1e3a2c" : "#e6f6ed"
    readonly property color warningBg: dark ? "#3a2e1a" : "#fdf2dd"
    readonly property color dangerBg:  dark ? "#3d2222" : "#fdeaea"
    readonly property color infoBg:    dark ? "#20324a" : "#e5f2ff"

    // ---- 交互底色（对应设计稿 --hover / --active）----
    readonly property color hover:  dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.045)
    readonly property color active: dark ? alphaColor(accent, 0.18) : alphaColor(accent, 0.12)
    // 模态遮罩（窗口内覆盖层 / 对话框遮罩）
    readonly property color scrim:  dark ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(0, 0, 0, 0.35)
    // 语义色按下态（危险按钮/标题栏关闭键 pressed）
    readonly property color dangerPressed: dark ? Qt.darker(danger, 1.22) : Qt.darker(danger, 1.14)
    readonly property color successPressed: dark ? Qt.darker(success, 1.22) : Qt.darker(success, 1.14)
    readonly property color warningPressed: dark ? Qt.darker(warning, 1.22) : Qt.darker(warning, 1.14)
    readonly property color infoPressed: dark ? Qt.darker(info, 1.22) : Qt.darker(info, 1.14)
    // 中性按压态（列表行/页签/菜单项按下时比 hover 更深一档）
    readonly property color pressed: dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.09)
    // 键盘焦点环（Tab 导航 / 显式聚焦时的外描边）
    readonly property color focusRing: dark ? mixColor(accent, "#ffffff", 0.3) : accent
    readonly property int focusRingWidth: 2
    // 禁用态统一透明度（按钮/输入框/开关/字段共用，避免 0.5/0.55/0.6 多种写法）
    readonly property real disabledOpacity: 0.55
    // ---- 数值步进箭头（未聚焦胶囊 / 聚焦态箭头色）----
    readonly property color spinArrowBg:      dark ? "#4a5563" : "#434445"
    readonly property color spinArrowFg:      dark ? "#eef2f6" : "#d8dadc"
    readonly property color spinArrowFocusFg: dark ? "#b6c2cf" : "#545454"

    // ---- 菜单样式（沿用设计稿浮层，仅字体与选中色跟随系统）----
    readonly property int menuItemHeight: 32

    // ---- 图标尺寸档位（收敛散落的 Icon.size / D.Button.iconSize 数值）----
    // xs=10 树形折叠箭头/微标 · sm=12 紧凑按钮与标签页关闭 · md=14 默认控件/工具按钮
    // lg=16 工具栏/卡片 · xl=20 36px 图标底座 · hero=24 空态与大图标
    readonly property int iconXs: 10
    readonly property int iconSm: 12
    readonly property int iconMd: 14
    readonly property int iconLg: 16
    readonly property int iconXl: 20
    readonly property int iconHero: 24

    // ---- 字体（与 DDE 标准字体/字号同步）----
    readonly property string fontFamily: {
        if (typeof SystemTheme !== "undefined" && SystemTheme && SystemTheme.fontFamily)
            return SystemTheme.fontFamily;
        return "";
    }
    readonly property string monoFamily: {
        if (typeof SystemTheme !== "undefined" && SystemTheme && SystemTheme.monoFontFamily)
            return SystemTheme.monoFontFamily;
        return "monospace";
    }
    readonly property int systemFontPx: {
        if (typeof SystemTheme !== "undefined" && SystemTheme && SystemTheme.fontPixelSize > 0)
            return SystemTheme.fontPixelSize;
        return 15;
    }
    readonly property real fontScale: systemFontPx / 15.0
    readonly property int menuFontSize: systemFontPx

    // ---- 字号阶梯（阶段 2：对齐 DTK DFontManager T1–T11 的相对层级）----
    // DTK T1=40 / T2=30 / T3=24 / T4=20 / T5=16 / T6=14(正文) / T7=13 / T8=12 / T9=11 / T10=10 / T11=8。
    // 本项目按「像素值 × fontScale（以 15px 为基准）」缩放，字号区间与 T 档对齐：
    //   caption(11)=T9 辅助说明/徽标 · body(14)=T6 正文 · title(18)=T3/T4 之间
    // 规则：正文用 fontBody(14)；表单标签/按钮/输入用 fontLabel(13)；辅助说明用 fontCaption(11)，
    // 不再将 12px 用于承载正文与表单标签。fs(px) 保留为兼容底层函数（乘 fontScale 取整）。
    readonly property int fontCaption: fs(11)
    readonly property int fontSmall: fs(12)
    readonly property int fontMicro: fs(10)
    readonly property int fontLabel: fs(13)
    readonly property int fontBody: fs(14)
    readonly property int fontSubtitle: fs(16)
    readonly property int fontTitle: fs(18)
    readonly property int fontHero: fs(20)
    function fs(px) {
        return Math.max(8, Math.round(px * fontScale));
    }

    // ---- 圆角阶梯（阶段 2：4 档收敛，替代散落的 2~20 字面量）----
    // sm=6 按钮/输入框/菜单项/标签页 · md=8 卡片/弹层/横幅/面板
    // lg=12 对话框/模态卡片/大容器 · xl=16 抽屉/超大容器
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12
    readonly property int radiusXl: 16
    // 圆角函数：保留旧调用，非档位入参就近吸附到 4 档（不再恒等映射）。
    function radius(size) {
        switch (size) {
        case 0: case 1: case 2: case 3: case 4: case 5: case 6: return radiusSm;
        case 7: case 8: case 9: case 10: return radiusMd;
        case 11: case 12: case 13: case 14: return radiusLg;
        default: return size >= 15 ? radiusXl : radiusMd;
        }
    }

    // ---- 控件高度（阶段 2：28/32/36 三档 × fontScale）----
    // sm=28 紧凑按钮/输入/页签操作条 · md=32 标准按钮/表单控件 · lg=36 大按钮/主操作行
    // 行高类（列表行、表格行、树行）独立于控件高度，见各组件自身定义。
    readonly property int controlHeightSm: Math.round(28 * fontScale)
    readonly property int controlHeightMd: Math.round(32 * fontScale)
    readonly property int controlHeightLg: Math.round(36 * fontScale)

    // ---- 几何令牌（保持既有 API）----
    // 间距 4px 基数：1=4 / 2=8 / 3=12 / 4=16 / 5=20 / 6=24 / 8=32 / 12=48 / 16=64
    // 非阶梯入参告警并就近吸附（不再静默返回 0）。
    function spacing(step) {
        switch (step) {
        case 1: return 4;  case 2: return 8;  case 3: return 12; case 4: return 16;
        case 5: return 20; case 6: return 24; case 8: return 32; case 12: return 48;
        case 16: return 64;
        default:
            console.warn("[Tokens] spacing(" + step + ") 非阶梯入参，已吸附到最近档位");
            return step <= 1 ? 4
                 : step <= 2 ? 8
                 : step <= 3 ? 12
                 : step <= 4 ? 16
                 : step <= 6 ? 24
                 : step <= 8 ? 32
                 : step <= 12 ? 48 : 64;
        }
    }
    function alpha(emphasis) {
        switch (emphasis) {
        case "primary":   return 1.0;
        case "secondary": return 190 / 255;
        case "tertiary":  return 145 / 255;
        default:          return 1.0;
        }
    }
    // 可访问性开关：Qt 自动化的 Accessible.* 默认开启，无需运行时判断。
}
