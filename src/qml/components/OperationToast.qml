// 操作结果 Toast（【方案】§5 OperationToast；长操作由控制器 busy/progress 驱动）
// 对齐 DTK FloatingMessage 语义：语义图标 + 正文 + 可关闭按钮。
// 仍用纯 QtQuick 自绘，规避 D.FloatingMessage 属性在不同 DTK 版本的不确定性。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    objectName: "operationToast"
    property string message: ""
    property string kind: "success"   // success | warning | danger
    property int duration: 3000
    visible: false
    z: 200
    radius: Tokens.radiusMd
    color: kind === "danger" ? Tokens.dangerBg
         : kind === "warning" ? Tokens.warningBg : Tokens.successBg
    border.color: kind === "danger" ? Tokens.danger
                : kind === "warning" ? Tokens.warning : Tokens.success
    border.width: 1
    implicitWidth: Math.min(msgText.implicitWidth + 76, 560)
    implicitHeight: Math.max(Tokens.controlHeightLg, msgText.implicitHeight + 16)

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        anchors.topMargin: 6
        anchors.bottomMargin: 6
        spacing: Tokens.spacing(2)

        Icon {
            Layout.alignment: Qt.AlignVCenter
            name: root.kind === "danger" ? "alert" : (root.kind === "warning" ? "warn" : "check")
            size: Tokens.iconLg
            color: root.kind === "danger" ? Tokens.danger
                 : (root.kind === "warning" ? Tokens.warning : Tokens.success)
            Accessible.ignored: true
        }
        Text {
            id: msgText
            text: root.message
            color: Tokens.textPrimary
            font.pixelSize: Tokens.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            Accessible.role: Accessible.StaticText
            Accessible.name: root.message
        }
        // 阶段 4：FloatingMessage 语义补齐独立关闭按钮（键盘可达 + 焦点环 + 无障碍名称）
        Item {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            Rectangle {
                anchors.fill: parent
                radius: Tokens.radiusSm
                color: closeArea.pressed ? Tokens.pressed
                     : (closeArea.containsMouse ? Tokens.hover : "transparent")
            }
            Icon {
                anchors.centerIn: parent
                name: "x"
                size: Tokens.iconMd
                color: closeArea.containsMouse ? Tokens.textPrimary : Tokens.textSecondary
                Accessible.ignored: true
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: -Tokens.focusRingWidth
                radius: Tokens.radiusSm
                color: "transparent"
                border.color: Tokens.focusRing
                border.width: closeArea.activeFocus ? Tokens.focusRingWidth : 0
                visible: closeArea.activeFocus
                z: 5
            }
            MouseArea {
                id: closeArea
                objectName: "toastClose"
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("关闭提示")
                onClicked: root.close()
                Keys.onReturnPressed: root.close()
                Keys.onEnterPressed: root.close()
                Keys.onSpacePressed: root.close()
            }
        }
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
    function close() {
        hideTimer.stop();
        root.visible = false;
    }
}
