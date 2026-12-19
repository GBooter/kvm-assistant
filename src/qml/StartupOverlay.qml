// 启动遮罩：ApplicationWindow 完全构建前的 3s 兜底（main_qml.cpp 会在窗口 show 后淡出）。
import QtQuick 2.15
import "components"

Rectangle {
    id: root
    objectName: "startupOverlay"
    color: Tokens.bg
    property bool hiding: false
    opacity: hiding ? 0 : 1
    Behavior on opacity { NumberAnimation { duration: 240 } }
    onOpacityChanged: { if (opacity === 0) visible = false; }

    Column {
        anchors.centerIn: parent
        spacing: Tokens.spacing(3)
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 48; height: 48; radius: 12; color: Tokens.brand
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("正在启动 KVM 助手…")
            color: Tokens.textSecondary
            font.pixelSize: 14
        }
    }
    function hide() { hiding = true; }
}
