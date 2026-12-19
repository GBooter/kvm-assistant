// 主页快捷卡（【方案】§5 QuickAction、【分配】§3.1：创建/导入/打开 ISO 库三卡）
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    objectName: "quickAction"
    property string title: ""
    property string caption: title
    property string subtitle: ""
    signal clicked()

    implicitHeight: 72
    radius: Tokens.radius(12)
    color: mouse.containsMouse ? Tokens.surface3 : Tokens.surface
    border.color: Tokens.surface3
    border.width: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(3)
        spacing: 4
        Text {
            text: root.title
            color: Tokens.textPrimary
            font.pixelSize: 14
            font.bold: true
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        Text {
            visible: root.subtitle !== ""
            text: root.subtitle
            color: Tokens.textSecondary
            font.pixelSize: 12
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: root.clicked()
    }
}
