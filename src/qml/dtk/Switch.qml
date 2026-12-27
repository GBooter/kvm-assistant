// 设计稿开关（替代 DTK D.Switch）
// 状态覆盖：hover / pressed / disabled(Tokens.disabledOpacity) / 键盘焦点环 / Enter·Space 切换与无障碍语义。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../components"

Item {
    id: root
    property alias text: label.text
    property bool checked: false
    signal toggled()
    implicitWidth: track.width + (label.text !== "" ? Tokens.spacing(2) + label.implicitWidth : 0)
    implicitHeight: Math.max(track.height, label.implicitHeight)
    opacity: enabled ? 1.0 : Tokens.disabledOpacity
    Layout.fillWidth: true

    // 键盘可达：Tab 聚焦 + Enter/Space 切换；无障碍：CheckBox + 勾选态
    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.CheckBox
    Accessible.name: label.text
    Accessible.checkable: true
    Accessible.checked: root.checked
    Keys.onReturnPressed: if (root.enabled) root.toggle()
    Keys.onEnterPressed: if (root.enabled) root.toggle()
    Keys.onSpacePressed: if (root.enabled) root.toggle()
    function toggle() {
        root.checked = !root.checked;
        root.toggled();
    }

    Rectangle {
        id: track
        width: 34; height: 18
        radius: height / 2
        anchors.verticalCenter: parent.verticalCenter
        color: root.checked
               ? (trackMouse.pressed ? Tokens.brandStrong : Tokens.brand)
               : (trackMouse.containsMouse && root.enabled ? Tokens.textTertiary : Tokens.borderStrong)
        Behavior on color { ColorAnimation { duration: 100 } }
        Rectangle {
            width: 14; height: 14; radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - width - 2 : 2
            color: Tokens.surface
            Behavior on x { NumberAnimation { duration: 100 } }
        }
        // 焦点环：只围绕开关轨道（不包住右侧文案），与 Button 的焦点环风格一致
        Rectangle {
            anchors.fill: parent
            anchors.margins: -Tokens.focusRingWidth
            radius: parent.radius + Tokens.focusRingWidth
            color: "transparent"
            border.color: Tokens.focusRing
            border.width: Tokens.focusRingWidth
            visible: root.activeFocus
        }
        MouseArea {
            id: trackMouse
            anchors.fill: parent
            enabled: root.enabled
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.toggle()
        }
    }
    Text {
        id: label
        anchors.left: track.right
        anchors.leftMargin: Tokens.spacing(2)
        anchors.verticalCenter: parent.verticalCenter
        color: Tokens.textPrimary
        font.pixelSize: Tokens.fontLabel
        wrapMode: Text.WordWrap
        width: Math.max(0, root.width - track.width - Tokens.spacing(2))
    }
    height: Math.max(track.height, label.implicitHeight)
}
