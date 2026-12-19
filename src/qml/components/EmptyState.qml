// 空列表占位（【方案】§5 EmptyState）
import QtQuick 2.15
import "."

Item {
    id: root
    objectName: "emptyState"
    property string message: qsTr("暂无内容")
    Column {
        anchors.centerIn: parent
        spacing: Tokens.spacing(2)
        Rectangle {
            objectName: "emptyIcon"
            anchors.horizontalCenter: parent.horizontalCenter
            width: 40; height: 40; radius: 20
            color: Tokens.surface3
        }
        Text {
            objectName: "emptyText"
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.message
            color: Tokens.textTertiary
            font.pixelSize: 13
        }
    }
}
