// 设计稿左侧列表项（.hw-item）：图标 + 标题 + 小字摘要；用于虚拟机设置/首选项/新建向导步骤
// 状态覆盖：hover / pressed / 键盘焦点环 / Enter·Space 激活 / 无障碍 Button 语义。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    property string text: ""
    property string visibleText: ""
    property string subtitle: ""
    property string iconName: ""
    property bool checked: false
    property bool done: false
    property string stepNumber: ""
    signal clicked()
    implicitHeight: subtitle !== "" ? 44 : 32
    radius: Tokens.radiusSm
    color: root.checked
           ? (mouse.pressed ? Tokens.selectedBgHover
              : (mouse.containsMouse ? Tokens.selectedBgHover : Tokens.selectedBg))
           : (mouse.pressed ? Tokens.pressed
              : (mouse.containsMouse ? Tokens.hover : "transparent"))

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 8

        // 步骤序号圆（新建向导用）
        Rectangle {
            visible: root.stepNumber !== ""
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            Layout.alignment: Qt.AlignVCenter
            radius: height / 2
            color: root.done ? Tokens.success : (root.checked ? Tokens.brand : "transparent")
            border.width: root.checked || root.done ? 0 : 1
            border.color: Tokens.borderStrong
            Text {
                anchors.centerIn: parent
                text: root.stepNumber
                color: (root.checked || root.done) ? Tokens.inverseText : Tokens.textTertiary
                font.pixelSize: Tokens.fontMicro
                font.bold: true
            }
        }

        Icon {
            visible: root.iconName !== ""
            Layout.alignment: Qt.AlignVCenter
            name: root.iconName
            size: Tokens.iconLg
            color: root.checked ? Tokens.selectedFg : Tokens.textTertiary
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 1
            Text {
                objectName: "navLabel"
                text: root.visibleText !== "" ? root.visibleText : root.text
                color: root.checked ? Tokens.selectedFg : Tokens.textSecondary
                font.pixelSize: Tokens.fontBody
                font.bold: root.checked
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                visible: root.subtitle !== ""
                text: root.subtitle
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontSmall
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
        }
    }
    // 键盘可达与无障碍
    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.Button
    Accessible.name: root.visibleText !== "" ? root.visibleText : root.text
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    Keys.onSpacePressed: if (root.enabled) root.clicked()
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
