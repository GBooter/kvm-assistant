// 分节标题 + 细分隔线（【方案】§5 SectionTitle，配置窗口静态说明折叠规则）
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "sectionTitle"
    property string text: ""
    implicitHeight: col.implicitHeight + Tokens.spacing(2)
    ColumnLayout {
        id: col
        anchors.left: parent.left; anchors.right: parent.right
        RowLayout {
            Layout.fillWidth: true
            Text {
                objectName: "sectionLabel"
                text: root.text
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontLabel; font.bold: true
                Layout.fillWidth: true
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Tokens.surface3 }
    }
}
