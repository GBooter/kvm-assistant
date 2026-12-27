// 应用标题栏（阶段 1：DTK 原生 TitleBar）。
// - 原生平台（dxcb/Wayland）：使用 org.deepin.dtk 的 TitleBar（50px：应用图标 + 居中标题 +
//   菜单按钮 + 最小化/最大化/关闭），拖动由 DPlatformHandle 系统移动接管，双击由 DTK
//   内置 toggleWindowState 处理；菜单替换为项目动作（preferences/about/quit），避免 DTK
//   默认 QuitAction 绕过 AppShell 的运行中 VM 退出确认。
// - 无原生装饰平台（offscreen/minimal）：自绘 50px 降级标题栏，保持相同高度与按钮热区，
//   以便离屏测试与截图稳定。
import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import org.deepin.dtk 1.0 as DTK
import "../components"

Item {
    id: root
    property string title: ""
    // 标题栏菜单动作（首选项 / 关于 / 退出）→ AppShell.handleAction，走项目统一门控。
    signal menuActionRequested(string actionId)

    // 与主窗口 ApplicationWindow 保持同一判定：平台不支持原生装饰时走自绘降级。
    readonly property bool nativeFrameSupported: Qt.platform.pluginName !== "offscreen"
                                                 && Qt.platform.pluginName !== "minimal"
    readonly property bool nativeFrame: !!Window.window && Window.window.nativeFrame === true
    readonly property bool windowMaximized: !!Window.window
                                           && (Window.window.visibility === Window.Maximized
                                               || Window.window.visibility === Window.FullScreen)
    // 与 DTK DS.Style.titleBar.height 一致的 50px。
    implicitHeight: 50
    height: 50
    width: parent && parent.width !== undefined ? parent.width : 1180

    function minimizeWindow() {
        var w = Window.window;
        if (w) w.showMinimized();
    }
    function toggleMaximize() {
        var w = Window.window;
        if (!w) return;
        if (w.visibility === Window.Maximized || w.visibility === Window.FullScreen)
            w.showNormal();
        else
            w.showMaximized();
    }
    function closeWindow() {
        var w = Window.window;
        if (w) w.close();
    }

    Loader {
        anchors.fill: parent
        sourceComponent: root.nativeFrame ? nativeTitleBar : fallbackTitleBar
    }

    // ---- 原生：DTK TitleBar ----
    Component {
        id: nativeTitleBar
        DTK.TitleBar {
            id: bar
            title: root.title
            icon.name: "io.github.kvmassistant"
            // 菜单按钮保留，但内容改为项目动作（不触发 DTK 默认 Qt.quit()/ThemeMenu）。
            menu: Component {
                DTK.Menu {
                    DTK.MenuItem {
                        text: qsTr("首选项…")
                        onTriggered: root.menuActionRequested("preferences")
                    }
                    DTK.MenuSeparator { }
                    DTK.MenuItem {
                        text: qsTr("关于 KVM 助手")
                        onTriggered: root.menuActionRequested("about")
                    }
                    DTK.MenuSeparator { }
                    DTK.MenuItem {
                        text: qsTr("退出")
                        onTriggered: root.menuActionRequested("quit")
                    }
                }
            }
            // 不额外连接 toggleWindowState：DTK 内置 WindowButtonGroup 已连接 maxOrWinded，
            // 重复连接会造成双击最大化后立即还原。
        }
    }

    // ---- 降级：自绘 50px 标题栏（offscreen/minimal）----
    Component {
        id: fallbackTitleBar
        Item {
            id: fb
            anchors.fill: parent

            Rectangle {
                anchors.fill: parent
                color: Tokens.chrome
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            }

            Image {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 20; height: 20
                source: "../assets/app-icon.png"
                sourceSize.width: 60
                sourceSize.height: 60
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }

            Text {
                anchors.centerIn: parent
                text: root.title
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                elide: Text.ElideRight
                width: parent.width - 240
                horizontalAlignment: Text.AlignHCenter
            }

            Row {
                id: buttonRow
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                spacing: 0

                Rectangle {
                    objectName: "titleBarMinBtn"
                    width: 50; height: parent.height
                    color: minMouse.pressed ? Tokens.active
                           : (minMouse.containsMouse ? Tokens.hover : "transparent")
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("最小化")
                    Keys.onReturnPressed: root.minimizeWindow()
                    Keys.onEnterPressed: root.minimizeWindow()
                    Keys.onSpacePressed: root.minimizeWindow()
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
                    Icon { anchors.centerIn: parent; name: "minus"; size: Tokens.iconMd; color: Tokens.textSecondary }
                    MouseArea {
                        id: minMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.minimizeWindow()
                    }
                }
                Rectangle {
                    objectName: "titleBarMaxBtn"
                    width: 50; height: parent.height
                    color: maxMouse.pressed ? Tokens.active
                           : (maxMouse.containsMouse ? Tokens.hover : "transparent")
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: root.windowMaximized ? qsTr("还原") : qsTr("最大化")
                    Keys.onReturnPressed: root.toggleMaximize()
                    Keys.onEnterPressed: root.toggleMaximize()
                    Keys.onSpacePressed: root.toggleMaximize()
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
                        name: root.windowMaximized ? "restore" : "window"
                        size: Tokens.iconMd
                        color: Tokens.textSecondary
                    }
                    MouseArea {
                        id: maxMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.toggleMaximize()
                    }
                }
                Rectangle {
                    objectName: "titleBarCloseBtn"
                    width: 50; height: parent.height
                    color: closeMouse.pressed ? Tokens.dangerPressed
                           : (closeMouse.containsMouse ? Tokens.danger : "transparent")
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("关闭")
                    Keys.onReturnPressed: root.closeWindow()
                    Keys.onEnterPressed: root.closeWindow()
                    Keys.onSpacePressed: root.closeWindow()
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
                        color: closeMouse.containsMouse ? Tokens.inverseText : Tokens.textSecondary
                    }
                    MouseArea {
                        id: closeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.closeWindow()
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                anchors.right: buttonRow.left
                acceptedButtons: Qt.LeftButton
                onPressed: { if (Window.window && Window.window.startSystemMove) Window.window.startSystemMove(); }
                onDoubleClicked: root.toggleMaximize()
            }
        }
    }
}
