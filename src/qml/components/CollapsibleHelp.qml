// 静态说明折叠为一行（【方案】§5 CollapsibleHelp，配置窗口规则）
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "collapsibleHelp"
    property string text: ""
    property bool expanded: false
    implicitHeight: 24   // RowLayout 的 implicitHeight 常为 0，固定单行高度避免与上方控件重叠
    RowLayout {
        id: row
        anchors.left: parent.left; anchors.right: parent.right
        spacing: Tokens.spacing(1)
        Text {
            objectName: "helpText"
            text: "?"; color: Tokens.info
            font.pixelSize: 12; font.bold: true
            Layout.preferredWidth: 16
        }
        Text {
            text: root.text
            color: Tokens.textTertiary
            font.pixelSize: 12
            elide: root.expanded ? Text.ElideNone : Text.ElideRight
            wrapMode: root.expanded ? Text.Wrap : Text.NoWrap
            Layout.fillWidth: true
        }
        MouseArea {
            Layout.preferredWidth: 24; Layout.preferredHeight: 20
            onClicked: root.expanded = !root.expanded
        }
    }
}
