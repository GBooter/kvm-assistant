// 启动遮罩：仅覆盖 QML 首帧构建期；AppShell 在 Component.onCompleted 后立即收起。
import QtQuick 2.15
import "components"

Rectangle {
    id: root
    objectName: "startupOverlay"
    color: Tokens.bg
    property bool hiding: false
    opacity: hiding ? 0 : 1
    Behavior on opacity { NumberAnimation { duration: 120 } }
    onOpacityChanged: { if (opacity === 0) visible = false; }

    Column {
        anchors.centerIn: parent
        spacing: Tokens.spacing(3)
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 48; height: 48; radius: Tokens.radiusLg; color: Tokens.brand
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("正在启动 KVM 助手…")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontBody
        }
    }
    function hide() { hiding = true; }
}
