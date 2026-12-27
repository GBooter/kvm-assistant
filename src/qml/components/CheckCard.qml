// 环境九项检测卡片（【方案】§5 CheckCard、设计图场景 8）：
// 三态圆点（绿/黄/红）+ 标题 + 状态徽标 + 一句结论（detail）+ 修复建议（guidance）+ 可选自动动作按钮。
// 文案/三态/动作标签全部来自 EnvController（envmanagerlogic 复用 envdetector 口径），QML 不重复判定。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Card {
    id: root
    objectName: "checkCard"
    property string title: ""
    property string detail: ""
    property bool ok: false
    // 状态键：外部仍用 green | yellow | red（EnvController/QML 矩阵断言依赖），
    // 同时兼容 success | warning | danger 语义别名（内部归一化到三态键）。
    property string state: ""
    property string stateText: ""
    property string guidance: ""
    property string actionLabel: ""
    property bool actionEnabled: false
    property string actionObjectName: "checkActionButton"
    signal actionTriggered()

    function stateKey() {
        var s = root.state;
        if (s === "")
            s = root.ok ? "green" : "red";
        switch (s) {
        case "success": return "green";
        case "warning": return "yellow";
        case "danger":  return "red";
        default:        return s;
        }
    }
    function stateColor() {
        switch (stateKey()) {
        case "green":  return Tokens.success;
        case "yellow": return Tokens.warning;
        default:       return Tokens.danger;
        }
    }

    function stateBg() {
        switch (stateKey()) {
        case "green":  return Tokens.successBg;
        case "yellow": return Tokens.warningBg;
        default:       return Tokens.dangerBg;
        }
    }
    function stateIcon() {
        switch (stateKey()) {
        case "green":  return "check";
        case "yellow": return "warn";
        default:       return "x";
        }
    }

    implicitHeight: Math.max(84, layout.implicitHeight + root.pad * 2)

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: root.pad
        spacing: 5

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Rectangle {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                Layout.alignment: Qt.AlignVCenter
                radius: Tokens.radiusLg
                color: root.stateBg()
                Icon {
                    anchors.centerIn: parent
                    name: root.stateIcon()
                    size: Tokens.iconMd
                    color: root.stateColor()
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        objectName: "checkTitle"
                        text: root.title
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        font.bold: true
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Text {
                        objectName: "checkStateText"
                        visible: text !== ""
                        text: root.stateText
                        color: root.stateColor()
                        font.pixelSize: Tokens.fontSmall
                        font.bold: true
                    }
                }
                Text {
                    objectName: "checkDetail"
                    visible: text !== ""
                    text: root.detail
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontLabel
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
            }
        }
        Text {
            objectName: "checkGuidance"
            visible: text !== ""
            text: root.guidance
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        D.Button {
            objectName: root.actionObjectName
            visible: root.actionLabel !== ""
            enabled: root.actionEnabled
            text: root.actionLabel
            highlighted: root.actionEnabled
            height: Tokens.controlHeightSm
            leftPadding: 10; rightPadding: 10
            font.pixelSize: Tokens.fontSmall
            Layout.alignment: Qt.AlignLeft
            onClicked: root.actionTriggered()
        }
    }
}
