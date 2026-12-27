// 应用根窗口（阶段 1：DTK 原生窗口装饰）。
// - flags 只保留标准窗口 hint（不加 FramelessWindowHint），由 D.DWindow 在 dxcb/Wayland
//   下通过 NoTitlebar 协议接管系统标题栏，同时保留 motifDecorations 的 DECOR_TITLE；
// - 圆角/阴影/边框交给 DPlatformHandle（D.DWindow），窗口内由 DTK TitleBar 提供标题与按钮；
// - 无 dxcb 的平台（offscreen/minimal，测试/冒烟）关闭 D.DWindow，由 TitleBar 自绘降级，
//   并补齐 8 向边缘缩放热区。
import QtQuick.Window
import QtQuick
import org.deepin.dtk 1.0 as DTK
import "../components"

DTK.ApplicationWindow {
    id: root

    // 当前平台是否具备 DTK 原生窗口装饰（dxcb/Wayland）；offscreen/minimal 走降级自绘。
    readonly property bool nativeFrameSupported: Qt.platform.pluginName !== "offscreen"
                                                 && Qt.platform.pluginName !== "minimal"
    // 实际是否启用了原生装饰（平台不支持时为 false，TitleBar/DialogWindow 据此降级）。
    readonly property bool nativeFrame: DTK.DWindow.enabled

    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint
           | Qt.WindowMinimizeButtonHint | Qt.WindowMaximizeButtonHint | Qt.WindowCloseButtonHint
    color: Tokens.windowBg
    palette: ThemePalette { id: windowPalette }
    background: Rectangle { color: Tokens.windowBg }
    // 覆盖 DTK 基类的 palette 绑定（active ? D.DTK.palette : D.DTK.inactivePalette），
    // 以 Tokens 调色板作为窗口内原生 Controls 与 DTK TitleBar 的统一取色入口。

    // 启用 DTK 原生窗口装饰；平台不支持时显式传入 false（setEnabled(false) 为空操作，不产生告警）。
    DTK.DWindow.enabled: nativeFrameSupported
    // 使用 Binding 而非直接赋值：仅当原生装饰真正启用时才调用 platform handle，
    // 避免 offscreen 下反复触发 "Failed to enable NoTitlebar" 告警。
    Binding {
        target: root.DTK.DWindow
        property: "windowRadius"
        value: DTK.DTK.platformTheme.windowRadius > 0 ? DTK.DTK.platformTheme.windowRadius : 12
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "shadowRadius"
        value: 40
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "shadowOffset"
        value: Qt.point(0, 8)
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "shadowColor"
        value: Tokens.dark ? Qt.rgba(0, 0, 0, 0.2) : Qt.rgba(0, 0, 0, 0.1)
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "borderWidth"
        value: 1
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "borderColor"
        value: Tokens.dark ? Qt.rgba(0, 0, 0, 0.7) : Qt.rgba(0, 0, 0, 0.1)
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "enableSystemResize"
        value: true
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "enableSystemMove"
        value: true
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }

    readonly property int grip: 5
    Repeater {
        model: [
            { e: Qt.LeftEdge,             h: "full", x: 0, y: 0 },
            { e: Qt.RightEdge,            h: "full", x: 1, y: 0 },
            { e: Qt.TopEdge,              h: "horz", x: 0, y: 0 },
            { e: Qt.BottomEdge,           h: "horz", x: 0, y: 1 },
            { e: Qt.LeftEdge | Qt.TopEdge,    h: "corner-tl", x: 0, y: 0 },
            { e: Qt.RightEdge | Qt.TopEdge,   h: "corner-tr", x: 1, y: 0 },
            { e: Qt.LeftEdge | Qt.BottomEdge, h: "corner-bl", x: 0, y: 1 },
            { e: Qt.RightEdge | Qt.BottomEdge,h: "corner-br", x: 1, y: 1 }
        ]
        delegate: MouseArea {
            z: 9999
            visible: root.visibility !== Window.Maximized && root.visibility !== Window.FullScreen
            width: modelData.h === "full" ? root.grip : (modelData.h === "horz" ? root.width : 10)
            height: modelData.h === "horz" ? root.grip : (modelData.h === "full" ? root.height : 10)
            x: modelData.h === "full" ? (modelData.x === 0 ? 0 : root.width - width)
               : (modelData.h === "horz" ? 0 : (modelData.x === 0 ? 0 : root.width - width))
            y: modelData.h === "horz" ? (modelData.y === 0 ? 0 : root.height - height)
               : (modelData.h === "full" ? 0 : (modelData.y === 0 ? 0 : root.height - height))
            acceptedButtons: Qt.LeftButton
            cursorShape: {
                if (modelData.h === "full") return Qt.SizeHorCursor;
                if (modelData.h === "horz") return Qt.SizeVerCursor;
                if (modelData.h === "corner-tl" || modelData.h === "corner-br") return Qt.SizeFDiagCursor;
                return Qt.SizeBDiagCursor;
            }
            onPressed: {
                if (root.startSystemResize)
                    root.startSystemResize(modelData.e);
            }
        }
    }


    // 阶段 3：调色板随 Shell.darkTheme 同步。ThemePalette 内部只有静态字面量、
    // 无任何声明式绑定；这里在初始化与主题变化时命令式写入具体颜色，
    // 避免 QML 单例绑定在退出阶段重算（Qt 6.8 已知析构竞态）。
    Connections {
        target: Shell
        function onDarkThemeChanged() { windowPalette.applyTheme(Shell.darkTheme) }
    }
    Component.onCompleted: windowPalette.applyTheme(Shell.darkTheme)
}
