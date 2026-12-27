// 原生 QtQuick.Controls 调色板：Chameleon 样式与 DTK 控件的统一取色入口。
// 色值镜像 components/Tokens.qml（亮/暗两套），供窗口内原生 Controls 与
// DTK TitleBar 取色，使独立对话框（D.DialogWindow）暗色主题下不再白底。
//
// 阶段 3 修复：原 ColorGroup 内嵌绑定在 Qt 6.8 不被求值（恒返回 Qt 默认浅色调色板），
// 改为「静态字面量 + 命令式 applyTheme(isDark)」：角色属性不留声明式绑定，
// 由宿主窗口在 Component.onCompleted 与 onDarkThemeChanged 中按 Shell.darkTheme
// 一次性写入具体颜色，避免退出阶段残留绑定被重算。
import QtQuick 6.2

Palette {
    id: root

    window: "#f4f6f8"
    windowText: "#1b232c"
    base: "#ffffff"
    alternateBase: "#f7f9fb"
    toolTipBase: "#ffffff"
    toolTipText: "#1b232c"
    text: "#1b232c"
    placeholderText: "#5a6773"
    button: "#f7f9fb"
    buttonText: "#1b232c"
    brightText: "#ffffff"
    light: "#ffffff"
    midlight: "#dde3ea"
    mid: "#c7d0da"
    dark: "#9fa6ae"
    shadow: "#8b8d8e"
    highlight: "#0081ff"
    highlightedText: "#ffffff"
    link: "#0081ff"
    linkVisited: "#006dd8"

    // 命令式套用一套主题（暗/亮）：所有取值在调用瞬间求值，不留绑定。
    function applyTheme(isDark) {
        window = isDark ? "#1b1f25" : "#f4f6f8"
        windowText = isDark ? "#e8edf3" : "#1b232c"
        base = isDark ? "#242930" : "#ffffff"
        alternateBase = isDark ? "#2a3038" : "#f7f9fb"
        toolTipBase = isDark ? "#282e36" : "#ffffff"
        toolTipText = isDark ? "#e8edf3" : "#1b232c"
        text = isDark ? "#e8edf3" : "#1b232c"
        placeholderText = isDark ? "#93a1af" : "#5a6773"
        button = isDark ? "#2a3038" : "#f7f9fb"
        buttonText = isDark ? "#e8edf3" : "#1b232c"
        brightText = isDark ? "#ffffff" : "#ffffff"
        light = isDark ? "#242930" : "#ffffff"
        midlight = isDark ? "#333b46" : "#dde3ea"
        mid = isDark ? "#44505e" : "#c7d0da"
        dark = isDark ? "#36404b" : "#9fa6ae"
        shadow = isDark ? "#0f1215" : "#8b8d8e"
        highlight = isDark ? "#2e98ff" : "#0081ff"
        highlightedText = "#ffffff"
        link = isDark ? "#2e98ff" : "#0081ff"
        linkVisited = isDark ? "#47a4ff" : "#006dd8"
    }
}
