// 环境九项检测卡片（【方案】§5 CheckCard、设计图场景 8）：
// 三态圆点（绿/黄/红）+ 标题 + 状态徽标 + 一句结论（detail）+ 修复建议（guidance）+ 可选自动动作按钮。
// 文案/三态/动作标签全部来自 EnvController（envmanagerlogic 复用 envdetector 口径），QML 不重复判定。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "."

Card {
    id: root
    objectName: "checkCard"
    property string title: ""
    property string detail: ""
    property bool ok: false
    property string state: ""          // green | yellow | red（空时按 ok 回落）
    property string stateText: ""
    property string guidance: ""
    property string actionLabel: ""
    property bool actionEnabled: false
    property string actionObjectName: "checkActionButton"
    signal actionTriggered()

    function stateKey() {
        if (root.state !== "")
            return root.state;
        return root.ok ? "green" : "red";
    }
    function stateColor() {
        switch (stateKey()) {
        case "green":  return Tokens.success;
        case "yellow": return Tokens.warning;
        default:       return Tokens.danger;
        }
    }

    implicitHeight: Math.max(96, layout.implicitHeight + root.pad * 2)

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: root.pad
        spacing: Tokens.spacing(1)

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Rectangle {
                Layout.preferredWidth: 10
                Layout.preferredHeight: 10
                radius: 5
                color: root.stateColor()
            }
            Text {
                objectName: "checkTitle"
                text: root.title
                color: Tokens.textPrimary
                font.pixelSize: 13
                font.bold: true
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                objectName: "checkStateText"
                visible: text !== ""
                text: root.stateText
                color: root.stateColor()
                font.pixelSize: 11
                font.bold: true
            }
        }
        Text {
            objectName: "checkDetail"
            visible: text !== ""
            text: root.detail
            color: Tokens.textSecondary
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        Text {
            objectName: "checkGuidance"
            visible: text !== ""
            text: root.guidance
            color: Tokens.textTertiary
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        D.Button {
            objectName: root.actionObjectName
            visible: root.actionLabel !== ""
            enabled: root.actionEnabled
            text: root.actionLabel
            highlighted: root.actionEnabled
            Layout.alignment: Qt.AlignLeft
            onClicked: root.actionTriggered()
        }
    }
}
