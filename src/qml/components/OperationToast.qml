// 操作结果 Toast（【方案】§5 OperationToast；长操作由控制器 busy/progress 驱动）
// 用纯 QtQuick 自绘，规避 D.FloatingMessage 属性在不同 DTK 版本的不确定性。
import QtQuick 2.15
import "."

Rectangle {
    id: root
    objectName: "operationToast"
    property string message: ""
    property string kind: "success"   // success | warning | danger
    property int duration: 3000
    visible: false
    z: 200
    radius: 6
    color: kind === "danger" ? Tokens.dangerBg
         : kind === "warning" ? Tokens.warningBg : Tokens.successBg
    border.color: kind === "danger" ? Tokens.danger
                : kind === "warning" ? Tokens.warning : Tokens.success
    border.width: 1
    implicitWidth: Math.min(msgText.implicitWidth + 32, 520)
    implicitHeight: msgText.implicitHeight + 24

    Text {
        id: msgText
        anchors.centerIn: parent
        text: root.message
        color: Tokens.textPrimary
        font.pixelSize: 14
        wrapMode: Text.Wrap
    }

    Timer {
        id: hideTimer
        interval: root.duration
        onTriggered: root.visible = false
    }
    function show(msg, msgKind) {
        root.message = msg;
        if (msgKind) root.kind = msgKind;
        root.visible = true;
        hideTimer.restart();
    }
}
