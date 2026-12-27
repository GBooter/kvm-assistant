// 状态胶囊（对齐设计稿 .badge：圆角胶囊 + 语义浅底 + 圆点）
import QtQuick 2.15
import "."

Rectangle {
    id: root
    objectName: "statusBadge"
    // state: running | paused | off | saved | error | notready
    property string state: "off"
    property string customText: ""
    readonly property string text: customText !== "" ? customText : labelFor(state)
    // 最大宽度：长池名/长挂载目标（如「默认池：xxx」「已挂载到 xxx」）截断省略，避免撑破标题行/表格列。
    property real maxWidth: 240
    radius: height / 2
    height: 21
    width: Math.min(badgeRow.implicitWidth + 16, root.maxWidth)
    color: bgFor(state)
    // 无障碍：状态胶囊作为静态文本暴露当前状态
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    Row {
        id: badgeRow
        anchors.centerIn: parent
        spacing: 5
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6; height: 6; radius: height / 2
            color: fgFor(root.state)
        }
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: fgFor(root.state)
            font.pixelSize: Tokens.fontCaption
            font.bold: true
            elide: Text.ElideRight
            width: Math.min(implicitWidth, Math.max(0, root.maxWidth - 27))
        }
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
