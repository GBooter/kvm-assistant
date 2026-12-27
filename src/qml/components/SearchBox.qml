// 设计稿搜索框（纯 QtQuick 自绘，规避 DTK SearchEdit 内置占位文案本地化冲突）
import QtQuick 2.15
import "."

Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: qsTr("搜索虚拟机…")
    implicitHeight: Tokens.controlHeightSm
    radius: Tokens.radiusSm
    color: Tokens.surface
    border.color: input.activeFocus ? Tokens.brand : Tokens.border
    border.width: 1

    Icon {
        anchors.left: parent.left
        anchors.leftMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        name: "search"; size: Tokens.iconMd; color: Tokens.textTertiary
    }
    TextInput {
        id: input
        objectName: "searchBoxInput"
        anchors.left: parent.left
        anchors.leftMargin: 28
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        color: Tokens.textPrimary
        selectionColor: Tokens.brand
        selectedTextColor: Tokens.inverseText
        font.pixelSize: Tokens.fontLabel
        clip: true
        selectByMouse: true
        // 无障碍：搜索框以占位文案作为可访问名称（已有译文，不新增文案）
        Accessible.role: Accessible.EditableText
        Accessible.name: root.placeholder
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.placeholder
            visible: input.text.length === 0
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontLabel
        }
    }
}
