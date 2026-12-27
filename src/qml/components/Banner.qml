// 提示条：环境警示（黄）、冷修改/discard（info）、连接状态（【方案】§5 Banner）
// 简化规则：仅未就绪时显示黄色警示条；envReady=true 时调用方令 visible=false。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    objectName: "banner"
    // kind: warning | info | danger
    property string kind: "warning"
    property string message: ""
    property alias action: actionSlot.data
    radius: Tokens.radiusMd
    color: bgFor(kind)
    border.color: fgFor(kind); border.width: 1
    implicitHeight: row.implicitHeight + Tokens.spacing(3)
    // 无障碍：提示条作为静态文本暴露整条消息（内部 Text 仅显示，不含语义）
    Accessible.role: Accessible.StaticText
    Accessible.name: root.message

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Tokens.spacing(2)
        spacing: Tokens.spacing(2)
        Text {
            objectName: "bannerText"
            text: root.message
            color: fgFor(root.kind)
            font.pixelSize: Tokens.fontLabel
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        Item { id: actionSlot; Layout.preferredHeight: 24 }
    }
    function fgFor(k) {
        return k === "danger" ? Tokens.danger : (k === "info" ? Tokens.info : Tokens.warning);
    }
    function bgFor(k) {
        return k === "danger" ? Tokens.dangerBg : (k === "info" ? Tokens.infoBg : Tokens.warningBg);
    }
}
