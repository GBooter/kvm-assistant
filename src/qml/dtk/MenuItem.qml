// deepin 风格菜单项（文本项 / 分隔线 / 快捷键提示）
import QtQuick 2.15
import "../components"

Item {
    id: root
    property string text: ""
    property bool separator: false
    // 阶段 4：弹层菜单方向键导航时的高亮态（与鼠标 hover 表现一致）
    property bool keyboardHighlighted: false
    signal triggered()
    implicitHeight: separator ? 9 : Tokens.menuItemHeight
    implicitWidth: 220
    width: parent ? parent.width : implicitWidth
    height: implicitHeight

    Rectangle {
        visible: root.separator
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left; anchors.leftMargin: 8
        anchors.right: parent.right; anchors.rightMargin: 8
        height: 1
        color: Tokens.border
    }
    Rectangle {
        visible: !root.separator
        anchors.fill: parent
        anchors.leftMargin: 2
        anchors.rightMargin: 2
        radius: Tokens.radiusSm
        color: mouse.pressed && root.enabled ? Tokens.pressed
             : ((mouse.containsMouse || root.keyboardHighlighted) && root.enabled ? Tokens.active : "transparent")
    }
    Text {
        visible: !root.separator
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: !root.enabled ? Tokens.textTertiary
             : ((mouse.containsMouse || root.keyboardHighlighted) ? Tokens.brandText : Tokens.menuText)
        font.pixelSize: Tokens.menuFontSize
        font.weight: Font.Normal
        elide: Text.ElideRight
    }
    // 无障碍：分隔线不暴露为菜单项（NoRole），文本项暴露为菜单项并支持辅助技术触发
    Accessible.role: root.separator ? Accessible.NoRole : Accessible.MenuItem
    Accessible.name: root.separator ? "" : root.text
    Accessible.onPressAction: if (root.enabled && !root.separator) root.triggered()
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled && !root.separator
        cursorShape: root.enabled && !root.separator ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.triggered()
    }
}
