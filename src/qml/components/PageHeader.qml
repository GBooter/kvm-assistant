// 页标题 + 副标题 + 右侧动作（【方案】§5 PageHeader）
// 简化规则：envReady=true 时主页不渲染副标题（由调用方控制 subtitle 是否传值）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "pageHeader"
    property string title: ""
    property string subtitle: ""
    property alias actions: actionsRow.data
    implicitHeight: col.implicitHeight

    ColumnLayout {
        id: col
        anchors.left: parent.left; anchors.right: parent.right
        spacing: Tokens.spacing(1)
        RowLayout {
            Layout.fillWidth: true
            Text {
                objectName: "headerTitle"
                text: root.title
                color: Tokens.textPrimary
                font.pixelSize: 20; font.bold: true
                Layout.fillWidth: true
            }
            Row { id: actionsRow; spacing: Tokens.spacing(2); layoutDirection: Qt.RightToLeft }
        }
        Text {
            objectName: "headerSubtitle"
            visible: root.subtitle !== ""
            text: root.subtitle
            color: Tokens.textSecondary
            font.pixelSize: 13
            Layout.fillWidth: true
        }
    }
}
