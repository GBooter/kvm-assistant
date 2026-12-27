// 模态对话框基类（阶段 1：DTK 原生窗口装饰 + DTK DialogTitleBar）。
// - 原生平台（dxcb/Wayland）：D.DWindow 接管圆角/阴影/边框与系统缩放，标题条使用
//   org.deepin.dtk 的 DialogTitleBar（50px：居中标题 + 关闭按钮 + 右键系统菜单）。
// - 无原生装饰平台（offscreen/minimal）：D.DWindow 关闭，标题条自绘降级（同为 50px），
//   关闭按钮仍走 root.close() 以保留各对话框 onClosing 的脏数据/创建中拦截。
// - 保留既有 API：contentData 默认属性、headerVisible/headerTitle/headerHeight、
//   resizeEnabled、centerOnHost()、Esc 关闭、visible 初始 false。
import QtQuick
import QtQuick.Window
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as DTK
import "../components"

Window {
    id: root
    visible: false

    // 平台是否具备 DTK 原生窗口装饰；offscreen/minimal 走降级自绘。
    readonly property bool nativeFrameSupported: Qt.platform.pluginName !== "offscreen"
                                                 && Qt.platform.pluginName !== "minimal"
    readonly property bool nativeFrame: DTK.DWindow.enabled
    // 是否允许边缘缩放：默认仅在声明了 minimumWidth/Height 时开启（与旧实现一致）。
    property bool resizeEnabled: root.minimumWidth > 0 || root.minimumHeight > 0
    property bool headerVisible: true
    // 子页内弹出层（Popup）打开时暂时让出 Esc：先关弹层，再按一次才关整个对话框。
    property bool suppressEscapeClose: false
    property string headerTitle: title
    // 标题条高度与 DTK DialogTitleBar 统一为 50px。
    readonly property int headerHeight: 50
    readonly property int grip: 5

    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
           | (resizeEnabled ? 0 : Qt.MSWindowsFixedSizeDialogHint)
    color: Tokens.windowBg
    palette: ThemePalette { id: windowPalette }
    // 独立顶层窗口不继承主窗口 palette，这里显式绑定 Tokens 调色板，
    // 让对话框内的原生 Controls 与 DTK DialogTitleBar 随亮/暗主题统一取色。
    default property alias contentData: contentArea.data

    // DTK 原生窗口装饰：仅在平台支持时启用；绑定只在启用后写入，避免离屏告警。
    DTK.DWindow.enabled: nativeFrameSupported
    Binding {
        target: root.DTK.DWindow
        property: "windowRadius"
        value: DTK.DTK.platformTheme.windowRadius > 0 ? DTK.DTK.platformTheme.windowRadius : 12
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "wmWindowTypes"
        value: DTK.WindowManagerHelper.DialogType
        when: root.nativeFrame
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.DTK.DWindow
        property: "enableSystemResize"
        value: root.resizeEnabled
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
    Binding {
        target: root.DTK.DWindow
        property: "motifFunctions"
        value: root.resizeEnabled
               ? DTK.WindowManagerHelper.FUNC_ALL
               : (DTK.WindowManagerHelper.FUNC_ALL & ~DTK.WindowManagerHelper.FUNC_RESIZE)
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

    function centerOnHost() {
        var cx = Screen.width / 2;
        var cy = Screen.height / 2;
        var host = transientParent;
        if (host && host.visible && host.width > 0 && host.height > 0) {
            cx = host.x + host.width / 2;
            cy = host.y + host.height / 2;
        }
        x = Math.max(0, Math.min(Math.max(0, Screen.width - width), Math.round(cx - width / 2)));
        y = Math.max(0, Math.min(Math.max(0, Screen.height - height), Math.round(cy - height / 2)));
    }

    onVisibleChanged: {
        if (visible)
            Qt.callLater(centerOnHost);
    }
    Shortcut {
        sequence: "Escape"
        enabled: !root.suppressEscapeClose
        onActivated: root.close()
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.windowBg
        // 原生模式下边框由 DWindow 绘制；降级模式下保留窗口内描边。
        border.color: Tokens.borderStrong
        border.width: root.nativeFrame ? 0 : 1

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // 标题条：原生用 DTK DialogTitleBar，离屏降级用自绘 50px 条。
            Loader {
                id: headerLoader
                visible: root.headerVisible
                active: root.headerVisible
                Layout.fillWidth: true
                Layout.preferredHeight: root.headerHeight
                sourceComponent: root.nativeFrame ? nativeHeader : fallbackHeader
            }

            Item {
                id: contentArea
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
    }

    // ---- 原生标题条：DTK DialogTitleBar（关闭按钮由 DTK 调 Window.window.close()）----
    Component {
        id: nativeHeader
        DTK.DialogTitleBar {
            title: root.headerTitle
            icon.name: ""
        }
    }

    // ---- 降级标题条：自绘 50px，与 DTK DialogTitleBar 尺寸/布局一致 ----
    Component {
        id: fallbackHeader
        Item {
            id: fbHeader
            Rectangle {
                anchors.fill: parent
                color: Tokens.chrome
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            }
            Text {
                anchors.centerIn: parent
                text: root.headerTitle
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                elide: Text.ElideRight
                width: parent.width - 100
                horizontalAlignment: Text.AlignHCenter
            }
            Rectangle {
                id: fbClose
                objectName: "dialogCloseBtn"
                width: 50; height: parent.height
                anchors.right: parent.right
                color: fbCloseMouse.pressed ? Tokens.dangerPressed
                       : (fbCloseMouse.containsMouse ? Tokens.danger : "transparent")
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("关闭")
                Keys.onReturnPressed: root.close()
                Keys.onEnterPressed: root.close()
                Keys.onSpacePressed: root.close()
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -Tokens.focusRingWidth
                    radius: Tokens.radiusSm
                    color: "transparent"
                    border.color: Tokens.focusRing
                    border.width: Tokens.focusRingWidth
                    visible: parent.activeFocus
                    z: 5
                }
                Icon {
                    anchors.centerIn: parent
                    name: "x"; size: Tokens.iconMd
                    color: fbCloseMouse.containsMouse ? Tokens.inverseText : Tokens.textSecondary
                }
                MouseArea {
                    id: fbCloseMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.close()
                }
            }
            MouseArea {
                anchors.fill: parent
                anchors.right: fbClose.left
                acceptedButtons: Qt.LeftButton
                onPressed: { if (root.startSystemMove) root.startSystemMove(); }
            }
        }
    }

    // 8 向边缘缩放热区：原生模式由 DWindow 系统缩放负责，仅降级模式启用。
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
            visible: root.resizeEnabled && !root.nativeFrame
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
