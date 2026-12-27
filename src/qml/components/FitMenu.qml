// 适应窗口/分辨率菜单：顶部为自动适应窗口（随窗口大小同步客户机分辨率），下方为常用固定分辨率。
import QtQuick 2.15
import QtQuick.Controls 2.15
import "."

Popup {
    id: root
    objectName: "fitMenu"
    signal fitRequested()
    signal resolutionRequested(int width, int height)

    width: 236
    implicitWidth: 236
    implicitHeight: column.implicitHeight + 10
    height: implicitHeight
    padding: 5
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    z: 10000
    background: Rectangle {
        color: Tokens.menuBg
        border.color: Tokens.borderStrong
        border.width: 1
        radius: Tokens.radiusMd
    }

    readonly property var resolutions: [
        { width: 800,  height: 600 },
        { width: 1024, height: 768 },
        { width: 1280, height: 720 },
        { width: 1280, height: 800 },
        { width: 1366, height: 768 },
        { width: 1440, height: 900 },
        { width: 1600, height: 900 },
        { width: 1920, height: 1080 },
        { width: 1920, height: 1200 },
        { width: 2560, height: 1440 }
    ]

    // 阶段 4：方向键导航（第 0 项为「适应窗口」，其后为分辨率列表）
    property int _navIndex: -1
    readonly property int _navCount: 1 + resRepeater.count
    function _move(delta) {
        if (root._navCount === 0) return;
        root._navIndex = Math.max(0, Math.min(root._navCount - 1, root._navIndex + delta));
    }
    function _activate() {
        if (root._navIndex === 0) toolFitAuto.clicked();
        else if (root._navIndex > 0) {
            var d = resRepeater.itemAt(root._navIndex - 1);
            if (d) d.clicked();
        }
    }
    onOpened: { root._navIndex = 0; contentItem.forceActiveFocus() }
    onClosed: root._navIndex = -1

    contentItem: Item {
        implicitHeight: column.implicitHeight
        Keys.onDownPressed: function(event) { root._move(1); event.accepted = true }
        Keys.onUpPressed: function(event) { root._move(-1); event.accepted = true }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home) { root._navIndex = 0; event.accepted = true }
            else if (event.key === Qt.Key_End) { root._navIndex = root._navCount - 1; event.accepted = true }
        }
        Keys.onReturnPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onEnterPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onSpacePressed: function(event) { root._activate(); event.accepted = true }
        Column {
            id: column
            width: parent.width
            spacing: 0

            // 置顶项：恢复自动适应窗口（随窗口尺寸自动同步客户机分辨率）。
            Item {
                id: toolFitAuto
                objectName: "toolFitAuto"
                width: parent.width
                height: 44
                property bool keyboardHighlighted: root._navIndex === 0
                signal clicked()
                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 2; anchors.rightMargin: 2
                    radius: Tokens.radiusSm
                    color: autoMouse.pressed ? Tokens.pressed
                         : ((autoMouse.containsMouse || toolFitAuto.keyboardHighlighted) ? Tokens.active : "transparent")
                }
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    spacing: 8
                    Icon {
                        name: "monitor"
                        size: Tokens.iconLg
                        color: Tokens.brand
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Column {
                        spacing: 1
                        Text {
                            text: qsTr("适应窗口")
                            color: (autoMouse.containsMouse || toolFitAuto.keyboardHighlighted) ? Tokens.brandText : Tokens.menuText
                            font.pixelSize: Tokens.menuFontSize
                            font.bold: true
                        }
                        Text {
                            text: qsTr("随窗口大小自动同步客户机分辨率")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontCaption
                        }
                    }
                }
                MouseArea {
                    id: autoMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: parent.clicked()
                }
                onClicked: {
                    root.close();
                    root.fitRequested();
                }
            }

            Rectangle {
                x: 8
                width: parent.width - 16
                height: 1
                color: Tokens.border
            }

            Item {
                width: parent.width
                height: 24
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    text: qsTr("常用分辨率")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontCaption
                }
            }

            Repeater {
                id: resRepeater
                model: root.resolutions
                delegate: Item {
                    objectName: "toolFitRes_" + modelData.width + "x" + modelData.height
                    width: column.width
                    height: Tokens.menuItemHeight
                    property bool keyboardHighlighted: root._navIndex === (1 + index)
                    signal clicked()
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 2; anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: resMouse.pressed ? Tokens.pressed
                             : ((resMouse.containsMouse || keyboardHighlighted) ? Tokens.active : "transparent")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        text: modelData.width + " × " + modelData.height
                        color: (resMouse.containsMouse || keyboardHighlighted) ? Tokens.brandText : Tokens.menuText
                        font.pixelSize: Tokens.menuFontSize
                    }
                    MouseArea {
                        id: resMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: parent.clicked()
                    }
                    onClicked: {
                        root.close();
                        root.resolutionRequested(modelData.width, modelData.height);
                    }
                }
            }
        }
    }
}
