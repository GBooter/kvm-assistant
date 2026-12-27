// 静态说明折叠为一行（【方案】§5 CollapsibleHelp，配置窗口规则）
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "collapsibleHelp"
    property string text: ""
    property bool expanded: false
    implicitHeight: Math.max(24, helpText.implicitHeight + 4)
    RowLayout {
        id: row
        anchors.left: parent.left; anchors.right: parent.right
        spacing: Tokens.spacing(1)
        // 帮助提示：改用语义图标（info）替代字符「?」，与全站线性图标风格一致
        Icon {
            objectName: "helpIcon"
            name: "info"
            size: Tokens.iconMd
            color: Tokens.info
            Layout.preferredWidth: 16
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            id: helpText
            text: root.text
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            elide: root.expanded ? Text.ElideNone : Text.ElideRight
            wrapMode: root.expanded ? Text.Wrap : Text.NoWrap
            Layout.fillWidth: true
        }
        // 展开/收起是独立可操作控件：补键盘可达、焦点环与无障碍名称
        Item {
            Layout.preferredWidth: 24; Layout.preferredHeight: 20
            Rectangle {
                anchors.fill: parent
                anchors.margins: -Tokens.focusRingWidth
                radius: Tokens.radiusSm
                color: helpToggle.pressed ? Tokens.pressed
                     : (helpToggle.containsMouse ? Tokens.hover : "transparent")
                border.color: Tokens.focusRing
                border.width: helpToggle.activeFocus ? Tokens.focusRingWidth : 0
                z: 5
            }
            MouseArea {
                id: helpToggle
                objectName: "helpToggle"
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: root.expanded ? qsTr("收起说明") : qsTr("展开说明")
                Accessible.description: root.text
                onClicked: root.expanded = !root.expanded
                Keys.onReturnPressed: root.expanded = !root.expanded
                Keys.onEnterPressed: root.expanded = !root.expanded
                Keys.onSpacePressed: root.expanded = !root.expanded
            }
        }
    }
}
