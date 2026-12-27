// 主页快捷卡（对齐设计稿 .qa：36px 图标块 + 标题/副标题，悬停蓝色描边）
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    objectName: "quickAction"
    property string title: ""
    property string caption: title
    property string subtitle: ""
    property string iconName: "plus"
    // 语义色名：brand | success | violet（旧值 "green" 仍兼容，避免外部调用失效）
    property string accent: "brand"
    signal clicked()

    implicitHeight: 66
    radius: Tokens.radiusMd
    color: Tokens.surface
    border.color: mouse.containsMouse ? Tokens.brand : Tokens.border
    // 按下反馈：卡片轻微下沉（不改变布局）
    scale: mouse.pressed ? 0.985 : 1.0
    Behavior on scale { NumberAnimation { duration: 80 } }
    border.width: 1

    function accentColor() {
        switch (root.accent) {
        case "success":
        case "green":  return Tokens.success;
        case "violet": return Tokens.violet;
        default:       return Tokens.brand;
        }
    }
    function accentBg() {
        switch (root.accent) {
        case "success":
        case "green":  return Tokens.successBg;
        case "violet": return Tokens.violetBg;
        default:       return Tokens.brandWeak;
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 11
        Rectangle {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            Layout.alignment: Qt.AlignVCenter
            radius: Tokens.radiusMd
            color: root.accentBg()
            Icon {
                anchors.centerIn: parent
                name: root.iconName
                size: Tokens.iconXl
                color: root.accentColor()
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 2
            Text {
                text: root.title
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontBody
                font.bold: true
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                visible: root.subtitle !== ""
                text: root.subtitle
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontLabel
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
        }
    }
    // 键盘可达与无障碍：快捷卡整体作为可点击按钮
    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.Button
    Accessible.name: root.title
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
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
