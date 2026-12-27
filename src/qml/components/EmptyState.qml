// 空列表占位（【方案】§5 EmptyState）
// 阶段 4：灰圆底座内补语义线性图标（默认 info），避免空态只剩一个无信息量的灰圆。
import QtQuick 2.15
import "."

Item {
    id: root
    objectName: "emptyState"
    property string message: qsTr("暂无内容")
    property string icon: "info"
    Column {
        anchors.centerIn: parent
        spacing: Tokens.spacing(2)
        Rectangle {
            objectName: "emptyIcon"
            anchors.horizontalCenter: parent.horizontalCenter
            width: 40; height: 40; radius: height / 2
            color: Tokens.surface3
            Icon {
                anchors.centerIn: parent
                name: root.icon
                size: Tokens.iconHero
                color: Tokens.textTertiary
                Accessible.ignored: true
            }
        }
        Text {
            objectName: "emptyText"
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.message
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontLabel
        }
    }
}
