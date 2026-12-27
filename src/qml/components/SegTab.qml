// 设计稿顶部页签（.seg-tab）：硬件 / 选项
// 状态覆盖：hover / pressed / 键盘焦点环 / Enter·Space 激活 / 无障碍 Tab 语义。
import QtQuick 2.15
import "."

Rectangle {
    id: root
    property string text: ""
    property bool checked: false
    signal clicked()
    implicitHeight: Tokens.controlHeightMd
    implicitWidth: label.implicitWidth + 30
    radius: Tokens.radiusSm
    color: root.checked
           ? Tokens.windowBg
           : (mouse.pressed ? Tokens.pressed
              : (mouse.containsMouse ? Tokens.hover : "transparent"))
    border.width: root.checked ? 1 : 0
    border.color: Tokens.border

    // 键盘可达与无障碍：页签按单选页签（Tab）语义暴露
    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.PageTab
    Accessible.name: root.text
    Accessible.checked: root.checked
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    Keys.onSpacePressed: if (root.enabled) root.clicked()

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.checked ? Tokens.selectedFg : Tokens.textSecondary
        font.pixelSize: Tokens.fontLabel
        font.bold: root.checked
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Tokens.focusRingWidth
        radius: root.radius + Tokens.focusRingWidth
        color: "transparent"
        border.color: Tokens.focusRing
        border.width: Tokens.focusRingWidth
        visible: root.activeFocus
        z: 5
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
