// 状态胶囊：运行/暂停/关机/已保存/异常/未就绪（【方案】§5 StatusBadge）
// 文案走 qsTr 便于中英切换；颜色取 Tokens 语义色 + 配套浅背景。
import QtQuick 2.15
import "."

Rectangle {
    id: root
    objectName: "statusBadge"
    // state: running | paused | off | saved | error | notready
    property string state: "off"
    property string customText: ""
    radius: Tokens.spacing(2)
    height: Tokens.spacing(4) + 4
    width: label.implicitWidth + Tokens.spacing(4)
    color: bgFor(state)
    border.color: fgFor(state); border.width: 1

    readonly property string text: customText !== "" ? customText : labelFor(state)

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: fgFor(root.state)
        font.pixelSize: 12
    }

    function labelFor(s) {
        switch (s) {
        case "running":  return qsTr("运行中");
        case "paused":   return qsTr("已暂停");
        case "saved":    return qsTr("已保存状态");
        case "error":    return qsTr("异常");
        case "notready": return qsTr("未就绪");
        default:         return qsTr("已关机");
        }
    }
    function fgFor(s) {
        switch (s) {
        case "running":  return Tokens.success;
        case "paused":   return Tokens.warning;
        case "saved":    return Tokens.info;
        case "error":    return Tokens.danger;
        case "notready": return Tokens.warning;
        default:         return Tokens.textSecondary;
        }
    }
    function bgFor(s) {
        switch (s) {
        case "running":  return Tokens.successBg;
        case "paused":   return Tokens.warningBg;
        case "saved":    return Tokens.infoBg;
        case "error":    return Tokens.dangerBg;
        case "notready": return Tokens.warningBg;
        default:         return Tokens.surface2;
        }
    }
}
